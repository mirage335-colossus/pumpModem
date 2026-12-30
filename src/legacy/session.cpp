#include "datapump/legacy/session.hpp"
#include "datapump/station_clock.hpp"
#include "datapump/legacy/if_capture.hpp"
#include "datapump/legacy/clock_pair.hpp"
#include "datapump/legacy/fec.hpp"
#include "datapump/legacy/receive_calibration.hpp"
#include "satellite_if_capture.hpp"
#include <chrono>
#include <cmath>
#include "datapump/execution.hpp"
#include "datapump/audio.hpp"
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
namespace datapump::legacy {
static_assert(sample_rate==8000,"Legacy receive calibration requires 8 kHz PCM");
namespace {
audio::Options options_for(const Settings& s) {
    audio::Options options;options.transmit_gain=s.transmit_gain;options.exclusive=s.exclusive;
    options.capture_channels=s.channel_mode;
    options.minimum_hardware_rate=s.minimum_hardware_rate;
    return options;
}
void check(const Settings& s) {
    validate(s.config);audio::validate_options(options_for(s));
    if(s.satellite_if&&(!s.observer||s.if_offsets.empty()||
       s.if_offsets.size()>1+audio::IfSlice::max_adjacent||s.if_offsets.front()!=0))
        throw std::invalid_argument("Missing or invalid Legacy IF channel plan");
    ReceiveCalibration::validate(s.rx_sample_ppm,s.rx_shift_hz);
    validate_ft_tones(s.config,s.ft_tone_hz);
    if(!s.ft_tone_hz.empty()&&(!s.ft_slot||!s.playback_ready))
        throw std::invalid_argument("FT tone path requires a direct-radio FT slot");
    if((s.playback_ready||s.playback_heartbeat||s.playback_finish)&&
       !(s.playback_ready&&s.playback_heartbeat&&s.playback_finish))
        throw std::invalid_argument("Incomplete Legacy playback interlock");
    if(s.ft_slot&&FtSlot::audio_start(s.config.mode,s.ft_slot->utc)!=s.ft_slot->utc)
        throw std::invalid_argument("Invalid FT slot");
    if((s.signing.ring||!s.signing.signer.empty()||!s.signing.public_keys.empty())&&
       (!s.signing.ring||s.signing.signer.empty()||!carries_signed_text(s.config.mode)))
        throw std::invalid_argument("Choose a local Legacy signing key and a PSK or Olivia mode");
    if(s.device.empty())throw std::invalid_argument("Select a Legacy audio device");
}
void check_format(const Settings& s,const audio::StreamFormat& f) {
    auto highest=s.config;
    if(!s.ft_tone_hz.empty())
        highest.carrier_hz=*std::max_element(s.ft_tone_hz.begin(),s.ft_tone_hz.end());
    if(upper_edge_hz(highest)>f.usable_passband_hz)throw std::runtime_error("Legacy signal exceeds the audio device passband");
}
void check_text(const std::string& text) {
    if(text.empty()||text.size()>text_byte_limit||text.find('\0')!=std::string::npos)
        throw std::invalid_argument("Legacy text must contain 1 to 32768 non-NUL bytes");
}
struct CaptureSegment {
    const audio::CaptureMonitor& observer;
    explicit CaptureSegment(const audio::CaptureMonitor& cb):observer(cb) {
        if(observer)observer({},sample_rate);
    }
    ~CaptureSegment() {if(observer)try {observer({},0);}catch(...) {}}
};
using InputDelivery=std::function<bool(std::span<const float>,std::chrono::steady_clock::time_point,CaptureTiming)>;

// One implementation owns the physical capture, calibration, IF projection,
// timestamping and discontinuity behavior shared by Session and the
// synchronous satellite survey API.
void capture_input(const Settings& s,std::stop_token stop,
                   const std::function<void()>& on_ready,
                   const InputDelivery& output,
                   const std::function<void()>& on_gap) {
    auto options=options_for(s);
    const auto input_rate=s.satellite_if?detail::SatelliteIfCapture::rate:sample_rate;
    std::optional<detail::SatelliteIfCapture> wide;
    if(s.satellite_if) {
        wide.emplace(s);
        options.resampling_band=audio::ResamplingBand::wide_audio;
    }
    auto calibration=std::make_unique<ReceiveCalibration>(s.rx_sample_ppm,s.rx_shift_hz);
    ReceiveCalibrationCalendar calendar(s.rx_sample_ppm);
    std::optional<audio::TimePrediction> stamp;
    if(wide||(s.observer&&(s.timed_observer||s.capture_observer))) {
        options.request_capture_timing=true;
        options.capture_timing=[&](const auto& prediction){stamp=prediction;};
    }
    const auto gap=[&] {
        if(s.observer)s.observer({},sample_rate);
        if(on_gap)on_gap();
    };
    options.capture_discontinuity=[&] {
        stamp.reset();
        if(wide)wide->reset();
        calibration=std::make_unique<ReceiveCalibration>(s.rx_sample_ppm,s.rx_shift_hz);
        calendar.reset();
        gap();
    };
    const auto deliver=[&](std::span<const float> block,std::span<const Monitor::IfSlice> extra,
                           std::chrono::steady_clock::time_point end,CaptureTiming timing) {
        if(wide&&s.if_observer)s.if_observer(block,extra,end,timing);
        else if(s.observer&&s.capture_observer)
            s.capture_observer(block,sample_rate,end,timing);
        else if(s.observer&&s.timed_observer)
            s.timed_observer(block,sample_rate,end);
        else if(s.observer)s.observer(block,sample_rate);
        return output?output(block,end,timing):!stop.stop_requested();
    };
    bool ready_called=false;
    const auto mark_ready=[&] {
        if(on_ready&&!std::exchange(ready_called,true))on_ready();
    };
    audio::capture(input_rate,s.device,[&](std::span<const float> block) {
        if(block.empty())return !stop.stop_requested();
        mark_ready();
        using namespace std::chrono;
        const auto arrival=station_clock::endpoint()?detail::clock_pair().steady:steady_clock::now();
        auto end=arrival;
        using Source=CaptureTiming::Source;
        CaptureTiming timing{Source::arrival};
        std::optional<steady_clock::time_point> input_anchor;
        if(stamp&&stamp->quality!=audio::TimingQuality::unavailable) {
            const auto pair=detail::clock_pair();
            const auto wall=duration<long double>(pair.wall.time_since_epoch()).count();
            const auto first_offset=stamp->utc_seconds-wall;
            const auto physical_rate=input_rate*(wide?1+s.rx_sample_ppm*1.e-6:1.);
            const auto sample_step=station_clock::endpoint()&&std::isfinite(stamp->seconds_per_frame)&&stamp->seconds_per_frame>0?
                static_cast<long double>(stamp->seconds_per_frame):1.L/physical_rate;
            const auto end_offset=first_offset+static_cast<long double>(block.size())*sample_step;
            if(pair.reliable&&std::isfinite(end_offset)&&end_offset>=-2&&end_offset<=.01L) {
                input_anchor=pair.steady+duration_cast<steady_clock::duration>(duration<long double>(first_offset));
                end=pair.steady+duration_cast<steady_clock::duration>(duration<long double>(end_offset));
                timing.source=Source::provider;
                timing.callback_lag_us=static_cast<std::int32_t>(std::llround(-end_offset*1e6L));
            } else timing.source=Source::uncertain;
        }
        stamp.reset();
        if(wide)return wide->push(block,end,timing,deliver,gap);
        std::vector<float> corrected;
        if(calibration->active()) {
            if(timing.source==Source::arrival)timing.source=Source::extrapolated;
            calendar.input(input_anchor,block.size(),end);
            corrected=calibration->process(block);
            block=corrected;
            end=calendar.output(block.size(),calibration->delay());
            if(block.empty())return !stop.stop_requested();
        }
        return deliver(block,{},end,timing);
    },stop,[&](const auto& format){
        if(wide&&(format.logical_rate!=input_rate||format.hardware_rate<input_rate||
                  !(format.usable_passband_hz>=19500)))
            throw std::runtime_error("Legacy satellite IF requires 48 kHz capture through 19.5 kHz");
        check_format(s,format);
        mark_ready();
    },std::move(options));
}
// The output worker owns one interlock for each physical send. Its normal
// release can report a failure. During unwinding preserve the first error.
struct PlaybackGate {
    const Settings& settings;
    bool ready=false,finished=false;
    explicit PlaybackGate(const Settings& s):settings(s) {}
    PlaybackGate(const PlaybackGate&)=delete;
    void finish() {
        if(!std::exchange(finished,true)&&settings.playback_finish)settings.playback_finish();
    }
    ~PlaybackGate() {try{finish();}catch(...){}}
};
}
void capture_if(const Settings& s,std::stop_token stop,std::function<void()> on_ready) {
    if(!s.satellite_if||!s.if_observer||!s.observer)
        throw std::invalid_argument("Legacy IF capture requires satellite IF settings and both observers");
    check(s);
    CaptureSegment segment{s.observer};
    try {
        capture_input(s,stop,on_ready,{},{});
    } catch(...) {
        if(!stop.stop_requested())throw;
    }
}
struct Session::Impl {
    mutable execution::Mutex mutex;
    Settings settings;
    Snapshot current;
    execution::Task worker;
    struct Loopback {Settings output;std::string text;};
    std::optional<Loopback> pending;
    bool closing=false;
    std::uint64_t event_serial=0;
    std::size_t retained_text=0;
    ~Impl(){worker.request_stop();if(worker.joinable())worker.join();}
    template<class Action>void update(Action action) {std::lock_guard lock(mutex);action(current);++current.revision;}
    void append(std::string_view text,bool tx,std::string key={},std::uint64_t sample_end=0) {
        if(text.empty())return;
        update([&](auto& out) {
            out.events.push_back({++event_serial,tx,std::string(text),std::move(key),0,sample_end});retained_text+=text.size();
            while(retained_text>65536&&!out.events.empty()) {
                retained_text-=out.events.front().text.size();out.events.erase(out.events.begin());
            }
        });
    }
    std::optional<Loopback> samples(std::span<const float> input) {
        std::optional<Loopback> request;
        update([&](auto& out) {
            if(pending)request.swap(pending);
            ++out.audio_revision;out.sample_end+=input.size();
            constexpr std::size_t limit=4096;
            if(input.size()>=limit)out.recent_samples.assign(input.end()-limit,input.end());
            else {
                const auto remove=out.recent_samples.size()+input.size()>limit?out.recent_samples.size()+input.size()-limit:0;
                out.recent_samples.erase(out.recent_samples.begin(),out.recent_samples.begin()+static_cast<std::ptrdiff_t>(remove));
                out.recent_samples.insert(out.recent_samples.end(),input.begin(),input.end());
            }
        });
        return request;
    }
    void receive(std::stop_token stop,const Settings& s) {
        // The full-band FT decoder also provides the tuned channel. Do not
        // run an identical LDPC search again for the selected carrier.
        std::uint64_t decoded_end=0;
        std::unique_ptr<Receiver> receiver;
        if(!s.observer||!is_ft(s.config.mode))
            receiver=std::make_unique<Receiver>(s.config,[&](std::string_view text) {
                const auto mark=s.config.mode==Mode::morse?receiver->morse_observation().sample_end:0;
                append(text,false,{},mark?mark:decoded_end);
            });
        CaptureSegment segment{s.observer};
        execution::Mutex queue_mutex;execution::StopCondition changed;
        std::deque<std::vector<float>> queue;std::size_t queued_samples=0;
        bool done=false,overrun=false;std::string capture_error;
        execution::Task capture([&](std::stop_token capture_stop) {
            try {
                capture_input(s,capture_stop,{},[&](std::span<const float> block,
                                                    std::chrono::steady_clock::time_point,
                                                    CaptureTiming) {
                    std::lock_guard lock(queue_mutex);
                    if(block.size()>sample_rate-queued_samples) {overrun=true;changed.notify_all();return false;}
                    queue.emplace_back(block.begin(),block.end());queued_samples+=block.size();changed.notify_all();
                    return !stop.stop_requested();
                },[&] {
                    std::lock_guard lock(queue_mutex);
                    if(queue.empty()||!queue.back().empty())queue.emplace_back();
                    changed.notify_all();
                });
            }catch(const std::exception& e) {
                std::lock_guard lock(queue_mutex);if(!capture_stop.stop_requested()&&!stop.stop_requested())capture_error=e.what();
            }
            {std::lock_guard lock(queue_mutex);done=true;}changed.notify_all();
        });
        std::stop_callback stop_capture(stop,[&]{capture.request_stop();changed.notify_all();});
        // Owned by this capture. A cancelled or failed receive operation
        // stops and joins playback before releasing the shared audio lease.
        execution::Task playback;
        while(!stop.stop_requested()) {
            execution::checkpoint();
            std::vector<float> block;
            {
                std::unique_lock lock(queue_mutex);
                changed.wait(lock,stop,[&]{return done||overrun||!queue.empty();});
                if(stop.stop_requested())break;
                if(overrun)throw std::runtime_error("Legacy input overrun; receive stream interrupted");
                if(queue.empty()) {
                    if(!capture_error.empty())throw std::runtime_error(capture_error);
                    if(done)break;
                    continue;
                }
                block=std::move(queue.front());queue.pop_front();queued_samples-=block.size();
            }
            if(block.empty()) {
                // A serial gap invalidates any incomplete line in the UI.
                // Never demodulate or authenticate across missing samples.
                if(receiver)receiver->reset();
                decoded_end=0;
                update([&](auto& out){
                    ++event_serial;
                    ++out.audio_segment;out.sample_end=0;out.recent_samples.clear();
                    out.status="Input interrupted · listening resumed";
                });
                continue;
            }
            decoded_end+=block.size();
            // Receiver callbacks publish text immediately. A snapshot with
            // those bytes must already contain their corresponding PCM.
            if(auto request=samples(block);request&&!stop.stop_requested()) {
                // A real input block must arrive before opening output. Keep
                // processing the capture queue throughout signing and playback.
                playback=execution::Task([this,stop,job=std::move(*request)](std::stop_token playback_stop) {
                    // Cancel output immediately even if input teardown is
                    // slow. Losing the input also stops the owned playback.
                    std::stop_source cancel;
                    const auto stop_output=[&]{cancel.request_stop();};
                    std::stop_callback on_cancel(stop,stop_output);
                    std::stop_callback on_input_end(playback_stop,stop_output);
                    const auto tx_stop=cancel.get_token();
                    std::string error;
                    try {send(tx_stop,job.output,job.text,true);}
                    catch(const std::exception& e) {error=e.what();}
                    catch(...) {error="Unexpected Legacy playback failure";}
                    update([&](auto& out) {
                        out.transmitting=false;
                        if(!tx_stop.stop_requested()) {
                            out.error=std::move(error);
                            out.status=out.error.empty()?"Listening · live loopback":"Loopback output error";
                        }
                    });
                });
            }
            if(receiver)receiver->push(block);
        }
        capture.request_stop();capture.join();
    }
    void send(std::stop_token stop,const Settings& s,const std::string& text,bool loopback=false) {
        const bool signing=bool(s.signing.ring),announce=!s.signing.public_keys.empty();
        const auto count=announce?s.signing.public_keys.size():1;
        for(std::size_t part=0;part<count;++part) {
            if(part&&stop.stop_requested())return;
            PlaybackGate gate(s);
            // An accepted send owns its cleanup even if removed from the
            // queue before the worker first gets to run.
            if(stop.stop_requested())return;
            using namespace std::chrono;
            // Reserve the FT opening before signing. Signed UTC represents the
            // expected end of the complete on-air waveform, so a slow PSK or
            // Olivia message remains fresh when its last samples arrive.
            // At 19200 baud the IC-7100 took 0.64 s for full split
            // readback and 0.67 s to verify the final pre-PTT state.
            // Allow a pending dial step, audio open and PTT confirmation.
            const auto lead=s.playback_ready?FtSlot::radio_lead:s.ft_slot?FtSlot::audio_lead:milliseconds(0);
            std::optional<system_clock::time_point> slot_start;
            const auto clock_source=station_clock::endpoint();
            const auto clock_epoch=clock_source?clock_source->epoch():0;
            const auto check_clock=[&] {
                const auto current=station_clock::endpoint();
                if(current!=clock_source||(current&&current->epoch()!=clock_epoch))
                    throw std::runtime_error("Station clock changed before FT playback");
                if(!current&&s.ft_slot&&!s.ft_slot->clock_valid(station_clock::now(),steady_clock::now()))
                    throw std::runtime_error("Legacy clock moved before FT playback");
            };
            if(is_ft(s.config.mode)) {
                slot_start=s.ft_slot?s.ft_slot->utc:FtSlot::audio_start(s.config.mode,station_clock::now()+lead);
            }
            const auto planned_start=slot_start.value_or(station_clock::now()+lead);
            std::chrono::sys_seconds signed_completion{};
            const auto signed_body=[&](system_clock::time_point completion) {
                if(!signing)return text;
                const auto utc=floor<seconds>(completion);
                signed_completion=utc;
                const auto canonical=announce?
                    s.signing.ring->sign_public_key(s.signing.signer,s.signing.public_keys[part],utc):
                    s.signing.ring->sign_text(s.signing.signer,text,utc);
                return auth::on_air(canonical);
            };
            std::string body=text;
            const bool lines=carries_signed_text(s.config.mode)||is_contestia(s.config.mode);
            std::uint64_t total=0;
            if(signing) {
                update([&](auto& out){out.status="Signing "+std::to_string(part+1)+" of "+std::to_string(count);});
                // Varicode makes the exact duration depend on the signature
                // symbols. Begin with the bounded structural estimate, then
                // make at most two measured corrections before playback.
                auto estimate=auth::estimated_attachment(
                    announce?s.signing.public_keys[part]:text,announce);
                if(lines)estimate="\n\n\n"+estimate+"\n\n\n";
                const auto estimated_samples=transmit_samples(s.config,estimate);
                auto completion=planned_start+duration_cast<system_clock::duration>(
                    duration<double>(double(estimated_samples)/sample_rate));
                bool bounded=false;
                for(unsigned attempt=0;attempt<3;++attempt) {
                    body=signed_body(completion);
                    if(lines)body="\n\n\n"+body+"\n\n\n";
                    total=transmit_samples(s.config,body);
                    const auto actual_completion=floor<seconds>(planned_start+
                        duration_cast<system_clock::duration>(duration<double>(double(total)/sample_rate)));
                    if(abs(actual_completion-signed_completion)<=seconds(10)) {
                        bounded=true;
                        break;
                    }
                    completion=actual_completion;
                }
                if(!bounded)
                    throw std::runtime_error("Could not predict Legacy signed-message completion within 10 seconds");
            }
            else {
                if(lines)body="\n\n\n"+body+"\n";
                total=transmit_samples(s.config,body);
            }
            const auto wire_size=body.size();
            update([&](auto& out){
                out.tx_samples=total;out.generated_samples=0;out.tx_part=part+1;out.tx_parts=count;
            });
            std::size_t encoded=0,previous_percent=0;
            const std::string action=announce?"Signed key "+std::to_string(part+1)+" of "+std::to_string(count):
                signing?"Signed text":loopback?"Live loopback · transmitting and listening":"Transmitting · simplex";
            Transmitter transmitter(s.config,std::move(body),[&](std::string_view sent){
                // Echo the actual encoded characters, including the labelled
                // signature/key data. Only drained playback commits a draft.
                append(sent,true);
                if(!signing)return;
                encoded+=sent.size();
                const auto percent=encoded*100/wire_size;
                if(percent!=previous_percent) {
                    previous_percent=percent;
                    update([&](auto& out){out.status=action+" · "+std::to_string(percent)+"% encoded";});
                }
            },s.ft_tone_hz);
            if(is_ft(s.config.mode)) {
                // Never roll a reserved handoff into a later slot.
                update([](auto& out){out.status="Waiting for UTC transmit slot…";});
                while(!stop.stop_requested()&&station_clock::now()<*slot_start-lead) {
                    check_clock();
                    execution::sleep_for(clock_source?microseconds(100):milliseconds(2));
                }
                check_clock();
                if(s.ft_slot&&station_clock::now()>*slot_start-lead+FtSlot::tolerance)
                    throw std::runtime_error("Legacy audio handoff missed the FT slot");
            }
            if(stop.stop_requested())return;
            update([&](auto& out){out.status=signing?action+" · 0% encoded":action;});
            const auto opened=[&](const audio::StreamFormat& format) {
                check_format(s,format);
                if(signing&&abs(station_clock::now()-planned_start)>seconds(10))
                    throw std::runtime_error("Legacy signed UTC became stale before playback");
                if(!s.playback_ready&&!s.ft_slot)return;
                if(gate.ready)throw std::runtime_error("Legacy playback device reopened during transmission");
                check_clock();
                if(s.playback_ready&&slot_start&&station_clock::now()>=*slot_start)
                    throw std::runtime_error("Legacy audio missed the FT slot before keying");
                const auto deadline=steady_clock::now()+lead;
                if(s.playback_ready&&(stop.stop_requested()||!s.playback_ready(stop)||stop.stop_requested()))
                    throw std::runtime_error("Legacy transmitter did not confirm readiness");
                if(slot_start) {
                    // Bound the keyed wait even if UTC steps backward. Refuse
                    // to start late if keying itself overran the opening.
                    if(s.playback_ready&&station_clock::now()>=*slot_start)
                        throw std::runtime_error("Legacy transmitter missed the FT slot while keying");
                    while(!stop.stop_requested()&&station_clock::now()<*slot_start) {
                        check_clock();
                        if(!clock_source&&steady_clock::now()>=deadline)
                            throw std::runtime_error("Legacy clock moved during FT keying");
                        execution::sleep_for(clock_source?microseconds(100):milliseconds(2));
                    }
                    check_clock();
                    if(station_clock::now()>*slot_start+FtSlot::tolerance)
                        throw std::runtime_error("Legacy FT slot lost before playback");
                }
                gate.ready=true;
            };
            std::uint64_t rendered=0;
            audio::playback(sample_rate,s.device,[&](std::span<float> out) {
                if(stop.stop_requested())return std::size_t{};
                if((s.playback_ready||s.ft_slot)&&!gate.ready)throw std::runtime_error("Legacy output is not ready");
                const auto n=transmitter.read(out);
                if(n) {
                    if(!loopback)samples(out.first(n));
                    update([&](auto& state){state.generated_samples+=n;});
                    if(s.playback_heartbeat&&(stop.stop_requested()||!s.playback_heartbeat()))
                        throw std::runtime_error("Legacy transmitter lost readiness during playback");
                    rendered+=n;
                }
                return n;
            },stop,opened,audio::output_channels(s.mono,s.channel_mode),options_for(s));
            gate.finish();
            if((s.playback_ready||s.ft_slot)&&!stop.stop_requested()&&(!gate.ready||rendered!=total))
                throw std::runtime_error("Legacy playback ended before the complete waveform");
            if(!stop.stop_requested()&&signing)
                append(announce?"Signed public key sent\n":text+'\n',true,s.signing.signer);
            else if(!stop.stop_requested()&&!lines)append("\n",true);
        }
        if(!stop.stop_requested()&&!announce)update([&](auto& out){out.sent_bytes=text.size();});
    }
    void launch(bool tx,std::string text={}) {
        Settings s;
        {
            std::lock_guard lock(mutex);
            if(closing)throw std::runtime_error("Legacy session is closing");
            if(current.active)throw std::runtime_error("Legacy audio is already active");
            check(settings);
            if(tx)check_text(text);
            s=settings;current.active=true;current.listening=!tx;current.transmitting=tx;current.error.clear();
            current.live_loopback=false;
            ++current.audio_segment;current.sample_end=0;current.recent_samples.clear();
            if(tx){++current.transmission;current.sent_bytes=0;current.tx_samples=current.generated_samples=0;}
            current.status=tx?"Transmitting · simplex":"Listening · simplex";++current.revision;
        }
        if(worker.joinable())worker.join();
        worker=execution::Task([this,s,tx,text=std::move(text)](std::stop_token stop) {
            try {if(tx)send(stop,s,text);else receive(stop,s);}
            catch(const std::exception& e) {if(!stop.stop_requested())update([&](auto& out){out.error=e.what();});}
            catch(...) {if(!stop.stop_requested())update([](auto& out){out.error="Unexpected Legacy audio failure";});}
            update([&](auto& out) {
                pending.reset();
                out.active=out.listening=out.transmitting=false;
                out.status=!out.error.empty()?"Legacy audio error":stop.stop_requested()?"Legacy audio stopped":tx?"Text sent":"Legacy input closed";
            });
        });
    }
};
Session::Session():impl_(std::make_unique<Impl>()){}
Session::~Session()=default;
void Session::configure(const Settings& settings) {
    check(settings);std::lock_guard lock(impl_->mutex);
    if(impl_->current.active)throw std::runtime_error("Stop Legacy audio before changing settings");
    impl_->settings=settings;
}
void Session::listen(){impl_->launch(false);}
void Session::transmit_text(const std::string& text){impl_->launch(true,text);}
void Session::test_loopback_text(const Settings& output,const std::string& text) {
    check(output);check_text(text);
    auto& p=*impl_;
    std::lock_guard lock(p.mutex);
    auto& state=p.current;
    if(p.closing||!state.listening||state.transmitting||p.worker.get_stop_token().stop_requested())
        throw std::runtime_error("Live loopback needs an active Legacy input");
    p.pending.emplace(Impl::Loopback{output,text});
    state.live_loopback=state.transmitting=true;
    ++state.transmission;state.sent_bytes=0;state.tx_samples=state.generated_samples=0;
    state.error.clear();state.status="Live loopback · waiting for input…";++state.revision;
}
void Session::cancel(){impl_->worker.request_stop();}
Snapshot Session::poll()const{std::lock_guard lock(impl_->mutex);return impl_->current;}
Snapshot Session::take_snapshot() {
    std::lock_guard lock(impl_->mutex);
    // A long signature can otherwise copy thousands of old single-character
    // events under the audio mutex on every UI poll.
    std::vector<TextEvent> events;
    events.swap(impl_->current.events);
    impl_->retained_text=0;
    auto snapshot=impl_->current;
    snapshot.events=std::move(events);
    return snapshot;
}
bool Session::active()const{std::lock_guard lock(impl_->mutex);return impl_->current.active;}
void Session::close(){std::lock_guard lock(impl_->mutex);impl_->closing=true;impl_->worker.request_stop();}
bool Session::ready_to_close()const{return !active();}
}
