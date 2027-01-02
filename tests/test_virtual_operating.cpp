#include "datapump/audio.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/satellite/rig.hpp"
#include "datapump/tunnel/sonate_page.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "datapump/virtual_radio/station.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
namespace vr = datapump::virtual_radio;

namespace {
double tone_correlation(std::span<const float> pcm, double hz, std::uint32_t rate);
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int guest_main(bool default_monitor) {
    try {
        vr::start_guest();
        auto station = vr::endpoint();
        check(station && station->guest(), "guest process did not receive a virtual station");
        check(!vr::skip_to(station->utc()+600.),"guest moved the shared clock");
        if(std::getenv("DATAPUMP_TEST_GUEST_LISTEN_DURING_TX")) {
            vr::declare_oscillators("off","off");
            datapump::satellite::RigPlan listen;
            listen.rx_dial_hz=14'124'000;
            listen.tx_dial_hz=14'124'000;
            listen.tx_lsb=false;
            listen.profile=datapump::satellite::RigProfile::console_usb;
            station->tune(listen);
            std::vector<float> received;
            constexpr std::size_t frames=8'000*7/10;
            received.reserve(frames);
            datapump::audio::capture(8'000,std::string(vr::device_id),[&](std::span<const float> samples) {
                const auto count=std::min(samples.size(),frames-received.size());
                received.insert(received.end(),samples.begin(),
                    samples.begin()+static_cast<std::ptrdiff_t>(count));
                return received.size()<frames;
            });
            check(received.size()==frames&&tone_correlation(received,1'000,8'000)>.08,
                  "joining guest did not receive the in-progress host transmission");
            vr::stop();
            return 0;
        }
        vr::declare_oscillators("crystal","cb-ssb");
        const auto error=vr::oscillator_errors();
        check(std::abs(error.rf_ppm)<=20.&&std::abs(error.sample_ppm)<=50.,"guest oscillator exceeds declaration");
        datapump::satellite::RigPlan plan;
        plan.rx_dial_hz = 14'124'000;
        // Correct the independently drawn RF error at the dial. A mixer
        // missing either radio's LO would miss the fixed correlation bin.
        plan.tx_dial_hz = 14'124'000/(1.+error.rf_ppm*1e-6);
        plan.tx_lsb = false;
        plan.profile = datapump::satellite::RigProfile::console_usb;
        if (!default_monitor) {
            // Exercise the virtual endpoint's inverting voice split. The
            // 2.5 kHz LSB probe must land at 14.126500 MHz, 2 kHz above
            // the host's dial. A USB mapping puts it outside the filter.
            plan.profile = datapump::satellite::RigProfile::ssb_voice;
            plan.tx_lsb = true;
            plan.tx_dial_hz = 14'129'000/(1.+error.rf_ppm*1e-6);
        }
        station->tune(plan);
        station->key(true);

        constexpr std::uint32_t rate = 8'000;
        constexpr std::size_t tone_frames = 8'000;
        constexpr std::size_t leading_silence = 16'000;
        constexpr std::size_t trailing_silence = 24'000;
        const auto baseband = datapump::legacy::ftx_baseband(
            datapump::legacy::Mode::ft8, "CQ K1ABC FN42");
        std::vector<float> transmission(tone_frames + leading_silence + baseband.size() +
                                        trailing_silence, 0.f);
        for (std::size_t i = 0; i < tone_frames; ++i)
            transmission[i] = .35f * std::sin(2.0 * std::numbers::pi * (default_monitor ? 1'000.0 : 2'500.0) *
                                              static_cast<double>(i) / rate);
        for (std::size_t i = 0; i < baseband.size(); ++i) {
            const auto phase = 2.0 * std::numbers::pi * 1'500.0 *
                               static_cast<double>(i) / rate;
            transmission[tone_frames + leading_silence + i] =
                .35f * std::imag(baseband[i] * std::polar(1.0f, static_cast<float>(phase)));
        }
        // Use a distinct short probe to make the later guest's launch
        // default observable through the radio, without opening a speaker.
        if(!default_monitor)transmission.resize(tone_frames);
        std::size_t cursor = 0;
        const auto start = std::chrono::steady_clock::now();
        datapump::audio::playback(
            rate, std::string(vr::device_id),
            [&](std::span<float> output) {
                if(cursor==output.size()) {
                    const auto before=station->utc();
                    std::this_thread::sleep_for(85ms);
                    check(station->utc()-before<.025,
                          "slow playback callback inserted silent RF blocks");
                }
                const auto count = std::min(output.size(), transmission.size() - cursor);
                std::copy_n(transmission.begin() + static_cast<std::ptrdiff_t>(cursor), count,
                            output.begin());
                cursor += count;
                return count;
            });
        station->key(false);
        check(cursor == transmission.size(), "guest playback did not deliver all requested samples");
        check(std::chrono::steady_clock::now() - start < 25s,
              "guest playback exceeded its bounded operating interval");
        vr::stop();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "virtual guest test failed: " << error.what() << '\n';
        vr::stop();
        return 2;
    }
}

void public_metadata_omits_absolute_station_details() {
    vr::start_host(1798714297.);
    vr::Radio settings;
    settings.site_valid=settings.tx_site_valid=1;
    settings.latitude=settings.tx_latitude=30.503322;
    settings.longitude=settings.tx_longitude=-97.801092;
    settings.rx_hz=settings.tx_hz=145825000.;
    vr::configure(settings);
    const auto origin=vr::endpoint();
    vr::record(origin,{.modem=vr::Modem::tunnel,.outcome=vr::Outcome::weak,
        .norad=59112,.position=92,.utc=1798714298.,.vote=33.176,.ratio=1.077,
        .timing_s=1.727,.processing_s=.321,.tracking=0});
    vr::record(origin,{.modem=vr::Modem::relay,.outcome=vr::Outcome::rf_window,
        .norad=59112,.position=92,.utc=1798714298.,.rf_blocks=128,.rf_archive_blocks=128,
        .modeled_signal_dbfs=-32.49,.modeled_background_dbfs=-66.9,.modeled_offset_hz=48.123});
    vr::record(origin,{.modem=vr::Modem::tunnel,.outcome=vr::Outcome::erasure,
        .norad=59112,.position=95,.utc=1798714310.});
    // The shared marker gate runs before rounding. Values on opposite
    // sides can both print as 1.20, despite decisive lane scores.
    for(double marker:{1.1999,1.2001}) {
        const datapump::tunnel::sonate::Decision d{
            .vote=760.,.ratio=5.16,.paired=true,.pilot_ratio=marker};
        check(d.weak()==(marker>1.20)&&d.strong()==d.weak(),"Paired marker gate changed");
        vr::record(origin,{.modem=vr::Modem::tunnel,
            .outcome=d.strong()?vr::Outcome::strong:vr::Outcome::erasure,
            .norad=59112,.position=104,.utc=1798714318.,.vote=d.vote,.ratio=d.ratio,.tracking=1,
            .field_profile=datapump::tunnel::sonate::Profile::balanced,
            .marker_ratio=marker,.marker_accepted=d.marker_ok(),.strong_positions=14,
            .candidate_positions=15,.profiles_s=.316,.after_profiles_samples=15360});
    }
    const auto report=vr::bug_report();
    check(report.find("local metadata v3 | build revision ")!=report.npos&&
          report.find("speaker=off")!=report.npos&&
          report.find("sim_s=")!=report.npos&&report.find("RX_site=set TX_site=set")!=report.npos&&
          report.find("sat=59112 p=92")!=report.npos&&report.find("ratio=1.08")!=report.npos&&
          report.find("range-noise")!=report.npos&&report.find("downlink_residual_Hz=50")!=report.npos&&
          report.find("modeled_CN0_dBHz~")!=report.npos&&report.find("no_decision=93-94")!=report.npos,
          "Virtual metadata lost quantized RF, missed positions or receiver evidence");
    check(report.find("marker_ratio=1.20 marker=reject")!=report.npos&&
          report.find("marker_ratio=1.20 marker=pass")!=report.npos&&
          report.find("strong_positions=14 candidates=15 profiles_s=0.32 after_profiles_samples=15360")!=report.npos&&
          report.find("1.1999")==report.npos&&report.find("1.2001")==report.npos&&
          report.find(" correct=")==report.npos&&report.find(" wrong=")==report.npos,
          "Bug lost the actual marker gate, rounded time or unverified position counts");
    for(const auto* value:{"2026-12-31","179871429","30.503322","97.801092","145825000","48.123","33.176","1.727"})
        check(report.find(value)==report.npos,"Bug exposed absolute time, site, dial or raw measurements");
    vr::stop();
    vr::record(origin,{.modem=vr::Modem::relay,.outcome=vr::Outcome::rf_window});
    check(vr::bug_report().empty(),"Closed report became available after a delayed event");
}

void guest_joins_in_flight_host_transmission() {
    vr::start_host();
    auto host=vr::endpoint();
    check(host&&!host->guest(),"missing host in guest-join test");
    vr::declare_oscillators("off","off");
    datapump::satellite::RigPlan plan;
    plan.profile=datapump::satellite::RigProfile::tunnel_if;
    plan.rx_dial_hz=145'825'000;
    plan.tx_power_watts=25;
    vr::Radio settings;
    settings.margin_db=11;settings.power_w=12;
    vr::configure(settings);
    host->tune(plan);
    for(bool keyed:{false,true}) {
        host->key(keyed);
        const auto header=vr::bug_report();
        check(header.find("RX=IF12")!=std::string::npos&&header.find("margin_dB=11")!=std::string::npos&&
              header.find("power_W=25")!=std::string::npos,"Bug reported the wrong live radio plan");
    }
    host->key(false);
    vr::configure({});
    plan.tx_power_watts.reset();
    plan.rx_dial_hz=14'124'000;
    plan.tx_dial_hz=14'124'000;
    plan.tx_lsb=false;
    plan.profile=datapump::satellite::RigProfile::console_usb;
    host->tune(plan);
    const char* previous=std::getenv("DATAPUMP_TEST_GUEST_LISTEN_DURING_TX");
    const std::string saved=previous?previous:"";
    const bool had_value=previous!=nullptr;
    check(::setenv("DATAPUMP_TEST_GUEST_LISTEN_DURING_TX","1",1)==0,
          "cannot set the isolated guest test mode");
    struct Restore {
        bool had;
        std::string value;
        ~Restore() {if(had)::setenv("DATAPUMP_TEST_GUEST_LISTEN_DURING_TX",value.c_str(),1);
                    else ::unsetenv("DATAPUMP_TEST_GUEST_LISTEN_DURING_TX");}
    } restore{had_value,saved};
    vr::launch_guest(false);
    const auto deadline=std::chrono::steady_clock::now()+3s;
    while(vr::guests()<1&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(2ms);
    check(vr::guests()==1,"initial listener did not join the host");
    std::this_thread::sleep_for(60ms);
    host->key(true);
    constexpr std::size_t frames=48'000*2;
    std::vector<float> tone(frames);
    for(std::size_t i=0;i<tone.size();++i)
        tone[i]=.3f*std::sin(2*std::numbers::pi*1'000.*double(i)/48'000.);
    std::atomic_bool second_started=false,second_joined=false;
    std::exception_ptr launch_error;
    double previous_utc=host->utc(),first_utc=previous_utc,last_utc=previous_utc;
    bool monotonic=true;
    const auto begin=std::chrono::steady_clock::now();
    std::size_t cursor=0;
    datapump::audio::playback(48'000,std::string(vr::device_id),[&](std::span<float> output) {
        const auto now=host->utc();
        if(now<previous_utc)monotonic=false;
        last_utc=previous_utc=now;
        const auto count=std::min(output.size(),tone.size()-cursor);
        std::copy_n(tone.begin()+static_cast<std::ptrdiff_t>(cursor),count,output.begin());
        cursor+=count;
        if(cursor>=7'200&& !second_started.exchange(true)) {
            try {vr::launch_guest(true);}
            catch(...) {launch_error=std::current_exception();}
            if(!launch_error)second_joined=vr::guests()==2&&host->keyed();
        }
        return count;
    });
    host->key(false);
    if(launch_error)std::rethrow_exception(launch_error);
    check(second_started&&second_joined,
          "second guest was not admitted during host playback");
    check(cursor==frames&&monotonic&&last_utc-first_utc>1.5&&
          std::chrono::steady_clock::now()-begin<4s,
          "admitting a guest interrupted or rewound host playback");
    const auto joined_deadline=std::chrono::steady_clock::now()+3s;
    while(vr::guests()&&std::chrono::steady_clock::now()<joined_deadline)
        std::this_thread::sleep_for(5ms);
    check(vr::guests()==0&&!vr::disconnected(),"joining listener did not finish cleanly");
    vr::stop();
}

double tone_correlation(std::span<const float> pcm, double hz, std::uint32_t rate) {
    if (pcm.empty()) return 0;
    long double in_phase = 0, quadrature = 0, power = 0;
    for (std::size_t n = 0; n < pcm.size(); ++n) {
        const auto phase = 2.0 * std::numbers::pi * hz * static_cast<double>(n) / rate;
        in_phase += pcm[n] * std::cos(phase);
        quadrature += pcm[n] * std::sin(phase);
        power += static_cast<long double>(pcm[n]) * pcm[n];
    }
    if (power <= 1e-24L) return 0;
    return static_cast<double>(std::hypot(in_phase, quadrature) /
                               std::sqrt(power * static_cast<long double>(pcm.size())));
}

struct CloseMonitor {
    ~CloseMonitor() { vr::monitor("disabled"); }
};

void monitor_discontinuities(const std::shared_ptr<vr::Endpoint>& host) {
    // The operator can enable the speaker between modem capture sessions.
    // Count actual non-silent playback PCM, not the selected device name.
    std::atomic_uint audible{},silent{},attempts{};
    vr::Speaker::Hooks sink{[&](const auto& next,std::stop_token stop) {
        vr::Samples block{};
        while(!stop.stop_requested()&&next(block)==block.size()) {
            if(std::ranges::any_of(block,[](float x){return std::abs(x)>1e-5f;}))++audible;
            else ++silent;
        }
    }};
    CloseMonitor close;
    const auto await=[](auto ready,const char* failure) {
        const auto end=std::chrono::steady_clock::now()+2s;
        while(!ready()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(2ms);
        check(ready(),failure);
    };
    const auto hear=[&] {
        const auto count=audible.load();
        await([&]{return audible>=count+4;},"no monitored RX samples with the modem between capture sessions");
    };
    for(int jump=0;jump<2;++jump) {
        const auto epoch=host->epoch();
        check(vr::skip_to(host->utc()+3600.),"monitor test skip failed");
        await([&]{return host->epoch()!=epoch;},"monitor test did not reach next epoch");
        if(!jump)vr::monitor("default",sink);
        hear();
    }
    for(unsigned factor:{2u,6u,60u,1440u,1u}) {
        vr::set_speed(factor);
        await([&]{return host->speed()==factor;},"monitor prevented clock change");
        if(factor<=6)hear();
        else {
            const auto count=silent.load();
            await([&]{return silent>=count+3;},"fast-forward failed to mute monitor");
        }
    }
    vr::monitor("disabled");
    check(vr::monitor_device()=="disabled","speaker stayed selected");
    vr::monitor("default",sink);
    hear();
    vr::monitor("default",{[&](const auto& next,std::stop_token stop) {
        if(!attempts++)throw std::runtime_error("transient device error");
        sink.playback(next,stop);
    }});
    hear();
    check(attempts==2,"transient speaker failure was not recovered on the selected route");
    vr::monitor("default",{[](const auto&,std::stop_token){throw std::runtime_error("sink unavailable");}});
    await([]{return vr::status().find("speaker unavailable")!=std::string::npos;},
          "broken playback sink was reported as running");
    check(vr::monitor_device()=="disabled","failed output looked selected and prevented a fresh Default choice");
    vr::monitor("default",sink);
    hear();
    check(vr::status().find("speaker unavailable")==std::string::npos&&!host->keyed(),
          "reselecting Default did not restore receive monitoring independently of PTT");
}

void process_audio_round_trip() {
    vr::start_host();
    auto host = vr::endpoint();
    check(host && !host->guest(), "host process has no host virtual station");
    const auto initial=vr::oscillator_errors();
    check(std::abs(initial.rf_ppm)<=.5&&std::abs(initial.sample_ppm)<=50.,
          "IC-7100 oscillator range must be per station");
    vr::declare_oscillators("crystal","baseband-clock");
    check(vr::oscillator_errors().rf_ppm==initial.sample_ppm,"shared oscillator did not follow the sample clock");
    vr::declare_oscillators("off","off");
    check(vr::oscillator_errors().rf_ppm==0&&host->sample_clock_ppm()==0,"Off oscillator added error");
    vr::declare_oscillators("crystal","cb-ssb");
    const auto error=vr::oscillator_errors();
    check(error.sample_ppm==initial.sample_ppm&&std::abs(error.rf_ppm-initial.rf_ppm*40.)<1e-10,
          "changing oscillator bounds rerolled the station");
    datapump::satellite::RigPlan plan;
    // Offset the receiver by 500 Hz. The 1 kHz probe must arrive at 500 Hz
    // and the native FT8 waveform at 1 kHz after the ordinary RF translation.
    plan.rx_dial_hz = 14'124'500/(1.+error.rf_ppm*1e-6);
    plan.tx_dial_hz = 14'124'000;
    plan.tx_lsb = false;
    plan.profile = datapump::satellite::RigProfile::console_usb;
    host->tune(plan);
    check(vr::oscillator_errors().rf_ppm==error.rf_ppm,"tuning rerolled the RF reference");
    auto epoch=host->epoch();
    const auto future=host->utc()+86400.;
    check(vr::skip_to(future),"host rejected a future UTC");
    const auto jump_deadline=std::chrono::steady_clock::now()+1s;
    while(host->epoch()==epoch&&std::chrono::steady_clock::now()<jump_deadline)
        std::this_thread::sleep_for(1ms);
    check(host->utc()>=future&&host->utc()<future+.5&&vr::speed()==1&&vr::time_shifted(),
          "jump did not move directly to future UTC at the current rate");
    epoch=host->epoch();
    vr::set_speed(2);
    const auto accelerated_deadline=std::chrono::steady_clock::now()+1s;
    while(vr::speed()!=2&&std::chrono::steady_clock::now()<accelerated_deadline)
        std::this_thread::sleep_for(1ms);
    check(vr::speed()==2&&vr::time_shifted(),"acceleration cleared the shifted clock marker");
    const auto shifted_utc=host->utc();
    vr::set_speed(1);
    const auto realtime_deadline=std::chrono::steady_clock::now()+1s;
    while(vr::speed()!=1&&std::chrono::steady_clock::now()<realtime_deadline)
        std::this_thread::sleep_for(1ms);
    check(vr::speed()==1&&host->epoch()==epoch&&vr::time_shifted()&&
          host->utc()>=shifted_utc&&vr::oscillator_errors().rf_ppm==error.rf_ppm,
          "returning to 1× changed the shifted timeline or oscillator");
    vr::reset_time();
    const auto reset_deadline=std::chrono::steady_clock::now()+1s;
    while((host->epoch()==epoch||vr::time_shifted())&&std::chrono::steady_clock::now()<reset_deadline)
        std::this_thread::sleep_for(1ms);
    const auto reset_wall=std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    check(!vr::time_shifted()&&host->epoch()!=epoch&&vr::speed()==1&&
          std::abs(host->utc()-reset_wall)<.5&&vr::oscillator_errors().rf_ppm==error.rf_ppm,
          "explicit Reset did not return the shared clock to system UTC at 1×");

    vr::set_noise_db(-60);
    check(vr::noise_db() == -60, "default receiver noise did not retain -60 dB");
    epoch=host->epoch();
    vr::set_speed(2);
    const auto rate_deadline = std::chrono::steady_clock::now() + 1s;
    while (vr::speed() != 2 && std::chrono::steady_clock::now() < rate_deadline)
        std::this_thread::sleep_for(1ms);
    check(vr::speed() == 2, "host acceleration did not reach the shared station clock");
    const auto before_rate_change=host->utc();
    vr::set_speed(1);
    const auto rate_return_deadline = std::chrono::steady_clock::now() + 1s;
    while (vr::speed() != 1 && std::chrono::steady_clock::now() < rate_return_deadline)
        std::this_thread::sleep_for(1ms);
    const auto wall_now = std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    check(vr::speed() == 1 && host->epoch()==epoch &&
          std::abs(host->utc()-before_rate_change)<.25&&
          std::abs(host->utc() - wall_now) < .25,
          "return to real-time rate changed the timeline or stalled the clock");

    monitor_discontinuities(host);
    vr::set_speed(6);
    const auto probe_deadline=std::chrono::steady_clock::now()+2s;
    while(host->speed()!=6&&std::chrono::steady_clock::now()<probe_deadline)
        std::this_thread::sleep_for(1ms);
    check(host->speed()==6,"probe started before the host applied 6x");
    // Listen to the same guest used by the native FT8 decoder. Its 500 Hz
    // probe reaches 3 kHz at full speed. Under load the monitor adapts
    // to the sustained radio rate. Test the exact bin for each full pull.
    double ratio=0.,peak_correlation=0.,peak_hz=0.;
    CloseMonitor close;
    vr::monitor("default",{[&](const auto& next,std::stop_token stop) {
        vr::Samples block{};
        auto due=std::chrono::steady_clock::now();
        while(!stop.stop_requested()&&next(block)==block.size()) {
            if(ratio>0.&&ratio<=1.&&peak_correlation<=.4) {
                const auto hz=3'000*ratio;
                const auto score=tone_correlation(block,hz,vr::sample_rate);
                if(score>peak_correlation){peak_correlation=score;peak_hz=hz;}
            }
            ratio=0.;
            // The sink consumes 960 frames every 20 ms, including while
            // the accelerated radio is preparing the next group of packets.
            due+=20ms;
            std::this_thread::sleep_until(due);
        }
    },[&](double step){ratio=step;}});
    vr::launch_guest(true);
    check(vr::guests() == 1, "host did not register its separate guest process");

    std::vector<float> received;
    constexpr std::size_t frames = 8'000 * 23;
    received.reserve(frames);
    bool blocking_contract = false;
    datapump::audio::capture(
        8'000, std::string(vr::device_id),
        [&](std::span<const float> samples) {
            const auto count = std::min(samples.size(), frames - received.size());
            received.insert(received.end(), samples.begin(),
                            samples.begin() + static_cast<std::ptrdiff_t>(count));
            return received.size() < frames;
        }, {}, [&](const datapump::audio::StreamFormat& format) {
            blocking_contract = format.capture_callback_may_block &&
                                format.logical_rate == 8'000;
        });

    vr::monitor("disabled");
    std::cout<<"guest probe "<<peak_hz<<" Hz, correlation "<<peak_correlation<<'\n';
    check(peak_correlation>.4,"speaker missed the pitch-shifted guest probe after satellite skips");
    check(blocking_contract, "virtual capture did not publish its bounded backpressure contract");
    check(received.size() == frames, "host did not receive a complete guest audio interval");
    check(std::all_of(received.begin(), received.end(), [](float x) { return std::isfinite(x); }),
          "virtual radio delivered non-finite PCM");
    check(tone_correlation(std::span<const float>(received).first(8'000), 500, 8'000) > .08,
          "receiver tuning did not translate the guest transmission by 500 Hz");

    std::string decoded;
    datapump::legacy::FtxBrowser receiver(false, [&](datapump::legacy::Config,
                                                       std::string_view text) {
        decoded.assign(text);
    });
    for (std::size_t offset = 0; offset < received.size(); offset += 733)
        receiver.push(std::span<const float>(received).subspan(
            offset, std::min<std::size_t>(733, received.size() - offset)));
    check(decoded == "CQ K1ABC FN42",
          "ordinary native FT8 receiver did not decode the guest transmission");

    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (vr::guests() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(10ms);
    check(vr::guests() == 0, "completed guest process was not reaped by the host");
    check(!vr::disconnected(), "normal guest shutdown was reported as a broken pipe");

    vr::launch_guest(true);
    received.clear();
    datapump::audio::capture(8'000,std::string(vr::device_id),[&](std::span<const float> samples) {
        received.insert(received.end(),samples.begin(),samples.end());
        return received.size()<16'000;
    });
    check(tone_correlation(std::span<const float>(received).first(8'000),2'000,8'000)>.08,
          "later guest inherited default monitoring or lost its voice split LSB");
    vr::stop();
}
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::string_view(argv[1]) == "--virtual-guest") {
        if(argc!=2&&(argc!=3||std::string_view(argv[2])!="--default-monitor"))return 3;
        return guest_main(argc==3);
    }
    try {
        check(vr::supported(), "virtual station transport is unavailable on this test platform");
        process_audio_round_trip();
        public_metadata_omits_absolute_station_details();
        guest_joins_in_flight_host_transmission();
        std::cout << "virtual operating path passed\n";
        return 0;
    } catch (const std::exception& error) {
        vr::stop();
        std::cerr << "virtual operating path failed: " << error.what() << '\n';
        return 1;
    }
}
