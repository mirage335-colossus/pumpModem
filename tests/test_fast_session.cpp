#include "fast_test_key.hpp"
#include "datapump/fast/session.hpp"
#include "../src/fast/cable_loopback.hpp"
#include "../src/fast/session_state.hpp"
#include "../src/fast/session_time.hpp"
#include "../src/fast/telemetry.hpp"
#include "../src/fast/fsk_schedule.hpp"
#include "../src/fast/fsk_parallel.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/file_transfer.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/audio.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <fstream>
#include <iostream>
#include <limits>
#include <mutex>
#include <numbers>
#include <random>
#include <thread>

using namespace datapump;
using namespace std::chrono_literals;
namespace fixture {
std::atomic<unsigned> opened=0,active=0,played=0;
std::atomic<audio::ChannelMode> last_channels=audio::ChannelMode::stereo;
std::atomic<double> last_gain=1.0;
std::atomic<bool> last_exclusive=false;
std::atomic<bool> capture_gain_requested=false;
std::atomic<double> capture_gain_db=0.;
std::atomic<unsigned> capture_gain_changes=0;
std::atomic<unsigned> capture_fine_gain_changes=0;
std::atomic<std::size_t> clipped_capture_samples=0;
std::mutex mutex;
std::condition_variable_any input_ready;
std::vector<float> input;
std::vector<float> output;
std::string capture_device,playback_device;
std::size_t offset=0,capture_limit=0;
std::optional<std::uint32_t> capture_format_rate;
std::optional<double> capture_usable_passband;
bool hold=false,record=false,loopback=false,pace_playback=false,capture_may_block=false;
bool model_capture_gain=false,expose_capture_gain=false;
bool satellite_if_fixture=false;
double satellite_if_shift_hz=0.,satellite_if_slope_hz_s=0.,satellite_if_dial_step_hz=0.;
double satellite_if_dial_step_after_s=1.;
bool satellite_if_lsb=false;
class UpperSsbIf {
    static constexpr std::size_t taps=129,delay=taps/2;
    std::array<double,taps> hilbert_{};
    std::array<float,taps> history_{};
    std::uint64_t sample_=0;
    double phase_=0.;
public:
    UpperSsbIf() {
        for(std::size_t lag=0;lag<taps;++lag) {
            const double n=static_cast<double>(lag)-static_cast<double>(delay);
            if(n==0.||std::fmod(std::abs(n),2.)<.5)continue;
            const double window=.42-.5*std::cos(2.*std::numbers::pi*lag/(taps-1))+
                .08*std::cos(4.*std::numbers::pi*lag/(taps-1));
            hilbert_[lag]=2./(std::numbers::pi*n)*window;
        }
    }
    void apply(std::span<float> samples,double carrier,double slope_hz_s,double dial_step_hz,
               double dial_step_after_s,bool lsb,std::uint32_t rate) {
        for(auto& sample:samples) {
            history_[sample_%taps]=sample;
            double quadrature=0.;
            for(std::size_t lag=0;lag<taps;++lag)
                quadrature+=hilbert_[lag]*history_[(sample_+taps-lag)%taps];
            const float delayed=history_[(sample_+taps-delay)%taps];
            const double t=static_cast<double>(sample_)/rate;
            // The callback's offset is logical dial minus actual radio dial;
            // a positive physical dial step therefore moves received IF down.
            const double frequency=carrier+slope_hz_s*t-(t>=dial_step_after_s?dial_step_hz:0.);
            const double phase=phase_;
            phase_+=2.*std::numbers::pi*frequency/rate;
            if(phase_>2.*std::numbers::pi)phase_=std::remainder(phase_,2.*std::numbers::pi);
            const double side=lsb?-1.:1.;
            sample=2.F*static_cast<float>(delayed*std::cos(phase)-side*quadrature*std::sin(phase));
            ++sample_;
        }
    }
};
std::optional<double> capture_unity_gain;
std::optional<double> capture_maximum_gain;
float capture_adc_noise=0.F;
bool playback_active=false;
std::chrono::milliseconds block_period=50ms;
std::optional<long double> capture_utc_origin;
std::atomic<bool> fail_playback=false;
std::atomic<bool> capture_gap=false;
void reset(std::vector<float> samples={},bool pause=false,bool record_output=false,bool loop=false,bool fail=false,bool paced=false,
           std::chrono::milliseconds period=50ms) {
    std::lock_guard lock(mutex);
    input=std::move(samples);offset=0;capture_limit=0;hold=pause;record=record_output;
    loopback=loop;pace_playback=paced;playback_active=false;capture_may_block=false;
    model_capture_gain=false;expose_capture_gain=false;capture_gain_requested=false;
    satellite_if_fixture=false;satellite_if_shift_hz=0.;satellite_if_slope_hz_s=0.;
    satellite_if_dial_step_hz=0.;satellite_if_dial_step_after_s=1.;satellite_if_lsb=false;
    capture_unity_gain.reset();capture_maximum_gain.reset();capture_adc_noise=0.F;
    capture_gain_db=0.;capture_gain_changes=0;capture_fine_gain_changes=0;clipped_capture_samples=0;
    capture_device.clear();playback_device.clear();
    capture_format_rate.reset();capture_usable_passband.reset();
    capture_utc_origin.reset();
    block_period=period;fail_playback=fail;output.clear();
    capture_gap=false;
    input_ready.notify_all();
}
void link_live_pcm() {
    reset({},true,false,true);
    // This controlled PCM provider can wait for the bounded Session FIFO,
    // as supported by the host capture transport. Cable tests keep the
    // default nonblocking provider.
    capture_may_block=true;
}
}
// Device fixture replaces hardware symbols only in this executable. It never
// feeds transmitter decisions into the sampled receiver.
namespace datapump::audio {
namespace {
class FixtureCaptureGain final : public CaptureGain {
public:
    std::optional<double> gain_db() override {
        std::lock_guard lock(mutex_);
        if(!open_)return {};
        return fixture::capture_gain_db.load();
    }
    std::optional<double> set_gain_db(double target) override {
        std::lock_guard lock(mutex_);
        if(!open_)return {};
        return apply(target);
    }
    std::optional<double> capture_unity_gain_db() override {return unity_;}
    std::optional<double> capture_maximum_gain_db() override {return maximum_;}
    std::optional<double> step_fine_gain_db(int direction,double maximum_step_db) override {
        std::lock_guard lock(mutex_);
        if(!open_)return {};
        const auto gain=fixture::capture_gain_db.load();
        if((direction!=1&&direction!=-1)||maximum_step_db<.5)return gain;
        const auto next=apply(gain+.5*direction);
        if(next!=gain)++fixture::capture_fine_gain_changes;
        return next;
    }
    void close() {
        std::lock_guard lock(mutex_);
        open_=false;
        fixture::capture_gain_db=original_;
    }
private:
    double apply(double target) {
        const auto level=std::clamp(std::round(2.*target)/2.,-15.,maximum_.value_or(15.));
        if(fixture::capture_gain_db.exchange(level)!=level)++fixture::capture_gain_changes;
        return level;
    }
    const double original_=fixture::capture_gain_db.load();
    const std::optional<double> unity_=fixture::capture_unity_gain;
    const std::optional<double> maximum_=fixture::capture_maximum_gain;
    std::mutex mutex_;
    bool open_=true;
};

void capture_fixture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,std::stop_token stop,
                     const StreamFormatCallback& format,const Options& options) {
    ++fixture::opened;++fixture::active;
    struct Done {~Done(){--fixture::active;}} done;
    const auto utc_origin=[&] {
        std::lock_guard lock(fixture::mutex);
        fixture::capture_device=device;
        return fixture::capture_utc_origin;
    }();
    struct GainLease {
        std::shared_ptr<FixtureCaptureGain> control;
        ~GainLease(){if(control)control->close();}
    } lease{options.exclusive&&options.request_capture_gain&&fixture::expose_capture_gain?
        std::make_shared<FixtureCaptureGain>():nullptr};
    fixture::capture_gain_requested=options.request_capture_gain;
    if(format) {
        std::uint32_t reported_rate=rate;
        double reported_passband=rate*.49;
        {
            std::lock_guard lock(fixture::mutex);
            if(fixture::capture_format_rate)reported_rate=*fixture::capture_format_rate;
            if(fixture::capture_usable_passband)reported_passband=*fixture::capture_usable_passband;
        }
        StreamFormat stream{reported_rate,reported_rate,reported_passband,4096};
        stream.capture_transport={CaptureTransportKind::fixed_nominal_audio,reported_rate,reported_rate};
        stream.capture_callback_may_block=fixture::capture_may_block;
        stream.capture_gain=lease.control;
        format(stream);
    }
    std::size_t delivered=0;
    fixture::UpperSsbIf ssb_if;
    const auto noise_peak=fixture::capture_adc_noise;
    std::minstd_rand noise_engine(1027);
    std::uniform_real_distribution<float> adc_noise(-noise_peak,noise_peak);
    while(!stop.stop_requested()) {
        std::vector<float> block;
        {
            std::unique_lock lock(fixture::mutex);
            if(fixture::loopback && fixture::playback_active &&
               !fixture::input_ready.wait(lock,stop,[]{
                   return !fixture::playback_active || fixture::offset<fixture::input.size();
               }))break;
            if(fixture::capture_limit && delivered>=fixture::capture_limit)break;
            const auto maximum=fixture::capture_limit?
                std::min<std::size_t>(rate/20,fixture::capture_limit-delivered):rate/20;
            const auto n=std::min(maximum,fixture::input.size()-fixture::offset);
            if(n) {block.assign(fixture::input.begin()+static_cast<std::ptrdiff_t>(fixture::offset),fixture::input.begin()+static_cast<std::ptrdiff_t>(fixture::offset+n));fixture::offset+=n;}
            else if(!fixture::hold)block.assign(maximum,0);
        }
        if(fixture::model_capture_gain) {
            const auto gain=static_cast<float>(std::pow(10.,fixture::capture_gain_db.load()/20.));
            std::size_t clipped=0;
            for(auto& sample:block) {
                sample*=gain;
                // Converter noise is independent of the upstream hardware gain.
                if(noise_peak>0.F)sample+=adc_noise(noise_engine);
                clipped+=std::abs(sample)>=1.F;
                sample=std::clamp(sample,-1.F,1.F);
            }
            fixture::clipped_capture_samples.fetch_add(clipped);
        }
        if(fixture::capture_gap.exchange(false)&&options.capture_discontinuity)
            options.capture_discontinuity();
        if(fixture::satellite_if_fixture&&!block.empty()) {
            // The Fast playback already contains its audio carrier.
            ssb_if.apply(block,12000.+fixture::satellite_if_shift_hz,
                fixture::satellite_if_slope_hz_s,fixture::satellite_if_dial_step_hz,
                fixture::satellite_if_dial_step_after_s,fixture::satellite_if_lsb,rate);
        }
        if(options.capture_monitor&&!block.empty())options.capture_monitor(block,rate);
        if(!block.empty()) {
            if(utc_origin&&options.capture_timing)
                options.capture_timing({*utc_origin+static_cast<long double>(delivered)/rate,
                    .01,1./rate,TimingQuality::bounded,0.});
            delivered+=block.size();
            if(!consume(block))break;
        }
        // Capacity decoding is intentionally exercised against the production
        // bounded FIFO. Feed Fast's 50 ms blocks at audio pace; the old 3 ms
        // fixture clock imposed an unrelated 16.7x real-time requirement.
        std::this_thread::sleep_for(rate>=44100?fixture::block_period:3ms);
    }
}
}
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,std::stop_token stop,StreamFormatCallback format) {
    capture_fixture(rate,device,consume,stop,format,{});
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,std::stop_token stop,StreamFormatCallback format,ChannelMode channels) {
    fixture::last_channels=channels;
    const bool paced_playback=[&] {
        std::lock_guard lock(fixture::mutex);
        fixture::playback_device=device;
        if(fixture::loopback)fixture::playback_active=true;
        return fixture::loopback||fixture::pace_playback;
    }();
    struct PlaybackEnded {
        bool active;
        ~PlaybackEnded() {
            if(active) {
                {std::lock_guard lock(fixture::mutex);fixture::playback_active=false;}
                fixture::input_ready.notify_all();
            }
        }
    } ended{fixture::loopback};
    ++fixture::active;struct Done {~Done(){--fixture::active;}} done;
    if(fixture::fail_playback.load())throw Error("fixture playback failure");
    if(format)format({rate,rate,rate*.49,4096});
    std::vector<float> block(rate/20);
    while(!stop.stop_requested()) {
        if(fixture::fail_playback.load())throw Error("fixture playback failure");
        auto n=source(block);if(!n)break;++fixture::played;
        {
            std::lock_guard lock(fixture::mutex);
            const auto end=block.begin()+static_cast<std::ptrdiff_t>(n);
            if(fixture::record)fixture::output.insert(fixture::output.end(),block.begin(),end);
            if(fixture::loopback)fixture::input.insert(fixture::input.end(),block.begin(),end);
        }
        if(fixture::loopback)fixture::input_ready.notify_one();
        // The cable loopback fixture represents a physical audio device: keep
        // its captured sample clock contiguous instead of draining playback
        // many times faster than capture. Other tests retain the fast fixture.
        std::this_thread::sleep_for(paced_playback&&rate>=44100?fixture::block_period:3ms);
    }
}
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,std::stop_token stop,StreamFormatCallback format,Options options) {
    fixture::last_gain=options.transmit_gain;fixture::last_exclusive=options.exclusive;
    capture_fixture(rate,device,consume,stop,format,options);
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,std::stop_token stop,StreamFormatCallback format,ChannelMode channels,Options options) {
    fixture::last_gain=options.transmit_gain;fixture::last_exclusive=options.exclusive;
    playback(rate,device,source,stop,std::move(format),channels);
}
}
namespace {
void check(bool value,const char* message){if(!value)throw Error(message);}
template<class P> void await(P predicate,const char* message) {
    const auto deadline=std::chrono::steady_clock::now()+10s;
    while(!predicate()){if(std::chrono::steady_clock::now()>deadline)throw Error(message);std::this_thread::sleep_for(5ms);}
}
template<class P> void await_cable(P predicate,const char* message) {
    const auto deadline=std::chrono::steady_clock::now()+45s;
    while(!predicate()){if(std::chrono::steady_clock::now()>deadline)throw Error(message);std::this_thread::sleep_for(5ms);}
}
void fast_cancel() {
    const auto path=std::filesystem::temp_directory_path()/("datapump-fast-session-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    {std::ofstream file(path,std::ios::binary);std::string bytes(65536,'x');file.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));}
    struct Remove {std::filesystem::path path;~Remove(){std::error_code ec;std::filesystem::remove(path,ec);}} cleanup{path};
    fast::Session session;fast::Settings s;s.device="fixture";s.key=fast_test::key(Bytes(32,0x72));session.configure(s);
    check(s.mono&&s.channel_mode==audio::ChannelMode::left_mono,"Default cable API settings must drive the left output channel");
    const auto before=fixture::played.load();session.transmit(path);
    await([&]{return fixture::played>before;},"fast playback did not start");
    check(fixture::last_channels.load()==audio::ChannelMode::left_mono,"Session lost default cable left output routing");
    check(fixture::last_gain==1.0&&!fixture::last_exclusive,"Fast default changed output volume or required exclusive audio");
    bool blocked=false;try{session.configure(s);}catch(const Error&){blocked=true;}
    check(blocked,"active fast settings changed midstream");session.cancel();
    await([&]{return !session.active();},"fast cancellation did not release audio");
    auto result=session.poll();check(result.cancelled&&!result.complete&&!result.physical_complete&&!result.file,"cancelled fast TX claimed reception");
    s.transmit_gain=.0001;s.exclusive=audio::exclusive_supported();session.configure(s);
    fixture::reset({},true);session.listen();await([]{return fixture::active>0;},"fast capture did not start");
    check(fixture::last_gain==s.transmit_gain&&fixture::last_exclusive==s.exclusive,"Fast capture lost selected audio options");
    session.close();
    await([&]{return session.ready_to_close();},"fast shutdown blocked");
    result=session.poll();check(!result.complete&&!result.physical_complete&&!result.file,"capture cancellation manufactured completion");
}
void passive_capture_observer() {
    fast::Settings settings;settings.device="fixture";settings.key=fast_test::key(Bytes(32,0x62));
    settings.exclusive=audio::exclusive_supported();
    const auto block_size=settings.profile.sample_rate/20;
    for(const bool gap:{false,true}) {
        fixture::reset(std::vector<float>(block_size,.0125f),true);
        std::mutex mutex;
        std::vector<std::pair<std::size_t,std::uint32_t>> events;
        std::vector<float> observed;
        fast::Session session;session.configure(settings);
        session.set_capture_observer([&](std::span<const float> pcm,std::uint32_t rate) {
            std::lock_guard lock(mutex);
            events.emplace_back(pcm.size(),rate);
            observed.insert(observed.end(),pcm.begin(),pcm.end());
        });
        session.listen();
        await([&]{std::lock_guard lock(mutex);return observed.size()==block_size;},"Passive Fast observer missed native capture PCM");
        if(gap) {
            fixture::capture_gap=true;
            await([&]{return !session.active();},"Fast capture gap did not stop the foreground receiver");
            const auto result=session.poll();
            check(!result.complete&&!result.physical_complete&&result.error.find("discontinuity")!=std::string::npos,
                "Passive Fast observer changed foreground discontinuity failure");
        } else {
            std::atomic<unsigned> replacement_starts=0,replacement_samples=0,replacement_ends=0;
            session.set_capture_observer([&](std::span<const float> pcm,std::uint32_t rate) {
                if(!rate)++replacement_ends;
                else if(pcm.empty())++replacement_starts;
                else replacement_samples.fetch_add(pcm.size());
                throw Error("passive observer fixture failure");
            });
            {
                std::lock_guard lock(fixture::mutex);
                fixture::input.insert(fixture::input.end(),block_size,.025f);
            }
            await([&]{return replacement_samples==block_size;},"Fast observer could not attach during an active capture");
            check(session.active(),"Passive observer exception stopped Fast capture");
            session.cancel();await([&]{return !session.active();},"Fast observer capture did not cancel");
            check(replacement_starts==1&&replacement_ends==1,"Replaced Fast observer lost capture boundary events");
        }
        std::lock_guard lock(mutex);
        check(!events.empty()&&events.front()==std::pair<std::size_t,std::uint32_t>{0,settings.profile.sample_rate}&&
            events.back()==std::pair<std::size_t,std::uint32_t>{0,0},"Passive Fast observer lost stream boundary events");
        check(std::count(events.begin(),events.end(),std::pair<std::size_t,std::uint32_t>{0,settings.profile.sample_rate})==(gap?2:1),
            "Passive Fast observer lost or invented a capture gap");
        check(observed==std::vector<float>(block_size,.0125f),"Passive Fast observer changed borrowed PCM");
        check(!settings.exclusive||fixture::capture_gain_requested,"Passive Fast observer displaced exclusive gain control");
    }
}
void text_audio_roundtrip() {
    const auto text=std::string("Fast text: café\nline two")+std::string(1,'\0')+" tail";
    for(bool encrypted:{false,true})for(bool attachment:{false,true}) {
        if(attachment&&!encrypted)continue;
        fast::Settings s;s.device="fixture";s.profile=fast::capacity_profile(fast::Channel::wire);
        // Keep the session roundtrip on a modest current capacity profile.
        // The fixture still streams the fixed 20-second training at audio pace;
        // use the same short pulse as the general CLI audio roundtrips.
        s.profile.constellation=4;s.profile.code_rate=fast::CodeRate::three_quarters;
        s.profile.interleave_depth=1;s.profile.symbol_rate=12000;s.profile.carrier_hz=10000;
        s.profile.rolloff=.20;
        s.channel_mode=encrypted?audio::ChannelMode::right_mono:audio::ChannelMode::stereo;
        s.mono=encrypted; // Explicit local routing overrides stay usable.
        s.transmit_gain=encrypted?1.75:.1;s.exclusive=encrypted&&audio::exclusive_supported();
        if(encrypted)s.key=fast_test::key(Bytes(32,37));
        // Pass fresh PCM between two ordinary live Session endpoints using
        // their automatic clock-based acquisition.
        fixture::link_live_pcm();
        const auto path=std::filesystem::temp_directory_path()/("datapump-fast-session-file-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
        struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code error;std::filesystem::remove(path,error);}} cleanup{path};
        fast::Session tx;tx.configure(s);
        fast::Session rx;rx.configure(s);
        const auto opened=fixture::opened.load(),played=fixture::played.load();
        const auto receive_started=std::chrono::steady_clock::now();
        rx.listen();
        await([&]{return fixture::opened>opened;},"Live text capture did not open");
        if(attachment) {
            std::ofstream file(path,std::ios::binary);file.write(text.data(),static_cast<std::streamsize>(text.size()));file.close();
            tx.transmit(path);
        } else tx.transmit_text(text);
        try {await_cable([&]{return !tx.active();},"text audio TX did not finish");}
        catch(const Error& error) {
            const auto pending=tx.poll();
            throw Error(std::string(error.what())+" (fraction "+std::to_string(pending.transmit_fraction)+
                ", expected seconds "+std::to_string(pending.estimated_seconds)+")");
        }
        const auto sent=tx.poll();
        check(fixture::last_channels.load()==audio::output_channels(s.mono,s.channel_mode),"Session ignored explicit local output routing");
        check(fixture::last_gain==s.transmit_gain&&fixture::last_exclusive==s.exclusive,"Fast playback lost selected gain or exclusive access");
        if(!sent.error.empty())throw Error("Live text playback failed. "+sent.error);
        check(sent.source_bytes==text.size()&&sent.encrypted==encrypted,
              "text audio source or encryption selection changed");
        check(sent.estimated_seconds>6.25&&sent.transmit_fraction==1&&sent.playback_complete,
              "TX estimate and terminal playback evidence missing");
        auto after_playback=sent;
        fast::detail::finish_worker(after_playback,true);
        check(!after_playback.cancelled&&after_playback.playback_complete,
              "A late stop revoked completed audio playback");
        check(sent.waveform_epoch.value_or(0)>0,"Live TX did not expose its original acquisition epoch");
        check(!sent.authenticated&&!sent.complete,"text TX claimed remote authentication or completion");
        check(fixture::played>played,"text transmission did not produce audio");
        await_cable([&]{return !rx.active();},"text audio RX did not finish");
        const auto received=rx.poll();
        if(!received.complete || !received.physical_complete || !received.file || !received.error.empty()) {
            std::size_t delivered=0,total=0;
            {std::lock_guard lock(fixture::mutex);delivered=fixture::offset;total=fixture::input.size();}
            std::cerr<<"text RX: "<<received.status<<"; error="<<received.error
                <<"; encrypted="<<encrypted<<"; attachment="<<attachment
                <<"; physical_end="<<received.physical_complete<<"; intervals="<<received.intervals
                <<"; wall_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-receive_started).count()
                <<"; session_seconds="<<received.elapsed_seconds
                <<"; delivered_samples="<<delivered<<"/"<<total<<"; sample_rate="<<s.profile.sample_rate
                <<"; last_telemetry_samples="<<(received.diagnostics?received.diagnostics->samples:0)
                <<"; coding_cycles="<<received.coding_cycles<<"; failed_cycles="<<received.failed_cycles
                <<"; ldpc_frames="<<received.ldpc_frames<<"; ldpc_failed="<<received.ldpc_failed_frames
                <<"; ldpc_iterations="<<received.ldpc_iterations<<'\n';
        }
        check(received.complete&&received.physical_complete&&received.file&&received.error.empty(),
              "text audio reception did not observe a valid physical end");
        check(received.capture_queue_capacity_samples>0&&
              received.peak_capture_backlog_samples<=received.capture_queue_capacity_samples,
              "Bounded ordinary capture exceeded its PCM FIFO reserve");
        check(Bytes(received.file->bytes().begin(),received.file->bytes().end())==Bytes(text.begin(),text.end()),"text audio changed UTF-8, newline or zero bytes");
        check(received.file->is_attachment()==attachment&&
            received.file->filename()==(attachment?path.filename().string():std::string{}),
            "Live text/file attachment classification or filename changed");
        check(received.encrypted==encrypted&&received.authenticated==encrypted,
              "public text was labelled authenticated or encryption state lost");
        check(encrypted?(received.authenticated_groups>0&&received.checksum_groups==0):
                        (received.authenticated_groups==0&&received.checksum_groups>0),
              "text authentication and public checksum counters were confused");
        // Deterministically exercise a stop between publication of this real
        // physical-end result and the worker's separate teardown update.
        auto stopping_after_end=received;stopping_after_end.active=stopping_after_end.listening=true;
        fast::detail::finish_worker(stopping_after_end,true);
        check(!stopping_after_end.active&&!stopping_after_end.cancelled&&stopping_after_end.complete&&
              stopping_after_end.physical_complete&&stopping_after_end.file==received.file&&
              stopping_after_end.authenticated==received.authenticated&&stopping_after_end.status==received.status,
              "A stop during teardown revoked an already published physical-end result");
        if(encrypted)s.key.reset();else s.key=fast_test::key(Bytes(32,38));
        rx.configure(s);
        check(rx.poll().encrypted==encrypted&&rx.poll().authenticated==encrypted,
              "changing the next transfer's mode relabelled completed content");
        bool rejected=false;
        try{rx.transmit_text(std::string(fast::text_byte_limit+1,'x'));}catch(const Error&){rejected=true;}
        check(rejected&&!rx.active()&&rx.poll().file==received.file,"oversized text disturbed a completed reception");
    }
}
void satellite_if_roundtrip() {
    // Exercise Fast's production SSB encoder and receiver against a real-valued
    // 48 kHz IF waveform. The receive path must find the keyed opening several
    // kilohertz from the nominal 12 kHz centre and return ordinary virtual AF
    // to the passive observer.
    const std::string text="AB3PI EM10";
    fast::Settings tx_settings;tx_settings.device="fixture";
    tx_settings.profile=fast::profile(fast::Channel::ssb);
    tx_settings.key=fast_test::sequence_key();
    // Record the actual SSB Session output once. The capture fixture
    // replays it without wall-clock pacing, so this exercises the production
    // transmitter and receiver while keeping the test bounded.
    fixture::reset({},false,true,false);
    fast::Session tx;tx.configure(tx_settings);tx.transmit_text(text);
    await_cable([&]{return !tx.active();},"Fast satellite IF source transmission did not finish");
    const auto sent=tx.poll();
    check(sent.error.empty()&&sent.source_bytes==text.size(),
          "Fast satellite IF transmitter did not finish the local source");
    std::vector<float> sent_waveform;
    {std::lock_guard lock(fixture::mutex);sent_waveform=fixture::output;}
    check(!sent_waveform.empty(),"Fast satellite IF fixture did not record the production SSB waveform");

    check(sent.waveform_epoch.has_value(),"Missing Fast source epoch");
    const long double capture_origin=*sent.waveform_epoch;
    const auto run_receive=[&](double displacement,bool lsb,double slope_hz_s,
                               double dial_step_hz,double step_after_s,bool change_generation) {
        fixture::reset(sent_waveform,false,false,false,false,false,1ms);
        {
            std::lock_guard lock(fixture::mutex);
            fixture::satellite_if_fixture=true;
            fixture::satellite_if_shift_hz=displacement;
            fixture::satellite_if_slope_hz_s=slope_hz_s;
            fixture::satellite_if_dial_step_hz=dial_step_hz;
            fixture::satellite_if_dial_step_after_s=step_after_s;
            fixture::satellite_if_lsb=lsb;
            fixture::capture_may_block=true;
            // Actual post-playback silence from the mock ADC covers the
            // projection delays. EOF alone must not complete the transfer.
            fixture::capture_limit=sent_waveform.size()+48000*5;
            fixture::capture_utc_origin=capture_origin;
        }
        fast::Settings rx_settings=tx_settings;
        rx_settings.satellite_if=[=](double utc)->std::optional<audio::TuningSegment> {
            const bool stepped=dial_step_hz!=0.&&utc>=double(capture_origin)+step_after_s;
            const bool changed=change_generation&&utc>=double(capture_origin)+3.;
            const double boundary=double(capture_origin)+(change_generation?3.:step_after_s);
            const auto end=(!stepped&&dial_step_hz!=0.)||(!changed&&change_generation)?
                boundary:double(capture_origin)+1000.;
            return audio::TuningSegment{.offset_hz=slope_hz_s*(utc-double(capture_origin))-
                    (stepped?dial_step_hz:0.),
                .rate_hz_s=slope_hz_s,.until_utc=end,.generation=changed?2u:1u,
                .capture_correction_ms=0,.satellite_if=true,
                .if_band={-4500.,7500.,1500.,1200.},.if_lsb=lsb};
        };
        // Resolve the opening epoch from the dated capture, just as in live
        // reception. The sender's epoch is never a decoder input.
        std::mutex observer_mutex;
        std::vector<std::uint32_t> observer_rates;
        fast::Session rx;rx.configure(rx_settings);
        rx.set_capture_observer([&](std::span<const float> samples,std::uint32_t rate) {
            if(!samples.empty()) {
                std::lock_guard lock(observer_mutex);
                observer_rates.push_back(rate);
            }
        });
        rx.listen();
        await_cable([&]{return !rx.active();},"Fast satellite IF receiver did not observe completion");
        const auto received=rx.poll();
        if(change_generation) {
            check(!received.complete&&!received.physical_complete&&!received.file&&
                  received.error.find("tuning changed")!=std::string::npos,
                  "Fast satellite IF tuning change did not fail an incomplete receive");
            return;
        }
        if(!received.complete||!received.physical_complete||!received.authenticated||
           !received.file||!received.error.empty())
            throw Error("Fast satellite IF keyed reception failed at displacement "+
                std::to_string(displacement)+" Hz: "+received.status+" / "+received.error);
        check(Bytes(received.file->bytes().begin(),received.file->bytes().end())==
              Bytes(text.begin(),text.end()),"Fast satellite IF changed its received payload");
        std::lock_guard lock(observer_mutex);
        check(!observer_rates.empty()&&
              std::ranges::all_of(observer_rates,[](std::uint32_t rate){return rate==8000;}),
              "Fast satellite IF capture observer received raw IF instead of virtual AF");
    };
    run_receive(-4000.,false,0.,0.,1.,false);
    // LSB exercises the opposite-sideband receiver path while a 25 Hz/s
    // Doppler slope and a +400 Hz physical radio dial step move the same
    // generation's IF carrier across a scheduled tuning-segment boundary.
    // A negative RF offset reverses sign in LSB. The two cases exercise
    // opposite signed residuals at the input to Fast's ordinary receiver.
    run_receive(-4000.,true,25.,400.,2.,false);

    fast::Settings bad_format;bad_format.device="fixture";
    bad_format.profile=fast::profile(fast::Channel::ssb);
    bad_format.key=fast_test::sequence_key();
    bad_format.satellite_if=[](double utc)->std::optional<audio::TuningSegment> {
        return audio::TuningSegment{.offset_hz=0.,.rate_hz_s=0.,.until_utc=utc+1.,
            .generation=1,.capture_correction_ms=0,.satellite_if=true,
            .if_band={-4500.,7500.,1500.,6000.}};
    };
    fixture::reset();
    {
        std::lock_guard lock(fixture::mutex);
        fixture::capture_format_rate=32000;
        fixture::capture_usable_passband=15680.;
    }
    fast::Session rejected;rejected.configure(bad_format);rejected.listen();
    await([&]{return !rejected.active();},"Fast accepted an undersampled satellite IF capture");
    const auto unavailable=rejected.poll();
    check(!unavailable.complete&&!unavailable.physical_complete&&
          (unavailable.error.find("IF")!=std::string::npos||unavailable.status.find("IF")!=std::string::npos),
          "Fast satellite IF did not reject a capture lacking usable IF bandwidth");

    // A retuned IF generation is a capture boundary. Reuse the real session
    // burst and change generation after it has begun, without a hardware wait.
    run_receive(0.,false,0.,0.,1.,true);
}
void tape_replay_epoch(bool mark_enabled=false) {
    constexpr std::uint64_t recorded_epoch=1767225600;
    const std::string text="Recorded Fast transmission";
    fast::Settings settings;
    settings.device="fixture";
    settings.key=fast_test::sequence_key();
    settings.profile=fast::resolve_snr_preset(fast::Channel::acoustic_short,-6).profile;
    settings.receive_epoch=recorded_epoch;
    settings.mark_tape=mark_enabled;
    fast::StreamEncoder encoder(settings.profile,settings.key,
        fast::xz_source(fast::byte_source(Bytes(text.begin(),text.end()))),fast::SourceEncoding::xz);
    fast::Transmitter transmitter(settings.profile,[&](auto bits){return encoder.next_interval(bits);},
        {},{settings.key,recorded_epoch});
    std::vector<float> recording(settings.profile.sample_rate/4);
    std::array<float,4096> block;
    while(const auto count=transmitter.read(block))
        recording.insert(recording.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
    fixture::reset(std::move(recording));
    fast::Session receiver;
    receiver.configure(settings);
    receiver.listen();
    await_cable([&]{return !receiver.active();},"Tape replay did not complete under its explicitly entered epoch");
    const auto result=receiver.poll();
    if(!result.complete)throw Error("Tape replay failed: "+result.status+" ("+result.error+")");
    check(result.waveform_epoch==recorded_epoch&&result.physical_complete&&result.authenticated&&result.file&&
          std::ranges::equal(result.file->bytes(),Bytes(text.begin(),text.end())),
          "Replay did not recover the authenticated source and selected epoch from PCM");
}
void exclusive_capture_gain() {
    fast::Settings settings;
    settings.device="fixture";
    settings.key=fast_test::sequence_key();
    settings.profile=fast::resolve_snr_preset(fast::Channel::acoustic_short,-6).profile;
    settings.receive_epoch=1767225600;
    const auto rate=settings.profile.sample_rate;
    std::vector<float> overload(rate*5/4);
    for(std::size_t i=0;i<overload.size();++i)
        overload[i]=static_cast<float>(1.8*std::sin(2.*std::numbers::pi*997.*i/rate));

    const auto start=[&](fast::Session& session,std::vector<float> samples,bool exclusive,bool available) {
        fixture::reset(std::move(samples));
        fixture::model_capture_gain=true;
        fixture::expose_capture_gain=available;
        settings.exclusive=exclusive;
        session.configure(settings);
        session.listen();
        await([&]{return fixture::clipped_capture_samples>rate/40;},
            "Capture fixture did not reproduce pre-conversion overload");
    };
    const auto check_unsupported=[&](bool exclusive,bool available) {
        fast::Session session;
        start(session,overload,exclusive,available);
        await([&]{return fixture::clipped_capture_samples>rate/5;},
            "Fixed-gain capture did not continue past overload");
        check(fixture::capture_gain_requested==exclusive&&fixture::capture_gain_changes==0&&
              !session.poll().capture_gain_db,"Unsupported capture adjusted the input setting");
        session.cancel();
        await([&]{return !session.active();},"Capture without gain capability did not stop");
    };
    check_unsupported(false,true);
    if(!audio::exclusive_supported())return;
    check_unsupported(true,false);

    const auto await_backoff=[](const fast::Session& session) {
        await([&]{const auto gain=session.poll().capture_gain_db;return gain&&*gain<0.;},
            "Exclusive Fast receive did not back off a clipping input");
    };
    {
        fast::Session session;
        start(session,overload,true,true);
        await_backoff(session);
        session.cancel();
        await([&]{return !session.active();},"Gain-adjusted capture did not stop on cancellation");
        check(fixture::capture_gain_db==0.&&!session.poll().physical_complete,
              "Cancelled gain-adjusted capture left gain changed or claimed completion");
    }

    // Apply the hardware model to a continuous stream, including both the
    // overload and a real keyed Fast waveform. The receiver still has to
    // recover its opening, source, and physical terminal from captured PCM.
    const Bytes message{'G','a','i','n',' ','c','h','e','c','k'};
    fast::StreamEncoder encoder(settings.profile,settings.key,
        fast::xz_source(fast::byte_source(message)),fast::SourceEncoding::xz);
    fast::Transmitter transmitter(settings.profile,[&](auto bits){return encoder.next_interval(bits);},
        {},{settings.key,*settings.receive_epoch});
    auto recording=std::move(overload);
    recording.resize(recording.size()+rate/4);
    std::array<float,4096> block;
    while(const auto count=transmitter.read(block))
        recording.insert(recording.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));

    fast::Session receiver;
    start(receiver,std::move(recording),true,true);
    await_backoff(receiver);
    await_cable([&]{return !receiver.active();},"Exclusive gain-adjusted Fast reception did not finish");
    const auto result=receiver.poll();
    if(!result.complete)throw Error("Exclusive gain-adjusted reception failed: "+result.status+" ("+result.error+")");
    check(result.physical_complete&&result.authenticated&&result.file&&
          std::ranges::equal(result.file->bytes(),message),"Gain change altered the authenticated transfer or physical end");
    check(fixture::capture_gain_changes>0&&fixture::capture_gain_db==0.,
          "Gain-adjusted capture did not restore the original input level");
}
void exclusive_capture_weak_start() {
    if(!audio::exclusive_supported())return;
    constexpr double starting_gain=-15.;
    const Bytes message{'W','e','a','k',' ','i','n','p','u','t'};
    fast::Settings settings;
    settings.exclusive=true;
    settings.key=fast_test::sequence_key();
    settings.profile=fast::resolve_snr_preset(fast::Channel::acoustic_short,-6).profile;
    settings.receive_epoch=1767225600;
    const auto rate=settings.profile.sample_rate;
    fast::StreamEncoder encoder(settings.profile,settings.key,
        fast::xz_source(fast::byte_source(message)),fast::SourceEncoding::xz);
    fast::Transmitter transmitter(settings.profile,[&](auto bits){return encoder.next_interval(bits);},
        {},{settings.key,*settings.receive_epoch});
    std::vector<float> waveform;
    std::array<float,4096> block;
    while(const auto count=transmitter.read(block))
        waveform.insert(waveform.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
    float peak=0.F;
    for(const auto sample:waveform)peak=std::max(peak,std::abs(sample));
    check(peak>0.F,"Weak capture test did not produce Fast PCM");
    // This electrical path puts the coded opening near the bottom of the
    // converter's useful range at the initial mixer setting.
    constexpr float opening_peak=.005F;
    const auto path_gain=opening_peak/(peak*static_cast<float>(std::pow(10.,starting_gain/20.)));
    const auto opening=std::span(waveform).first(std::min<std::size_t>(waveform.size(),rate/2));
    double opening_power=0.;
    for(const auto sample:opening)opening_power+=std::pow(sample*opening_peak/peak,2);
    std::cout<<"Weak-start fixture opening signal RMS "<<std::sqrt(opening_power/opening.size())
             <<" FS before gain adjustment, converter noise peak .002 FS\n";
    for(auto& sample:waveform)sample*=path_gain;

    struct Start {
        const char* description;
        bool noise_first;
        std::optional<double> unity;
    };
    for(const auto start:{Start{"with signal already present",false,{}},
                          Start{"after noise-only prefix",true,{}},
                          Start{"with calibrated unity",true,0.}}) {
        fixture::reset(start.noise_first?std::vector<float>(rate):waveform);
        fixture::model_capture_gain=true;
        fixture::expose_capture_gain=true;
        fixture::capture_gain_db=starting_gain;
        fixture::capture_unity_gain=start.unity;
        fixture::capture_adc_noise=.002F;
        fast::Session receiver;
        receiver.configure(settings);
        receiver.listen();
        if(start.noise_first) {
            await([&]{
                std::lock_guard lock(fixture::mutex);
                return fixture::offset>=rate*3/4;
            },"Weak capture fixture did not deliver its noise-only prefix");
            check(!receiver.poll().receiver_acquired,"Converter noise alone caused false acquisition");
            if(start.unity) {
                await([&]{return fixture::capture_gain_db>starting_gain;},
                    "Calibrated weak capture did not raise hardware gain before the opening arrived");
                check(fixture::capture_gain_db<=*start.unity,
                    "Calibrated idle capture exceeded the provider's unity setting");
            } else {
                check(fixture::capture_gain_changes==0,"Converter noise alone caused an uncalibrated gain change");
            }
            std::lock_guard lock(fixture::mutex);
            fixture::input.insert(fixture::input.end(),waveform.begin(),waveform.end());
        }
        fast::Snapshot first_adjustment;
        await([&]{
            const auto progress=receiver.poll();
            check(!progress.receiver_acquired,"Weak input did not receive gain until after acquisition");
            const bool adjusted=progress.capture_gain_db&&*progress.capture_gain_db>starting_gain&&
                progress.capture_gain_adjustments>0;
            if(adjusted)first_adjustment=progress;
            return adjusted;
        },"Exclusive capture did not raise a weak input before lock");
        await_cable([&]{return !receiver.active();},"Weak exclusive reception did not finish");
        const auto result=receiver.poll();
        if(!result.complete)throw Error("Weak exclusive reception failed: "+result.status+" ("+result.error+")");
        check(result.receiver_acquired&&result.physical_complete&&result.physical_completion_input_tick&&
              result.authenticated&&result.file&&
              std::ranges::equal(result.file->bytes(),message),
              "Weak exclusive reception lost the authenticated source or physical terminal");
        check(fixture::capture_gain_requested&&fixture::capture_gain_changes>0&&
              fixture::clipped_capture_samples==0&&fixture::capture_gain_db==starting_gain,
              "Weak capture did not restore input gain or clipped the received source");
        std::cout<<"Weak exclusive capture "<<start.description
                 <<" raised input from "<<starting_gain<<" to "<<*first_adjustment.capture_gain_db
                 <<" dB before acquisition and recovered the authenticated source\n";
    }
}
void exclusive_loopback_gain() {
    constexpr double starting_gain=15.;
    const std::string text="Gain check";
    fast::Settings settings;
    settings.device="fixture";
    settings.key=fast_test::sequence_key();
    settings.profile=fast::capacity_profile(fast::Channel::wire);
    settings.profile.constellation=4;
    settings.profile.code_rate=fast::CodeRate::three_quarters;
    settings.profile.interleave_depth=1;
    settings.profile.symbol_rate=12000;
    settings.profile.carrier_hz=10000;
    settings.profile.rolloff=.20;
    fast::SimulationSettings channel;
    channel.seed=7401;
    channel.noise_dbm_hz.reset();

    const auto start=[&](fast::Session& session,bool exclusive,bool gain_available) {
        fixture::reset({},false,false,true);
        fixture::model_capture_gain=true;
        fixture::expose_capture_gain=gain_available;
        fixture::capture_gain_db=starting_gain;
        settings.exclusive=exclusive;
        session.configure(settings);
        session.test_loopback_text(channel,text);
        // Preroll is initially quiet. Clipping comes from the real Fast
        // transmit waveform passing through the mock input stage and ADC.
        await([&]{return fixture::clipped_capture_samples>100;},
            "Loopback transmit waveform did not overload the test capture input");
        std::lock_guard lock(fixture::mutex);
        const std::string_view selected=exclusive?"default":"fixture";
        check(fixture::capture_device==selected&&fixture::playback_device==selected&&
              fixture::last_exclusive==settings.exclusive_playback(),
            "Fast loopback did not use the correct device for its sharing mode");
    };
    const auto fixed_gain=[&](bool exclusive,bool gain_available) {
        fast::Session session;
        start(session,exclusive,gain_available);
        session.cancel();
        await_cable([&]{return !session.active();},"Fixed-input loopback did not release audio");
        const auto result=session.poll();
        check(fixture::capture_gain_requested==exclusive&&fixture::capture_gain_changes==0&&
              fixture::capture_gain_db==starting_gain&&!result.capture_gain_db&&
              !result.capture_gain_start_db&&!result.capture_gain_adjustments&&!result.capture_gain_active,
              "Fixed-input loopback changed capture gain or reported a gain lease");
        check(result.capture_gain_requested==exclusive&&result.capture_gain_review.severity==
              (exclusive?fast::CaptureGainSeverity::failure:fast::CaptureGainSeverity::none),
              "Loopback did not distinguish unavailable Exclusive control from Shared audio");
    };
    fixed_gain(false,true);
    if(!audio::exclusive_supported())return;
    fixed_gain(true,false);

    {
        fast::Session split;
        settings.shared_playback=true;
        start(split,true,true);
        await([&]{return fixture::capture_gain_requested&&fixture::capture_gain_changes>0;},
            "Shared TX lost hardware input gain adjustment");
        split.cancel();
        await_cable([&]{return !split.active();},"Shared TX did not release the capture gain lease");
        check(fixture::active==0&&fixture::capture_gain_db==starting_gain,
            "Shared TX left the exclusive input gain changed");
        settings.shared_playback=false;
    }

    fast::Session session;
    start(session,true,true);
    await([&] {
        const auto progress=session.poll();
        return progress.active&&progress.capture_gain_active&&progress.capture_gain_db&&
            *progress.capture_gain_db<starting_gain&&progress.capture_gain_adjustments>0;
    },"Exclusive loopback did not report attenuation during capture");
    await_cable([&]{return !session.active();},"Exclusive gain-adjusted loopback did not finish");
    const auto result=session.poll();
    if(!result.complete)throw Error("Exclusive gain-adjusted loopback failed: "+result.status+" ("+result.error+")");
    check(result.loopback_test&&result.physical_complete&&result.authenticated&&result.file&&
          fast::detail::received_text_matches(*result.file,text),
          "Gain-adjusted loopback lost the exact authenticated source or physical terminal");
    check(fixture::active==0&&fixture::capture_gain_requested&&fixture::capture_gain_changes>0&&
          fixture::capture_gain_db==starting_gain,"Exclusive loopback did not attenuate and restore its input");
    check(result.capture_gain_start_db==starting_gain&&result.capture_gain_db&&
          *result.capture_gain_db<starting_gain&&result.capture_gain_adjustments==fixture::capture_gain_changes&&
          !result.capture_gain_active,
          "Loopback result did not retain the gain used during capture or release control at completion");
    check(result.capture_gain_review.severity!=fast::CaptureGainSeverity::failure,
          "Normal Exclusive teardown was reported as a gain control failure");
    std::cout<<"Exclusive loopback capture gain: "<<starting_gain<<" to "<<*result.capture_gain_db
             <<" dB during capture, restored to "<<fixture::capture_gain_db.load()<<" dB after "
             <<result.capture_gain_adjustments<<" adjustments\n";
}
void exclusive_high_start_gain() {
    if(!audio::exclusive_supported())return;
    const Bytes message{'H','i','g','h',' ','g','a','i','n'};
    fast::Settings settings;
    settings.exclusive=true;
    settings.key=fast_test::sequence_key();
    settings.profile=fast::resolve_snr_preset(fast::Channel::acoustic_short,-6).profile;
    settings.receive_epoch=1767225600;
    const auto rate=settings.profile.sample_rate;
    fast::StreamEncoder encoder(settings.profile,settings.key,
        fast::xz_source(fast::byte_source(message)),fast::SourceEncoding::xz);
    fast::Transmitter transmitter(settings.profile,[&](auto bits){return encoder.next_interval(bits);},
        {},{settings.key,*settings.receive_epoch});
    std::vector<float> waveform;
    std::array<float,4096> block;
    float peak=0.;
    while(const auto count=transmitter.read(block)) {
        for(const auto sample:std::span(block).first(count))peak=std::max(peak,std::abs(sample));
        waveform.insert(waveform.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
    }
    check(peak>0.F,"High-start fixture could not generate a weak preamble");
    const auto path=.16F/(peak*static_cast<float>(std::pow(10.,15./20.)));
    for(auto& sample:waveform)sample*=path;
    for(const auto initial:{-15.,0.,15.}) {
        fixture::reset(initial==0.?std::vector<float>(rate/2):std::vector<float>{});
        fixture::input.insert(fixture::input.end(),waveform.begin(),waveform.end());
        fixture::model_capture_gain=true;
        fixture::expose_capture_gain=true;
        fixture::capture_gain_db=initial;
        fixture::capture_unity_gain=0.;
        fixture::capture_maximum_gain=15.;
        fixture::capture_adc_noise=.00017F;
        fast::Session session;
        session.configure(settings);
        session.listen();
        fast::Snapshot startup;
        await([&] {
            startup=session.poll();
            return startup.capture_gain_startup_status=="Started at maximum capture volume";
        },"Exclusive reception did not initialize to the hardware's maximum from all starts");
        check(!startup.receiver_acquired&&startup.capture_gain_start_db==initial&&startup.capture_gain_db==15.,
            "Exclusive initial raise was late or lost the original gain");
        await_cable([&]{return !session.active();},"High-start Exclusive capture did not finish");
        const auto result=session.poll();
        check(result.complete&&result.physical_complete&&result.authenticated&&result.file&&
              std::ranges::equal(result.file->bytes(),message)&&fixture::capture_gain_db==initial&&
              fixture::clipped_capture_samples==0,
            "High-start Exclusive capture lost the weak source or failed to restore its mixer");
        std::cout<<"Exclusive startup "<<initial<<" to "<<*startup.capture_gain_db
                 <<" dB before acquisition · exact authenticated source\n";
    }
}
void exclusive_preamble_gain() {
    if(!audio::exclusive_supported())return;
    fast::SimulationSettings effects;
    effects.seed=7401;
    effects.noise_dbm_hz.reset();
    const auto assumptions=fast::channel_assumptions(effects);
    const auto tested=fast::resolve_snr_preset(fast::Channel::wire,
        fast::default_expected_snr(fast::Channel::wire),assumptions);
    const auto preset=fast::resolve_generous_snr_preset(tested,50.,0,assumptions);
    fast::Settings settings;
    settings.device="fixture";
    settings.key=fast_test::sequence_key();
    settings.exclusive=true;
    settings.profile=preset.profile;
    settings.receiver_assumptions=assumptions;
    settings.expected_snr_db=preset.expected_snr_db;
    const std::string text="Preamble gain check";
    fixture::reset({},false,false,true);
    fixture::model_capture_gain=true;
    fixture::expose_capture_gain=true;
    fixture::capture_adc_noise=.0001F;
    fast::Session session;
    session.configure(settings);
    session.test_loopback_text(effects,text);
    await([&]{return fixture::capture_fine_gain_changes>0;},
        "Dense Exclusive opening did not try an adjacent hardware gain step");
    const auto trial=session.poll();
    check(!trial.receiver_acquired&&trial.transmitted_samples<8ULL*settings.profile.sample_rate,
        "Dense cable gain trial missed the early training window");
    await_cable([&]{return !session.active();},"Preamble gain loopback did not finish");
    const auto result=session.poll();
    check(result.complete&&result.physical_complete&&result.authenticated&&result.file&&
          fast::detail::received_text_matches(*result.file,text)&&!result.ldpc_failed_frames,
        "Preamble gain step disturbed the terminal, first DATA, or exact source");
    check(!result.capture_preamble_gain_trial_status.empty()&&
          fixture::capture_fine_gain_changes<=2&&fixture::capture_gain_db==0.,
        "Session lost the preamble trial outcome, retried DATA gain, or failed to restore hardware");
    std::cout<<"Dense preamble hardware changes "<<fixture::capture_fine_gain_changes.load()
             <<" · "<<result.capture_preamble_gain_trial_status<<" · exact authenticated source\n";
}
void marked_tape_replay() {
    constexpr std::array<std::uint64_t,2> epochs{1767225600,1577836951};
    constexpr std::array<std::string_view,2> messages{"First marked tape source", "Second marked tape source"};
    fast::Settings settings;
    settings.device="fixture";
    settings.key=fast_test::sequence_key();
    settings.profile=fast::resolve_snr_preset(fast::Channel::acoustic_short,-6).profile;
    settings.mark_tape=true;
    std::vector<float> recording(settings.profile.sample_rate/4);
    {
        // An isolated timestamp must not occupy the receiver until an ordinary
        // preamble arrives. Begin the first actual recording immediately after it.
        fast::Transmitter orphan(settings.profile,[](auto){return false;},
            {},{settings.key,1749000000,{},{},true});
        const auto lead=recording.size();
        recording.resize(lead+fast::tape_mark_samples(settings.profile));
        check(orphan.read(std::span(recording).subspan(lead))==recording.size()-lead,
            "Could not build orphan tape timestamp fixture");
        recording.resize(recording.size()+settings.profile.sample_rate/8);
    }
    for(std::size_t n=0;n<epochs.size();++n) {
        const auto message=messages[n];
        fast::StreamEncoder encoder(settings.profile,settings.key,
            fast::xz_source(fast::byte_source(Bytes(message.begin(),message.end()))),fast::SourceEncoding::xz);
        fast::Transmitter transmitter(settings.profile,[&](auto bits){return encoder.next_interval(bits);},
            {},{settings.key,epochs[n],{},{},true});
        std::array<float,4096> block;
        while(const auto count=transmitter.read(block))
            recording.insert(recording.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
        recording.resize(recording.size()+fast::end_silence_samples(settings.profile));
    }
    fixture::reset(std::move(recording),true,false,false,false,false,20ms);
    fixture::capture_may_block=true;
    fast::Session receiver;
    receiver.configure(settings);
    for(std::size_t n=0;n<epochs.size();++n) {
        // Rearm on the same sample stream, without setting an epoch from the
        // first recording. The native GUI rearms its monitor in the same way.
        receiver.listen();
        await_cable([&]{return !receiver.active();},"Marked tape playback did not complete");
        const auto result=receiver.poll();
        const auto message=messages[n];
        if(!result.complete)throw Error("Marked tape playback failed: "+result.status+" ("+result.error+")");
        check(result.marked_tape_epoch==epochs[n]&&result.physical_complete&&result.authenticated&&result.file&&
              std::ranges::equal(result.file->bytes(),Bytes(message.begin(),message.end())),
              "Marked tape lost its public time or published a mismatched source");
    }

    const auto path=std::filesystem::temp_directory_path()/("datapump-marked-tape-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".wav");
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code error;std::filesystem::remove(path,error);}} cleanup{path};
    const auto written=fast::transmit_text_wave(settings,"Marked WAV",path);
    {
        // Remove the container epoch while leaving the PCM bytes identical.
        std::fstream file(path,std::ios::in|std::ios::out|std::ios::binary);
        std::array<char,4> tag{};
        file.seekg(36);file.read(tag.data(),tag.size());
        check(file&&std::string_view(tag.data(),tag.size())=="dpfe","Marked WAV fixture lacks its epoch chunk");
        file.seekp(36);file.write("JUNK",4);
        check(bool(file),"Could not remove the marked WAV fixture's epoch metadata");
    }
    const auto recovered=fast::receive_wave(settings,path);
    check(recovered.complete&&recovered.physical_complete&&recovered.authenticated&&recovered.file&&
        recovered.marked_tape_epoch==written.waveform_epoch&&
        std::ranges::equal(recovered.file->bytes(),Bytes{'M','a','r','k','e','d',' ','W','A','V'}),
        "Native WAV replay did not acquire the marked time directly from audio");
    settings.mark_tape=false;
    settings.receive_epoch=written.waveform_epoch;
    const auto ignored=fast::receive_wave(settings,path);
    check(!ignored.marked_tape_epoch&&ignored.complete&&ignored.physical_complete&&ignored.authenticated,
        "Manual Tape time did not acquire the ordinary waveform after an ignored mark");
    tape_replay_epoch(true);
}
void marked_public_clock_recovery() {
    constexpr auto offset=std::chrono::duration_cast<std::chrono::seconds>(48h).count();
    const auto local_epoch=std::chrono::floor<std::chrono::seconds>(
        std::chrono::system_clock::now()-120s).time_since_epoch().count();
    const fast::WaveformTimeAnchor anchor{static_cast<std::uint64_t>(local_epoch-offset),
        {0x19,0x28,0x37,0x46,0x55,0x64,0x73,0x82,0x91,0xa0,0xb9,0xc8,0xd7,0xe6,0xf5,0x04},375};
    fast::Settings settings;
    settings.device="fixture";
    settings.profile=fast::resolve_snr_preset(fast::Channel::acoustic_short,22.).profile;
#ifdef _WIN32
    settings.exclusive=true;
#endif
    settings.receive_time=true;
    settings.mark_tape=true;
    const auto rate=settings.profile.sample_rate;
    const auto leading=rate/4;
    const auto tape_samples=fast::tape_mark_samples(settings.profile);
    Bytes payload(4096);
    std::mt19937 random(92);
    std::ranges::generate(payload,[&]{return static_cast<std::uint8_t>(random());});
    auto encoded=fast::prepare_xz_attachment(fast::byte_source(std::move(payload)),"recovery.bin");
    fast::StreamEncoder encoder(settings.profile,{},std::move(encoded.encoded),encoded.source_description(),
        fast::SourceEncoding::xz,{},true,anchor);
    fast::Transmitter transmitter(settings.profile,[&](auto bits){return encoder.next_interval(bits);},
        {},{{},anchor.epoch,{},anchor.nonce,true});
    std::vector<float> recording(leading);
    std::array<float,4096> block;
    while(const auto count=transmitter.read(block))
        recording.insert(recording.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
    recording.resize(recording.size()+fast::end_silence_samples(settings.profile));

    for(bool shellcode:{false,true}) {
        settings.shellcode_mode=shellcode;
        fixture::reset(recording,true,false,false,false,false,10ms);
        fixture::capture_may_block=true;
        // Replay the same waveform in the local UTC domain. The marker and
        // primary waveform epoch remain 48 hours behind the capture clock.
        fixture::capture_utc_origin=local_epoch+anchor.milliseconds*.001L-
            static_cast<long double>(leading+tape_samples)/rate;
        fast::Session receiver;
        receiver.configure(settings);
        receiver.listen();
        await_cable([&]{return !receiver.active();},"Marked keyless Receive time did not finish");
        const auto result=receiver.poll();
        if(!result.physical_complete||result.complete||result.authenticated||result.file||
           result.status.find("refuses unauthenticated file transfers on this profile")==std::string::npos)
            throw Error("Marked keyless recovery changed Short's payload policy: "+result.status);
        if(!shellcode) {
            check(!result.clock_correction,"Marked keyless time escaped the Shellcode gate");
            continue;
        }
        if(!result.clock_correction)throw Error("Marked keyless clock recovery failed: "+result.receive_time_status);
        const auto& correction=*result.clock_correction;
        const auto elapsed=std::chrono::duration<long double>(
            std::chrono::steady_clock::now()-correction.reference).count();
        const auto local_utc=std::chrono::duration<long double>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto error=correction.utc_microseconds*.000001L+elapsed-(local_utc-offset);
        std::cout<<"Marked keyless clock recovery estimated a 48-hour offset with "<<error
                 <<" s error and "<<correction.uncertainty_seconds<<" s modeled uncertainty\n";
        check(!correction.authenticated&&std::abs(error)<.3L,
            "Marked keyless recovery did not estimate the 48-hour offset within 0.3 s");
    }
}
void damaged_cycle_continues() {
    fast::Settings s;s.device="fixture";s.profile=fast::capacity_profile(fast::Channel::wire);
    s.profile.constellation=4;s.profile.code_rate=fast::CodeRate::three_quarters;
    s.profile.interleave_depth=1;s.profile.symbol_rate=12000;s.profile.carrier_hz=10000;
    s.profile.rolloff=.20;
    const auto cycle=fast::cycle_intervals(s.profile);
    // The previous Classic fixture's 440 bytes spanned three short source
    // groups. Current capacity cycles are much larger, so size the random
    // source beyond two actual encoded capacities to retain exactly three.
    const auto source_capacity=fast::capacity_source_bytes_per_cycle(s.profile,false);
    Bytes source(2*source_capacity+512);std::uint32_t random=417;
    for(auto& byte:source){random^=random<<13;random^=random>>17;random^=random<<5;byte=static_cast<std::uint8_t>(random);}
    fast::StreamEncoder encoder(s.profile,std::nullopt,fast::xz_source(fast::byte_source(std::move(source))),fast::SourceEncoding::xz);
    std::size_t intervals=0;
    fast::Transmitter transmitter(s.profile,[&](std::span<std::uint8_t> bits) {
        if(!encoder.next_interval(bits))return false;
        // Damage the second source cycle, retaining all sampled modem markers
        // and pilots. The final source cycle must still reach its checksum.
        if(intervals/cycle==2)std::fill(bits.begin(),bits.end(),0);
        ++intervals;return true;
    });
    fixture::link_live_pcm();
    const auto opened=fixture::opened.load();
    fast::Session rx;rx.configure(s);rx.listen();
    await([&]{return fixture::opened>opened;},"Damaged cycle capture did not open");
    // Let the final interval reach the matched filter without providing the
    // complete terminal. Keep the rest of the waveform in the transmitter.
    const auto data_end=fast::simulation_source_data_end_sample(s.profile,4*cycle);
    const auto wave_end=fast::transmission_samples(s.profile,4*cycle);
    auto prefix=data_end+(wave_end-data_end)/2;
    audio::playback(s.profile.sample_rate,s.device,[&](std::span<float> output) {
        const auto sent=transmitter.read(output.first(std::min<std::uint64_t>(prefix,output.size())));
        prefix-=sent;
        return sent;
    },{},{},audio::ChannelMode::left_mono);
    check(intervals==4*cycle,"Damaged session fixture must contain bootstrap and three source cycles");
    await_cable([&]{const auto r=rx.poll();return r.coding_cycles==4||!r.active;},"Later sampled cycle was not decoded after damage");
    const auto pending=rx.poll();
    check(pending.active&&!pending.decoding_stopped&&pending.failed_cycles==1&&pending.checksum_groups==2,
        "Session stopped processing valid cycles after a damaged cycle");
    check(!pending.physical_complete&&!pending.complete&&!pending.file&&pending.source_bytes==0&&pending.error.empty(),
        "Damaged pending session exposed source or manufactured physical completion");
    check(pending.status.find("continuing decoding")!=std::string::npos&&pending.verified_bytes>0,
        "Session did not report continued decoding with missing data");
    auto stopping_before_end=pending;
    fast::detail::finish_worker(stopping_before_end,true);
    check(stopping_before_end.cancelled&&!stopping_before_end.active&&!stopping_before_end.complete&&
        !stopping_before_end.physical_complete&&!stopping_before_end.file,
        "Stopping before physical end manufactured a completed result");
    std::size_t drain=s.profile.sample_rate/10;
    audio::playback(s.profile.sample_rate,s.device,[&](std::span<float> output) {
        if(const auto sent=transmitter.read(output))return sent;
        const auto count=std::min(drain,output.size());
        std::fill_n(output.begin(),count,0.f);
        drain-=count;
        return count;
    },{},{},audio::ChannelMode::left_mono);
    await_cable([&]{return !rx.active();},"Damaged reception did not end after its verified terminal");
    const auto result=rx.poll();
    check(result.physical_complete&&!result.complete&&!result.file&&!result.error.empty()&&
        result.failed_cycles==1&&result.checksum_groups==2&&!result.decoding_stopped,
        "Damaged reception lost later verified cycles or became a complete file");
    bool refused=false;try{rx.save("/tmp/datapump-must-not-save-damaged-session.bin");}catch(const Error&){refused=true;}
    check(refused,"Session allowed saving an incomplete file");
}
}
void cable_display_during_receiver_work() {
    const auto profile=fast::capacity_profile(fast::Channel::wire);
    const auto rate=profile.sample_rate;
    const auto stream=fast::next_diagnostics_stream_id();
    fast::detail::CaptureTelemetry display(profile,stream);
    std::vector<float> tone(rate/2);
    for(std::size_t i=0;i<tone.size();++i)
        tone[i]=static_cast<float>(.25*std::sin(2*std::numbers::pi*static_cast<double>(i)/16));
    fixture::reset(std::move(tone),true);
    const auto played=fixture::played.load();
    std::atomic<std::shared_ptr<const fast::Diagnostics>> latest;
    const fast::detail::CableOptions options{profile,"fixture","fixture",audio::ChannelMode::left_mono,
        .1,0,false,2ULL*rate,std::chrono::steady_clock::now()+2s};
    fast::detail::CableCallbacks callbacks;
    callbacks.produce=[](std::span<float>) {return fast::detail::CableProduced{0,false};};
    callbacks.capture_observer=[&](std::span<const float> pcm) {display.record_pcm(pcm);return true;};
    callbacks.publish_display=[&] {if(auto frame=display.publish())latest.store(std::move(frame));};
    callbacks.consume=[&](std::span<const float> pcm,bool) {
        // Hold the first receiver call across two publications. No consumed
        // block can reach the previous post-DSP waterfall path.
        const auto deadline=std::chrono::steady_clock::now()+1s;
        std::shared_ptr<const fast::Diagnostics> first,second;
        while(std::chrono::steady_clock::now()<deadline) {
            auto frame=latest.load();
            if(frame) {
                if(!first)first=std::move(frame);
                else if(frame->samples>first->samples) {second=std::move(frame);break;}
            }
            std::this_thread::sleep_for(5ms);
        }
        check(first&&second&&second->revision>first->revision&&second->stream_id==stream&&
              second->spectrum_valid&&second->waveform_count==1024&&!second->transmitting&&
              !second->acquired&&!second->constellation_count&&!second->input_count,
              "Cable waterfall did not advance from actual PCM while receiver work was paused");
        const auto peak=std::ranges::max_element(second->spectrum_db);
        check(peak-second->spectrum_db.begin()==32&&std::abs(second->waveform_peak-.25f)<1e-6f,
              "Cable waterfall did not contain the actual capture tone");
        return fast::detail::CableConsumed{pcm.size(),true};
    };
    std::stop_source stop;
    const auto result=fast::detail::run_cable_loopback(options,callbacks,stop);
    check(result.end==fast::detail::CableEnd::receiver&&result.error.empty()&&
          result.consumed_samples<rate/4&&fixture::active==0&&fixture::played==played,
          "Cable display worker leaked audio or began playback during paused preroll");
}
void cable_transport_bounds() {
    const auto profile=fast::capacity_profile(fast::Channel::wire);
    const auto rate=profile.sample_rate;
    {
        fixture::reset({},true);
        fast::detail::CableOptions options{profile,"fixture","fixture",audio::ChannelMode::left_mono,
            .1,0,false,2ULL*rate,std::chrono::steady_clock::now()+2s};
        options.capture_start_timeout=100ms;
        fast::detail::CableCallbacks callbacks;
        callbacks.produce=[](std::span<float> pcm) {std::fill(pcm.begin(),pcm.end(),0.f);return fast::detail::CableProduced{pcm.size(),false};};
        callbacks.consume=[](std::span<const float> pcm,bool) {return fast::detail::CableConsumed{pcm.size(),false};};
        std::stop_source stop;
        const auto result=fast::detail::run_cable_loopback(options,callbacks,stop);
        check(result.end==fast::detail::CableEnd::capture_timeout&&!result.error.size()&&
              stop.stop_requested()&&result.transmitted_samples==0&&fixture::active==0,
              "Cable capture startup timeout invented playback or left audio workers running");
    }
    {
        fixture::reset({},false,false,true);
        fast::detail::CableOptions options{profile,"fixture","fixture",audio::ChannelMode::left_mono,
            .1,0,false,5ULL*rate,std::chrono::steady_clock::now()+5s};
        options.completion_grace_samples=rate/10;
        const auto source_samples=rate/2;
        const auto captured_source_end=fast::detail::cable_capture_preroll(rate)+source_samples;
        fast::detail::CableCallbacks callbacks;
        std::uint64_t produced=0;
        callbacks.produce=[&](std::span<float> pcm) {
            const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(pcm.size(),source_samples-produced));
            std::fill_n(pcm.begin(),count,.1f);produced+=count;
            return fast::detail::CableProduced{count,false};
        };
        callbacks.consume=[](std::span<const float> pcm,bool) {return fast::detail::CableConsumed{pcm.size(),false};};
        std::atomic<bool> waited=false;
        callbacks.publish_progress=[&](const fast::detail::CableProgress& progress) {
            if(progress.phase==fast::detail::CablePhase::waiting_completion)waited=true;
        };
        std::stop_source stop;
        const auto result=fast::detail::run_cable_loopback(options,callbacks,stop);
        check(result.end==fast::detail::CableEnd::no_completion&&result.error.empty()&&
              result.consumed_samples>captured_source_end&&
              result.consumed_samples<=captured_source_end+options.completion_grace_samples+4096&&
              result.transmitted_samples>source_samples&&result.captured_samples>=result.consumed_samples&&
              waited&&stop.stop_requested()&&fixture::active==0,
              "Source EOF was treated as receiver completion or failed to bound the physical quiet tail");
    }
    {
        fixture::reset({},false,false,true);
        fast::detail::CableOptions options{profile,"fixture","fixture",audio::ChannelMode::left_mono,
            .1,0,false,5ULL*rate,std::chrono::steady_clock::now()+5s};
        options.completion_grace_samples=rate;
        fast::detail::CableCallbacks callbacks;
        std::uint64_t produced=0;
        callbacks.produce=[&](std::span<float> pcm) {
            if(produced>=rate/4)return fast::detail::CableProduced{0,true};
            const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(pcm.size(),rate/4-produced));
            std::fill_n(pcm.begin(),count,.1f);produced+=count;
            return fast::detail::CableProduced{count,false};
        };
        callbacks.consume=[&](std::span<const float> pcm,bool quiet) {
            return fast::detail::CableConsumed{pcm.size(),quiet&&produced>=rate/4};
        };
        std::stop_source stop;
        const auto result=fast::detail::run_cable_loopback(options,callbacks,stop);
        check(result.end==fast::detail::CableEnd::receiver&&result.error.empty()&&
              !stop.stop_requested()&&result.transmitted_samples>rate/4&&
              result.consumed_samples>=rate/4&&fixture::active==0,
              "Physical receiver stop did not release audio after the transmitted quiet tail");
    }
    {
        fixture::reset({},false,false,true);
        fast::detail::CableOptions options{profile,"fixture","fixture",audio::ChannelMode::left_mono,
            .1,0,false,5ULL*rate,std::chrono::steady_clock::now()+5s};
        options.completion_grace_samples=2ULL*rate;
        fast::detail::CableCallbacks callbacks;
        std::uint64_t produced=0;
        std::atomic<bool> source_eof=false;
        callbacks.produce=[&](std::span<float> pcm) {
            if(produced>=rate/4) {source_eof=true;return fast::detail::CableProduced{0,false};}
            const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(pcm.size(),rate/4-produced));
            std::fill_n(pcm.begin(),count,.1f);produced+=count;
            return fast::detail::CableProduced{count,false};
        };
        callbacks.consume=[](std::span<const float> pcm,bool) {return fast::detail::CableConsumed{pcm.size(),false};};
        std::stop_source stop;
        callbacks.publish_progress=[&](const fast::detail::CableProgress& progress) {
            if(source_eof&&progress.phase==fast::detail::CablePhase::waiting_completion)stop.request_stop();
        };
        const auto result=fast::detail::run_cable_loopback(options,callbacks,stop);
        check(source_eof&&result.end==fast::detail::CableEnd::cancelled&&result.error.empty()&&
              result.transmitted_samples>rate/4&&fixture::active==0,
              "Cancellation after source EOF fabricated receiver completion or leaked audio workers");
    }
    {
        fixture::reset({},false,false,true);
        fast::detail::CableOptions options{profile,"fixture","fixture",audio::ChannelMode::left_mono,
            .1,0,false,5ULL*rate,std::chrono::steady_clock::now()+5s};
        options.completion_grace_samples=2ULL*rate;
        fast::detail::CableCallbacks callbacks;
        std::uint64_t produced=0;
        std::atomic<bool> source_eof=false;
        callbacks.produce=[&](std::span<float> pcm) {
            if(produced>=rate/4) {
                source_eof=true;fixture::fail_playback=true;
                return fast::detail::CableProduced{0,false};
            }
            const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(pcm.size(),rate/4-produced));
            std::fill_n(pcm.begin(),count,.1f);produced+=count;
            return fast::detail::CableProduced{count,false};
        };
        callbacks.consume=[](std::span<const float> pcm,bool) {return fast::detail::CableConsumed{pcm.size(),false};};
        std::stop_source stop;
        const auto result=fast::detail::run_cable_loopback(options,callbacks,stop);
        check(source_eof&&result.end==fast::detail::CableEnd::audio_error&&
              result.error.find("fixture playback failure")!=std::string::npos&&
              stop.stop_requested()&&fixture::active==0,
              "Playback failure after source EOF fabricated receiver completion or leaked audio workers");
    }
}
void radio_cable_admission() {
    Bytes payload(100'000);
    std::mt19937 rng(0x7100cab1);
    for(auto& byte:payload)byte=static_cast<std::uint8_t>(rng());

    for(const auto channel:{fast::Channel::fm,fast::Channel::ssb}) {
        const auto path=std::filesystem::temp_directory_path()/(
            "datapump-fast-radio-budget-"+std::to_string(static_cast<unsigned>(channel))+"-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
        {std::ofstream file(path,std::ios::binary);file.write(
            reinterpret_cast<const char*>(payload.data()),static_cast<std::streamsize>(payload.size()));}
        struct Remove {std::filesystem::path path;~Remove(){std::error_code error;std::filesystem::remove(path,error);}} cleanup{path};

        fast::Settings settings;settings.device="fixture";settings.profile=fast::capacity_profile(channel);
        settings.key=fast_test::key(Bytes(32,0x73));
        fast::Session session;session.configure(settings);
        fixture::reset({},true);
        const auto opened_before=fixture::opened.load();
        const auto played_before=fixture::played.load();
        session.test_loopback_file(fast::SimulationSettings{},path);
        await([&]{return fixture::opened>opened_before||!session.active();},
              "Long radio cable source failed before opening capture");
        const auto admitted=session.poll();
        const auto active_seconds=admitted.estimated_seconds-
            static_cast<double>(fast::end_silence_samples(settings.profile))/settings.profile.sample_rate;
        const bool within_budget=admitted.loopback_audio_limit_seconds>=admitted.estimated_seconds&&
            admitted.loopback_audio_limit_seconds<=1200.&&admitted.loopback_wall_limit_seconds>admitted.estimated_seconds&&
            admitted.loopback_wall_limit_seconds<=1200.;
        session.cancel();
        await_cable([&]{return !session.active();},"Long radio cable preflight cancellation did not join");
        const auto cancelled=session.poll();
        check(fixture::opened>opened_before&&fixture::played==played_before&&active_seconds>=75.&&within_budget&&
              cancelled.cancelled&&!cancelled.complete&&!cancelled.physical_complete&&!cancelled.file,
              "Long FM/SSB cable source did not pass its derived budget or cancel before playback");
        session.close();
    }
}
void cable_test() {
    fast::Settings settings;
    settings.device="fixture";
    settings.profile=fast::capacity_profile(fast::Channel::wire);
    settings.profile.constellation=4;settings.profile.code_rate=fast::CodeRate::three_quarters;
    settings.profile.interleave_depth=1;settings.profile.symbol_rate=12000;settings.profile.carrier_hz=10000;
    settings.profile.rolloff=.20;
    settings.key=fast_test::key(Bytes(32,0x73));
    settings.transmit_gain=.27;
    fast::SimulationSettings channel;
    channel.noise_dbm_hz.reset();
    channel.transmit_watts=std::numeric_limits<double>::quiet_NaN();
    channel.path_loss_db=std::numeric_limits<double>::infinity();
    channel.noise_dbm_hz=std::numeric_limits<double>::infinity();
    channel.seed=7401;
    fast::Session session;
    session.configure(settings);

    const std::string draft="fox";
    fixture::reset({},false,true,true);
    session.test_loopback_text(channel,draft);
    const auto active=session.poll();
    check(active.active&&active.loopback_test&&active.transmitting&&active.listening&&!active.simulated&&
          active.diagnostics&&!active.diagnostics->transmitting,
          "Fast cable test did not publish actual receive diagnostics and duplex identity");
    await_cable([&]{return !session.active();},"Fast cable test did not finish after actual capture");
    const auto complete=session.poll();
    if(!complete.complete)throw Error(complete.status+" ("+complete.error+")");
    check(complete.loopback_test&&complete.physical_complete&&complete.authenticated&&complete.file&&
          !complete.file->is_attachment()&&complete.file->size()==draft.size()&&
          std::string(reinterpret_cast<const char*>(complete.file->bytes().data()),complete.file->bytes().size())==draft&&
          complete.source_bytes==draft.size()&&complete.simulation&&complete.simulation->earliest_data_end_sample&&
          complete.status.find("exact selected text received (3 bytes)")!=std::string::npos&&
          complete.diagnostics&&!complete.diagnostics->transmitting&&complete.diagnostics->input_count>0,
          "Fast cable test did not expose the exact selected protected draft after actual PCM reception");
    check(fixture::active==0&&fixture::last_gain==settings.transmit_gain&&
          !complete.simulation->link_budget_applied&&!complete.simulation->cn0_db_hz&&
          complete.simulation->noise_variance==0,
          "Live cable test applied modeled link budget/noise or lost the selected TX gain");
    check(fast::detail::received_text_matches(*complete.file,draft)&&
          !fast::detail::received_text_matches(*complete.file,"owl"),
          "Exact-source comparison accepted different authenticated text of the same size");

    std::vector<float> other_source(settings.profile.sample_rate/4,0.f);
    {
        std::lock_guard lock(fixture::mutex);
        other_source.insert(other_source.end(),fixture::output.begin(),fixture::output.end());
    }
    // Replay the previous authenticated transmission at audio pace. The new
    // loopback fixes a different local epoch before it opens capture.
    fixture::reset(std::move(other_source),false,false,false,false,true);
    session.test_loopback_text(channel,"owl");
    await_cable([&]{return !session.active();},"Fast cable prior-epoch replay did not stop");
    const auto replay=session.poll();
    check(!replay.physical_complete&&!replay.complete&&!replay.authenticated&&!replay.file&&!replay.source_bytes&&
          replay.intervals==0&&replay.error.find("no Fast training acquired")!=std::string::npos&&fixture::active==0,
          "Fast cable test admitted a previously authenticated waveform under a different local epoch");

    fixture::reset({},false,false,true);
    {
        std::lock_guard lock(fixture::mutex);
        const auto preroll=fast::detail::cable_capture_preroll(settings.profile.sample_rate);
        const auto data_end=*complete.simulation->earliest_data_end_sample;
        const auto wave_end=fast::transmission_samples(settings.profile,complete.intervals);
        fixture::capture_limit=preroll+data_end+(wave_end-data_end)/2;
    }
    session.test_loopback_text(channel,draft);
    await_cable([&]{return !session.active();},"Fast cable capture EOF did not stop the test");
    const auto eof=session.poll();
    check(eof.loopback_test&&eof.intervals>0&&!eof.complete&&!eof.physical_complete&&!eof.authenticated&&
          !eof.file&&eof.error.find("capture ended")!=std::string::npos&&fixture::active==0,
          "Cable capture EOF after actual payload fabricated physical completion or exposed source bytes");

    const auto key=settings.key;
    settings.key.reset();
    session.configure(settings);
    const auto path=std::filesystem::temp_directory_path()/("datapump-fast-cable-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    struct Remove {std::filesystem::path path;~Remove(){std::error_code error;std::filesystem::remove(path,error);}} cleanup{path};
    const std::string file_contents("file\0bytes\xff",11);
    {std::ofstream file(path,std::ios::binary);file.write(file_contents.data(),file_contents.size());}
    fixture::reset();
    const auto before_file=fixture::opened.load();
    bool public_file_rejected=false;
    try {session.test_loopback_file(channel,path);}catch(const Error&){public_file_rejected=true;}
    check(public_file_rejected&&!session.active()&&fixture::opened==before_file,
          "Public Fast cable file was not rejected before preparation or audio startup");
    settings.key=key;
    session.configure(settings);

    fixture::reset({},true,false,true);
    const auto opened=fixture::opened.load(),played=fixture::played.load();
    session.test_loopback_text(channel,draft);
    await([&]{return fixture::opened>opened;},"Fast cable test did not open capture");
    check(fixture::played==played,"Fast cable playback started without actual capture preroll");
    session.cancel();
    await_cable([&]{return !session.active();},"Fast cable test cancellation did not join audio");
    const auto cancelled=session.poll();
    check(cancelled.loopback_test&&cancelled.cancelled&&!cancelled.complete&&!cancelled.physical_complete&&
          !cancelled.file&&fixture::active==0&&fixture::played==played,
          "Fast cable cancellation fabricated a result or started playback");

    fixture::reset({},false,false,true,true);
    session.test_loopback_text(channel,draft);
    await_cable([&]{return !session.active();},"Fast cable output failure did not stop capture");
    const auto failed=session.poll();
    check(!failed.complete&&!failed.physical_complete&&!failed.file&&
          failed.error.find("fixture playback failure")!=std::string::npos&&fixture::active==0,
          "Fast cable output error was lost or completed the transfer");

    settings.profile=fast::capacity_profile(fast::Channel::wire);
    settings.profile.constellation=4;settings.profile.symbol_rate=12000;settings.profile.carrier_hz=10000;
    session.configure(settings);
    fixture::reset();
    const auto before=fixture::opened.load();
    bool empty_refused=false,oversize_refused=false;
    try {session.test_loopback_text(channel,"");}catch(const Error&){empty_refused=true;}
    try {session.test_loopback_text(channel,std::string(fast::text_byte_limit+1,'x'));}catch(const Error&){oversize_refused=true;}
    check(empty_refused&&oversize_refused&&!session.active()&&fixture::opened==before,
          "Fast cable test opened audio or truncated invalid selected text");
    const auto source_estimate=fast::estimate_xz_transmission(settings.profile,settings.key.has_value(),
        fast::byte_source(Bytes(draft.begin(),draft.end())));
    auto short_local_budget=fast::loopback_budget(settings.profile,channel,source_estimate);
    short_local_budget.audio_limit_samples=1;
    session.test_loopback_text(channel,draft,short_local_budget);
    await([&]{return !session.active();},"Oversized Fast cable test was not rejected");
    const auto limited=session.poll();
    check(!limited.complete&&limited.error.find("preflight loopback audio budget")!=std::string::npos&&fixture::opened==before,
          "Fast cable test opened audio beyond its caller's finite local budget");
    cable_display_during_receiver_work();
    cable_transport_bounds();
    radio_cable_admission();
}
void acoustic_fsk_active_tail_session() {
    fast::Settings settings;
    settings.device="fixture";
    settings.profile=fast::profile(fast::Channel::acoustic_short);
    fast::apply_fsk_mode(settings.profile,fast::fsk_modes()[0].id);
    settings.key=fast_test::key(Bytes(32,0x73));
    fast::SimulationSettings effects;
    effects.noise_dbm_hz.reset();
    effects.baseband_ppm=75;
    effects.seed=7401;
    const std::string draft="fox";
    for(const bool cable:{false,true}) {
        // Pace both mock endpoints equally. Three private intervals carry
        // the compressed text and whole-source MAC, so use a 12 ms fixture
        // period for each unchanged 50 ms PCM block.
        fixture::reset({},false,false,cable,false,false,12ms);
        settings.simulation=cable?std::nullopt:std::optional(effects);
        fast::Session session;
        session.configure(settings);
        if(cable)session.test_loopback_text(effects,draft);
        else session.transmit_text(draft);
        const auto deadline=std::chrono::steady_clock::now()+130s;
        while(session.active()) {
            if(std::chrono::steady_clock::now()>deadline)
                throw Error(cable?"Acoustic FSK cable Session did not finish":"Acoustic FSK simulation did not finish");
            std::this_thread::sleep_for(10ms);
        }
        const auto complete=session.poll();
        if(cable) {
            std::cout<<"Acoustic FSK cable capture "<<complete.captured_samples<<" samples at "
                     <<complete.capture_sample_rate<<" Hz, transmitted "<<complete.transmitted_samples
                     <<", post-channel DATA end "
                     <<(complete.simulation?complete.simulation->data_end_sample.value_or(0):0)
                     <<", FIFO peak "<<complete.peak_capture_backlog_samples<<" / "
                     <<complete.capture_queue_capacity_samples<<" samples\n";
        }
        if(!complete.complete)throw Error(complete.status+" ("+complete.error+")");
        const auto quiet_start=complete.simulation&&complete.simulation->quiet_start_sample?
            *complete.simulation->quiet_start_sample:0;
        const auto data_end=complete.simulation&&complete.simulation->data_end_sample?
            *complete.simulation->data_end_sample:0;
        const auto data_samples=fast::fsk::data_transmission_samples(settings.profile,complete.intervals);
        const auto waveform_samples=fast::fsk::transmission_samples(settings.profile,complete.intervals);
        const auto terminal_samples=waveform_samples-data_samples;
        const auto clock_error=complete.simulation?complete.simulation->sample_clock_error_ppm:0.;
        const auto terminal_capture_samples=static_cast<std::uint64_t>(
            std::floor(terminal_samples/(1.+clock_error*1e-6)));
        const auto completion_rate=complete.capture_sample_rate?complete.capture_sample_rate:settings.profile.sample_rate;
        const bool verified_terminal=complete.loopback_test==cable&&complete.simulated!=cable&&
              complete.physical_complete&&complete.physical_completion_input_tick&&complete.authenticated&&
              complete.file&&complete.file->bytes().size()==draft.size()&&
              std::equal(draft.begin(),draft.end(),complete.file->bytes().begin())&&
              data_end&&*complete.physical_completion_input_tick>=data_end+terminal_capture_samples-completion_rate&&
              *complete.physical_completion_input_tick<data_end+terminal_capture_samples+2ULL*completion_rate&&
              fixture::active==0;
        if(!verified_terminal) {
            std::cerr<<"Acoustic FSK "<<(cable?"cable":"simulation")<<" completion "
                     <<complete.physical_completion_input_tick.value_or(0)<<" at "<<completion_rate
                     <<" Hz, DATA end "<<data_end<<", quiet start "<<quiet_start
                     <<", terminal width "<<terminal_capture_samples<<", intervals "<<complete.intervals
                     <<", authenticated "<<complete.authenticated
                     <<", retained bytes "<<(complete.file?complete.file->size():0)
                     <<", active providers "<<fixture::active<<'\n';
            throw Error("Acoustic FSK Session did not complete promptly after the full legal-tone terminal");
        }
        if(cable)
            check(complete.peak_capture_backlog_samples>0&&
                  complete.peak_capture_backlog_samples<complete.capture_queue_capacity_samples,
                  "Acoustic FSK cable Session exhausted its finite capture reserve");
        std::cout<<"Acoustic FSK "<<(cable?"cable":"simulation")
                 <<" completed after the terminal at capture tick "<<*complete.physical_completion_input_tick<<'\n';
    }
}

void parallel_fsk_simulation_preroll() {
    namespace bank=fast::fsk::parallel;
    for(unsigned mode=0;mode<3;++mode) {
        fast::Settings settings;
        settings.device="fixture";
        settings.profile=fast::capacity_profile(fast::Channel::acoustic_short);
        fast::apply_fsk_mode(settings.profile,bank::mode_id);
        if(mode==0) {settings.profile.fsk_groups=1;settings.profile.carrier_hz=bank::single_carrier_hz;}
        if(mode==2)settings.profile.fsk_observations=bank::diversity_observations;
        settings.key=fast_test::key(Bytes(32,0x73));
        fast::SimulationSettings effects;
        effects.noise_dbm_hz=30.+10.*std::log10(effects.transmit_watts)-effects.path_loss_db-
            22.-10.*std::log10(17500.);
        effects.seed=7401;
        settings.simulation=effects;
        fixture::reset();
        fast::Session session;
        session.configure(settings);
        session.transmit_text("fox");
        const auto deadline=std::chrono::steady_clock::now()+150s;
        while(session.active()) {
            if(std::chrono::steady_clock::now()>deadline)throw Error("Parallel FSK simulation did not finish");
            std::this_thread::sleep_for(10ms);
        }
        const auto result=session.poll();
        if(!result.complete)throw Error("Parallel FSK simulation failed: "+result.status+" ("+result.error+")");
        const auto preroll=fast::detail::cable_capture_preroll(settings.profile.sample_rate);
        const auto data_end=fast::simulation_source_data_end_sample(settings.profile,result.intervals)+preroll;
        check(result.simulated&&result.physical_complete&&result.authenticated&&result.file&&
              std::ranges::equal(result.file->bytes(),Bytes{'f','o','x'})&&result.simulation&&
              result.simulation->noise_variance>0.&&
              result.simulation->data_end_sample&&*result.simulation->data_end_sample==data_end&&
              result.simulation->source_samples>=data_end&&result.physical_completion_input_tick&&
              *result.physical_completion_input_tick>=data_end,
              "Parallel FSK simulation lost its observed preroll or source DATA guard");
    }
}
void simulation_file_size_limit() {
    const auto path=std::filesystem::temp_directory_path()/("datapump-fast-simulation-file-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    struct Remove {std::filesystem::path path;~Remove(){std::error_code ec;std::filesystem::remove(path,ec);}} cleanup{path};
    {std::ofstream file(path,std::ios::binary);file.write("fox",3);}

    fast::Settings settings;
    settings.profile=fast::capacity_profile(fast::Channel::wire);
    settings.profile.constellation=4;settings.profile.code_rate=fast::CodeRate::three_quarters;
    settings.profile.symbol_rate=12000;settings.profile.carrier_hz=10000;settings.profile.rolloff=.20;
    settings.profile.interleave_depth=2;settings.profile.burst_data_cycles=2;settings.profile.burst_parity_cycles=1;
    settings.key=fast_test::key(Bytes(32,0x74));
    settings.simulation.emplace().noise_dbm_hz.reset();
    settings.simulation_decode_threads=1;
    settings.simulation_file_max_bytes=3;
    fast::Session session;
    session.configure(settings);
    session.transmit(path);
    await_cable([&]{return !session.active();},"Fast bounded file simulation did not finish");
    const auto result=session.poll();
    if(!result.complete)throw Error("Fast bounded file simulation failed: "+result.error);
    check(result.physical_complete&&result.authenticated&&result.file&&result.file->is_attachment()&&
          std::ranges::equal(result.file->bytes(),Bytes{'f','o','x'}),
          "Fast simulation file size limit changed the decoder storage quota or source content");

    {std::ofstream file(path,std::ios::binary|std::ios::app);file.put('!');}
    session.transmit(path);
    await([&]{return !session.active();},"Fast simulation did not check the reopened file size");
    const auto grown=session.poll();
    check(!grown.complete&&!grown.file&&grown.error.find("Fast source exceeds local storage quota")!=std::string::npos,
          "Fast simulation accepted a file larger than the suite budget");
}
void receive_time_reference() {
    for(const auto lead:{.75,2.,5.})for(const auto tape:{0.,12345./48000.})
        for(const auto now:{1797236492.,1797236492.2499998,1797236492.9996}) {
            const auto start=fast::detail::waveform_start(now,lead,tape);
            const auto primary=start.epoch+start.milliseconds*.001;
            check(start.milliseconds<1000&&std::abs(primary-tape-start.playback)<1e-6&&
                  start.playback>=now+lead-1e-6&&start.playback<now+lead+.001001,
                "Fast playback rounded to a whole second or lost the marked waveform origin");
        }
    {
        audio::detail::UtcPlaybackScope normal(true);
        check(audio::minimum_lead_seconds()==2.,"Regular UTC playback lost its original lead");
        audio::schedule_output(123.);
        {
            audio::detail::UtcPlaybackScope brief(true,true);
            check(audio::minimum_lead_seconds()==.75&&!audio::detail::utc_playback_epoch,
                "Preflighted start-only playback did not isolate its short lead");
            std::stop_source cancelled;
            cancelled.request_stop();
            try {audio::schedule_output(124.,cancelled.get_token());} catch(const Error&) {}
            check(!audio::detail::utc_playback_epoch,"Cancelled start committed a waveform time");
        }
        check(audio::minimum_lead_seconds()==2.&&audio::detail::utc_playback_epoch==123.,
            "Short playback lead escaped its callback");
    }
    constexpr std::uint32_t rate=48000;
    const fast::WaveformTiming waveform{0,{},rate/2.,5ULL*rate};
    fast::Settings settings;
    settings.shellcode_mode=true;
    fast::StreamDecoder unbound(settings.profile,{},settings.quota_bytes,
        fast::SourceEncoding::xz,{},settings.shellcode_mode);
    fast::Snapshot snapshot;
    fast::ModemProgress progress;
    progress.waveform_timing=waveform;
    --progress.waveform_timing->locked_samples;
    fast::detail::evaluate_receive_time(snapshot,unbound,progress,{},rate,settings);
    check(!snapshot.clock_correction&&snapshot.receive_time_status.find("five continuous seconds")!=std::string::npos,
        "Less than five seconds of verified lock passed the Receive time gate");
    progress.waveform_timing=waveform;
    fast::detail::evaluate_receive_time(snapshot,unbound,progress,{},rate,settings);
    check(!snapshot.clock_correction&&snapshot.receive_time_status.find("no matching waveform time reference")!=std::string::npos,
        "An unbound public waveform passed the Receive time gate");
    for(const auto offset:{-2.5L,.25L}) {
        fast::detail::ReceiveTimeCapture capture;
        const std::chrono::duration<long double> base=std::chrono::system_clock::now().time_since_epoch();
        const auto start=static_cast<std::int64_t>(std::llround((base.count()-1.5L+offset)*1000000.L));
        const auto now=[] {return std::chrono::steady_clock::now();};
        check(!capture.correction(waveform,start,now(),0),"Undated audio authorized clock correction");
        capture.stamp({base.count()-2.L,.01,1./rate,audio::TimingQuality::estimated,1e-5});
        capture.pcm(rate);
        const auto correction=capture.correction(waveform,start,now(),0);
        check(correction.has_value(),"Dated waveform did not yield a clock correction");
        const auto elapsed=std::chrono::duration<long double>(now()-correction->reference).count();
        const std::chrono::duration<long double> wall=std::chrono::system_clock::now().time_since_epoch();
        const auto estimated=correction->utc_microseconds*.000001L+elapsed-wall.count();
        check(std::abs(estimated-offset)<.03L,"Fast time estimate did not preserve the clock offset");
        capture.pcm(rate);
        check(!capture.correction(waveform,start,now(),0),"Capture without a timing witness retained clock eligibility");
        capture.stamp({base.count(),.8,1./rate,audio::TimingQuality::estimated,1e-5});
        capture.pcm(rate);
        check(!capture.correction(waveform,start,now(),0),"Fast time estimate exceeded its accuracy limit");
    }

    // Simulate a long transfer without waiting for hundreds of seconds of PCM.
    // A late timing observation alone cannot back-project this far at 2000 ppm.
    for(bool invalid_timestamp:{false,true}) {
        fast::detail::ReceiveTimeCapture long_capture;
        const auto first_utc=std::chrono::duration<long double>(
            std::chrono::system_clock::now().time_since_epoch()).count()-500.L;
        const auto deliver=[&](std::uint64_t first_frame,std::size_t count,
                               audio::TimingQuality quality=audio::TimingQuality::estimated) {
            long_capture.stamp({first_utc+static_cast<long double>(first_frame)/rate,.01,1./rate,quality,.002});
            long_capture.pcm(count);
        };
        const auto start=static_cast<std::int64_t>(std::llround((first_utc+.75L)*1000000.L));
        deliver(0,rate);
        long_capture.retain_origin(waveform);
        deliver(rate,399*rate);
        deliver(400*rate,rate);
        auto other_waveform=waveform;
        other_waveform.nonce[0]=1;
        const auto now=std::chrono::steady_clock::now();
        check(!long_capture.correction(other_waveform,start,now,0),
            "Fast time accepted an over-age estimate without a witness for this waveform");
        const auto correction=long_capture.correction(waveform,start,now,0);
        check(correction&&correction->uncertainty_seconds<.25,
            "Fast time lost the dated opening of a long transfer");
        const std::chrono::duration<long double> elapsed=std::chrono::steady_clock::now()-correction->reference;
        const std::chrono::duration<long double> wall=std::chrono::system_clock::now().time_since_epoch();
        check(std::abs(correction->utc_microseconds*.000001L+elapsed.count()-wall.count()-.25L)<.03L,
            "Fast time did not preserve the expected long-transfer offset");
        if(invalid_timestamp)deliver(401*rate,rate,audio::TimingQuality::unavailable);
        else long_capture.pcm(rate);
        check(!long_capture.correction(waveform,start,std::chrono::steady_clock::now(),0),
            "PCM without a usable timestamp did not revoke Fast's retained opening witness");
        deliver(402*rate,rate);
        check(!long_capture.correction(waveform,start,std::chrono::steady_clock::now(),0),
            "A new timestamp revived an invalidated Fast opening witness");
    }
}
int main(int argc,char** argv) try {
    if(argc==1) {
        passive_capture_observer();
        receive_time_reference();
        simulation_file_size_limit();
        fast_cancel();
        // A cancelled transmitter consumed its whole-second live epoch.
        const auto now=std::chrono::system_clock::now();
        std::this_thread::sleep_for(std::chrono::floor<std::chrono::seconds>(now)+1s-now);
        text_audio_roundtrip();tape_replay_epoch();damaged_cycle_continues();
        cable_test();
    } else if(argc==2&&std::string_view(argv[1])=="--capture-observer")passive_capture_observer();
    else if(argc==2&&std::string_view(argv[1])=="--satellite-if")satellite_if_roundtrip();
    else if(argc==2&&std::string_view(argv[1])=="--tape-replay")tape_replay_epoch();
    else if(argc==2&&std::string_view(argv[1])=="--marked-tape")marked_tape_replay();
    else if(argc==2&&std::string_view(argv[1])=="--cable")cable_test();
    else if(argc==2&&std::string_view(argv[1])=="--radio-cable-admission")radio_cable_admission();
    else if(argc==2&&std::string_view(argv[1])=="--acoustic-fsk-active-tail")acoustic_fsk_active_tail_session();
    else if(argc==2&&std::string_view(argv[1])=="--parallel-fsk-preroll")parallel_fsk_simulation_preroll();
    else if(argc==2&&std::string_view(argv[1])=="--simulation-file-size-limit")simulation_file_size_limit();
    else if(argc==2&&std::string_view(argv[1])=="--exclusive-capture-gain")exclusive_capture_gain();
    else if(argc==2&&std::string_view(argv[1])=="--exclusive-capture-weak-start")exclusive_capture_weak_start();
    else if(argc==2&&std::string_view(argv[1])=="--exclusive-loopback-gain")exclusive_loopback_gain();
    else if(argc==2&&std::string_view(argv[1])=="--exclusive-high-start-gain")exclusive_high_start_gain();
    else if(argc==2&&std::string_view(argv[1])=="--exclusive-preamble-gain")exclusive_preamble_gain();
    else if(argc==2&&std::string_view(argv[1])=="--receive-time-reference")receive_time_reference();
    else if(argc==2&&std::string_view(argv[1])=="--receive-time-shellcode-marked")marked_public_clock_recovery();
    else return 2;
    std::cout<<"Fast Session checks passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
