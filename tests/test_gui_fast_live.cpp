#include "fast/controller.hpp"
#include "fast/screen.hpp"
#include "application.hpp"
#include "bitmap.hpp"
#include "theme.hpp"
#include "datapump/audio.hpp"
#include "datapump/audio_entropy.hpp"
#include "datapump/utc_timing.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/session.hpp"
#include "datapump/resampler.hpp"
#include "fast_test_key.hpp"
#include "fixture_keyfile.hpp"
#include "datapump/types.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <memory>
#include <mutex>
#include <numbers>
#include <thread>
#include <vector>

using namespace datapump;
using namespace datapump::gui;
using namespace std::chrono_literals;
namespace {
std::string fast_signal_log_label(const ui::Record& row) {
    if(row.cells.empty())return {};
    auto label=row.cells.front().text;
    if(row.cells.size()>1)label+=" · "+row.cells[1].text;
    return label;
}
}
namespace fixture {
std::mutex mutex;
std::condition_variable_any input_ready;
std::vector<float> transmitted,input;
std::size_t position=0;
long double input_utc_origin=0;
bool input_utc_valid=false;
thread_local long double capture_first_sample_utc=0;
bool loopback_playing=false;
audio::ChannelMode last_channels=audio::ChannelMode::stereo;
std::atomic<unsigned> capture_opens=0,capture_active=0,capture_registered=0;
std::atomic<std::uint64_t> capture_samples=0;
std::atomic<bool> capture_overlap=false;
std::atomic<bool> loopback_audio=false;
std::atomic<bool> pace_playback=false;
std::atomic<bool> clocked_playback=false;
std::atomic<double> scheduled_lead=0.;
std::atomic<bool> hold_capture_close=false;
std::atomic<bool> relinquish_capture_gain=false;
std::atomic<bool> fail_exclusive_playback=false;
std::atomic<unsigned> playback_opens=0;
std::atomic<double> playback_gain=1.;
std::string last_device;
std::string capture_error;
std::string last_playback_device;
bool last_playback_exclusive=false;
std::atomic<unsigned> playback_completions=0;
// Enabled only in the key-generation regression; never linked into the app.
std::atomic<int> keygen_samples{0};
audio::Options last_options;

class RelinquishedCaptureGain final : public audio::CaptureGain {
public:
    std::optional<double> gain_db() override {
        if(read_)return std::nullopt;
        read_=true;
        return 4.;
    }
    std::optional<double> set_gain_db(double) override {return 4.;}

private:
    bool read_=false;
};
}
// Only hardware is replaced. The real Fast encoder, sampled modem, receiver,
// telemetry worker and shared GUI controller process all samples and symbols.
namespace datapump::audio {
std::vector<Device> devices() {return {{"fixture","Fast fixture"}};}

void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,
              std::stop_token stop,StreamFormatCallback format,ChannelMode channels,Options options) {
    {
        std::lock_guard lock(fixture::mutex);
        fixture::last_playback_device=device;
        fixture::last_playback_exclusive=options.exclusive;
    }
    ++fixture::playback_opens;
    if(options.exclusive&&fixture::fail_exclusive_playback)
        throw Error("cannot open Exclusive System default output (fixture busy)");
    const bool loopback=fixture::loopback_audio;
    const bool paced=loopback||fixture::pace_playback;
    const bool clocked=fixture::clocked_playback;
    std::optional<detail::UtcPlaybackScope> utc_scope;
    if(clocked) {
        if(!options.follow_system_clock||!options.allow_start_only_timing)
            throw Error("Fast dated playback did not request scheduled waveform-origin timing");
        utc_scope.emplace(true,options.allow_start_only_timing&&options.timing_status);
    }
    fixture::playback_gain=options.transmit_gain;
    {
        std::lock_guard lock(fixture::mutex);
        fixture::last_channels=channels;
        if(loopback&&!clocked)fixture::loopback_playing=true;
    }
    struct PlaybackEnded {
        bool loopback;
        ~PlaybackEnded() {
            if(!loopback)return;
            {std::lock_guard lock(fixture::mutex);fixture::loopback_playing=false;}
            fixture::input_ready.notify_all();
        }
    } ended{loopback};
    const auto before_format=std::chrono::system_clock::now();
    if(format)format({rate,rate,rate*.49,4096});
    if(clocked&&detail::utc_playback_epoch) {
        const auto target=std::chrono::system_clock::time_point(
            std::chrono::duration_cast<std::chrono::system_clock::duration>(
                std::chrono::duration<long double>(*detail::utc_playback_epoch)));
        fixture::scheduled_lead=std::chrono::duration<double>(target-before_format).count();
        while(!stop.stop_requested()&&std::chrono::system_clock::now()<target)
            std::this_thread::sleep_for(1ms);
    }
    if(loopback&&clocked) {
        {std::lock_guard lock(fixture::mutex);
            fixture::input_utc_origin=detail::utc_playback_epoch.value_or(0.);
            fixture::input_utc_valid=detail::utc_playback_epoch.has_value();
            fixture::loopback_playing=true;
        }
        fixture::input_ready.notify_all();
    }
    std::vector<float> block(rate/20);
    while(!stop.stop_requested()) {
        const auto count=source(block);
        if(!count) {
            if(!stop.stop_requested())++fixture::playback_completions;
            break;
        }
        {std::lock_guard lock(fixture::mutex);
            fixture::transmitted.insert(fixture::transmitted.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(count));
            if(loopback)for(std::size_t i=0;i<count;++i)
                fixture::input.push_back(static_cast<float>(std::clamp(block[i]*options.transmit_gain,-1.,1.)));
        }
        if(loopback)fixture::input_ready.notify_one();
        // Linked endpoints preserve audio time and feed the captured stream
        // at the receiver's sample rate. Playback-only plots can run faster.
        std::this_thread::sleep_for(paced?50ms:6ms);
    }
}
void capture(std::uint32_t rate,const std::string&,const CaptureCallback& consume,
             std::stop_token stop,StreamFormatCallback format) {
    // The fixture negotiates equal native/logical rates, for which the real
    // fixed converter is identity. Publish its actual construction witness and
    // process the samples through it, as the production capture adapter does.
    Resampler converter(rate,rate);
    if(format) {
        StreamFormat value{rate,rate,rate*.49,4096+converter.workspace_bytes()};
        value.capture_transport=converter.capture_transport();
        format(value);
    }
    std::uint32_t sample_state=0x6d2b79f5U;
    std::uint64_t idle_sample=0;
    std::uint64_t dated_idle_samples=0;
    while(!stop.stop_requested()) {
        std::vector<float> block;
        {std::unique_lock lock(fixture::mutex);
            if(!fixture::capture_error.empty()) {
                auto error=std::move(fixture::capture_error);fixture::capture_error.clear();
                throw Error(error);
            }
            if(const auto mode=fixture::keygen_samples.load()) {
                block.resize(rate/20);
                if(mode==1)for(auto& sample:block) {
                    sample_state^=sample_state<<13;sample_state^=sample_state>>17;sample_state^=sample_state<<5;
                    sample=static_cast<float>(static_cast<std::int32_t>(sample_state))/2147483648.0F*.01F;
                }
            } else {
                // The mock DAC and ADC use separate threads. Preserve the
                // emitted sample timeline if waveform generation takes longer
                // than a tick, instead of splicing idle tone into a burst.
                if(fixture::loopback_audio&&!fixture::input_ready.wait(lock,stop,[]{
                    return !fixture::loopback_playing||fixture::position<fixture::input.size();
                }))break;
                const auto first=fixture::position;
                const auto count=std::min<std::size_t>(rate/20,fixture::input.size()-fixture::position);
                block.assign(fixture::input.begin()+static_cast<std::ptrdiff_t>(fixture::position),
                             fixture::input.begin()+static_cast<std::ptrdiff_t>(fixture::position+count));
                fixture::position+=count;
                fixture::capture_first_sample_utc=fixture::input_utc_valid?
                    fixture::input_utc_origin+static_cast<long double>(first+dated_idle_samples)/rate:
                    std::chrono::duration<long double>(std::chrono::system_clock::now().time_since_epoch()).count();
                if(!count&&fixture::loopback_audio) {
                    block.resize(rate/20);
                    if(fixture::input_utc_valid)dated_idle_samples+=block.size();
                    for(auto& sample:block) {
                        sample=.006F*std::sin(2*std::numbers::pi*137.0*static_cast<double>(idle_sample++)/rate);
                    }
                }
            }}
        if(!block.empty()) {
            std::vector<float> converted(block.size());
            const auto progress=converter.process(block,converted,false);
            if(progress.consumed!=block.size()||progress.produced!=block.size())
                throw Error("Fixture equal-rate capture changed its sample count");
            if(!consume(converted))break;
            fixture::capture_samples+=converted.size();
        }
        // Preserve real capture pacing: injecting eight times real-time audio
        // can overflow the production FIFO for reasons unrelated to the GUI.
        std::this_thread::sleep_for(50ms);
    }
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,
              std::stop_token stop,StreamFormatCallback format,ChannelMode channels) {
    playback(rate,device,source,stop,std::move(format),channels,{});
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,
              std::stop_token stop,StreamFormatCallback format,double transmit_gain,ChannelMode channels) {
    Options options;
    options.transmit_gain=transmit_gain;
    playback(rate,device,source,stop,std::move(format),channels,std::move(options));
}
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,
             std::stop_token stop,StreamFormatCallback format,Options options) {
    if(fixture::capture_active.fetch_add(1))fixture::capture_overlap=true;
    struct Done {~Done(){--fixture::capture_active;}} done;
    {std::lock_guard lock(fixture::mutex);fixture::last_device=device;fixture::last_options=options;}
    ++fixture::capture_opens;
    detail::CaptureEntropyRegistration registration(device,options.entropy_capture_owner);
    ++fixture::capture_registered;
    struct Registered {~Registered(){--fixture::capture_registered;}} registered;
    auto monitor=registration.monitor(options.capture_monitor);
    const auto gain=options.request_capture_gain&&fixture::relinquish_capture_gain?
        std::make_shared<fixture::RelinquishedCaptureGain>():nullptr;
    if(gain&&format) {
        format=[publish=std::move(format),gain](StreamFormat value) {
            value.capture_gain=gain;
            publish(value);
        };
    }
    try {
        capture(rate,device,[&](std::span<const float> samples) {
            if(monitor)monitor(samples,rate);
            if(options.capture_timing) {
                audio::TimePrediction prediction;
                prediction.utc_seconds=fixture::capture_first_sample_utc;
                prediction.seconds_per_frame=1.0L/rate;
                prediction.quality=audio::TimingQuality::bounded;
                prediction.uncertainty_seconds=.015;
                prediction.rate_uncertainty_fraction=1e-5;
                options.capture_timing(prediction);
            }
            return consume(samples);
        },stop,std::move(format));
        while(fixture::hold_capture_close)std::this_thread::sleep_for(5ms);
    } catch(...) {registration.failed(std::current_exception());throw;}
}
}
namespace {
void select_clean_tested(auto& gui,std::string_view id) {
    using F=ui::Field;
    gui.select(F::fast_sim_spread,"none");
    gui.select(F::fast_expected_snr,std::string(id));
}
const std::string console_message="Continuous Fast console: café and exact bytes.;()\\&\n";
const std::string restricted_message="Continuous Fast console_ caf__ and exact bytes._____\n";
const std::string shellcode_message="Continuous Fast console: caf__ and exact bytes.;()\\&\n";
void check(bool condition,const char* why) {if(!condition)throw Error(why);}
struct LiveAudioLink {
    LiveAudioLink() {
        std::lock_guard lock(fixture::mutex);
        fixture::input.clear();fixture::position=0;
        fixture::input_utc_origin=0;fixture::input_utc_valid=false;
        fixture::loopback_audio=true;
    }
    LiveAudioLink(const LiveAudioLink&)=delete;
    LiveAudioLink& operator=(const LiveAudioLink&)=delete;
    ~LiveAudioLink() {disconnect();}
    void disconnect() {
        fixture::loopback_audio=false;
        fixture::input_ready.notify_all();
    }
};
std::string path_text(const std::filesystem::path&);
void device_ownership() {
    using F=ui::Field;using C=ui::Command;
    const auto wait=[](fast_ui::Controller& controller,const auto& predicate,const char* reason) {
        const auto deadline=std::chrono::steady_clock::now()+10s;
        while(!predicate()) {
            controller.poll();check(std::chrono::steady_clock::now()<deadline,reason);
            std::this_thread::sleep_for(5ms);
        }
    };
    const auto capture_before=fixture::capture_opens.load(),playback_before=fixture::playback_opens.load();
    for(const bool suite:{false,true}) {
        fast_ui::Controller simulation([] {throw Error("Simulation requested physical audio");return false;},true);
        simulation.select(F::fast_profile,"acoustic-short");select_clean_tested(simulation,"22");
        simulation.edit(F::fast_text,"device ownership probe");simulation.set_selected(true);
        check(!simulation.using_device(),"Idle Fast simulation reserved a physical device");
        const auto command=suite?C::fast_suite_spreads:C::fast_transmit;
        check(simulation.enabled(command),"Fast device ownership simulation fixture is unavailable");
        simulation.activate(command);
        check(simulation.active()&&!simulation.using_device(),"Fast simulation or simulation suite reserved physical audio");
        simulation.close();
        wait(simulation,[&]{return simulation.ready_to_close();},"Fast simulation ownership fixture did not close");
        check(!simulation.using_device(),"Closed Fast simulation retained physical audio");
    }
    {
        fast_ui::Controller pending([] {return false;});
        pending.edit(F::fast_device,"fixture");pending.set_selected(true);pending.poll();
        check(pending.active()&&pending.using_device(),"Pending Fast live reception did not reserve its device");
        pending.select(F::fast_simulation,"simulation");
        check(!pending.using_device(),"Switching an unopened Fast request to simulation retained its audio reservation");
        pending.close();
    }
    check(fixture::capture_opens==capture_before&&fixture::playback_opens==playback_before,
        "Fast simulation ownership fixtures opened physical audio");
    {
        fast_ui::Controller live([] {return true;});
        struct ReleaseCapture {~ReleaseCapture(){fixture::hold_capture_close=false;}} release;
        live.edit(F::fast_device,"fixture");live.set_selected(true);
        wait(live,[&]{return fixture::capture_active==1;},"Fast ownership fixture did not open live input");
        check(live.using_device(),"Fast live capture was omitted from device ownership");
        fixture::hold_capture_close=true;
        live.select(F::fast_simulation,"simulation");
        check(live.using_device(),"Switching to Fast simulation hid a closing live capture");
        live.close();
        check(live.using_device(),"Closing Fast released its reservation before the device closed");
        fixture::hold_capture_close=false;
        wait(live,[&]{return live.ready_to_close();},"Fast live ownership fixture did not release input");
        check(!live.using_device()&&fixture::capture_active==0,"Closed Fast capture retained its device reservation");
    }
    {
        const auto path=std::filesystem::temp_directory_path()/
            ("datapump-fast-entropy-ownership-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key");
        struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code error;std::filesystem::remove(path,error);
            path.replace_extension(".pub");std::filesystem::remove(path,error);fixture::keygen_samples=0;}} cleanup{path};
        fast_ui::Controller entropy([] {return true;});
        entropy.edit(F::fast_device,"fixture");entropy.toggle(F::fast_encryption,true);
        fixture::keygen_samples=1;
        entropy.activate(C::fast_generate_key);const auto requests=entropy.take_services();
        check(requests.size()==1,"Fast entropy ownership fixture cannot request a keyfile");
        entropy.complete_service({requests.front().id,false,path_text(path),{}});
        check(entropy.using_device(),"Fast key-entropy capture did not reserve physical input");
        entropy.close();
        wait(entropy,[&]{return entropy.ready_to_close();},"Fast entropy ownership fixture did not cancel");
        check(!entropy.using_device()&&fixture::capture_active==0,"Cancelled Fast entropy capture retained its reservation");
    }
    std::cout<<"Fast physical device ownership distinguishes live, simulation, suites and entropy\n";
}

void communications_waveform() {
    using F=ui::Field;using C=ui::Command;
    const auto channel=fast::Channel::ssb;
    constexpr auto modulation="4-31.25spacing_31.25rate-FSK";
    auto profile=fast::profile(channel);
    fast::apply_fsk_mode(profile,modulation);
    const auto samples_per_symbol=static_cast<std::size_t>(profile.sample_rate/profile.symbol_rate);
    constexpr std::size_t symbols=32;
    const auto extent=(symbols+1)*samples_per_symbol;

    const auto playback=[&](const char* mode) {
        LiveAudioLink link;
        {
            std::lock_guard lock(fixture::mutex);
            fixture::transmitted.clear();
        }
        fast_ui::Controller controller([] {return true;});
        controller.select(F::fast_profile,"ssb");
        controller.select(F::fast_expected_snr,"62");
        controller.select(F::fast_simulation,mode);
        controller.select(F::fast_sim_baseband_oscillator,"off");
        controller.select(F::fast_sim_shift_oscillator,"off");
        controller.edit(F::fast_sim_shift_hz,"0");
        controller.edit(F::fast_sim_margin,"1");
        controller.select(F::fast_sim_spread,"ft8-disturbed");
        controller.select(F::fast_constellation,modulation);
        controller.edit(F::fast_device,"fixture");
        controller.edit(F::fast_text,"Declared spread waveform check");
        controller.set_selected(true);
        const auto wait=[&](auto predicate,const char* message) {
            const auto deadline=std::chrono::steady_clock::now()+12s;
            while(!predicate()) {
                controller.poll();
                if(std::chrono::steady_clock::now()>=deadline)
                    throw Error(std::string(message)+". "+controller.field(F::fast_status).text);
                std::this_thread::sleep_for(5ms);
            }
        };
        wait([&] {return controller.enabled(C::fast_transmit);},"Fast spread waveform fixture cannot transmit");
        check(controller.field(F::fast_constellation).selected==modulation&&
              controller.field(F::fast_sim_spread).selected=="ft8-disturbed",
              "Fast spread waveform fixture lost its modulation or HF Common declaration");
        controller.activate(C::fast_transmit);
        wait([&] {
            std::lock_guard lock(fixture::mutex);
            return fixture::transmitted.size()>=extent;
        },"Fast spread waveform fixture did not reach device playback");
        check(controller.transmitting(),"Station controls were not reserved during Fast playback");
        controller.close();
        wait([&] {return controller.ready_to_close();},"Fast spread waveform fixture did not release audio");
        check(!controller.transmitting(),"Completed Fast playback retained the station controls");
        std::lock_guard lock(fixture::mutex);
        // The first symbol includes the intentional burst-on ramp.
        return std::vector<float>(fixture::transmitted.begin()+static_cast<std::ptrdiff_t>(samples_per_symbol),
                                  fixture::transmitted.begin()+static_cast<std::ptrdiff_t>(extent));
    };

    const auto clean=playback("live");
    const auto faded=playback("loopback");
    const double nominal_power=profile.amplitude*profile.amplitude/2.;
    const auto legal_symbols=[&](const std::vector<float>& samples) {
        std::size_t count=0;
        for(std::size_t first=0;first<samples.size();first+=samples_per_symbol) {
            double power=0.;
            for(std::size_t i=0;i<samples_per_symbol;++i)power+=samples[first+i]*samples[first+i];
            if(std::abs(power/samples_per_symbol-nominal_power)>.02*nominal_power)continue;
            for(unsigned tone=0;tone<profile.fsk_tones;++tone) {
                const auto frequency=fast::occupied_lower_hz(profile)+tone*profile.fsk_spacing_hz;
                const auto angle=2.*std::numbers::pi*frequency/profile.sample_rate;
                double real=0.,imag=0.;
                for(std::size_t i=0;i<samples_per_symbol;++i) {
                    real+=samples[first+i]*std::cos(i*angle);
                    imag+=samples[first+i]*std::sin(i*angle);
                }
                if(2.*(real*real+imag*imag)/samples_per_symbol >= .999*power) {
                    ++count;
                    break;
                }
            }
        }
        return count;
    };
    const auto clean_count=legal_symbols(clean);
    if(clean_count!=symbols)
        throw Error("Communications playback recognized "+std::to_string(clean_count)+
                    " of "+std::to_string(symbols)+" legal constant-power FSK symbols");
    check(legal_symbols(faded)<symbols,"Explicit Live loopback failed to apply its selected fading");
}

void configure_live_peer(fast::Session& peer,fast::Channel channel,
        const std::optional<fast::AmateurKey>& signing_key={}) {
    fast::Settings settings;
    const auto expected=fast::default_expected_snr(channel);
    settings.profile=fast::resolve_snr_preset(channel,expected).profile;
    settings.expected_snr_db=expected;
    settings.device="fixture";
    settings.amateur_key=signing_key;
    peer.configure(settings);
}
void audio_reconfiguration() {
    using F=ui::Field;
    fast_ui::Controller controller([] {return true;});
    const auto initial_opens=fixture::capture_opens.load();
    controller.set_devices({{"first","First interface"},{"second","Second interface"}});
    controller.select(F::fast_device,"first");controller.set_selected(true);
    const auto wait=[&](auto predicate,const char* message) {
        const auto deadline=std::chrono::steady_clock::now()+3s;
        do {
            controller.poll();if(predicate())return;
            check(std::chrono::steady_clock::now()<deadline,message);std::this_thread::sleep_for(5ms);
        }while(true);
    };
    wait([&] {return fixture::capture_active==1&&fixture::capture_opens>initial_opens;},"Fast initial capture did not open");
    auto opens=fixture::capture_opens.load();
    controller.select(F::fast_volume,"0.1");
    for(unsigned i=0;i<15;++i) {controller.poll();std::this_thread::sleep_for(10ms);}
    check(fixture::capture_opens==opens&&fixture::capture_active==1,"Changing Fast volume restarted reception");
    controller.select(F::fast_device,"second");
    wait([&] {return fixture::capture_opens==opens+1&&fixture::capture_active==1;},"Fast device selection did not restart reception");
    {std::lock_guard lock(fixture::mutex);
        check(fixture::last_device=="second"&&fixture::last_options.transmit_gain==.001&&!fixture::last_options.exclusive,
              "Fast device restart lost the selected device or volume");}
    if(audio::exclusive_supported()) {
        ++opens;controller.select(F::fast_profile,"wire");
        wait([&] {return fixture::capture_opens==opens+1&&fixture::capture_active==1;},
            "Selecting Fast Audio cable did not restart reception in Exclusive mode");
        {
            std::lock_guard lock(fixture::mutex);
            check(fixture::last_device=="default"&&fixture::last_options.exclusive&&
                  fixture::last_options.request_capture_gain,
                "Fast Audio cable did not reopen capture on System default with Exclusive access");
        }
        opens=fixture::capture_opens.load();
        controller.select(F::fast_device,"default-shared-tx");
        for(unsigned i=0;i<15;++i) {controller.poll();std::this_thread::sleep_for(10ms);}
        check(fixture::capture_opens==opens&&fixture::capture_active==1,
            "Changing only Fast output sharing interrupted Exclusive reception");
        {
            std::lock_guard lock(fixture::mutex);
            check(fixture::last_device=="default"&&fixture::last_options.exclusive&&
                  fixture::last_options.request_capture_gain,
                "Shared Fast output disabled Exclusive capture gain");
        }
        controller.toggle(F::fast_exclusive,false);
        wait([&] {return fixture::capture_opens==opens+1&&fixture::capture_active==1;},
            "Turning Fast Exclusive off did not restart shared capture");
        std::lock_guard lock(fixture::mutex);
        check(fixture::last_device=="second"&&!fixture::last_options.exclusive,
            "Turning Fast Exclusive off did not restore the shared capture route");
    }

    // Fast can borrow Legacy's satellite IF stream. A same-device reconnect
    // can be shorter than the GUI polling interval, so the route needs the
    // radio epoch as well as its device and IF-presence state.
    const auto original_profile=controller.field(F::fast_profile).selected;
    const auto before_ssb=fixture::capture_opens.load();
    controller.select(F::fast_profile,"ssb");
    wait([&]{return controller.field(F::fast_profile).selected=="ssb"&&fixture::capture_active==1&&
        (original_profile=="ssb"||fixture::capture_opens>before_ssb);},
        "Fast SSB profile did not become active for IF capture");
    const auto provide_if_audio=[] {
        std::lock_guard lock(fixture::mutex);
        fixture::position=0;
        fixture::input.resize(48000*4);
        for(std::size_t i=0;i<fixture::input.size();++i)
            fixture::input[i]=.01F*std::sin(2*std::numbers::pi*1000*static_cast<double>(i)/48000);
    };
    provide_if_audio();
    std::atomic<unsigned> initial_if_queries=0,reconnected_if_queries=0;
    const auto if_tuning=[](double offset,std::atomic<unsigned>& queries) -> audio::ReceiveTuning {
        return [&queries,offset](double utc)->std::optional<audio::TuningSegment> {
            ++queries;
            return audio::TuningSegment{offset,0.,utc+0.5,17,0,true,
                audio::IfBand{-4500.,7500.,0.,6000.,false}};
        };
    };
    std::uint64_t radio_epoch=41;
    opens=fixture::capture_opens.load();
    controller.set_radio_audio("paired-if",false,if_tuning(-2800.,initial_if_queries),radio_epoch,6000.);
    wait([&] {
        return fixture::capture_opens==opens+1&&fixture::capture_active==1&&
            controller.satellite_search_radius()==6000.&&
            controller.field(F::fast_status).text.find("Satellite WideIF ±6000 Hz")!=std::string::npos;
    },"Fast borrowed satellite IF did not become ready for its wide search");
    check(initial_if_queries>0,"Fast did not query its borrowed satellite IF tuning callback");
    const auto if_ready_opens=fixture::capture_opens.load();
    for(unsigned i=1;i<=8;++i) {
        controller.set_radio_audio("paired-if",false,if_tuning(-2800.+i*20.,initial_if_queries),radio_epoch,6000.);
        controller.poll();
    }
    check(fixture::capture_opens==if_ready_opens&&fixture::capture_active==1,
          "Fast Doppler updates reopened its borrowed IF capture");
    provide_if_audio();
    ++radio_epoch;
    controller.set_radio_audio("paired-if",false,if_tuning(-2800.,reconnected_if_queries),radio_epoch,6000.);
    wait([&] {
        return fixture::capture_opens==if_ready_opens+1&&fixture::capture_active==1&&
            controller.satellite_search_radius()==6000.&&reconnected_if_queries>0;
    },"Fast same-route radio reconnect did not use a fresh borrowed IF callback");
    const auto after_reconnect=fixture::capture_opens.load();
    for(unsigned i=1;i<=8;++i) {
        controller.set_radio_audio("paired-if",false,if_tuning(-2800.+i*20.,reconnected_if_queries),radio_epoch,6000.);
        controller.poll();
    }
    check(fixture::capture_opens==after_reconnect&&fixture::capture_active==1,
          "Fast post-reconnect Doppler updates reopened the borrowed IF capture");
    controller.set_radio_audio("second");
    wait([&] {return fixture::capture_opens==after_reconnect+1&&fixture::capture_active==1;},
         "Fast leaving the borrowed IF did not restore ordinary audio");
    const auto before_restore=fixture::capture_opens.load();
    controller.select(F::fast_profile,original_profile);
    wait([&] {return controller.field(F::fast_profile).selected==original_profile&&fixture::capture_active==1&&
        (original_profile=="ssb"||fixture::capture_opens>before_restore);},
        "Fast original profile did not resume after IF testing");
    check(!fixture::capture_overlap,"Fast borrowed IF reconnect overlapped old and new captures");
    check(!fixture::capture_overlap,"Fast reconfiguration opened audio before the old capture closed");
    controller.close();wait([&] {return controller.ready_to_close();},"Fast reconfigured capture did not close");
    check(fixture::capture_active==0,"Fast close acknowledged before capture release");
    {std::lock_guard lock(fixture::mutex);fixture::input.clear();fixture::position=0;}

    // A modem switch stops receive-only capture. The boundary is visible
    // immediately and remains in the waterfall when reception resumes.
    // The idle mock device otherwise returns empty blocks. Supply real PCM
    // so the production telemetry can publish a 512-sample spectrum.
    struct InputFixture {
        std::vector<float> saved;
        std::size_t position;
        InputFixture() {
            std::lock_guard lock(fixture::mutex);
            saved.swap(fixture::input);position=fixture::position;
            fixture::position=0;fixture::input.resize(48000);
            for(std::size_t i=0;i<fixture::input.size();++i)
                fixture::input[i]=.01F*std::sin(2*std::numbers::pi*1000*static_cast<double>(i)/48000);
        }
        ~InputFixture() {
            std::lock_guard lock(fixture::mutex);
            saved.swap(fixture::input);fixture::position=position;
        }
    } input_fixture;
    fast_ui::Controller switched([] {return true;});
    switched.edit(F::fast_device,"fixture");switched.set_selected(true);
    const auto red_rows=[&] {
        BitmapImage image(128,80);
        switched.bitmap(ui::Bitmap::fast_waterfall).paint(full_bitmap_request(128,80,false,true),
            [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
        std::vector<unsigned> rows;
        for(unsigned y=0;y<80;++y) {
            const auto red=[&](unsigned x) {
                const auto i=(static_cast<std::size_t>(y)*128+x)*3;
                const auto& p=image.pixels();
                return p[i]==255&&p[i+1]==0&&p[i+2]==0;
            };
            if(red(0)&&red(127))rows.push_back(y);
        }
        return rows;
    };
    wait([&] {switched.poll();return fixture::capture_active==1&&
        switched.bitmap_title(ui::Bitmap::fast_waterfall).find("Live RX")!=std::string::npos&&
        switched.bitmap_caption(ui::Bitmap::fast_waterfall).find("Waiting")==std::string::npos;},
        "Fast interruption fixture did not start capture");
    check(red_rows().empty(),"Fast initial capture showed an interruption");
    const auto before_stop=std::chrono::steady_clock::now();
    switched.set_selected(false);
    const auto stopped=red_rows();
    check(stopped.size()>=5&&stopped.front()==0,"Deselecting Fast did not mark the waterfall");
    wait([&] {return fixture::capture_active==0;},"Fast deselection did not release capture");
    switched.set_selected(true);
    wait([&] {switched.poll();return fixture::capture_active==1&&
        switched.bitmap_title(ui::Bitmap::fast_waterfall).find("Live RX")!=std::string::npos;},
        "Fast interrupted capture did not resume");
    // Only enforce the short side here when even the whole operation
    // (including test scheduling) fits below the cutoff. Deterministic
    // clock tests exercise both sides precisely.
    const auto resumed=red_rows();
    check(!resumed.empty(),"Fast resume discarded the interruption boundary");
    if(std::chrono::steady_clock::now()-before_stop<1s)
        check(resumed.size()==1,"A rapid Fast modem switch left a thick interruption bar");
    switched.close();wait([&] {return switched.ready_to_close();},"Fast interruption fixture did not close");
}

void station_audio_handoff() {
    using F=ui::Field;using C=ui::Command;
    bool acquire=true;
    fast_ui::Controller controller([&] {return acquire;});
    const auto wait=[&](auto predicate,const char* reason) {
        const auto deadline=std::chrono::steady_clock::now()+8s;
        do {
            controller.poll();
            if(predicate())return;
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(reason)+". "+controller.field(F::fast_status).text);
            std::this_thread::sleep_for(5ms);
        }while(true);
    };
    const auto listening=[&](std::string_view id,audio::ChannelMode channels) {
        std::lock_guard lock(fixture::mutex);
        return fixture::capture_registered==1&&fixture::last_device==id&&
            fixture::last_options.capture_channels==channels;
    };
    controller.set_devices({{"fixture","Ordinary device"}});
    controller.set_station_field(F::fast_device,"fixture");
    controller.set_station_field(F::fast_mono,"right");
    controller.set_station_field(F::fast_sim_shift_hz,"145910000");
    controller.set_station_field(F::fast_sim_baseband_oscillator,"off");
    controller.set_station_field(F::fast_sim_shift_oscillator,"off");
    controller.select(F::fast_profile,"ssb");
    controller.select(F::fast_profile,"wire");
    check(controller.field(F::fast_mono).selected=="right"&&controller.field(F::fast_device).selected=="fixture"&&
          controller.field(F::fast_sim_shift_hz).text=="145910000"&&
          controller.field(F::fast_sim_baseband_oscillator).selected=="off"&&
          controller.field(F::fast_sim_shift_oscillator).selected=="off",
          "Switching Fast profiles replaced a station setting");
    controller.edit(F::fast_text,"station handoff");
    controller.set_selected(true);
    wait([&]{return listening("fixture",audio::ChannelMode::right_mono);},"Station-selected input was not used");
    controller.set_radio_audio("");
    wait([&]{return !controller.using_device()&&!fixture::capture_active;},"Fast failed to release ordinary audio");
    const auto opens=fixture::capture_opens.load(),sends=fixture::playback_opens.load();
    controller.activate(C::fast_transmit);controller.poll();
    check(!controller.enabled(C::fast_listen)&&!controller.enabled(C::fast_transmit)&&
          !controller.enabled(C::fast_transmit_noise)&&fixture::capture_opens==opens&&fixture::playback_opens==sends,
          "Fast opened host audio while the radio was waiting for its USB device");
    controller.set_radio_audio("usb-1",false);
    wait([&]{return listening("usb-1",audio::ChannelMode::stereo);},"Fast did not follow the paired capture route");
    const auto paired_opens=fixture::capture_opens.load();
    controller.activate(C::fast_transmit);
    check(!controller.transmitting()&&!controller.enabled(C::fast_transmit)&&!controller.enabled(C::fast_transmit_noise)&&
          !controller.enabled(C::fast_suite_channels)&&controller.field(F::fast_status).text.find("receive only")!=std::string::npos,
          "A microphone or RX-only radio route allowed Fast output or omitted the reason");
    controller.set_radio_audio("usb-1",true);
    controller.set_radio_audio("usb-1",true);
    controller.poll();
    check(controller.enabled(C::fast_transmit)&&fixture::capture_opens==paired_opens&&
          listening("usb-1",audio::ChannelMode::stereo)&&fixture::playback_opens==sends,
          "Radio PTT or USB TX permissions disturbed passive Fast reception");
    acquire=false;
    controller.activate(C::fast_transmit);
    check(controller.transmitting(),"Queued Fast playback was not reserved");
    controller.set_radio_audio("");
    acquire=true;
    controller.set_radio_audio("usb-2");
    wait([&]{return listening("usb-2",audio::ChannelMode::stereo);},"Fast did not resume after radio re-enumeration");
    check(fixture::playback_opens==sends&&!controller.transmitting(),"Fast replayed a queued transmission after USB loss");
    // A stale Auto drive capability must fail before looking up any native
    // mixer, even if the new PCM route itself is ready for operator PTT.
    controller.set_satellite_drive(matrix_ui::Ic7100BorrowedDrive{
        {"fixture-port","usb-1","fixture-serial","old",{}},{"fixture"},44});
    for(const auto action:{C::fast_transmit,C::fast_transmit_noise}) {
        check(controller.enabled(action),"Fast fixture did not reach the Auto playback guard");
        controller.activate(action);
        wait([&]{return !controller.transmitting()&&
            controller.field(F::fast_status).text.find("paired satellite USB")!=std::string::npos;},
            "Fast accepted a stale satellite codec identity");
        check(fixture::playback_opens==sends&&controller.field(F::fast_text).text=="station handoff",
              "A rejected Fast satellite send opened playback or lost the draft");
    }
    controller.set_satellite_drive(std::nullopt);
    controller.activate(C::fast_transmit);
    wait([&] {
        std::lock_guard lock(fixture::mutex);
        return fixture::playback_opens==sends+1&&fixture::last_playback_device=="usb-2"&&
            fixture::last_channels==audio::ChannelMode::stereo;
    },"Fast did not route playback to both paired outputs");
    controller.set_radio_audio("usb-2",false);
    wait([&]{return !controller.transmitting()&&listening("usb-2",audio::ChannelMode::stereo);},
         "Revoking radio output failed to stop TX and resume passive capture");
    controller.select(F::fast_simulation,"simulation");
    check(controller.enabled(C::fast_transmit),"An RX-only route blocked a local Fast simulation");
    controller.select(F::fast_simulation,"live");
    controller.set_radio_audio("");
    wait([&]{return !controller.using_device();},"Removing radio audio failed to release capture");
    controller.set_radio_audio(std::nullopt);
    wait([&]{return listening("fixture",audio::ChannelMode::right_mono);},"Fast did not restore station capture");
    check(!fixture::capture_overlap&&fixture::playback_opens==sends+1,"Fast overlapped capture or retried a cancelled send");
    controller.close();
    wait([&]{return controller.ready_to_close();},"Fast station test did not close");
}

void exclusive_output_recovery() {
    if(!audio::exclusive_supported())return;
    using F=ui::Field;using C=ui::Command;
    fast_ui::Controller controller([] {return true;});
    struct Reset {~Reset(){
        fixture::fail_exclusive_playback=false;
        fixture::clocked_playback=false;
        fixture::pace_playback=false;
    }} reset;
    const auto wait=[&](auto predicate,const char* message,std::chrono::seconds timeout=8s) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        while(!predicate()) {
            controller.poll();
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(message)+". "+controller.field(F::fast_status).text);
            std::this_thread::sleep_for(5ms);
        }
    };
    controller.select(F::fast_profile,"wire");
    controller.select(F::fast_expected_snr,"generous:50");
    controller.select(F::fast_volume,"30");
    controller.edit(F::fast_text,"fox");
    controller.set_selected(true);
    wait([&]{return fixture::capture_active==1;},
        "Fast Exclusive capture did not start for output recovery");
    fixture::fail_exclusive_playback=true;
    const auto before=fixture::playback_opens.load();
    const auto completions=fixture::playback_completions.load();
    check(controller.enabled(C::fast_transmit),"Fast Exclusive transmit was not enabled");
    controller.activate(C::fast_transmit);
    wait([&]{const auto& status=controller.field(F::fast_status).text;
        return status.find("fixture busy")!=std::string::npos&&status.find("Shared TX")!=std::string::npos;},
        "Exclusive output failure did not reach the Fast status");
    check(controller.field(F::fast_text).text=="fox",
        "Fast cleared a text draft when the selected output never played it");
    check(fixture::playback_opens==before+1,
        "Fast silently retried a busy Exclusive output");
    {
        std::lock_guard lock(fixture::mutex);
        check(fixture::last_playback_device=="default"&&fixture::last_playback_exclusive,
            "Fast did not try the selected Exclusive output");
    }
    controller.select(F::fast_device,"default-shared-tx");
    wait([&]{
        if(fixture::capture_active!=1)return false;
        std::lock_guard lock(fixture::mutex);
        return fixture::last_device=="default"&&fixture::last_options.exclusive&&
            fixture::last_options.request_capture_gain;
    },"Fast shared-output recovery did not retain Exclusive capture gain");
    check(controller.enabled(C::fast_transmit),"Fast shared-output transmit was not enabled");
    fixture::scheduled_lead=0.;
    fixture::clocked_playback=audio::utc_playback_start_supported(false);
    // Keep the cable FIFO at its physical consumer rate, as in the other
    // live cable fixtures. Plot-only playback runs over eight times faster.
    fixture::pace_playback=true;
    controller.activate(C::fast_transmit);
    wait([&]{return fixture::playback_opens==before+2;},
        "Fast did not open the explicitly selected shared output");
    {
        std::lock_guard lock(fixture::mutex);
        check(fixture::last_playback_device=="default"&&!fixture::last_playback_exclusive,
            "Fast shared-output recovery still requested Exclusive playback");
    }
    std::string last_status;
    wait([&]{
        if(fixture::capture_active==1&&controller.field(F::fast_text).enabled)return true;
        last_status=controller.field(F::fast_status).text;
        return false;
    },
        "Fast did not return to Exclusive reception after shared playback",50s);
    if(fixture::playback_completions!=completions+1)
        throw Error("Shared playback did not reach the end of the Fast transmission. "+last_status);
    check(fixture::playback_gain==.3,"Fast shared output lost the selected TX volume");
    if(fixture::clocked_playback)
        check(fixture::scheduled_lead>=.749&&fixture::scheduled_lead<1.25,
            "Fast text did not use the short preflighted playback lead");
    {
        std::lock_guard lock(fixture::mutex);
        check(fixture::last_options.exclusive&&fixture::last_options.request_capture_gain,
            "Fast did not restore Exclusive receive gain after shared playback");
    }
    controller.close();
    wait([&]{return controller.ready_to_close();},"Fast output recovery did not close");
    check(!fixture::capture_overlap,"Fast output recovery overlapped capture ownership");
}
void deselect_during_fsk_preflight_stops_monitor() {
    using F=ui::Field;using C=ui::Command;
    unsigned audio_handoffs=0;
    fast_ui::Controller controller([&]{++audio_handoffs;return true;});
    controller.select(F::fast_profile,"wire");
    select_clean_tested(controller,"65");
    controller.select(F::fast_simulation,"loopback");
    controller.select(F::fast_constellation,"2-62.5spacing_31.25rate-FSK");
    controller.edit(F::fast_device,"fixture");controller.edit(F::fast_text,"fox");
    const auto initial_opens=fixture::capture_opens.load();
    controller.set_selected(true);
    const auto wait=[&](auto predicate,const char* message) {
        const auto deadline=std::chrono::steady_clock::now()+5s;
        while(!predicate()) {
            controller.poll();
            if(std::chrono::steady_clock::now()>=deadline) {
                const auto startup=controller.simulation_startup();
                throw Error(std::string(message)+"; capture active="+
                    std::to_string(fixture::capture_active.load())+" opens="+
                    std::to_string(fixture::capture_opens.load())+" (initial="+
                    std::to_string(initial_opens)+"); controller active="+
                    std::to_string(controller.active())+"; transmit enabled="+
                    std::to_string(controller.enabled(C::fast_transmit))+"; listen enabled="+
                    std::to_string(controller.enabled(C::fast_listen))+"; startup error="+
                    startup.error+"; status="+controller.field(F::fast_status).text+
                    "; diagnostics="+controller.field(F::fast_diagnostics).text);
            }
            std::this_thread::sleep_for(5ms);
        }
    };
    wait([&]{return fixture::capture_active==1&&fixture::capture_opens>initial_opens&&controller.active();},
        "Fast loopback profile did not establish its idle monitor before preflight");
    const auto handoffs_before=audio_handoffs;
    controller.activate(C::fast_transmit);
    check(controller.active()&&fixture::capture_active==1&&audio_handoffs==handoffs_before,
        "FSK preflight did not preserve the current monitor before audio handoff");
    controller.set_selected(false);
    wait([&]{return fixture::capture_active==0&&!controller.active();},
        "Deselecting Fast during FSK preflight did not stop the idle monitor and stale request");
    check(audio_handoffs==handoffs_before&&!fixture::capture_overlap,
        "Deselecting during FSK preflight acquired a new audio owner or overlapped capture");
    controller.close();
}
std::string path_text(const std::filesystem::path& path) {
    const auto utf8=path.u8string();return {utf8.begin(),utf8.end()};
}
Bytes render(const BitmapSource& source) {
    BitmapImage image(128,80);
    source.paint(full_bitmap_request(128,80,false,true),[&](unsigned x,unsigned y,PixelBlock block) {image.blit(x,y,block);});
    return image.pixels();
}
constexpr std::array ids{ui::Bitmap::fast_waveform,ui::Bitmap::fast_waterfall,ui::Bitmap::fast_constellation};
void unsynchronized_audio(fast_ui::Controller& controller) {
    // An independently generated, quiet tone cannot contain Fast training or
    // payload symbols. It must still help an operator see microphone input.
    // The largest current OFDM profile needs just over two seconds for
    // three 32,768-sample opening observations and their alignment halo.
    constexpr std::size_t samples=48000*3;
    {
        std::lock_guard lock(fixture::mutex);
        fixture::input.resize(samples);fixture::position=0;
        for(std::size_t i=0;i<samples;++i)
            fixture::input[i]=.012f*std::sin(2*std::numbers::pi*(9300+173)*static_cast<double>(i)/48000);
    }
    controller.set_selected(true);controller.activate(ui::Command::fast_listen);
    check(controller.active(),"GUI did not start unsynchronized microphone capture");
    const auto empty=render(controller.bitmap(ui::Bitmap::fast_constellation));
    const auto deadline=std::chrono::steady_clock::now()+7s;
    bool displayed=false;
    while(!displayed) {
        controller.poll();
        bool consumed=false;
        {std::lock_guard lock(fixture::mutex);consumed=fixture::position==samples;}
        displayed=consumed&&controller.bitmap_title(ui::Bitmap::fast_constellation)=="Live RX input I/Q"&&
            controller.bitmap_caption(ui::Bitmap::fast_constellation).find("Unsynchronized")!=std::string::npos&&
            controller.bitmap_caption(ui::Bitmap::fast_constellation).find("auto ±")!=std::string::npos&&
            controller.bitmap_caption(ui::Bitmap::fast_waveform).find("RMS")!=std::string::npos&&
            controller.bitmap_caption(ui::Bitmap::fast_waveform).find("dBFS")!=std::string::npos&&
            render(controller.bitmap(ui::Bitmap::fast_constellation))!=empty;
        check(controller.active(),"Unacquired audio manufactured physical completion");
        check(!controller.enabled(ui::Command::fast_save),"Unacquired tone exposed a received file");
        if(std::chrono::steady_clock::now()>deadline) {
            throw Error("Unacquired microphone audio never produced useful input I/Q diagnostics: "+
                controller.field(ui::Field::fast_profile).selected+" · "+controller.bitmap_title(ui::Bitmap::fast_constellation)+
                " · "+controller.bitmap_caption(ui::Bitmap::fast_constellation)+" · "+controller.bitmap_caption(ui::Bitmap::fast_waveform)+
                " · "+controller.field(ui::Field::fast_status).text+" · changed="+std::to_string(render(controller.bitmap(ui::Bitmap::fast_constellation))!=empty)+
                " · consumed="+std::to_string(consumed));
        }
        std::this_thread::sleep_for(5ms);
    }
    const auto progress=controller.field(ui::Field::fast_progress).text;
    check(progress.find("0 source bytes")!=std::string::npos&&progress.find("0 intervals")!=std::string::npos,
          "Diagnostic input I/Q was mistaken for decoded intervals or source bytes");
    check(controller.field(ui::Field::fast_auth).text.find("awaiting physical end")!=std::string::npos,
          "Diagnostic input I/Q manufactured a physical end");
    std::array<BitmapSource,3> retained;
    std::array<Bytes,3> retained_pixels;
    for(std::size_t i=0;i<ids.size();++i) {
        retained[i]=controller.bitmap(ids[i]);retained_pixels[i]=render(retained[i]);
    }
    check(!controller.enabled(ui::Command::fast_cancel),"Receiving exposed the transmission-only Cancel action");
    controller.set_selected(false);
    const auto cancel_deadline=std::chrono::steady_clock::now()+5s;
    while(controller.active()) {
        controller.poll();
        if(std::chrono::steady_clock::now()>cancel_deadline)throw Error("Unacquired microphone capture did not cancel");
        std::this_thread::sleep_for(5ms);
    }
    controller.poll();
    check(controller.bitmap_title(ui::Bitmap::fast_constellation)=="Retained RX input I/Q",
          "Cancelling unacquired audio lost its diagnostic identity");
    check(!controller.enabled(ui::Command::fast_save)&&
          controller.field(ui::Field::fast_progress).text.find("CANCELLED")!=std::string::npos,
          "Cancelling diagnostic audio claimed completed reception");
    for(std::size_t i=0;i<ids.size();++i) {
        check(render(retained[i])==retained_pixels[i],"Cancelling capture mutated a retained diagnostic bitmap");
        const auto pixels=render(controller.bitmap(ids[i]));
        const auto revision=controller.bitmap_revision(ids[i]);
        controller.poll();
        check(render(controller.bitmap(ids[i]))==pixels&&controller.bitmap_revision(ids[i])==revision,
              "Idle polling discarded or advanced cancelled input diagnostics");
    }
    check(render(controller.bitmap(ui::Bitmap::fast_constellation))!=empty,
          "Cancelling capture discarded the observed input I/Q");
}
void run_transfer(fast_ui::Controller& controller,bool receive,const std::function<void()>& after_launch={},
                  std::chrono::seconds timeout=60s) {
    std::array<Bytes,3> empty;
    std::array<bool,3> changed{};
    controller.activate(receive?ui::Command::fast_listen:ui::Command::fast_transmit);
    check(controller.active(),"GUI did not start Fast audio");
    for(std::size_t i=0;i<ids.size();++i)empty[i]=render(controller.bitmap(ids[i]));
    if(after_launch)after_launch();
    const auto deadline=std::chrono::steady_clock::now()+timeout;
    std::array<std::uint64_t,3> revisions{};
    std::array<BitmapSource,3> retained;
    std::array<Bytes,3> retained_pixels;
    bool captured=false;
    while(controller.active()) {
        controller.poll();
        if(!receive)check(controller.field(ui::Field::fast_history).records.empty(),
            "An active transmission appeared in received Signals");
        for(std::size_t i=0;i<ids.size();++i) {
            const auto revision=controller.bitmap_revision(ids[i]);
            if(revision!=revisions[i]) {
                revisions[i]=revision;
                const auto pixels=render(controller.bitmap(ids[i]));
                changed[i]=changed[i]||pixels!=empty[i];
            }
        }
        if(!captured&&changed[0]&&changed[1]&&changed[2]) {
            for(std::size_t i=0;i<ids.size();++i) {
                retained[i]=controller.bitmap(ids[i]);retained_pixels[i]=render(retained[i]);
            }
            captured=true;
        }
        if(std::chrono::steady_clock::now()>deadline)
            throw Error("GUI Fast "+controller.field(ui::Field::fast_profile).selected+
                (receive?" receive":" transmit")+" exceeded the fixture deadline: "+
                controller.field(ui::Field::fast_status).text);
        std::this_thread::sleep_for(5ms);
    }
    controller.poll();
    if(!receive) {
        if(!controller.field(ui::Field::fast_progress).text.starts_with("TRANSMISSION FINISHED"))
            throw Error("Fast attachment playback did not finish: "+controller.field(ui::Field::fast_status).text);
        check(!controller.field(ui::Field::fast_airtime).text.starts_with("Transmitting"),
            "Completed manual transmission retained an active transmitting estimate");
        check(controller.field(ui::Field::fast_history).records.empty()&&controller.field(ui::Field::fast_files).records.empty(),
            "Transmitted content appeared in the received Signals or Files lists");
    }
    if(!(changed[0]&&changed[1]&&changed[2]&&captured)) {
        std::string diagnostic="Actual audio failed to update all three Fast plots: ";
        diagnostic+=controller.field(ui::Field::fast_profile).selected+(receive?" RX: ":" TX: ");
        diagnostic+=controller.field(ui::Field::fast_status).text+"; "+controller.field(ui::Field::fast_progress).text;
        for(std::size_t i=0;i<ids.size();++i)
            diagnostic+="; plot "+std::to_string(i)+" changed="+std::to_string(changed[i])+
                " revision="+std::to_string(revisions[i])+" "+controller.bitmap_caption(ids[i]);
        throw Error(diagnostic);
    }
    if(receive)check(controller.bitmap_title(ui::Bitmap::fast_constellation)=="Retained RX equalized constellation",
                     "Valid received payload never replaced unsynchronized input I/Q with equalized symbols");
    for(std::size_t i=0;i<ids.size();++i) {
        check(revisions[i]>1,"Live plot never advanced past its initial frame");
        check(render(retained[i])==retained_pixels[i],"Later audio mutated a retained bitmap snapshot");
        const auto final=render(controller.bitmap(ids[i]));
        const auto revision=controller.bitmap_revision(ids[i]);
        controller.poll();
        check(render(controller.bitmap(ids[i]))==final&&controller.bitmap_revision(ids[i])==revision,
              "Idle polling discarded or advanced the final signal capture");
    }
}
void continuous_console() {
    using F=ui::Field;using C=ui::Command;
    {
        std::lock_guard lock(fixture::mutex);
        fixture::transmitted.clear();fixture::input.clear();fixture::position=0;
    }
    fast_ui::Controller controller([] {return true;});
    controller.select(F::fast_profile,"acoustic-short");
    select_clean_tested(controller,"22");
    const auto initial_opens=fixture::capture_opens.load();
    controller.edit(F::fast_device,"fixture");
    const std::string original_tape_time="2024-02-29 86399";
    controller.edit(F::fast_epoch,original_tape_time);
    controller.set_selected(true);controller.poll();
    check(controller.active()&&controller.field(F::fast_text).enabled,"Selected Fast mode did not automatically listen with an editable draft");
    const auto empty_qr=render(controller.bitmap(ui::Bitmap::fast_qr));
    const auto& message=console_message;
    controller.edit(F::fast_text,message);
    check(controller.enabled(C::fast_transmit)&&render(controller.bitmap(ui::Bitmap::fast_qr))!=empty_qr,
        "Listening blocked composition, transmission or message QR updates");
    const auto dark=render(controller.bitmap(ui::Bitmap::fast_qr));
    const auto qr_revision=controller.bitmap_revision(ui::Bitmap::fast_qr);
    controller.select(F::fast_qr_brightness,"normal");const auto normal=render(controller.bitmap(ui::Bitmap::fast_qr));
    controller.select(F::fast_qr_brightness,"dim");const auto dim=render(controller.bitmap(ui::Bitmap::fast_qr));
    controller.select(F::fast_qr_brightness,"off");const auto off=render(controller.bitmap(ui::Bitmap::fast_qr));
    check(normal!=dark&&dim!=normal&&off!=dim&&controller.bitmap_revision(ui::Bitmap::fast_qr)>qr_revision&&controller.active(),
        "QR brightness changes did not repaint independent levels while listening");
    controller.select(F::fast_qr_brightness,"dark");
    const auto observation_started=std::chrono::steady_clock::now();
    std::vector<std::pair<double,std::string>> status_changes;
    const auto observe_status=[&] {
        const auto& status=controller.field(F::fast_status).text;
        if(status_changes.empty()||status_changes.back().second!=status) {
            if(status_changes.size()==32)status_changes.erase(status_changes.begin());
            status_changes.emplace_back(std::chrono::duration<double>(
                std::chrono::steady_clock::now()-observation_started).count(),status);
        }
    };
    const auto failure_diagnostics=[&] {
        std::cerr<<"Continuous Fast console: active="<<controller.active()
            <<"; status="<<controller.field(F::fast_status).text
            <<"; progress="<<controller.field(F::fast_progress).text
            <<"; integrity="<<controller.field(F::fast_auth).text
            <<"; correction="<<controller.field(F::fast_correction).text<<'\n';
        {
            std::lock_guard lock(fixture::mutex);
            std::cerr<<"fixture delivered_samples="<<fixture::position<<"/"<<fixture::input.size()<<'\n';
        }
        for(const auto& [seconds,status]:status_changes)
            std::cerr<<"status at "<<seconds<<" s: "<<status<<'\n';
        for(const auto& row:controller.field(F::fast_history).records) {
            std::cerr<<"history id="<<row.id<<"; activatable="<<row.activatable;
            for(const auto& cell:row.cells)std::cerr<<"; "<<cell.text;
            std::cerr<<'\n';
        }
    };
    const auto wait=[&](auto condition,const char* error) {
        const auto end=std::chrono::steady_clock::now()+45s;
        try {
            observe_status();
            while(!condition()) {
                controller.poll();observe_status();
                check(std::chrono::steady_clock::now()<end,error);std::this_thread::sleep_for(5ms);
            }
        } catch(...) {
            failure_diagnostics();
            throw;
        }
    };
    wait([&] {return fixture::capture_active==1&&fixture::capture_opens>initial_opens;},
        "Selected Fast console did not open its initial capture");
    const auto opens_before_tx=fixture::capture_opens.load();
    controller.activate(C::fast_transmit);
    // This fixture supplies no PCM until the receiver has reopened. Observe
    // the actual audio owner rather than requiring a live plot of absent PCM.
    wait([&] {return controller.active()&&fixture::capture_active==1&&fixture::capture_opens>opens_before_tx&&
        controller.field(F::fast_text).enabled&&!controller.enabled(C::fast_cancel);},
        "Simplex transmit did not finish and automatically resume reception");
    check(controller.field(F::fast_text).text.empty(),
        "Fast retained the submitted text after local playback completed");
    const auto emitted_tape_time=controller.field(F::fast_epoch).text;
    check(emitted_tape_time!=original_tape_time&&emitted_tape_time.size()>=12&&emitted_tape_time.size()<=16&&
          emitted_tape_time[4]=='-'&&emitted_tape_time[7]=='-'&&emitted_tape_time[10]==' ',
          "Live Fast TX did not replace the prior tape time with its own UTC date and seconds");
    check(controller.bitmap_title(ui::Bitmap::fast_waveform)!="Live RX waveform",
        "The restarted capture plotted live audio before the fixture supplied PCM");
    check(controller.field(F::fast_history).records.empty()&&controller.field(F::fast_files).records.empty(),
        "Continuous relistening added its own transmission to received content");
    const auto opens_before_rx=fixture::capture_opens.load();
    LiveAudioLink link;
    fast::Session peer;
    configure_live_peer(peer,fast::Channel::acoustic_short);
    peer.transmit_text(message);
    std::string pending_id;
    wait([&] {
        const auto& records=controller.field(F::fast_history).records;
        for(const auto& row:records)if(row.cells.front().text.find("RECEIVING / PENDING")!=std::string::npos) {
            if(pending_id.empty())pending_id=row.id;
            check(row.id==pending_id&&!row.activatable,"A pending Fast reception changed identity or exposed completed content");
        }
        return !records.empty()&&records.front().activatable;
    },"Continuous listener did not retain completed received text");
    check(!pending_id.empty()&&controller.field(F::fast_history).records.front().id==pending_id&&
        controller.field(F::fast_files).records.empty(),
        "Physical completion replaced the pending signal identity or populated Files with text");
    wait([&] {return controller.active()&&fixture::capture_active==1&&fixture::capture_opens>opens_before_rx;},
        "Completed reception did not restart continuous listening");
    check(peer.poll().error.empty(),"Independent Fast console peer could not send its live message");
    check(controller.field(F::fast_epoch).text==emitted_tape_time,
          "Automatic live reception lost the most recent transmit tape time");
    controller.select(F::fast_history,pending_id);
    check(controller.enabled(C::fast_copy_signal)&&controller.enabled(C::fast_paste_signal)&&!controller.enabled(C::fast_save),
        "Automatic relistening lost access to completed received content");
    controller.activate(C::fast_copy_signal);const auto copied=controller.take_services();
    check(copied.size()==1&&copied.front().kind==ui::ServiceKind::clipboard&&copied.front().value==restricted_message&&
        controller.field(F::fast_history).records.front().cells.size()==2&&
        controller.field(F::fast_history).records.front().cells[1].text==
            "Received text: "+restricted_message.substr(0,restricted_message.size()-1)+" ",
        "Fast received punctuation or UTF-8 escaped into a native row or clipboard");
    controller.set_shellcode_mode(true);
    check(controller.field(F::fast_history).records.front().cells.size()==2&&
          controller.field(F::fast_history).records.front().cells[1].text==
            "Received text: "+shellcode_message.substr(0,shellcode_message.size()-1)+" ",
        "Shellcode history did not preserve printable ASCII in a single row");
    controller.activate(C::fast_copy_signal);controller.set_shellcode_mode(false);
    const auto withdrawn=controller.take_services();
    check(withdrawn.size()==1&&withdrawn.front().value==restricted_message,
        "Queued Fast clipboard text retained shellcode after disabling the exception");
    controller.set_shellcode_mode(true);controller.activate(C::fast_paste_signal);
    check(controller.field(F::fast_text).text==shellcode_message,"Shellcode paste did not preserve permitted ASCII and LF");
    controller.edit(F::fast_text,controller.field(F::fast_text).text+"; locally typed");
    const auto shellcode_qr=render(controller.bitmap(ui::Bitmap::fast_qr));
    controller.set_shellcode_mode(false);
    check(controller.field(F::fast_text).text==restricted_message+"_ locally typed"&&
        render(controller.bitmap(ui::Bitmap::fast_qr))!=shellcode_qr,
        "Disabling Shellcode mode left received punctuation in the composer or its QR");
    controller.edit(F::fast_text,message);
    check(controller.field(F::fast_text).text==restricted_message,
        "A stale native edit or Undo restored unsafe received text after Shellcode mode was disabled");
    const auto received_history=controller.field(F::fast_text).text_history_revision;
    controller.edit(F::fast_text,"");
    check(controller.field(F::fast_text).text_history_revision>received_history,
        "Clearing a received draft did not invalidate native Undo history");
    controller.edit(F::fast_text,message);
    const auto local_qr=render(controller.bitmap(ui::Bitmap::fast_qr));
    const auto local_history=controller.field(F::fast_text).text_history_revision;
    controller.set_shellcode_mode(true);controller.set_shellcode_mode(false);
    check(controller.field(F::fast_text).text==message&&render(controller.bitmap(ui::Bitmap::fast_qr))==local_qr&&
        controller.field(F::fast_text).text_history_revision==local_history,
        "Receive policy altered an independently entered message, its Undo history or its QR");
    controller.edit(F::fast_text,"replace me");controller.activate(C::fast_paste_signal);
    check(controller.field(F::fast_text).text==restricted_message,"Paste bypassed the received ASCII restriction");
    controller.activate(C::fast_choose_file);const auto attachment=controller.take_services();
    check(attachment.size()==1,"Attach file was disabled while listening");
    controller.complete_service({attachment.front().id,false,"/tmp/fast-attachment.bin",{}});
    check(controller.field(F::fast_source).selected=="file","Attach file did not select the retained file draft");
    controller.activate(C::fast_use_text);
    check(controller.field(F::fast_source).selected=="text"&&controller.field(F::fast_text).text==restricted_message,
        "Use text discarded the retained composer");
    controller.activate(C::fast_clear_received);
    check(controller.field(F::fast_files).records.empty()&&controller.field(F::fast_history).records.empty()&&!controller.enabled(C::fast_save),
        "Clear received left retained files or copy/save eligibility");
    check(!controller.enabled(C::fast_cancel),"Continuous reception exposed a Pause/Cancel action");
    controller.activate(C::fast_cancel);controller.poll();check(controller.active(),"Transmission cancellation stopped continuous reception");
    controller.set_selected(false);
    wait([&] {return !controller.active();},"Leaving Fast mode did not release its continuous listener");
    controller.close();
}

void incomplete_history_reason() {
    using F=ui::Field;using C=ui::Command;
    {
        std::lock_guard lock(fixture::mutex);
        fixture::transmitted.clear();fixture::input.clear();fixture::position=0;fixture::capture_error.clear();
    }
    LiveAudioLink link;
    fast::Session peer;
    configure_live_peer(peer,fast::Channel::acoustic_short);
    fast_ui::Controller controller([] {return true;});
    controller.select(F::fast_profile,"acoustic-short");
    select_clean_tested(controller,"22");
    controller.edit(F::fast_device,"fixture");
    const auto wait=[&](auto predicate,const char* message) {
        const auto deadline=std::chrono::steady_clock::now()+30s;
        do {
            controller.poll();if(predicate())return;
            check(std::chrono::steady_clock::now()<deadline,message);std::this_thread::sleep_for(5ms);
        }while(true);
    };
    controller.set_selected(true);
    wait([&] {return fixture::capture_active==1;},"Incomplete-history listener did not open");
    peer.transmit_text("hi");
    wait([&] {return !controller.field(F::fast_history).records.empty();},
        "Incomplete-history fixture never acquired actual PCM");
    const auto pending=controller.field(F::fast_history).records.front();
    check(!pending.activatable&&pending.cells.front().text.find("RECEIVING / PENDING")!=std::string::npos,
        "Incomplete-history fixture did not fail during pending reception");
    const std::string reason="Capture frame position discontinuity before physical absence";
    const auto opens=fixture::capture_opens.load();
    peer.cancel();
    {
        std::lock_guard lock(fixture::mutex);
        // Fail the real capture worker, then leave the next continuous listener
        // open without another transmission. Include unsafe/oversized backend
        // diagnostic bytes to exercise the bounded history presentation.
        fixture::capture_error=reason+";\x1b"+std::string(600,'x');
        fixture::input.clear();fixture::position=0;
    }
    wait([&] {return controller.field(F::fast_history).records.front().cells.front().text.starts_with("INCOMPLETE");},
        "Capture failure did not retain an incomplete Signals row");
    const auto failed=controller.field(F::fast_history).records.front();
    check(failed.id==pending.id&&!failed.activatable&&failed.cells.front().text.find(reason)!=std::string::npos,
        "Incomplete Signals lost its identity, failure reason or content restriction");
    check(failed.cells.front().text.size()<600&&failed.cells.front().text.find('\x1b')==std::string::npos&&
        failed.cells.front().text.find(';')==std::string::npos,
        "Incomplete diagnostic bypassed bounded, restricted text presentation");
    wait([&] {return controller.active()&&fixture::capture_opens>opens;},
        "Incomplete reception did not automatically relisten");
    const auto& retained=controller.field(F::fast_history).records;
    check(retained.size()==1&&retained.front().id==pending.id&&retained.front().cells.front().text==failed.cells.front().text&&
        controller.field(F::fast_status).text.find(reason)==std::string::npos,
        "Automatic relistening erased or replaced the final capture failure explanation");
    controller.select(F::fast_history,pending.id);
    check(!controller.enabled(C::fast_copy_signal)&&!controller.enabled(C::fast_paste_signal)&&
        !controller.enabled(C::fast_save)&&controller.field(F::fast_files).records.empty(),
        "An incomplete diagnostic exposed copy, paste or save content");
    controller.close();wait([&] {return controller.ready_to_close();},"Incomplete-history listener did not close");
    std::cout<<"Fast incomplete history retains capture failure after automatic relistening\n";
}

void generated_key_preserves_capture() {
    using F=ui::Field;using C=ui::Command;
    const auto unique=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto base=std::filesystem::temp_directory_path()/std::filesystem::path("datapump-fast-keygen-"+unique);
    std::filesystem::create_directory(base);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code e;std::filesystem::remove_all(path,e);}} cleanup{base};
    const auto old_key=base/"old.key",fresh_key=base/"fresh.key",fallback_key=base/"fallback.key";
    check(create_keyring(old_key,{"Previous"},std::nullopt,fixture_keyfile::generation()).audio_used,
          "Fast prior-key fixture did not use its synthetic audio");
    fixture::keygen_samples=1;
    struct Reset {~Reset(){fixture::keygen_samples=0;}} reset;
    fast_ui::Controller controller([] {return true;});
    controller.edit(F::fast_device,"fixture");controller.toggle(F::fast_encryption,true);
    controller.activate(C::fast_open_key);auto requests=controller.take_services();
    check(requests.size()==1,"Fast old key open service unavailable");
    controller.complete_service({requests.front().id,false,path_text(old_key),{}});
    auto deadline=std::chrono::steady_clock::now()+20s;
    const auto wait=[&](auto predicate,const char* message) {
        while(true) {
            controller.poll();if(predicate())return;
            check(std::chrono::steady_clock::now()<deadline,message);std::this_thread::sleep_for(10ms);
        }
    };
    wait([&]{return controller.field(F::fast_key).options.size()==1&&
        controller.field(F::fast_key).options.front().label=="Previous - "+path_text(old_key);},"Fast prior key not loaded");
    controller.set_selected(true);
    wait([&]{return fixture::capture_active==1&&fixture::capture_registered==1;},"Fast keygen fixture did not start listening");
    const auto opens=fixture::capture_opens.load();
    const auto generate=[&](const auto& path) {
        controller.activate(C::fast_generate_key);auto pending=controller.take_services();
        check(pending.size()==1,"Fast keygen save service unavailable");
        controller.complete_service({pending.front().id,false,path_text(path),{}});
        deadline=std::chrono::steady_clock::now()+45s;
        wait([&]{return controller.field(F::fast_status).text.find("selection pending")!=std::string::npos;},
             "Fast key generation did not finish with pending selection");
        check(fixture::capture_active==1&&fixture::capture_opens==opens&&!fixture::capture_overlap,
            "Fast key generation interrupted or duplicated active capture");
        check(controller.field(F::fast_key).options.front().label=="Previous - "+path_text(old_key),
            "Fast key generation replaced active receive key");
    };
    generate(fresh_key);
    check(controller.field(F::fast_status).text.find("WARNING")==std::string::npos,
          "Valid mock audio spuriously reported OS-only generation");
    fixture::keygen_samples=2;
    generate(fallback_key);
    check(controller.field(F::fast_key_path).text.find("WARNING: OS-only entropy")!=std::string::npos,
          "Fast pending fallback warning was not retained for shared status presentation");
    controller.set_selected(false);deadline=std::chrono::steady_clock::now()+10s;
    wait([&]{return controller.field(F::fast_key).options.size()==1&&
        controller.field(F::fast_key).options.front().label=="Fast - "+path_text(fallback_key)+" (WARNING: OS-only entropy)";},"Pending Fast key was not applied after reception ended");
    check(controller.field(F::fast_key).options.front().label.find("WARNING: OS-only entropy")!=std::string::npos,
          "Fast fallback warning disappeared from the loaded key choice");
    controller.close();
    wait([&]{return controller.ready_to_close();},"Fast keygen fixture did not close");
}

enum class SuiteInputGain { shared, unavailable, relinquished };

void application_suite_loopback(SuiteInputGain control) {
    using F=ui::Field;using C=ui::Command;
    const bool exclusive=control!=SuiteInputGain::shared;
    if(exclusive&&!audio::exclusive_supported())return;
    // Audio cable has one spread, so this case runs through normal suite
    // completion. The Short cases exercise cancellation of a running suite.
    const bool complete_suite=control==SuiteInputGain::unavailable;
    LiveAudioLink link;
    fixture::capture_overlap=false;
    fixture::relinquish_capture_gain=control==SuiteInputGain::relinquished;
    struct ResetGain {~ResetGain(){fixture::relinquish_capture_gain=false;}} reset;
    const std::string_view gain_diagnostic=control==SuiteInputGain::unavailable?
        "Automatic input gain control unavailable":"Automatic input gain control became unavailable";
    Application app(Launch{});
    app.select(F::fast_mode,"fast");
    app.toggle(F::developer_mode,true);
    app.select_page(ui::Page::fast_simulation);
    app.select(F::fast_profile,complete_suite?"wire":"acoustic-short");
    app.select(F::fast_simulation,"loopback");
    if(complete_suite)app.select(F::fast_expected_snr,"generous:50");
    else select_clean_tested(app,"22");
    app.select(F::fast_sim_baseband_oscillator,"off");
    app.select(F::fast_sim_shift_oscillator,"off");
    app.select(F::fast_volume,"30");
    app.edit(F::fast_device,"fixture");
    app.toggle(F::fast_exclusive,exclusive);
    check(app.field(F::fast_exclusive).checked==exclusive,"Loopback suite did not select the intended audio mode");
    app.edit(F::fast_text,"fox");
    app.start();
    const auto wait=[&](const auto& predicate,const char* failure,std::chrono::seconds timeout) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        do {
            app.tick();
            if(predicate())return;
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(failure)+". "+app.field(F::fast_sim_status).text+". "+
                            app.field(F::fast_suite_log).text);
            std::this_thread::sleep_for(5ms);
        }while(true);
    };
    wait([&] {return fixture::capture_active==1&&app.enabled(C::fast_suite_spreads);},
         "Loopback suite did not start with ordinary background capture",10s);
    if(!complete_suite) {
        app.toggle(F::fast_suite_noise,true);
        check(app.field(F::fast_suite_noise).checked,"Live loopback did not allow the test-suite noise setting");
    }
    app.edit(F::fast_suite_log,"Loopback test note\n");
    const auto previous_opens=fixture::capture_opens.load();
    app.activate(C::fast_suite_spreads);
    const auto& log=app.field(F::fast_suite_log).text;
    app.edit(F::fast_suite_log,"Edited loopback test note\n"+log);
    wait([&] {return log.find("Signals: LOOPBACK TEST")!=std::string::npos&&log.find("fox")!=std::string::npos;},
         "The first live loopback suite case did not receive exact text",complete_suite?65s:20s);
    const auto& rows=app.field(F::fast_history).records;
    check(rows.size()==1&&!rows.front().cells.empty()&&
          fixture::capture_opens>previous_opens&&!fixture::capture_overlap&&fixture::playback_gain==.3,
          "The suite changed the normal Signals record, audio ownership or gain");
    check(rows.front().cells.size()==2,"Completed Fast signal did not separate status and text");
    const auto signal=fast_signal_log_label(rows.front());
    const auto case_start=log.find("Case 1 · ");
    check(case_start!=std::string::npos,"The successful loopback has no suite case title");
    const auto case_title=log.substr(case_start,log.find('\n',case_start)-case_start);
    check(log.find("Signals: "+signal)!=std::string::npos,
          "The loopback suite did not retain the signal browser result");
    if(exclusive) {
        check(signal.ends_with("Received text: fox")&&signal.find(gain_diagnostic)!=std::string::npos&&
              log.find("Input gain")!=std::string::npos&&log.find(gain_diagnostic)!=std::string::npos,
              "The Exclusive suite did not preserve the gain diagnostic for the exact received text");
        if(control==SuiteInputGain::relinquished)
            check(log.find("4.0 dB")!=std::string::npos,
                  "The Exclusive suite did not retain the gain measured before control became unavailable");
    } else {
        check(signal.ends_with("fox")&&log.find("Input gain")==std::string::npos,
              "The shared-audio suite presented an Exclusive gain diagnostic or changed the Signals record");
    }
    check(log.find("Waveform epoch: ")!=std::string::npos&&log.find("Channel seed: ")!=std::string::npos&&
          log.find("Receiver: acquired · Physical completion: yes · LDPC failed: ")!=std::string::npos&&
          log.find("Loopback audio: TX ")!=std::string::npos&&log.find("Peak RX backlog: ")!=std::string::npos,
          "The loopback suite did not report the replay epoch and audio/receiver outcome");
    if(!complete_suite) {
        check(log.find("Suite flat noise: cryptographically random · 22 dB over 17500 Hz")!=std::string::npos&&
              log.find("Added noise: ")!=std::string::npos,"The Short suite lost the Expected noise diagnostic");
        check(app.enabled(C::fast_cancel),"Live suite became uncancellable after its first completed case");
        if(exclusive) {
            auto oversized_edit=log;
            oversized_edit.resize(ui::fast_suite_log_byte_limit-64,' ');
            const auto original_size=log.size();
            app.edit(F::fast_suite_log,std::move(oversized_edit));
            check(log.size()==original_size,"An edit filled the space reserved for the active suite's results");
        }
        app.activate(C::fast_cancel);
    }
    const auto end=complete_suite?"Suite finished":"Suite cancelled";
    wait([&] {return log.find(end)!=std::string::npos&&fixture::capture_active==1;},
         "Ending the loopback suite did not restore background capture",15s);
    check(app.field(F::fast_sim_spread).selected=="none"&&app.field(F::fast_text).text=="fox"&&
          app.field(F::fast_history).records.size()==1&&!fixture::capture_overlap&&!app.enabled(C::fast_cancel),
          "Ending the suite changed its initial controls or published a spurious result");
    const auto summary=std::string_view(log).substr(log.find(end));
    check(log.starts_with("Edited loopback test note\nLoopback test note\n")&&
          summary.find("1 succeeded · 0 failed")!=std::string_view::npos,
          "The suite lost an edit or changed the successful transfer count");
    if(exclusive)
        check(summary.find("Exclusive input gain failures")!=std::string_view::npos&&
              summary.find(case_title)!=std::string_view::npos&&
              summary.find("transfer received")!=std::string_view::npos&&summary.find(gain_diagnostic)!=std::string_view::npos,
              "The suite omitted the completed case's distinct receive and Exclusive gain outcomes");
    else
        check(summary.find("Exclusive input gain")==std::string_view::npos,
              "The shared-audio suite introduced a false Exclusive gain failure");
    app.close();
    wait([&] {return app.finished()&&fixture::capture_active==0;},"Loopback suite did not release fake audio",5s);
}

void application_loopback() {
    using F=ui::Field;using C=ui::Command;using B=ui::Bitmap;
    {
        std::lock_guard lock(fixture::mutex);
        fixture::transmitted.clear();fixture::input.clear();fixture::position=0;fixture::capture_error.clear();
    }
    fixture::loopback_audio=true;fixture::capture_overlap=false;fixture::capture_samples=0;
    struct Reset {~Reset(){fixture::loopback_audio=false;}} reset;
    Application app(Launch{});
    app.select(F::fast_mode,"fast");
    app.enable_service_completions(true);
    app.toggle(F::developer_mode,true);
    app.select(F::fast_profile,"acoustic-short");
    select_clean_tested(app,"22");
    app.select(F::fast_sim_selective,"off");
    app.edit(F::fast_device,"fixture");
    app.start();
    const auto pump=[&] {app.tick();std::this_thread::sleep_for(5ms);};
    const auto wait=[&](auto predicate,const char* message,std::chrono::seconds timeout=60s) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        do {
            pump();if(predicate())return;
            if(std::chrono::steady_clock::now()>=deadline) {
                std::lock_guard lock(fixture::mutex);
                throw Error(std::string(message)+"; "+app.field(F::fast_status).text+"; "+
                    app.field(F::fast_sim_status).text+"; captured "+std::to_string(fixture::capture_samples.load())+
                    " samples; played "+std::to_string(fixture::transmitted.size())+
                    " samples; capture opens "+std::to_string(fixture::capture_opens.load())+
                    "; capture active "+std::to_string(fixture::capture_active.load())+
                    "; capture overlap "+std::to_string(fixture::capture_overlap.load())+
                    "; transmit enabled "+std::to_string(app.enabled(C::fast_transmit))+
                    "; listen enabled "+std::to_string(app.enabled(C::fast_listen)));
            }
        }while(true);
    };
    const auto check_monitor=[&](bool condition,const char* message,unsigned expected_opens) {
        if(condition)return;
        throw Error(std::string(message)+"; active "+std::to_string(fixture::capture_active.load())+
            "; opens "+std::to_string(fixture::capture_opens.load())+
            "; expected opens "+std::to_string(expected_opens)+
            "; overlap "+std::to_string(fixture::capture_overlap.load())+
            "; captured "+std::to_string(fixture::capture_samples.load())+
            "; transmit enabled "+std::to_string(app.enabled(C::fast_transmit))+
            "; listen enabled "+std::to_string(app.enabled(C::fast_listen))+
            "; status "+app.field(F::fast_status).text+
            "; test status "+app.field(F::fast_sim_status).text);
    };
    wait([&]{return fixture::capture_active==1&&fixture::capture_samples>0;},
         "Application did not begin capturing live PCM before its loopback test",10s);

    const auto find_bitmap=[](B id)->const ui::Control& {
        const auto& controls=ui::console_screen();
        const auto found=std::find_if(controls.begin(),controls.end(),[&](const auto& c){return c.bitmap==id;});
        if(found==controls.end())throw Error("Application fixture could not find the Fast plot control");
        return *found;
    };
    const auto& waterfall=find_bitmap(B::fast_waterfall);
    wait([&]{return fixture::capture_active==1&&fixture::capture_samples>0&&
                    app.bitmap(waterfall).title.find("Live RX")!=std::string::npos;},
         "Application did not publish and label its pre-test captured PCM",5s);
    auto frame=app.bitmap(waterfall);
    const auto before=frame.revision;

    app.edit(F::fast_text,"fox");
    app.select_page(ui::Page::fast_simulation);
    app.select(F::fast_simulation,"loopback");
    app.select_page(ui::Page::console);
    app.select(F::fast_volume,"30");
    check(app.enabled(C::fast_transmit),"Application did not enable the selected nonempty loopback source");

    // Delay the previous device owner's release beyond the handoff budget.
    // The queued test must fail without opening a second capture or starting TX.
    const auto opens_before_hold=fixture::capture_opens.load();
    {
        struct ReleaseCapture {~ReleaseCapture(){fixture::hold_capture_close=false;}} release;
        fixture::hold_capture_close=true;
        app.activate(C::fast_transmit);
        wait([&]{return app.field(F::fast_sim_status).text.find("Timed out waiting for the previous audio capture to stop")!=std::string::npos;},
             "A delayed monitor close left the queued loopback test waiting indefinitely",5s);
        check(fixture::capture_active==1&&fixture::capture_opens==opens_before_hold&&!fixture::capture_overlap&&
              !app.enabled(C::fast_cancel)&&app.field(F::fast_history).records.empty(),
              "A failed handoff opened a new owner or published received content");
        std::lock_guard lock(fixture::mutex);
        check(fixture::transmitted.empty(),"Timed out loopback started playback before the monitor released audio");
    }
    wait([&]{return fixture::capture_active==1&&fixture::capture_opens>opens_before_hold&&
                    app.bitmap(waterfall).title=="Live RX waterfall";},
         "Application did not recover monitoring after the previous device released audio",8s);
    app.activate(C::fast_transmit);
    bool saw_sending=false;
    wait([&]{
        const auto& airtime=app.field(F::fast_airtime).text;
        const bool sending=airtime.starts_with("Sending");
        const bool waiting=airtime.starts_with("Waiting for physical completion");
        if(sending||waiting) {
            const auto& progress=app.field(F::fast_progress).text;
            check(airtime.find("s elapsed")!=std::string::npos&&airtime.find("left")==std::string::npos&&
                  progress.find("TX queued")!=std::string::npos&&progress.find("RX captured")!=std::string::npos,
                  "Active loopback progress confused queued playback and capture with an estimated finish");
            saw_sending|=sending;
        }
        return app.field(F::fast_status).text.find("Loopback test passed")!=std::string::npos;
    },"Application loopback did not report the exact captured fox source");
    // A verified terminal can complete while playback is still draining.
    check(saw_sending,"Application did not show active loopback playback");
    wait([&]{return fixture::capture_active==1&&app.bitmap(waterfall).title=="Live RX waterfall";},
         "Application did not resume live monitoring after the loopback handoff",20s);
    auto after=app.bitmap(waterfall);
    check(after.revision>before&&fixture::capture_samples>0&&!fixture::capture_overlap&&fixture::playback_gain==.3,
          "Application loopback lost captured PCM, serial audio ownership or the selected TX volume");

    const auto& rows=app.field(F::fast_history).records;
    check(rows.size()==1&&rows.front().activatable&&
          rows.front().cells.front().text.find("LOOPBACK TEST")!=std::string::npos&&
          rows.front().cells.size()==2&&rows.front().cells[1].text=="Received text: fox",
          "Verified loopback text did not appear once in Application Signals with its provenance");
    const auto first_id=rows.front().id;
    check(app.field(F::fast_text).text=="fox","Loopback reception changed the Console draft");
    check(app.take_services().empty(),"Receiving a Fast message requested clipboard or disk access");
    app.select(F::fast_history,first_id);
    check(app.take_services().empty(),"A programmatic selection copied a Fast message");
    const auto& controls=fast_ui::screen();
    const auto signal=std::ranges::find(controls,F::fast_history,&ui::Control::field);
    check(signal!=controls.end()&&signal->activate_on_select,"Fast row click no longer requests a copy");
    app.activate_record(*signal,first_id);
    const auto clicked=app.take_services();
    check(clicked.size()==1&&clicked.front().kind==ui::ServiceKind::clipboard&&clicked.front().value=="fox",
          "Fast row click did not copy exactly the selected message");
    app.complete_service({clicked.front().id,false,{},{}});
    check(app.enabled(C::fast_copy_signal)&&app.enabled(C::fast_paste_signal)&&!app.enabled(C::fast_save),
          "Application Signals did not expose safe text actions for verified loopback text");
    app.toggle(F::shellcode_mode,true);
    app.activate(C::fast_copy_signal);
    const auto deferred=app.take_services();
    check(deferred.size()==1&&deferred.front().kind==ui::ServiceKind::clipboard&&
          deferred.front().valid&&*deferred.front().valid,
          "Application did not issue a revocable clipboard request");
    app.toggle(F::developer_mode,false);
    check(!*deferred.front().valid&&!app.field(F::shellcode_mode).checked,
          "Disabling Developer mode did not revoke the pending clipboard request");
    const auto status_after_revocation=app.field(F::fast_status).text;
    app.complete_service({deferred.front().id,false,{},{}});
    check(app.field(F::fast_status).text==status_after_revocation,
          "A late clipboard completion changed status after revocation");
    app.toggle(F::developer_mode,true);
    app.activate(C::fast_copy_signal);
    auto copied=app.take_services();
    check(copied.size()==1&&copied.front().kind==ui::ServiceKind::clipboard&&copied.front().value=="fox",
          "Application copy did not expose the received, restricted fox text");
    app.complete_service({copied.front().id,false,{},{}});
    app.activate(C::fast_paste_signal);
    check(app.field(F::fast_text).text=="fox","Application paste did not restore the verified received text");

    // A valid receiver edit queues a serial monitor restart. Rapid invalid
    // drafts must preserve that admitted handoff and keep live PCM flowing,
    // while blocking new transfers and receiver starts with the invalid draft.
    app.select_page(ui::Page::fast_simulation);
    check(app.field(F::fast_sim_status).text.find("LOOPBACK TEST")!=std::string::npos&&
          app.field(F::fast_sim_status).text.find("Loopback test passed")!=std::string::npos,
          "Switching to Simulation hid the last loopback outcome");
    const auto capture_opens=fixture::capture_opens.load();
    const auto samples_before_model=fixture::capture_samples.load();
    app.select(F::fast_sim_shift_oscillator,"gpsdo-tcxo");
    check(app.field(F::fast_sim_shift_oscillator).selected=="gpsdo-tcxo"&&app.enabled(C::fast_transmit),
          "A valid receiver declaration did not admit its monitor handoff");
    app.select(F::fast_sim_shift_oscillator,"ic-7100");
    // This is a free-form numeric declaration; select() only accepts the
    // preset choices listed by the field, so edit the deliberately large but
    // finite value to exercise the sampled-band admission path.
    app.edit(F::fast_sim_shift_hz,"23000000000");
    check(app.field(F::fast_sim_shift_hz).text=="23000000000",
          "The invalid receiver-bound fixture did not install its numeric shift");
    const auto rejected_audio_band=[&] {
        const auto& error=app.field(F::fast_sim_status).text;
        return error.starts_with("Fast receiver assumptions exceed the sampled audio band");
    };
    wait([&]{return fixture::capture_active==1&&fixture::capture_opens==capture_opens+1&&
                    fixture::capture_samples>samples_before_model&&rejected_audio_band();},
         "Invalid draft stranded the admitted monitor handoff or lost its bound error",5s);
    check_monitor(fixture::capture_active==1&&fixture::capture_opens==capture_opens+1&&!fixture::capture_overlap&&
          rejected_audio_band()&&
          !app.enabled(C::fast_transmit)&&!app.enabled(C::fast_listen),
          "Invalid receiver bounds stopped the admitted monitor or left new starts enabled",capture_opens+1);
    const auto stable_opens=fixture::capture_opens.load();
    const auto stable_samples=fixture::capture_samples.load();
    app.select_page(ui::Page::console);
    const auto stable_plot=app.bitmap(waterfall).revision;
    app.edit(F::fast_sim_shift_hz,"unfinished frequency");
    wait([&]{return fixture::capture_samples>stable_samples&&app.bitmap(waterfall).revision>stable_plot;},
         "An invalid numeric receiver draft stopped the existing monitor or waterfall",3s);
    check_monitor(fixture::capture_active==1&&fixture::capture_opens==stable_opens&&!fixture::capture_overlap&&
          app.field(F::fast_sim_status).text.find("Shift frequency must be a finite number")!=std::string::npos&&
          !app.enabled(C::fast_transmit)&&!app.enabled(C::fast_listen),
          "Invalid numeric receiver draft reopened capture or hid its validation error",stable_opens);
    app.select(F::fast_sim_shift_hz,"0");
    app.select(F::fast_sim_margin,"1");
    check(app.enabled(C::fast_transmit),"Restoring valid model bounds did not re-enable loopback testing");
    app.select_page(ui::Page::console);
    wait([&]{return fixture::capture_active==1&&fixture::capture_opens==stable_opens+1&&
                    app.bitmap(waterfall).revision>after.revision&&
                    app.bitmap(waterfall).title.find("Live RX")!=std::string::npos;},
         "Fast plots stopped advancing when switching Application tabs",10s);

    // Exercise an ordinary manual-rate edit and automatic-rate restoration
    // with the explicit clean receiver configuration selected above.
    const auto valid_snr=app.field(F::fast_expected_snr).selected;
    const auto waveform_opens=fixture::capture_opens.load();
    const auto waveform_samples=fixture::capture_samples.load();
    const auto waveform_plot=app.bitmap(waterfall).revision;
    app.toggle(F::developer_mode,true);
    app.select_page(ui::Page::fast_modem);
    const std::string manual_rate="ofdm:8192";
    const auto& rate_options=app.field(F::fast_symbol_rate).options;
    check(std::ranges::any_of(rate_options,[&](const auto& option) {
        return option.id==manual_rate&&option.enabled;
    }),"Short acoustic OFDM did not offer its alternate manual timing");
    app.select(F::fast_symbol_rate,manual_rate);
    check_monitor(app.field(F::fast_symbol_rate).selected==manual_rate&&
          app.field(F::fast_expected_snr).selected==valid_snr&&
          app.field(F::fast_detail).text.find("Manual waveform ·")!=std::string::npos&&
          app.field(F::fast_detail).text.find(valid_snr+" dB expected SNR")!=std::string::npos&&
          app.enabled(C::fast_transmit),
          "A valid manual-rate selection did not remain available",waveform_opens);
    app.select_page(ui::Page::console);
    wait([&]{return fixture::capture_active==1&&fixture::capture_opens==waveform_opens+1&&
                    fixture::capture_samples>waveform_samples&&app.bitmap(waterfall).revision>waveform_plot;},
         "Manual-rate selection did not restart and continue the live monitor",5s);
    check_monitor(fixture::capture_active==1&&fixture::capture_opens==waveform_opens+1&&!fixture::capture_overlap,
          "Manual-rate selection did not preserve serial audio ownership",waveform_opens+1);
    app.select(F::fast_expected_snr,valid_snr);
    check(app.enabled(C::fast_transmit)&&app.field(F::fast_symbol_rate).selected=="auto",
          "Restoring automatic timing did not re-enable transfers");
    const auto auto_restore_samples=fixture::capture_samples.load();
    wait([&]{return fixture::capture_active==1&&fixture::capture_opens==waveform_opens+2&&
                    fixture::capture_samples>auto_restore_samples;},
         "Restoring automatic timing did not complete its receiver handoff",5s);
    app.toggle(F::developer_mode,false);

    // A second transmission gets its own unique row, without replaying the
    // terminal snapshot or replacing the previous received selection.
    app.toggle(F::developer_mode,true);
    app.select_page(ui::Page::fast_simulation);
    app.select(F::fast_simulation,"loopback");
    app.select_page(ui::Page::console);
    app.activate(C::fast_transmit);
    wait([&]{return app.field(F::fast_status).text.find("Loopback test passed")!=std::string::npos&&
                    app.field(F::fast_history).records.size()==2;},
         "Second Application loopback did not create exactly one additional received signal");
    check(app.field(F::fast_history).records[0].id!=app.field(F::fast_history).records[1].id&&
          app.field(F::fast_history).records[0].cells.front().text.find("LOOPBACK TEST")!=std::string::npos&&
          app.field(F::fast_history).records[1].cells.front().text.find("LOOPBACK TEST")!=std::string::npos,
          "Repeated Application loopback duplicated or lost result provenance");

    // Lose the active capture after two verified results. The diagnostic
    // must survive the return to ordinary monitoring as its own Signals row.
    app.edit(F::fast_text,"failed source fixture");
    std::size_t failure_sent=0;
    {std::lock_guard lock(fixture::mutex);failure_sent=fixture::transmitted.size();}
    app.activate(C::fast_transmit);
    wait([&]{std::lock_guard lock(fixture::mutex);return fixture::transmitted.size()>failure_sent;},
         "Loopback failure fixture never began playing samples",10s);
    {
        std::lock_guard lock(fixture::mutex);
        fixture::capture_error="Fixture microphone disconnected during loopback";
    }
    wait([&]{return app.field(F::fast_sim_status).text.find("Fixture microphone disconnected")!=std::string::npos&&
                    !app.enabled(C::fast_cancel)&&fixture::capture_active==1&&
                    app.bitmap(waterfall).title=="Live RX waterfall";},
         "Failed loopback did not report the capture error and resume monitoring",20s);
    const auto& failed_rows=app.field(F::fast_history).records;
    check(failed_rows.size()==3&&!failed_rows.back().activatable&&
          failed_rows.back().cells.front().text.find("LOOPBACK TEST · INCOMPLETE")!=std::string::npos&&
          failed_rows.back().cells.front().text.find("Fixture microphone disconnected")!=std::string::npos&&
          failed_rows.back().cells.front().text.find("failed source fixture")==std::string::npos&&
          app.field(F::fast_files).records.empty(),
          "Failed loopback lost its diagnostic or published unverified source");
    app.select(F::fast_history,failed_rows.back().id);
    check(!app.enabled(C::fast_copy_signal)&&!app.enabled(C::fast_paste_signal)&&!app.enabled(C::fast_save),
          "Failed loopback diagnostic enabled payload actions");

    // Cancellation is explicitly incomplete and must never add a successful
    // Signals row, even though the ordinary listener resumes afterward.
    app.edit(F::fast_text,"cancel this loopback");
    std::size_t sent_before=0;
    {std::lock_guard lock(fixture::mutex);sent_before=fixture::transmitted.size();}
    app.activate(C::fast_transmit);
    wait([&]{std::lock_guard lock(fixture::mutex);return fixture::transmitted.size()>sent_before;},
         "Cancellation fixture never began sending audio",10s);
    app.activate(C::fast_cancel);
    check(app.field(F::fast_status).text.find("Stopping loopback test")!=std::string::npos&&
          !app.enabled(C::fast_cancel)&&!app.enabled(C::fast_transmit),
          "Application did not acknowledge cancellation while waiting for audio release");
    wait([&]{return app.field(F::fast_status).text.find("cancelled")!=std::string::npos||
                    app.field(F::fast_status).text.find("incomplete")!=std::string::npos;},
         "Cancelled Application loopback did not report an incomplete result",20s);
    const auto successful_rows=[&] {
        const auto& records=app.field(F::fast_history).records;
        return std::count_if(records.begin(),records.end(),[](const auto& row) {
            if(row.cells.empty())return false;
            const auto& text=row.cells.front().text;
            return text.find("LOOPBACK TEST")!=std::string::npos&&
                text.find("INCOMPLETE")==std::string::npos&&text.find("CANCELLED")==std::string::npos;
        });
    };
    check(successful_rows()==2,"Cancelled loopback was published as a completed received signal");
    wait([&]{return fixture::capture_active==1&&app.bitmap(waterfall).title=="Live RX waterfall";},
         "Application did not return to its live monitor after cancellation",20s);

    app.activate_record(*signal,first_id);
    const auto delayed_copy=app.take_services();
    check(delayed_copy.size()==1&&delayed_copy.front().valid&&*delayed_copy.front().valid,
          "Fast row click did not issue a revocable clipboard request");
    app.activate_record(*signal,first_id);
    app.activate(C::fast_clear_received);
    check(!*delayed_copy.front().valid&&app.take_services().empty()&&app.field(F::fast_history).records.empty(),
          "Clear received retained a pending copy or a message");

    // Exercise the explicit local audio exception. The short profile used
    // above must refuse the same public attachment even in Shellcode mode.
    const auto source=std::filesystem::temp_directory_path()/
        ("datapump-fast-loopback-source-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    const std::string payload="small loopback file\n";
    {std::ofstream out(source,std::ios::binary);out.write(payload.data(),static_cast<std::streamsize>(payload.size()));}
    struct RemoveSource {std::filesystem::path path;~RemoveSource(){std::error_code ec;std::filesystem::remove(path,ec);}} remove_source{source};
    app.activate(C::fast_choose_file);
    const auto choose=app.take_services();
    check(choose.size()==1,"Application did not request a selected file source");
    app.complete_service({choose.front().id,false,path_text(source),{}});
    check(app.field(F::fast_source).selected=="file","Application did not select the requested file source");
    app.toggle(F::shellcode_mode,true);
    check(!app.enabled(C::fast_transmit),"Short acoustic enabled a public attachment in Shellcode mode");
    app.select(F::fast_profile,"acoustic");
    select_clean_tested(app,"25");
    check(app.enabled(C::fast_transmit),"Full acoustic Shellcode session did not admit a public attachment");
    app.select_page(ui::Page::fast_simulation);app.select(F::fast_simulation,"loopback");app.select_page(ui::Page::console);
    const auto bulk=fast::resolve_snr_preset(fast::Channel::acoustic,fast::default_expected_snr(fast::Channel::acoustic)).profile;
    // The filename envelope and encoded fixture fit within 512 bytes.
    const auto bulk_airtime=fast::estimate_transmission(bulk,false,512).seconds;
    const auto bulk_budget=std::max(60s,std::chrono::ceil<std::chrono::seconds>(
        std::chrono::duration<double>(bulk_airtime))+12s);
    const auto& constellation=find_bitmap(B::fast_constellation);
    bool saw_opening_preview=false;
    std::string last_opening_caption;
    app.activate(C::fast_transmit);
    wait([&]{
        if(!saw_opening_preview) {
            const auto plot=app.bitmap(constellation);
            last_opening_caption=plot.caption;
            for(const auto stage:{fast::OpeningStage::timing_candidate,fast::OpeningStage::tracking}) {
                const auto label=fast::opening_status(stage);
                if(!plot.caption.starts_with(label)||plot.title.find("Live RX preamble I/Q")==std::string::npos||
                   app.field(F::fast_snr).text.find(label)==std::string::npos)continue;
                const auto pixels=render(plot.source);
                saw_opening_preview=std::ranges::any_of(pixels,[](auto intensity){return intensity>theme::grid;});
                if(saw_opening_preview) {
                    check(app.field(F::fast_files).records.empty()&&!app.enabled(C::fast_save),
                          "Long acoustic loopback exposed the attachment during opening verification");
                    break;
                }
            }
        }
        return app.field(F::fast_files).records.size()==1&&
            app.field(F::fast_sim_status).text.find("Loopback test passed")!=std::string::npos;
    },
         "Application did not publish the completed public audio loopback attachment",bulk_budget);
    if(!saw_opening_preview)throw Error("Long acoustic loopback did not show provisional preamble I/Q and stage text before verification: "+
        last_opening_caption);
    check(app.enabled(C::fast_save)&&!app.enabled(C::fast_copy_signal),
          "Application attachment did not use the Files/Save actions");
    const auto destination=std::filesystem::temp_directory_path()/
        ("datapump-fast-loopback-saved-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    struct RemoveSaved {std::filesystem::path path;~RemoveSaved(){std::error_code ec;std::filesystem::remove(path,ec);}} remove_saved{destination};
    app.activate(C::fast_save);
    const auto revoked=app.take_services();
    check(revoked.size()==1&&revoked.front().kind==ui::ServiceKind::save_file,
          "Application did not offer the explicit local file save");
    app.toggle(F::shellcode_mode,false);
    check(!app.enabled(C::fast_save),"Disabling Shellcode mode left the public Save action enabled");
    app.toggle(F::shellcode_mode,true);
    app.complete_service({revoked.front().id,false,path_text(destination),{},true});
    const auto revocation=app.take_service_completions();
    check(revocation.size()==1&&revocation.front().id==revoked.front().id&&
          !revocation.front().error.empty()&&!std::filesystem::exists(destination),
          "A deferred public save survived revoking Shellcode mode");
    app.activate(C::fast_save);
    const auto save=app.take_services();
    check(save.size()==1&&save.front().kind==ui::ServiceKind::save_file&&
          !std::filesystem::exists(destination),"Application saved a loopback attachment before explicit destination choice");
    app.complete_service({save.front().id,false,path_text(destination),{},true});
    std::optional<ui::ServiceCompletion> saved_completion;
    wait([&]{
        for(const auto& completion:app.take_service_completions())
            if(completion.id==save.front().id)saved_completion=completion;
        return saved_completion.has_value();
    },"Application did not report explicit loopback attachment save completion",5s);
    check(saved_completion->error.empty(),"Application explicit loopback attachment save failed");
    std::ifstream saved(destination,std::ios::binary);
    const std::string received((std::istreambuf_iterator<char>(saved)),std::istreambuf_iterator<char>());
    check(received==payload,"Application Save changed complete public audio attachment bytes");
    check(!fixture::capture_overlap,"Application opened simultaneous capture owners during loopback handoffs");
    app.close();
    wait([&]{return app.finished();},"Application did not release its live loopback monitor on close",10s);
    std::cout<<"Fast Application loopback Signals, Files, monitoring, tab and cancellation checks passed\n";
}

void application_noise_loopback() {
    using F=ui::Field;using C=ui::Command;
    LiveAudioLink link;
    {
        std::lock_guard lock(fixture::mutex);
        fixture::transmitted.clear();fixture::capture_error.clear();
    }
    fixture::capture_overlap=false;
    Application app(Launch{});
    app.select(F::fast_mode,"fast");
    app.enable_service_completions(true);
    app.toggle(F::developer_mode,true);
    app.select(F::fast_profile,"acoustic-short");
    select_clean_tested(app,"22");
    app.select(F::fast_sim_selective,"off");
    app.edit(F::fast_device,"fixture");
    app.select_page(ui::Page::fast_simulation);
    app.select(F::fast_simulation,"loopback");
    check(app.field(F::fast_simulation).selected=="loopback","Fast noise fixture did not select Live loopback test");
    app.select_page(ui::Page::console);
    app.select(F::fast_volume,"30");
    app.start();
    const auto wait=[&](auto predicate,const char* message,std::chrono::seconds timeout) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        do {
            app.tick();
            if(predicate())return;
            std::this_thread::sleep_for(5ms);
        }while(std::chrono::steady_clock::now()<deadline);
        throw Error(std::string(message)+"; "+app.field(F::fast_status).text+"; "+
                    app.field(F::fast_sim_status).text);
    };
    wait([&]{return fixture::capture_active==1;},
         "Fast noise could not start from the idle loopback monitor",10s);
    check(app.field(F::fast_text).text.empty()&&!app.enabled(C::fast_transmit)&&
          app.enabled(C::fast_transmit_noise),
          "Keyless Fast noise was not admitted independently of ordinary transmission");
    const auto profile=fast::resolve_snr_preset(fast::Channel::acoustic_short,22.).profile;
    const auto started_data=fast::transmission_samples(profile,2*fast::cycle_intervals(profile));
    const std::string retained_draft="Keep this draft while transmitting noise";
    const auto temporary=std::filesystem::temp_directory_path()/
        ("datapump-fast-noise-loopback-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(temporary);
    struct RemoveTemporary {
        std::filesystem::path path;
        ~RemoveTemporary(){std::error_code error;std::filesystem::remove_all(path,error);}
    } remove_temporary{temporary};
    const auto signer_path=temporary/"amateur.key";
    fast::AmateurKey::generate().save_signing(signer_path);
    app.select(F::fast_encryption,"amateur_auth");
    app.activate(C::fast_open_key);
    const auto key_request=app.take_services();
    check(key_request.size()==1,"Fast noise did not request the configured signing key");
    app.complete_service({key_request.front().id,false,path_text(signer_path),{}});
    wait([&]{return fixture::capture_active==1&&app.enabled(C::fast_transmit_noise);},
         "Loading the AMATEUR authentication key did not enable Fast noise",10s);
    const auto start_probe=[&] {
        std::size_t sent_before=0;
        {std::lock_guard lock(fixture::mutex);sent_before=fixture::transmitted.size();}
        app.activate(C::fast_transmit_noise);
        check(app.command_label(C::fast_transmit_noise)=="0bit · Stop noise",
              "Fast noise did not reset its bit count at start");
        wait([&]{
            std::lock_guard lock(fixture::mutex);
            return fixture::transmitted.size()-sent_before>=started_data;
        },"Fast noise never transmitted DATA",20s);
        wait([&]{
            const auto label=app.command_label(C::fast_transmit_noise);
            return label.ends_with(" · Stop noise")&&label!="0bit · Stop noise";
        },"Fast noise stop label did not count transmitted source bits",2s);
        check(app.enabled(C::fast_transmit_noise)&&app.enabled(C::fast_cancel)&&!app.enabled(C::fast_transmit),
              "Fast noise did not enable both stop controls while keeping ordinary transmission unavailable");
    };
    const auto save_entry=[&](const std::string& id,const std::filesystem::path& destination) {
        app.select(F::fast_files,id);
        check(app.enabled(C::fast_save),"Fast binary file row did not expose Save");
        app.activate(C::fast_save);
        const auto request=app.take_services();
        check(request.size()==1&&request.front().kind==ui::ServiceKind::save_file&&
              request.front().value=="message.bin"&&!std::filesystem::exists(destination),
              "Fast noise attachment did not use the ordinary explicit Save service");
        app.complete_service({request.front().id,false,path_text(destination),{},true});
        std::optional<ui::ServiceCompletion> finished;
        wait([&]{
            for(const auto& completion:app.take_service_completions())
                if(completion.id==request.front().id)finished=completion;
            return finished.has_value();
        },"Fast binary attachment save did not complete",5s);
        check(finished->error.empty(),"Fast binary attachment save failed");
        std::ifstream saved(destination,std::ios::binary);
        check(static_cast<bool>(saved),"Fast binary attachment destination was not created");
        return std::string(std::istreambuf_iterator<char>(saved),{});
    };

    std::size_t expected_rows=0;
    for(const auto stop:{C::fast_transmit_noise,C::fast_cancel}) {
        const auto draft=app.field(F::fast_text).text;
        start_probe();
        check(app.field(F::fast_history).records.size()==expected_rows&&
              app.field(F::fast_files).records.size()==expected_rows*2,
              "Fast noise loopback published content while transmitting");
        app.activate(stop);
        check(app.enabled(C::fast_cancel)&&app.command_label(C::fast_cancel)=="Force Stop Noise"&&
              !app.enabled(C::fast_transmit_noise),"Stopping Fast noise did not offer the Force Stop Noise action");
        const auto finishing_label=app.command_label(C::fast_transmit_noise);
        check(finishing_label.ends_with(" · Finishing")&&finishing_label!="0bit · Finishing",
              "Fast noise finishing label lost its accumulated source bit count");
        ++expected_rows;
        wait([&]{return app.field(F::fast_history).records.size()==expected_rows&&
                        fixture::capture_active==1&&!app.enabled(C::fast_cancel);},
             "Stopping Fast noise did not return to the loopback monitor",30s);
        const auto row=app.field(F::fast_history).records.back();
        const auto& label=row.cells.front().text;
        const auto expected_label="LOOPBACK TEST · authenticated";
        if(!label.starts_with(expected_label)||label.find(" · 0 bytes")!=std::string::npos)
            throw Error("Fast random source did not receive as an ordinary completed message: "+label);
        app.select(F::fast_history,row.id);
        const auto files=app.field(F::fast_files).records;
        check(!row.activatable&&!app.enabled(C::fast_copy_signal)&&files.size()==expected_rows*2,
              "Authenticated Fast random source did not produce ordinary received and sent attachment rows");
        const auto& sent=files.back();
        const auto received=std::ranges::find(files,row.id,[](const auto& item){return item.id;});
        check(sent.cells.front().text.starts_with("Sent · ")&&sent.cells.front().text.ends_with("Filename: message.bin")&&
              received!=files.end()&&received->cells.front().text.starts_with("Received · ")&&
              received->cells.front().text.ends_with("Filename: message.bin"),
              "Fast Files did not distinguish the latest local and received attachments");
        const auto round=std::to_string(expected_rows);
        const auto sent_bytes=save_entry(sent.id,temporary/("sent-"+round+".bin"));
        const auto received_bytes=save_entry(received->id,temporary/("received-"+round+".bin"));
        check(!sent_bytes.empty()&&sent_bytes==received_bytes,
              "Saving the sent and received random files produced different bytes");
        check(app.field(F::fast_text).text==draft,"Fast noise changed the message draft");
        app.edit(F::fast_text,retained_draft);
    }

    std::vector<std::string> retained_file_ids;
    for(const auto& item:app.field(F::fast_files).records)retained_file_ids.push_back(item.id);
    start_probe();
    app.activate(C::fast_transmit_noise);
    check(app.enabled(C::fast_cancel)&&app.command_label(C::fast_cancel)=="Force Stop Noise",
          "Stopping Fast noise did not arm the force-stop control");
    app.activate(C::fast_cancel);
    wait([&]{return !app.enabled(C::fast_cancel)&&app.enabled(C::fast_transmit_noise)&&
                    app.field(F::fast_sim_status).text.find("incomplete")!=std::string::npos;},
         "Force Stop Noise did not abort the final drain",10s);
    const auto& rows=app.field(F::fast_history).records;
    const auto successes=std::ranges::count_if(rows,[](const auto& item) {
        const auto& label=item.cells.front().text;
        return label.starts_with("LOOPBACK TEST · authenticated")||
            label.starts_with("LOOPBACK TEST · checksum verified, unauthenticated");
    });
    std::vector<std::string> files_after_abort;
    for(const auto& item:app.field(F::fast_files).records)files_after_abort.push_back(item.id);
    check(successes==static_cast<std::ptrdiff_t>(expected_rows)&&files_after_abort==retained_file_ids,
          "Force Stop Noise exposed an incomplete transfer as received or fully sent");
    check(!fixture::capture_overlap,"Fast noise handoffs opened overlapping capture owners");
    app.close();
    wait([&]{return app.finished()&&fixture::capture_active==0;},
         "Closing after Fast noise left the audio fixture active",5s);
    std::cout<<"Fast noise loopback verified ordinary receive, matching saved files, and both stop actions\n";
}

void independent_live_noise() {
    LiveAudioLink link;
    fast::Settings settings;
    const auto channel=fast::Channel::acoustic_short;
    const auto expected=fast::default_expected_snr(channel);
    settings.profile=fast::resolve_snr_preset(channel,expected).profile;
    settings.expected_snr_db=expected;
    settings.key=fast_test::sequence_key();
    settings.device="fixture";
    fast::Session sender,receiver;
    sender.configure(settings);
    receiver.configure(settings);
    const auto wait=[&](auto predicate,const char* message,std::chrono::seconds timeout) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        while(!predicate()) {
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(message)+"; TX "+sender.poll().status+"; RX "+receiver.poll().status);
            std::this_thread::sleep_for(5ms);
        }
    };

    const auto capture_before=fixture::capture_samples.load();
    receiver.listen();
    wait([&]{return fixture::capture_samples>capture_before;},"Fast noise peer capture did not start",5s);
    sender.transmit_noise();
    const auto data_samples=fast::transmission_samples(settings.profile,2*fast::cycle_intervals(settings.profile));
    const auto first_source_end=fast::simulation_source_data_end_sample(settings.profile,
        (settings.key?2:1)*fast::cycle_intervals(settings.profile));
    std::uint64_t last_transmitted_bits=0;
    bool count_regressed=false;
    bool saw_partial_waveform=false;
    bool saw_partial_count=false;
    bool first_source_block_completed_early=false;
    bool first_source_block_complete=false;
    wait([&]{
        const auto current=sender.poll();
        if(current.noise_transmitted_bits<last_transmitted_bits)count_regressed=true;
        last_transmitted_bits=current.noise_transmitted_bits;
        if(current.transmitted_samples>0) {
            if(current.transmitted_samples<first_source_end) {
                saw_partial_waveform=true;
                if(current.noise_first_block_complete)first_source_block_completed_early=true;
            }
            if(current.noise_transmitted_bits&&!current.noise_first_block_complete)saw_partial_count=true;
        }
        first_source_block_complete=first_source_block_complete||current.noise_first_block_complete;
        return current.transmitted_samples>=data_samples;
    },"Fast noise peer did not transmit DATA",20s);
    wait([&]{return sender.poll().noise_first_block_complete;},
         "Fast noise count did not snap to its first complete source block",3s);
    const auto data_snapshot=sender.poll();
    first_source_block_complete=first_source_block_complete||data_snapshot.noise_first_block_complete;
    check(!count_regressed&&saw_partial_waveform&&!first_source_block_completed_early&&
          saw_partial_count&&first_source_block_complete&&
          data_snapshot.noise_transmitted_bits>0,
          "Fast noise count regressed, lacked partial first-block progress or missed exact source-block completion");
    check(sender.poll().active&&!receiver.poll().complete,"Fast noise completed before the stop request");
    sender.cancel();
    check(sender.poll().finishing_noise,"Fast noise peer Cancel did not request a graceful finish");
    wait([&]{return !sender.active()&&!receiver.active();},"Fast noise peers did not finish",30s);

    const auto sent=sender.poll();
    const auto received=receiver.poll();
    if(!received.complete)throw Error("Fast noise peer did not verify reception: "+received.status);
    check(!received.noise&&received.physical_complete&&received.encrypted&&received.authenticated&&
          received.source_bytes>0&&received.source_bytes==sent.source_bytes&&received.file&&
          received.file->is_attachment()&&received.file->filename()=="message.bin"&&
          received.error.empty()&&!received.cancelled&&!received.loopback_test,
          "Fast noise peer did not produce an ordinary authenticated attachment");
    check(sent.noise&&!sent.complete&&!sent.physical_complete&&!sent.authenticated&&!sent.file&&
          sent.sent_file&&sent.sent_file->save_allowed()&&!sent.sent_file->authenticated()&&
          sent.sent_file->filename()==received.file->filename()&&
          std::ranges::equal(sent.sent_file->bytes(),received.file->bytes())&&
          sent.error.empty()&&!sent.cancelled&&!sent.loopback_test,
          "Fast noise sender did not retain the exact emitted file independently of reception");
    std::cout<<"Fast independent Live peers verified private noise and physical completion\n";
}

void authenticated_receive_time_live_noise(bool short_profile=false) {
    LiveAudioLink link;
    fixture::clocked_playback=true;
    struct DisableClockedPlayback {~DisableClockedPlayback(){fixture::clocked_playback=false;}} disable;
    using F=ui::Field;using C=ui::Command;
    const auto signer=fast::AmateurKey::generate();
    const auto key_path=std::filesystem::temp_directory_path()/
        ("datapump-fast-clock-signer-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key");
    struct RemoveSigner {std::filesystem::path path;~RemoveSigner(){std::error_code e;std::filesystem::remove(path,e);}} remove{key_path};
    signer.save_signing(key_path);
    std::atomic<unsigned> permission_checks=0,set_calls=0;
    std::atomic<bool> setter_after_audio_close=false;
    std::atomic<std::int64_t> set_utc=0;
    fast_ui::ClockControl clock_control;
    clock_control.check=[&](std::stop_token) {++permission_checks;};
    clock_control.set=[&](std::int64_t utc,std::chrono::steady_clock::time_point reference,std::stop_token) {
        const auto now=std::chrono::steady_clock::now();
        const auto corrected=std::chrono::system_clock::time_point(std::chrono::microseconds(utc))+
            std::chrono::duration_cast<std::chrono::system_clock::duration>(now-reference);
        setter_after_audio_close=fixture::capture_active==0&&fixture::capture_registered==0;
        set_utc=std::chrono::duration_cast<std::chrono::microseconds>(corrected.time_since_epoch()).count();
        ++set_calls;
    };
    fast_ui::Controller controller([] {return true;},false,clock_control);
    controller.select(F::fast_profile,short_profile?"acoustic-short":"wire");
    if(short_profile)select_clean_tested(controller,"22");
    else controller.select(F::fast_expected_snr,"generous:50");
    controller.edit(F::fast_device,"fixture");
#ifdef _WIN32
    controller.toggle(F::fast_exclusive,true);
#endif
    controller.select(F::fast_simulation,"loopback");
    controller.select(F::fast_encryption,"amateur_auth");
    controller.activate(C::fast_open_key);
    const auto key_request=controller.take_services();
    check(key_request.size()==1,"Receive-time fixture did not request an AMATEUR signing key");
    controller.complete_service({key_request.front().id,false,path_text(key_path),{}});
    controller.set_selected(true);
    controller.activate(C::fast_listen);
    const auto wait=[&](auto predicate,const char* message,std::chrono::seconds timeout=90s) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        while(!predicate()) {
            controller.poll();
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(message)+"; "+controller.field(F::fast_status).text+"; "+
                            controller.field(F::fast_sim_status).text);
            std::this_thread::sleep_for(5ms);
        }
    };
    wait([&]{return fixture::capture_active==1&&controller.active();},"Receive-time monitor did not start",5s);
    check(!controller.field(F::fast_receive_time).visible,
          "Receive time was visible before Developer mode was enabled");
    controller.toggle(F::fast_receive_time,true);
    check(permission_checks==0&&!controller.field(F::fast_receive_time).checked,
          "Hidden Receive time attempted a permission check or armed the clock");
    controller.set_developer_mode(true);
    check(controller.field(F::fast_receive_time).visible&&controller.field(F::fast_receive_time).enabled,
          "Developer mode did not expose authenticated Receive time");
    controller.toggle(F::fast_receive_time,true);
    wait([&]{return controller.field(F::fast_status).text.starts_with("Receive time armed");},
         "Receive-time permission check did not arm the authenticated listener",5s);
    check(permission_checks==1,"Receive time did not perform exactly one read-only privilege check");

    fixture::capture_samples=0;
    controller.activate(C::fast_transmit_noise);
    wait([&]{return controller.command_label(C::fast_transmit_noise).ends_with(" · Stop noise")&&
                    controller.command_label(C::fast_transmit_noise)!="0bit · Stop noise";},
         "Receive-time loopback did not start transmitting authenticated noise",55s);
    const auto lock_interval=std::chrono::steady_clock::now()+9s;
    while(std::chrono::steady_clock::now()<lock_interval) {
        controller.poll();
        std::this_thread::sleep_for(10ms);
    }
    controller.activate(C::fast_cancel);
    check(controller.enabled(C::fast_cancel)&&controller.command_label(C::fast_cancel)=="Force Stop Noise",
          "Graceful Receive-time noise stop did not offer Force Stop Noise");
    wait([&]{return set_calls==1&&controller.field(F::fast_status).text.starts_with("System clock synchronized");},
         "Authenticated Receive time did not complete after graceful noise stop");
    const auto actual=std::chrono::system_clock::now();
    const auto target=std::chrono::system_clock::time_point(std::chrono::microseconds(set_utc.load()));
    const auto clock_error=std::chrono::duration<double>(target-actual).count();
    if(!setter_after_audio_close||set_calls!=1||std::abs(clock_error)>.75)
        throw Error("Injected clock setter verification failed: closed="+std::to_string(setter_after_audio_close)+
            " calls="+std::to_string(set_calls.load())+" same-host error="+
            std::to_string(clock_error)+" s");
    controller.close();
    wait([&]{return controller.ready_to_close();},"Receive-time Controller did not close after clock synchronization",5s);
    std::cout<<"Fast Receive time proposed a correction of "<<clock_error
             <<" s after authenticated loopback noise and audio close\n";
}

void public_receive_time_live_noise(bool revoke_at_setter=false) {
    LiveAudioLink link;
    fixture::clocked_playback=true;
    struct DisableClockedPlayback {~DisableClockedPlayback(){fixture::clocked_playback=false;}} disable;
    using F=ui::Field;using C=ui::Command;
    std::atomic<unsigned> checks=0,set_attempts=0,applied=0;
    std::atomic<bool> setter_after_audio_close=false,setter_cancelled=false;
    std::atomic<double> clock_error=0;
    fast_ui::ClockControl clock_control;
    clock_control.check=[&](std::stop_token) {++checks;};
    clock_control.set=[&](std::int64_t utc,std::chrono::steady_clock::time_point reference,std::stop_token stop) {
        {
            std::lock_guard lock(fixture::mutex);
            setter_after_audio_close=fixture::capture_active==0&&fixture::capture_registered==0&&
                !fixture::loopback_playing;
        }
        ++set_attempts;
        if(revoke_at_setter) {
            const auto deadline=std::chrono::steady_clock::now()+5s;
            while(!stop.stop_requested()&&std::chrono::steady_clock::now()<deadline)
                std::this_thread::sleep_for(1ms);
            if(stop.stop_requested()) {
                setter_cancelled=true;
                throw Error("Fixture clock update cancelled");
            }
        }
        const auto elapsed=std::chrono::steady_clock::now()-reference;
        const auto expected=std::chrono::system_clock::time_point(std::chrono::microseconds(utc))+
            std::chrono::duration_cast<std::chrono::system_clock::duration>(elapsed);
        clock_error=std::chrono::duration<double>(expected-std::chrono::system_clock::now()).count();
        ++applied;
    };
    fast_ui::Controller controller([] {return true;},false,clock_control);
    controller.select(F::fast_profile,"acoustic-short");
    select_clean_tested(controller,"22");
    controller.edit(F::fast_device,"fixture");
#ifdef _WIN32
    controller.toggle(F::fast_exclusive,true);
#endif
    controller.select(F::fast_simulation,"loopback");
    controller.select(F::fast_encryption,"amateur_zeros");
    controller.set_selected(true);
    controller.set_developer_mode(true);
    const auto wait=[&](auto predicate,const char* message,std::chrono::seconds timeout) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        do {
            controller.poll();
            if(predicate())return;
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(message)+"; "+controller.field(F::fast_status).text+"; "+
                            controller.field(F::fast_sim_status).text);
            std::this_thread::sleep_for(5ms);
        }while(true);
    };
    check(controller.field(F::fast_receive_time).visible&&!controller.field(F::fast_receive_time).enabled,
          "AMATEUR zeros exposed clock arming with Shellcode mode off");
    controller.toggle(F::fast_receive_time,true);
    check(!controller.field(F::fast_receive_time).checked&&checks==0,
          "AMATEUR zeros began checking clock permission without Shellcode mode");
    controller.set_shellcode_mode(true);
    check(controller.field(F::fast_receive_time).enabled,"Shellcode did not enable AMATEUR zeros clock arming");
    controller.toggle(F::fast_receive_time,true);
    wait([&]{return controller.field(F::fast_status).text.starts_with(
            "Receive time armed; waiting for a complete unauthenticated AMATEUR zeros transmission");},
         "Public Receive time did not arm after the permission check",5s);
    check(checks==1,"Public Receive time did not check permission exactly once");

    controller.activate(C::fast_transmit_noise);
    wait([&]{return controller.command_label(C::fast_transmit_noise).ends_with(" · Stop noise")&&
                    controller.command_label(C::fast_transmit_noise)!="0bit · Stop noise";},
         "AMATEUR zeros loopback did not start transmitting source bits",55s);
    const auto lock_interval=std::chrono::steady_clock::now()+8s;
    while(std::chrono::steady_clock::now()<lock_interval) {
        controller.poll();
        std::this_thread::sleep_for(10ms);
    }
    check(set_attempts==0,"Public Receive time invoked the setter before the waveform ended");
    controller.activate(C::fast_cancel);
    check(controller.command_label(C::fast_cancel)=="Force Stop Noise",
          "Graceful public noise stop did not offer Force Stop Noise");
    wait([&]{return set_attempts==1;},"Public Receive time did not reach the setter after graceful stop",45s);
    check(setter_after_audio_close,"Public Receive time invoked the setter with audio open");

    if(revoke_at_setter) {
        check(controller.field(F::fast_status).text.starts_with("Applying unauthenticated Fast time"),
              "Public setter was not marked unauthenticated while pending");
        controller.set_shellcode_mode(false);
        wait([&]{return setter_cancelled.load();},"Shellcode off did not cancel the pending public setter",5s);
        check(applied==0&&!controller.field(F::fast_receive_time).checked&&
              !controller.field(F::fast_receive_time).enabled&&
              controller.field(F::fast_status).text=="Receive time cancelled because Shellcode mode was turned off.",
              "Turning Shellcode off left a public clock correction active or announced success");
    } else {
        wait([&]{return controller.field(F::fast_status).text.starts_with(
                "System clock synchronized from unauthenticated Fast time.");},
             "Public Receive time did not report unauthenticated synchronization",5s);
        check(applied==1&&set_attempts==1&&std::abs(clock_error.load())<=.75&&
              !controller.field(F::fast_receive_time).checked,
              "Public Receive time did not apply a single correction within 0.75 s and disarm");
    }
    const auto& signals=controller.field(F::fast_history).records;
    check(std::ranges::any_of(signals,[](const auto& row) {
        return row.cells.front().text.find("Fast refuses unauthenticated file transfers on this profile")!=std::string::npos;
    }),"Public timing superseded the Short profile's attachment refusal");
    const auto& files=controller.field(F::fast_files).records;
    check(std::ranges::all_of(files,[](const auto& row) {
        return row.cells.front().text.starts_with("Sent · ");
    }),"Public timing exposed a received attachment on Short");
    controller.close();
    wait([&]{return controller.ready_to_close();},"Public Receive time controller did not close",5s);
    if(revoke_at_setter)std::cout<<"Shellcode off cancelled the pending unauthenticated clock setter\n";
    else std::cout<<"Fast Receive time proposed a correction of "<<clock_error.load()
                  <<" s after unauthenticated loopback noise with the attachment refused\n";
}

void receive_time_permission_and_developer_cancel() {
    using F=ui::Field;using C=ui::Command;
    const auto signer=fast::AmateurKey::generate();
    const auto key_path=std::filesystem::temp_directory_path()/
        ("datapump-fast-clock-permission-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key");
    struct RemoveSigner {std::filesystem::path path;~RemoveSigner(){std::error_code e;std::filesystem::remove(path,e);}} remove{key_path};
    signer.save_signing(key_path);
    std::atomic<unsigned> checks=0,sets=0;
    std::atomic<bool> second_check_entered=false,second_check_cancelled=false;
    fast_ui::ClockControl clock_control;
    clock_control.check=[&](std::stop_token stop) {
        const auto attempt=++checks;
        if(attempt==1)throw Error("fixture denied clock permission");
        if(attempt>2)return;
        second_check_entered=true;
        while(!stop.stop_requested())std::this_thread::sleep_for(1ms);
        second_check_cancelled=true;
        throw Error("fixture permission check cancelled");
    };
    clock_control.set=[&](std::int64_t,std::chrono::steady_clock::time_point,std::stop_token){++sets;};
    fast_ui::Controller controller([] {return true;},false,clock_control);
    controller.select(F::fast_profile,"wire");
    controller.select(F::fast_expected_snr,"generous:50");
#ifdef _WIN32
    controller.toggle(F::fast_exclusive,false);
#endif
    controller.edit(F::fast_device,"fixture");
    controller.select(F::fast_simulation,"live");
    controller.select(F::fast_encryption,"amateur_auth");
    controller.activate(C::fast_open_key);
    const auto key_request=controller.take_services();
    check(key_request.size()==1,"Receive-time permission fixture did not request a signing key");
    controller.complete_service({key_request.front().id,false,path_text(key_path),{}});
    const auto key_deadline=std::chrono::steady_clock::now()+5s;
    while(!controller.field(F::fast_key_path).text.ends_with(" (signing credential)")) {
        controller.poll();
        if(std::chrono::steady_clock::now()>=key_deadline)
            throw Error("Receive-time permission signing key did not load: "+controller.field(F::fast_status).text);
        std::this_thread::sleep_for(2ms);
    }
    const auto wait=[&](auto predicate,const char* message,std::chrono::seconds timeout=5s) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        while(!predicate()) {
            controller.poll();
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(message)+"; "+controller.field(F::fast_status).text);
            std::this_thread::sleep_for(2ms);
        }
    };
    controller.set_selected(true);
    check(!controller.field(F::fast_receive_time).visible,
          "Receive time was visible while Developer mode was disabled");
    controller.toggle(F::fast_receive_time,true);
    check(checks==0&&!controller.field(F::fast_receive_time).checked&&sets==0,
          "Hidden Receive time attempted permission or clock operations");
#ifdef _WIN32
    check(!controller.field(F::fast_exclusive).checked&&controller.field(F::fast_device).selected=="fixture",
          "Hidden Receive time changed the shared Windows audio route");
#endif
    controller.set_developer_mode(true);
    if(!controller.field(F::fast_receive_time).enabled)
        throw Error("Authenticated Developer-mode Receive time was not enabled before audio started: "+
            controller.field(F::fast_status).text+"; security="+controller.field(F::fast_encryption).selected+
            "; key rows="+std::to_string(controller.field(F::fast_key).options.size())+
            "; profile="+controller.field(F::fast_profile).selected+
            "; expected="+controller.field(F::fast_expected_snr).selected);
#ifdef _WIN32
    wait([&] {
        std::lock_guard lock(fixture::mutex);
        return fixture::capture_active.load()>0&&fixture::last_device=="fixture"&&
            !fixture::last_options.exclusive&&!fixture::last_options.request_capture_timing;
    },"Windows shared capture did not start before checking Receive time");
#endif
    controller.toggle(F::fast_receive_time,true);
#ifdef _WIN32
    check(controller.field(F::fast_receive_time).checked&&controller.field(F::fast_exclusive).checked&&
          controller.field(F::fast_device).selected=="default",
          "Checking Windows Receive time did not immediately choose Exclusive and System default");
#endif
    wait([&]{return controller.field(F::fast_status).text.starts_with("Receive time unavailable:");},
         "Receive time did not reject missing clock permission");
    check(checks==1&&!controller.field(F::fast_receive_time).checked&&sets==0,
          "Denied clock permission left Receive time armed or attempted to set the clock");
#ifdef _WIN32
    check(controller.field(F::fast_status).text.find("fixture denied clock permission")!=std::string::npos,
          "Windows audio reconfiguration obscured the clock permission error");
    check(controller.field(F::fast_exclusive).checked&&controller.field(F::fast_device).selected=="default",
          "Denied clock permission changed the automatically selected Windows Exclusive route");
#endif
    controller.toggle(F::fast_receive_time,true);
    wait([&]{return second_check_entered.load();},"Second permission check did not enter its cancellable wait");
    controller.set_developer_mode(false);
    wait([&]{return second_check_cancelled.load();},
         "Turning Developer mode off did not cancel the pending permission check");
    controller.poll();
    check(!controller.field(F::fast_receive_time).visible&&!controller.field(F::fast_receive_time).checked&&
          checks==2&&sets==0,"Developer-mode cancellation left Receive time armed or invoked the setter");
#ifdef _WIN32
    controller.set_developer_mode(true);
    wait([&]{return controller.field(F::fast_receive_time).enabled;},
         "Windows Receive time did not recover from the cancelled permission check");
    controller.toggle(F::fast_exclusive,false);
    check(!controller.field(F::fast_exclusive).checked&&controller.field(F::fast_device).selected=="fixture",
          "Leaving Windows Exclusive audio did not restore the original shared device");
    controller.toggle(F::fast_receive_time,true);
    wait([&]{return controller.field(F::fast_status).text.starts_with("Receive time armed");},
         "Windows Exclusive Receive time did not arm");
    wait([&] {
        std::lock_guard lock(fixture::mutex);
        return fixture::last_device=="default"&&fixture::last_options.exclusive&&
            fixture::last_options.request_capture_timing;
    },"Armed Windows Receive time did not start timed capture on the Exclusive system default");
    controller.toggle(F::fast_exclusive,false);
    check(checks==3&&!controller.field(F::fast_receive_time).checked&&sets==0&&
          !controller.field(F::fast_exclusive).checked&&controller.field(F::fast_device).selected=="fixture",
          "Leaving Windows Exclusive audio did not revoke Receive time and restore the shared device");
#endif
    controller.close();
    wait([&]{return controller.ready_to_close();},"Permission fixture Controller did not close",5s);
#ifdef _WIN32
    check(!fixture::capture_overlap.load(),"Changing Windows Receive time routes opened overlapping capture sessions");
#endif
    std::cout<<"Fast Receive time denied unprivileged use and cancelled its pending permission check when Developer mode turned off\n";
}

void independent_public_live_noise() {
    LiveAudioLink link;
    fast::Settings settings;
    const auto channel=fast::Channel::acoustic_short;
    const auto expected=fast::default_expected_snr(channel);
    settings.profile=fast::resolve_snr_preset(channel,expected).profile;
    settings.expected_snr_db=expected;
    settings.device="fixture";
    settings.quota_bytes=1024*1024;
    check(!settings.key&&!settings.amateur_key&&!settings.permits_public_attachments(),
          "Keyless noise mock unexpectedly enabled encryption, signing, or public-file policy");
    fast::Session sender,receiver;
    sender.configure(settings);
    receiver.configure(settings);
    const auto wait=[&](auto predicate,const char* message,std::chrono::seconds timeout) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        while(!predicate()) {
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(message)+"; TX "+sender.poll().status+"; RX "+receiver.poll().status);
            std::this_thread::sleep_for(5ms);
        }
    };

    const auto capture_before=fixture::capture_samples.load();
    receiver.listen();
    wait([&]{return fixture::capture_samples>capture_before;},"Keyless noise peer capture did not start",5s);
    sender.transmit_noise();
    const auto data_samples=fast::transmission_samples(settings.profile,2*fast::cycle_intervals(settings.profile));
    wait([&]{return sender.poll().transmitted_samples>=data_samples;},
         "Keyless Fast noise did not physically play DATA",20s);
    check(sender.poll().active&&!receiver.poll().complete,
          "Keyless Fast noise completed before the graceful stop request");
    sender.cancel();
    check(sender.poll().finishing_noise,"Keyless Fast noise Cancel did not request a graceful finish");
    wait([&]{return !sender.active()&&!receiver.active();},
         "Keyless Fast noise transmission or reception did not finish",30s);

    const auto sent=sender.poll();
    const auto received=receiver.poll();
    check(sent.noise&&sent.error.empty()&&!sent.cancelled&&sent.source_bytes>0&&
          sent.source_bytes<=settings.quota_bytes&&sent.sent_file&&sent.sent_file->is_attachment()&&
          sent.sent_file->save_allowed()&&!sent.sent_file->authenticated()&&
          sent.sent_file->filename()=="message.bin"&&sent.sent_file->size()<=settings.quota_bytes,
          "Keyless generated attachment was not retained as a locally saveable file within quota");
    check(!received.complete&&!received.authenticated&&!received.file&&received.physical_complete&&
          received.error.find("Fast refuses unauthenticated file transfers")!=std::string::npos,
          "Ordinary keyless receiver exposed a public attachment without public-file policy");

    const auto destination=std::filesystem::temp_directory_path()/
        ("datapump-fast-public-noise-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
    struct RemoveSaved {std::filesystem::path path;~RemoveSaved(){std::error_code ec;std::filesystem::remove(path,ec);}} remove_saved{destination};
    sent.sent_file->save(destination);
    std::ifstream saved(destination,std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(saved)),std::istreambuf_iterator<char>());
    check(std::ranges::equal(std::as_bytes(std::span(bytes)),std::as_bytes(sent.sent_file->bytes())),
          "Keyless generated file could not be saved with its exact transmitted bytes");
    std::cout<<"Fast independent Live peers verified keyless noise playback, local save, and ordinary RX refusal\n";
}

void receiver_shellcode_live_noise() {
    using F=ui::Field;using C=ui::Command;
    LiveAudioLink link;
    {
        std::lock_guard lock(fixture::mutex);
        fixture::transmitted.clear();fixture::capture_error.clear();
    }
    fixture::capture_overlap=false;

    Application receiver(Launch{});
    receiver.select(F::fast_mode,"fast");
    receiver.enable_service_completions(true);
    receiver.toggle(F::developer_mode,true);
    receiver.select(F::fast_profile,"wire");
    receiver.select(F::fast_expected_snr,"generous:50");
    receiver.edit(F::fast_device,"fixture");
    receiver.start();
    const auto samples_before=fixture::capture_samples.load();
    const auto wait=[&](auto predicate,const char* message,std::chrono::seconds timeout) {
        const auto deadline=std::chrono::steady_clock::now()+timeout;
        do {
            receiver.tick();
            if(predicate())return;
            if(std::chrono::steady_clock::now()>=deadline)
                throw Error(std::string(message)+"; "+receiver.field(F::fast_status).text);
            std::this_thread::sleep_for(5ms);
        }while(true);
    };
    wait([&]{return fixture::capture_active==1&&fixture::capture_samples>samples_before;},
         "Fast receiver did not begin listening before Shellcode was enabled",10s);
    check(!receiver.field(F::shellcode_mode).checked,
          "Fast receiver test did not start with Shellcode mode off");

    const auto tested=fast::resolve_snr_preset(fast::Channel::wire,
        fast::default_expected_snr(fast::Channel::wire));
    const auto profile=fast::resolve_generous_snr_preset(tested,50.,
        fast::generous_additional_loss(fast::Channel::wire,50.),{},fast::OfdmPolicy::automatic).profile;
    fast::Settings peer_settings;
    peer_settings.profile=profile;
    peer_settings.expected_snr_db=50.;
    peer_settings.device="fixture";
    peer_settings.quota_bytes=1024*1024;
    fast::Session sender;
    sender.configure(peer_settings);

    const auto opens=fixture::capture_opens.load();
    receiver.toggle(F::shellcode_mode,true);
    check(receiver.field(F::shellcode_mode).checked,"Fast receiver did not enable Shellcode mode");
    wait([&]{return fixture::capture_opens==opens+1&&fixture::capture_active==1;},
         "Enabling Shellcode did not restart Fast's live receiver with the new setting",10s);
    check(!fixture::capture_overlap,"Enabling Shellcode opened a second capture before the first closed");

    const auto data_samples=fast::transmission_samples(profile,2*fast::cycle_intervals(profile));
    sender.transmit_noise();
    wait([&]{return sender.poll().transmitted_samples>=data_samples;},
         "Fast noise did not transmit DATA to the Shellcode-enabled receiver",60s);
    sender.cancel();
    check(sender.poll().finishing_noise,"Fast noise Cancel did not request a graceful finish");
    wait([&]{return !sender.active()&&receiver.field(F::fast_files).records.size()==1;},
         "Shellcode-enabled Fast receiver did not complete the noise attachment",45s);

    const auto sent=sender.poll();
    const auto row=receiver.field(F::fast_files).records.front();
    check(row.cells.front().text.starts_with("Received · ")&&row.cells.front().text.ends_with("Filename: message.bin")&&
          receiver.enabled(C::fast_save)&&
          receiver.field(F::fast_history).records.size()==1,
          "Shellcode-enabled Fast receiver did not publish ordinary Signals and Files rows");
    receiver.select(F::fast_files,row.id);
    receiver.activate(C::fast_save);
    const auto requests=receiver.take_services();
    check(requests.size()==1&&requests.front().kind==ui::ServiceKind::save_file&&
          requests.front().value=="message.bin",
          "Shellcode-enabled Fast receiver did not offer the ordinary message.bin Save action");
    const auto temporary=std::filesystem::temp_directory_path() /
        ("datapump-fast-shellcode-noise-"+
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(temporary);
    struct RemoveSaved {std::filesystem::path path;~RemoveSaved(){std::error_code error;std::filesystem::remove_all(path,error);}};
    auto remove_saved=RemoveSaved{temporary};
    const auto occupied=temporary/"message.bin";
    const std::string existing_contents="keep this existing file";
    {std::ofstream output(occupied,std::ios::binary);output<<existing_contents;}
    receiver.complete_service({requests.front().id,false,path_text(occupied),{},true});
    std::optional<ui::ServiceCompletion> completion;
    wait([&]{
        for(const auto& item:receiver.take_service_completions())
            if(item.id==requests.front().id)completion=item;
        return completion.has_value();
    },"Shellcode-enabled Fast receiver did not finish checking the occupied Save destination",5s);
    std::ifstream occupied_file(occupied,std::ios::binary);
    const std::string preserved((std::istreambuf_iterator<char>(occupied_file)),{});
    check(completion->error=="Fast save destination already exists. Choose a different filename."&&
          preserved==existing_contents,
          "Saving over an existing destination did not report failure and preserve its contents");

    receiver.activate(C::fast_save);
    const auto retry=receiver.take_services();
    check(retry.size()==1&&retry.front().kind==ui::ServiceKind::save_file&&
          retry.front().value=="message.bin",
          "Fast receiver could not retry Save after an occupied destination");
    const auto destination=temporary/"received.bin";
    receiver.complete_service({retry.front().id,false,path_text(destination),{},true});
    completion.reset();
    wait([&]{
        for(const auto& item:receiver.take_service_completions())
            if(item.id==retry.front().id)completion=item;
        return completion.has_value();
    },"Shellcode-enabled Fast receiver did not finish saving message.bin",5s);
    check(completion->error.empty()&&sent.sent_file&&sent.sent_file->is_attachment()&&
          !sent.sent_file->authenticated()&&sent.sent_file->filename()=="message.bin",
          "Fast noise sender did not retain the expected ordinary keyless attachment");
    std::ifstream saved(destination,std::ios::binary);
    const std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(saved),{});
    check(!bytes.empty()&&sent.source_bytes>0&&std::ranges::equal(bytes,sent.sent_file->bytes()),
          "Shellcode-enabled Fast receiver Save changed the transmitted message.bin bytes");
    check(!fixture::capture_overlap,"Fast Shellcode receive overlapped audio capture owners");
    receiver.close();
    wait([&]{return receiver.finished()&&fixture::capture_active==0;},
         "Fast receiver did not release live audio after saving the Shellcode attachment",10s);
    std::cout<<"Fast Shellcode enabled during live monitoring, received keyless noise, and saved message.bin\n";
}

void completion_between_polls() {
    using F=ui::Field;using C=ui::Command;
    // The independent peer generates a fresh Live opening for each reception.
    // Deliberately stop UI polls before the receiving worker completes.
    LiveAudioLink link;
    fast::Session peer;
    configure_live_peer(peer,fast::Channel::acoustic_short);
    fast_ui::Controller controller([] {return true;});
    controller.select(F::fast_profile,"acoustic-short");
    select_clean_tested(controller,"22");
    controller.edit(F::fast_device,"fixture");controller.edit(F::fast_text,"Next transmission");
    controller.activate(C::fast_listen);
    auto deadline=std::chrono::steady_clock::now()+45s;
    peer.transmit_text(console_message);
    while(controller.field(F::fast_history).records.empty()) {
        controller.poll();check(std::chrono::steady_clock::now()<deadline,"Delayed-poll fixture never acquired a pending reception");
        std::this_thread::sleep_for(5ms);
    }
    const auto pending_id=controller.field(F::fast_history).records.front().id;
    check(!controller.field(F::fast_history).records.front().activatable,
        "Delayed-poll fixture did not stop before content completion");
    // active() only inspects worker state. No final snapshot reaches the UI.
    while(controller.active()) {
        check(std::chrono::steady_clock::now()<deadline,"Delayed-poll receiver did not finish");
        std::this_thread::sleep_for(5ms);
    }
    check(!controller.field(F::fast_history).records.front().activatable,"Fixture accidentally polled the terminal receive snapshot");
    link.disconnect();
    controller.activate(C::fast_transmit);
    check(controller.active()&&controller.field(F::fast_history).records.size()==1&&
        controller.field(F::fast_history).records.front().id==pending_id&&controller.field(F::fast_files).records.empty(),
        "Launching between UI polls discarded the completed reception or changed its identity");
    check(controller.field(F::fast_history).records.front().cells.front().text.find("RECEIVED")!=std::string::npos&&
        controller.enabled(C::fast_copy_signal)&&!controller.enabled(C::fast_save),
        "Retained completion remained pending after the next launch");
    controller.activate(C::fast_copy_signal);const auto requests=controller.take_services();
    check(requests.size()==1&&requests.front().value==restricted_message,
        "Draining the terminal snapshot bypassed restricted received presentation");
    // Again allow the worker to finish without a UI poll. Clear must consume
    // this new terminal revision as well as the previously retained reception.
    deadline=std::chrono::steady_clock::now()+45s;
    while(controller.active()) {
        check(std::chrono::steady_clock::now()<deadline,"Delayed-poll fixture did not finish its second transmission");
        std::this_thread::sleep_for(5ms);
    }
    controller.poll();
    check(controller.field(F::fast_history).records.size()==1&&controller.field(F::fast_history).records.front().id==pending_id,
        "A terminal transmission appeared in received Signals after its active flag cleared");
    // Reception can complete at the terminal while the fixture peer is still
    // playing its finite PCM drain. Finish that playback before reusing the peer
    // and resetting the shared input timeline for another burst.
    while(peer.active()) {
        check(std::chrono::steady_clock::now()<deadline,"First delayed-poll peer did not release playback");
        std::this_thread::sleep_for(5ms);
    }
    check(peer.poll().error.empty(),"First delayed-poll peer reported a playback error");
    LiveAudioLink second_link;
    deadline=std::chrono::steady_clock::now()+45s;
    controller.activate(C::fast_listen);
    peer.transmit_text(console_message);
    while(controller.field(F::fast_history).records.size()==1) {
        controller.poll();check(std::chrono::steady_clock::now()<deadline,"Second delayed-poll reception never appeared");
        std::this_thread::sleep_for(5ms);
    }
    while(controller.active()) {
        check(std::chrono::steady_clock::now()<deadline,"Second delayed-poll reception did not finish");
        std::this_thread::sleep_for(5ms);
    }
    controller.activate(C::fast_clear_received);controller.poll();
    check(controller.field(F::fast_history).records.empty()&&controller.field(F::fast_files).records.empty()&&
        !controller.enabled(C::fast_copy_signal)&&!controller.enabled(C::fast_save),
        "The first poll after Clear recreated a terminal update that had not reached the UI");
    controller.close();
}

}
int main(int argc,char** argv) {
    try {
        if(argc==2&&std::string_view(argv[1])=="--device-ownership") {device_ownership();return 0;}
        if(argc==2&&std::string_view(argv[1])=="--audio-reconfiguration") {
            audio_reconfiguration();station_audio_handoff();exclusive_output_recovery();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--continuous-console") {continuous_console();return 0;}
        if(argc==2&&std::string_view(argv[1])=="--incomplete-history") {incomplete_history_reason();return 0;}
        if(argc==2&&std::string_view(argv[1])=="--keygen-staging") {generated_key_preserves_capture();return 0;}
        if(argc==2&&std::string_view(argv[1])=="--noise-loopback") {application_noise_loopback();return 0;}
        if(argc==2&&std::string_view(argv[1])=="--noise-live") {
            independent_public_live_noise();independent_live_noise();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--receive-time-live-noise") {
            authenticated_receive_time_live_noise();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--receive-time-short-live-noise") {
            authenticated_receive_time_live_noise(true);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--receive-time-public-live-noise") {
            public_receive_time_live_noise();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--receive-time-public-revocation") {
            public_receive_time_live_noise(true);return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--receive-time-permission") {
            receive_time_permission_and_developer_cancel();return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--shellcode-live-noise") {
            receiver_shellcode_live_noise();return 0;
        }
        if(argc==2&&(std::string_view(argv[1])=="--loopback"||std::string_view(argv[1])=="--suite-loopback")) {
            if(std::string_view(argv[1])=="--loopback") {
                application_loopback();
                application_noise_loopback();
            }
            for(const auto gain:{SuiteInputGain::shared,SuiteInputGain::unavailable,SuiteInputGain::relinquished})
                application_suite_loopback(gain);
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--communications-waveform") {communications_waveform();return 0;}
        check(argc==1,"Unknown Fast GUI live test selector");
        device_ownership();audio_reconfiguration();station_audio_handoff();exclusive_output_recovery();deselect_during_fsk_preflight_stops_monitor();continuous_console();completion_between_polls();
        incomplete_history_reason();communications_waveform();
        independent_public_live_noise();independent_live_noise();receiver_shellcode_live_noise();
        // Exercise the ordinary controller/session path for cable and both
        // separate acoustic profiles, including their startup, coding cycle
        // and physical-end geometry.
        const auto signer=fast::AmateurKey::generate();
        const auto signer_path=std::filesystem::temp_directory_path()/
            ("datapump-fast-live-signer-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".key");
        struct RemoveSigner {
            std::filesystem::path path;
            ~RemoveSigner(){std::error_code error;std::filesystem::remove(path,error);}
        } remove_signer{signer_path};
        signer.save_signing(signer_path);
        for(const auto profile:{"wire","acoustic","acoustic-short"}) {
            {
                std::lock_guard lock(fixture::mutex);
                fixture::transmitted.clear();fixture::input.clear();fixture::position=0;
            }
            fast_ui::Controller controller([] {return true;});
            controller.select(ui::Field::fast_profile,profile);
            const auto channel=fast::parse_channel(profile);
            select_clean_tested(controller,std::to_string(static_cast<int>(fast::default_expected_snr(channel))));
            std::string message="Live Fast plot check: café\nExact received bytes.";
            for(unsigned byte=0;byte<256;++byte)message+=static_cast<char>(byte);
            controller.edit(ui::Field::fast_device,"fixture");
            const auto suffix=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".txt";
            const auto filename=std::string("Fast ")+profile+" café;()-"+suffix;
            const auto displayed_filename=std::string("received.bin");
            // GUI service paths are UTF-8 even when the test process uses the
            // Windows ANSI code page. Keep the accented filename intact.
            const auto input_path=std::filesystem::temp_directory_path()/std::filesystem::path(std::u8string(filename.begin(),filename.end()));
            struct RemoveSource {std::filesystem::path path;~RemoveSource(){std::error_code ec;std::filesystem::remove(path,ec);}} remove_source{input_path};
            {std::ofstream input(input_path,std::ios::binary);input<<message;}
            controller.activate(ui::Command::fast_choose_file);const auto attachment_request=controller.take_services();
            check(attachment_request.size()==1,"Attachment fixture did not request a file");
            controller.complete_service({attachment_request.front().id,false,path_text(input_path),{}});
            controller.select(ui::Field::fast_encryption,"amateur_auth");
            controller.activate(ui::Command::fast_open_key);const auto key_request=controller.take_services();
            check(key_request.size()==1,"Live attachment fixture did not request a signing key");
            controller.complete_service({key_request.front().id,false,path_text(signer_path),{}});
            const auto key_deadline=std::chrono::steady_clock::now()+5s;
            while(!controller.enabled(ui::Command::fast_transmit)) {
                controller.poll();
                check(std::chrono::steady_clock::now()<key_deadline,"Live attachment signing key did not load");
                std::this_thread::sleep_for(5ms);
            }
            unsynchronized_audio(controller);
            // Consuming a 50 ms block every 6 ms can drain the dense cable
            // encoder during a coding-row refill. Exercise it at audio pace.
            fixture::pace_playback=channel==fast::Channel::wire;
            run_transfer(controller,false);
            fixture::pace_playback=false;
            std::chrono::seconds receive_budget;
            {
                std::lock_guard lock(fixture::mutex);
                check(fixture::last_channels==audio::ChannelMode::left_mono,
                    "GUI session did not pass the Left mono default to playback");
                check(!fixture::transmitted.empty(),"Live Fast TX produced no PCM");
                // The peer sends the same file with the same profile at audio pace.
                // Allow the emitted airtime plus fixture scheduling overhead.
                const auto airtime=std::chrono::duration<double>(
                    static_cast<double>(fixture::transmitted.size())/fast::profile(channel).sample_rate);
                receive_budget=std::max(60s,std::chrono::ceil<std::chrono::seconds>(airtime)+8s);
            }
            LiveAudioLink link;
            fast::Session peer;
            configure_live_peer(peer,channel,signer);
            run_transfer(controller,true,[&] {peer.transmit(input_path);},receive_budget);
            check(peer.poll().error.empty(),"Independent Live attachment peer failed to transmit");
            if(!controller.enabled(ui::Command::fast_save))
                throw Error(std::string("Fast GUI ")+profile+" did not complete reception: "+
                    controller.field(ui::Field::fast_status).text);
            check(controller.field(ui::Field::fast_files).records.size()==1&&
                controller.field(ui::Field::fast_files).records.front().cells.front().text.find(displayed_filename)!=std::string::npos&&
                !controller.enabled(ui::Command::fast_copy_signal)&&!controller.enabled(ui::Command::fast_paste_signal),
                "Received attachment filename bypassed the ASCII restriction or gained text-only actions");
            controller.set_shellcode_mode(true);
            const auto path=std::filesystem::temp_directory_path()/("datapump-fast-save-"+
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
            struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove(path,ec);}} cleanup{path};
            controller.activate(ui::Command::fast_save);
            const auto requests=controller.take_services();check(requests.size()==1&&requests.front().value==displayed_filename,
                "Save dialog received an unsafe filename, including in Shellcode mode");
            check(!std::filesystem::exists(path),"Receive wrote content before Save destination was chosen");
            controller.complete_service({requests.front().id,false,path_text(path),{}});
            const auto deadline=std::chrono::steady_clock::now()+5s;
            while(controller.field(ui::Field::fast_status).text!="Saved complete received bytes.") {
                controller.poll();check(std::chrono::steady_clock::now()<deadline,"Explicit Fast Save did not finish");
                std::this_thread::sleep_for(1ms);
            }
            std::ifstream saved(path,std::ios::binary);
            const std::string exact((std::istreambuf_iterator<char>(saved)),std::istreambuf_iterator<char>());
            check(exact==message,"Plot telemetry changed the saved source bytes");
            controller.close();
            check(controller.ready_to_close(),"Live plot controller failed to close after idle");
            std::cout<<"Fast GUI "<<profile<<" live PCM/constellation and retained snapshot checks passed\n";
        }
    }catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
