#include "../src/gui/matrix/controller.hpp"
#include "../src/gui/launch_command.hpp"
#include "datapump/audio.hpp"
#include "datapump/utc_timing.hpp"
#include "datapump/station_clock.hpp"
#include "datapump/satellite/uplink.hpp"
#include "datapump/satellite/station_time.hpp"
#include "datapump/satellite/storage.hpp"
#include "../src/gui/matrix/satellite_panel.hpp"
#include "../src/gui/satellite_clock_evidence.hpp"
#include "fixture_satellite_radio.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <iostream>
#include <iomanip>
#include <functional>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace datapump::gui::matrix_ui {
struct SatellitePanelTestAccess {
    static void set_handoff_warning(SatellitePanel& panel,std::string warning) {
        panel.handoff_warning_=std::move(warning);
    }
};
}

namespace {
using namespace std::chrono_literals;
namespace ui=datapump::gui::ui;
using F=ui::Field;
using C=ui::Command;
std::atomic<unsigned> opens{},active{},output_attempts{},unexpected_capture{};
using datapump::satellite::fixture::FakeRadio;
using datapump::satellite::fixture::LocalRadio;
std::shared_ptr<FakeRadio> tx_radio;
bool reject_open=false;
std::atomic<unsigned> nonzero_blocks{};
std::atomic<std::size_t> expected_playback_frames{};
std::atomic<bool> full_drive_block{};
std::atomic<double> last_tx_gain{};
std::atomic<bool> hold_playback{},playback_held{};
std::atomic<bool> fixture_usb_available{true};
std::atomic<unsigned> fixture_discoveries{};
std::function<void(std::span<const float>,std::size_t)> inspect_playback;
std::atomic<bool> prepared_playback{};
bool keyed() {
    std::lock_guard lock(tx_radio->mutex);
    return tx_radio->keyed!=0;
}
bool receiving_if() {
    std::lock_guard lock(tx_radio->mutex);
    return tx_radio->if_output==1&&!tx_radio->split&&!tx_radio->keyed&&
           tx_radio->mode[0]==FakeRadio::Bytes{5,0,1};
}
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
template<class Predicate>
void wait_for(datapump::gui::matrix_ui::Controller& controller,Predicate predicate,const char* message,
              std::chrono::seconds timeout=12s) {
    const auto deadline=std::chrono::steady_clock::now()+timeout;
    while(std::chrono::steady_clock::now()<deadline) {
        controller.poll(true);
        if(predicate())return;
        std::this_thread::sleep_for(20ms);
    }
    throw std::runtime_error(std::string(message)+" · "+controller.field(F::matrix_status).text+
        " / "+controller.field(F::satellite_status).text+" / "+controller.field(F::matrix_operation_status).text+
        " / capture opens "+std::to_string(opens.load())+", active "+std::to_string(active.load())+
        ", unexpected "+std::to_string(unexpected_capture.load()));
}
}

namespace datapump::audio {
// This test never opens a real audio endpoint. An unexpected operating
// capture or playback is an error, including during a mode handoff.
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& next,std::stop_token,
              StreamFormatCallback on_format,double gain,ChannelMode) {
    last_tx_gain=gain;
    ++output_attempts;
    if(!tx_radio||device!="fake-output")throw Error("Unexpected output in passive satellite test");
    check(!keyed(),"CI-V keyed before opening audio");
    {
        std::lock_guard lock(tx_radio->mutex);
        check(!tx_radio->if_output&&tx_radio->split==1,
              "playback opened before restoring the AF split");
    }
    if(reject_open)throw Error("Simulated playback failure");
    detail::UtcPlaybackScope utc_scope(true,prepared_playback);
    StreamFormat format;
    format.logical_rate=format.hardware_rate=rate;
    format.usable_passband_hz=rate/2.;
    on_format(format);
    check(keyed(),"CI-V did not wait for and key on format readiness");
    if(hold_playback) {
        playback_held=true;
        const auto deadline=std::chrono::steady_clock::now()+5s;
        while(hold_playback&&std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(1ms);
        playback_held=false;
        check(!hold_playback,"Playback observation timed out");
    }
    // Bound the fake device by the selected DATA calendar. A full
    // RS-44 word can exceed 480 seconds, well beyond 4096 buffers.
    const auto expected=expected_playback_frames.load();
    check(rate==matrix::audio_rate&&expected>0,"Missing playback geometry");
    std::array<float,2048> samples{};
    std::size_t emitted=0;
    for(std::size_t i=0;i<=(expected+samples.size()-1)/samples.size();++i) {
        const auto n=next(samples);
        if(!n) {
            check(keyed(),"CI-V released before playback drain");
            check(emitted==expected,"Satellite playback ended before the planned DATA boundary");
            return;
        }
        check(keyed()&&n<=samples.size(),"PCM escaped the verified TX interval");
        check(n<=expected-emitted,"Satellite playback exceeded the planned DATA boundary");
        if(inspect_playback)inspect_playback(std::span(samples).first(n),emitted);
        emitted+=n;
        if(std::any_of(samples.begin(),samples.begin()+n,[](auto x){return x!=0;}))++nonzero_blocks;
        if(n==samples.size()) {
            // A full-drive 0.7-amplitude DATA tone has mean square about
            // 0.245. Sharing the peak with a +3 dB Aux carrier halves it.
            double energy=0;
            for(float x:samples)energy+=x*x*gain*gain;
            if(energy/n>.20)full_drive_block=true;
        }
    }
    throw Error("Unbounded satellite playback");
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,
              std::stop_token stop,StreamFormatCallback format,ChannelMode channels,Options options) {
    playback(rate,device,source,stop,std::move(format),options.transmit_gain,channels);
}
void capture(std::uint32_t requested,const std::string& device,const CaptureCallback& chunk,
             std::stop_token stop,StreamFormatCallback on_format,Options options) {
    ++opens;++active;
    struct Close {~Close(){--active;}} close;
    // Manual surveys consume native PCM. Controlled surveys and Track
    // Matrix request dated PCM from the same USB sound card.
    const auto mode=options.capture_timing?CaptureRateMode::logical:CaptureRateMode::native;
    if(requested!=48000||options.capture_rate_mode!=mode||
       (tx_radio&&device!="fake-output")||(options.capture_timing&&!tx_radio)) {
        ++unexpected_capture;
        throw Error("Unexpected satellite capture format or endpoint");
    }
    if(options.capture_timing) {
        check(options.exclusive,
              "timed IC-7100 WideIF capture did not own the input exclusively");
        StreamFormat format;
        format.logical_rate=format.hardware_rate=requested;
        format.usable_passband_hz=requested/2.;
        format.capture_callback_may_block=true;
        if(on_format)on_format(format);
        constexpr std::size_t block=1024;
        std::array<float,block> pcm{};
        const long double utc=station_clock::utc_now();
        const auto start=std::chrono::steady_clock::now();
        std::size_t cursor=0;
        while(!stop.stop_requested()) {
            options.capture_timing({utc+static_cast<long double>(cursor)/requested,
                                    .0005,1./requested,TimingQuality::bounded});
            // On the survey VFO the 11 kHz IF tone is 1.8 kHz above
            // the virtual USB dial. A raw 48 kHz tap must never reach AF.
            if(options.minimum_hardware_rate==48000)
                for(std::size_t i=0;i<block;++i)
                    pcm[i]=.25f*std::sin(2*std::numbers::pi*11000*(cursor+i)/requested);
            if(options.capture_monitor)options.capture_monitor(pcm,requested);
            if(!chunk(pcm))return;
            cursor+=block;
            std::this_thread::sleep_until(start+std::chrono::duration<double>(
                static_cast<double>(cursor)/requested));
        }
        return;
    }
    StreamFormat format;
    format.logical_rate=format.hardware_rate=8000;
    format.usable_passband_hz=4000;
    if(on_format)on_format(format);
    constexpr int rate=8000,block=256;
    std::array<float,block> pcm{};
    std::uint32_t random=427;
    std::uint64_t cursor=0;
    const auto start=std::chrono::steady_clock::now();
    while(!stop.stop_requested()) {
        for(auto& x:pcm) {
            random=1664525u*random+1013904223u;
            const double noise=(double(random)/4294967296.-.5)*.08;
            x=static_cast<float>(.25*std::sin(2*std::numbers::pi*1550*double(cursor++)/rate)+noise);
        }
        std::this_thread::sleep_until(start+std::chrono::nanoseconds(cursor*125000));
        if(stop.stop_requested()||!chunk(pcm))return;
    }
}
}

namespace {
// Even with a pinned TX target the spare receiver can and should survey
// other enabled spacecraft. Isolate fixtures checking the RS-44 VFO.
void isolate_rs44(datapump::gui::matrix_ui::SatellitePanel& panel,const ui::FieldState& list) {
    const auto rows=list.records; // Each selection may refresh the list.
    for(const auto& row:rows)
        if(row.id.starts_with("mode-")&&row.id!="mode-0"&&row.cells.at(1).text.ends_with("ON"))
            check(panel.select(F::satellite_list,row.id),"could not isolate the test pass");
}

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
enum class ClickStart { connecting, listening, tracking, moving, failed_open };

// The IC-7100 can take a full tracking interval to update both VFOs.
// Keep the GUI clock advancing independently of the radio worker.
class MovingRadio final:public datapump::satellite::CivTransport {
    LocalRadio local{tx_radio};
public:
    bool open(std::string& error) override {return local.open(error);}
    void close() noexcept override {local.close();}
    bool write(std::span<const std::uint8_t> frame,Deadline end) override {
        if(frame.size()==12&&frame[4]==0x25)std::this_thread::sleep_for(110ms);
        return local.write(frame,end);
    }
    bool read(std::uint8_t& b,Deadline end) override {return local.read(b,end);}
};

// Exercise the actual Track Matrix receiver in two independent controller
// sessions, including a station whose return budget cannot support sending.
// The shared reference must select the same waveform without replacing watts.
void shared_receiver(datapump::gui::matrix_ui::Controller& controller,bool weak) {
    using namespace datapump;
    using gui::launch_command::format_number;
    const auto outputs=output_attempts.load();
    const auto power=weak?"0.002":"4";
    controller.select(F::satellite_margin,"13");
    controller.select(F::satellite_power,power);
    controller.activate(C::satellite_show_model);
    // Isolate the agreed C/N0 response from Auto's pass-duration floor.
    // The receding station exercises shared Auto tracking separately.
    controller.select(F::satellite_pass_use,"shortest");
    check(controller.field(F::satellite_pass_use).selected=="shortest","missing shortest shared profile");
    std::string previous;
    for(int level:{36,48}) {
        const auto& m=satellite::catalog()[0];
        const auto expected=gui::matrix_ui::shared_satellite_plan(
            matrix::SatelliteChannel::scheduled(m.norad),m.uplink_hz+gui::matrix_ui::matrix_channel(m).offset_hz,
            level,13,gui::matrix_ui::matrix_interruption(m));
        check(expected.fits,"missing shared receiver reference");
        const auto& p=expected.profile;
        std::string waveform="Tracking · FSK "+format_number(p.fsk_rate_hz())+
            " Hz rate / "+format_number(p.tone_spacing_hz())+" Hz spacing";
        if(p.coded_mfsk)waveform+=" · independently keyed MFSK · "+
            format_number(p.tone_samples()/p.iq_rate_hz())+" s per tone";
        waveform+=" · C/N₀ ";
        check(previous!=waveform,"shared receiver fixture needs distinct waveforms");
        previous=waveform;
        controller.select(F::satellite_shared_cn0,std::to_string(level));
        wait_for(controller,[&] {
            return controller.listening()&&controller.field(F::matrix_console_status).text.starts_with(waveform);
        },"live receiver failed to track the agreed waveform");
        check(controller.field(F::matrix_copies).selected==std::to_string(p.copies)&&
              controller.field(F::matrix_hold).selected==std::to_string(p.cells_per_tone)&&
              controller.field(F::matrix_radio_fsk_unit).selected=="w"&&
              std::stod(controller.field(F::matrix_radio_fsk).text)==std::stod(power),
              "shared receiver changed the local power or waveform geometry");
    }
    controller.activate(C::satellite_show_pass);
    if(weak)check(controller.field(F::satellite_status).text.find("Path below shared")!=std::string::npos,
                  "shared receiver reference invented a usable return path");
    check(!keyed()&&output_attempts==outputs,"changing the receive profile started TX");
}

std::shared_ptr<datapump::gui::matrix_ui::SatelliteHardware> fake_hardware(bool moving=false) {
    using namespace datapump::satellite;
    using namespace datapump::gui::matrix_ui;
    auto hardware=std::make_shared<SatelliteHardware>();
    hardware->monitor=std::make_shared<Monitor>([moving]() -> std::unique_ptr<CivTransport> {
        if(moving)return std::make_unique<MovingRadio>();
        return std::make_unique<LocalRadio>(tx_radio);
    });
    hardware->discover=[](std::string_view,std::string_view) {
        ++fixture_discoveries;
        if(!fixture_usb_available.load())return Ic7100Usb{.error="Fixture USB is disconnected"};
        return Ic7100Usb{.port="fake-port",.pcm="fake-output",.serial="fixture",.generation="1"};
    };
    hardware->playback=[](const Ic7100Usb& usb) {
        check(usb.port=="fake-port"&&usb.pcm=="fake-output","Unexpected USB mixer endpoint");
        return Ic7100Playback{.description="Fixture USB mixer"};
    };
    return hardware;
}

void matrix_pass_shoulders() {
    using namespace datapump;
    using namespace datapump::satellite;
    using namespace datapump::gui::matrix_ui;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<std::size_t>(f)];};
    tx_radio=std::make_shared<FakeRadio>();
    fixture_usb_available=true;
    const auto hardware=fake_hardware();
    const auto outputs=output_attempts.load();
    SatellitePanel panel(fields,*hardware);
    get(F::matrix_source).selected="live";
    const Orbit orbit(builtin_elements().at(44909));
    const double epoch=orbit.epoch_utc();
    const auto point=orbit.at(epoch,{});
    check(point.has_value(),"missing shoulder fixture orbit");
    const Site site{point->latitude_deg,point->longitude_deg};
    const auto passes=predict_passes(orbit,site,epoch-1200.,2400.);
    check(passes.size()==1&&passes[0].peak_elevation_deg>85.,"missing overhead RS-44 pass");
    const auto& pass=passes.front();
    const double early=pass.start_utc+10.,late=pass.end_utc-25.;
    panel.poll(early-2.,true,true,false);
    get(F::satellite_latitude).text=std::to_string(site.latitude_deg);
    get(F::satellite_longitude).text=std::to_string(site.longitude_deg);
    check(panel.activate(C::satellite_set_site)&&panel.refresh_usb(true),"missing maintenance radio");
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_operation,"track");
    isolate_rs44(panel,get(F::satellite_list));
    const auto wait_for_dial=[&](bool matrix_if) {
        const auto deadline=std::chrono::steady_clock::now()+3s;
        while(std::chrono::steady_clock::now()<deadline) {
            if(hardware->monitor->tuned(0)) {
                std::lock_guard lock(tx_radio->mutex);
                if(!tx_radio->split&&tx_radio->if_output==unsigned(matrix_if))return;
            }
            std::this_thread::sleep_for(5ms);
        }
        throw std::runtime_error("shoulder radio handoff failed · "+get(F::satellite_status).text);
    };
    panel.poll(early,true,true,false);
    check(!panel.maintaining()&&panel.channel()==145969000.&&panel.effective_watts()&&
          !panel.begin_transmit(1.)&&!keyed()&&!tx_radio->key_entered,
          "rising shoulder did not protect an unkeyed first Matrix word");
    panel.commit_link(panel.channel());
    panel.poll(early+.5,true,true,false);
    wait_for_dial(true);
    panel.poll(pass.peak_utc,true,true,false);
    check(!panel.maintaining()&&panel.channel()==145969000.&&panel.effective_watts(),
          "survey displaced Matrix at culmination");
    panel.commit_link(panel.channel());
    panel.poll(pass.peak_utc+1.,true,true,false);
    wait_for_dial(true);
    check(receiving_if()&&panel.effective_watts()&&!panel.transmit_ready(*panel.effective_watts()),
          "ordinary Matrix RX retained split TX authorization");
    // A DATA decision is still waiting for its physically scored quiet
    // slots. Polling the descending shoulder must not interrupt that RX.
    panel.poll(late,true,true,false,300.,1.,nullptr,true);
    check(!panel.maintaining()&&panel.channel()==145969000.,"survey stole a completing receiver");
    check(panel.queue_live(late,1)&&panel.live_transfer()&&panel.live_transfer()->start_utc>late+60.,
          "missing future reservation during quiet slots");
    const auto opening=panel.live_transfer()->start_utc;
    panel.poll(late+.5,true,true,false,300.,1.,nullptr,true);
    check(!panel.maintaining()&&panel.channel()==145969000.&&panel.automatic_pass_rx()&&
          panel.live_transfer()->start_utc==opening&&!panel.begin_transmit(1.),
          "a future launch displaced RX completion or its public receive calendar");
    panel.poll(late+1.,true,true,false);
    check(!panel.maintaining()&&panel.channel()==145969000.&&panel.live_transfer()->start_utc==opening&&
          !panel.begin_transmit(1.)&&!keyed()&&!tx_radio->key_entered,
          "idle descending shoulder abandoned a possible first word or allowed early TX");
    wait_for_dial(true);
    panel.finish_transfer("End of reservation test");
    check(panel.select(F::satellite_operation,"maintain"),"explicit survey unavailable");
    panel.poll(late+2.,true,true,false);
    check(panel.maintaining()&&!panel.queue_live(late+2.,1)&&!panel.begin_transmit(1.),
          "dedicated maintenance admitted transmission");
    wait_for_dial(true);
    panel.select(F::satellite_operation,"preview");
    panel.poll(late+4.,true,true,false);
    check(!panel.maintaining()&&!hardware->monitor->tuned(0)&&!keyed()&&!tx_radio->key_entered&&
          output_attempts==outputs,"map-only retained survey ownership or observation started TX");
    panel.stop();
    tx_radio.reset();
}

void receding_live_receiver(bool shared) {
    using namespace datapump;
    using namespace datapump::satellite;
    using namespace datapump::gui::matrix_ui;
    tx_radio=std::make_shared<FakeRadio>();
    fixture_usb_available=true;
    auto hardware=fake_hardware();
    const auto outputs=output_attempts.load();
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    const double peak=orbit.epoch_utc();
    const auto point=orbit.at(peak,{});
    check(point.has_value(),"missing receding-pass geometry");
    double wall=peak+35.;
    gui::SatelliteClockEvidence timing;
    const double slot=std::floor(wall/15.)*15.;
    for(int i=1;i<=4;++i)
        timing.observe_legacy(true,i,slot-i*7.5+2.972+2.*1500./299792.458-1.2,30.,1500.,wall);
    check(timing.proposal(wall)==1200,"receding fixture lacks a provisional clock");
    Controller controller([]{return true;},[]{return Crypto::amateur();},false,{},[&]{return wall;},hardware);
    controller.set_satellite_clock(&timing);
    controller.selected(true);
    if(shared) {
        controller.select(F::matrix_carrier_power,"40");
        check(controller.field(F::matrix_carrier_power).selected=="40","missing Console pilot fixture");
    } else {
        // The initial automatic weak-link plan can have hundreds of
        // visits. Enter a legal manual HF copy count before switching pools.
        controller.select(F::matrix_copies,"2");
        controller.select(F::matrix_position_pool,"guarded");
        controller.select(F::matrix_helper_live_assist,"on");
        check(controller.field(F::matrix_position_pool).selected=="guarded"&&
              controller.field(F::matrix_helper_live_assist).selected=="on","missing guarded Console fixture");
    }
    const auto console_shift=controller.field(F::matrix_link_rf_shift).text;
    const auto console_spread=controller.field(F::matrix_link_spread).selected;
    const auto console_hold=controller.field(F::matrix_hold).selected;
    controller.satellite_page(true);
    controller.toggle(F::matrix_gpu,false);
    controller.edit(F::satellite_latitude,std::to_string(point->latitude_deg));
    controller.edit(F::satellite_longitude,std::to_string(point->longitude_deg));
    controller.activate(C::satellite_set_site);
    controller.select(F::satellite_target,"mode-0");
    controller.select(F::satellite_gain,shared?"3":"6");
    if(shared)controller.select(F::satellite_shared_cn0,"40");
    controller.select(F::satellite_operation,"track");
    // While awaiting a PEP measurement, the operator needs the actual AF
    // split and RF power. Keep exercising the live power readback in this mode.
    controller.select(F::matrix_radio_mode,"calibrated");
    controller.edit(F::matrix_radio_reference,"100");
    const auto watts=[&] {return std::stod(controller.field(F::matrix_radio_fsk).text);};
    const auto ready=[&] {
        if(!controller.listening()||controller.field(F::matrix_radio_fsk_unit).selected!="w"||
           !hardware->monitor->power_ready(0,watts()))return false;
        const auto percent=ic7100_power_percent(catalog()[0].uplink_hz,watts());
        return hardware->monitor->rf_power_level()==(unsigned(percent)*255+50)/100;
    };
    wait_for(controller,ready,"receding station did not establish Matrix capture and RF readback");
    const auto waveform=[&] {
        const auto& text=controller.field(F::matrix_console_status).text;
        return text.substr(0,text.find(" · C/N₀"));
    };
    const auto original_waveform=waveform();
    check(original_waveform.starts_with("Tracking · FSK "),"receding fixture lacks accepted receiver waveform");
    const auto copies=controller.field(F::matrix_copies).selected;
    const auto hold=controller.field(F::matrix_hold).selected;
    const auto initial_watts=watts();
    const auto initial_opens=opens.load();
    wall=peak+200.;
    wait_for(controller,[&]{return watts()<initial_watts&&ready();},
             "Auto RF readback or Matrix power did not advance as the satellite receded");
    if(shared)check(initial_watts==50&&watts()<=35,"VHF Auto did not leave the zenith boost and cross the Console pilot power");
    else check(original_waveform.find("independently keyed MFSK")!=std::string::npos,
               "guarded Console pool prevented Auto satellite MFSK");
    check(opens==initial_opens&&active==1&&output_attempts==outputs&&!tx_radio->key_entered&&!keyed()&&
          waveform()==original_waveform&&controller.field(F::matrix_copies).selected==copies&&
          controller.field(F::matrix_hold).selected==hold,
          "automatic RF change interrupted or changed the accepted receiver or keyed the radio");
    // Exercise both the ordinary Matrix command and the same receiver
    // running under Legacy observation. The latter preserves Matrix history.
    timing.reset(wall);
    controller.set_satellite_clock(nullptr);
    if(shared)controller.activate(C::matrix_clear_received);
    else controller.reset_satellite_capture();
    controller.set_satellite_clock(&timing);
    wait_for(controller,[&]{return opens>initial_opens&&active==1&&ready();},
             "clearing satellite timing did not restart live Matrix acquisition");
    check(!timing.proposal(wall)&&output_attempts==outputs&&!tx_radio->key_entered&&!keyed(),
          "timing restart kept a correction or keyed the radio");
    if(!shared) {
        // An operator's new cap changes the configured station. It must
        // update RF and replan instead of inheriting the incidental hold.
        const auto after_reset=opens.load();
        controller.select(F::satellite_power,"4");
        wait_for(controller,[&]{return watts()<=4&&ready()&&opens>after_reset;},
                 "explicit RF limit failed to replan and restart the receiver");
        check(output_attempts==outputs&&!tx_radio->key_entered&&!keyed(),
              "explicit receive-station update keyed the radio");
    }
    controller.activate(C::satellite_set_site);
    wait_for(controller,[&] {
        return hardware->monitor->tuned(0)&&receiving_if()&&
               controller.field(F::satellite_status).text.find("Radio PEP confirmed")!=std::string::npos;
    },"confirmed PEP measurement did not release the split for IF reception");
    check(!hardware->monitor->power_ready(0,watts())&&!tx_radio->key_entered,
          "retained PEP confirmation authorized transmission on IF");
    check(output_attempts==outputs,"confirming a measurement started playback");
    if(!shared) {
        // Force the controller's asynchronous capture-stop path. A retained
        // reference must survive only until fresh AF verification. Reject the
        // fake output open, before manual PTT or any PCM can be requested.
        wait_for(controller,[&]{return controller.listening()&&controller.enabled(C::matrix_transmit_noise);},
                 "calibrated noise handoff was unavailable during IF reception");
        reject_open=true;
        controller.activate(C::matrix_transmit_noise);
        wait_for(controller,[&]{return output_attempts==outputs+1&&!controller.transmitting();},
                 "queued calibrated noise did not reach AF playback preparation");
        reject_open=false;
        wait_for(controller,[&]{return controller.listening()&&receiving_if();},
                 "failed calibrated noise did not resume IF reception");
        check(!tx_radio->key_entered&&!keyed(),"failed calibrated playback requested PTT");
    }
    controller.edit(F::matrix_radio_reference,"90");
    wait_for(controller,[&] {
        return ready()&&controller.field(F::satellite_status).text.find("Radio PEP unconfirmed")!=std::string::npos;
    },"a changed PEP reference did not restore the split for a fresh measurement");
    controller.satellite_page(false);
    if(shared)check(controller.field(F::matrix_carrier_power).selected=="40","Console pilot setting lost");
    else check(controller.field(F::matrix_position_pool).selected=="guarded"&&
               controller.field(F::matrix_copies).selected=="2"&&
               controller.field(F::matrix_hold).selected==console_hold&&
               controller.field(F::matrix_link_rf_shift).text==console_shift&&
               controller.field(F::matrix_link_spread).selected==console_spread&&
               controller.field(F::matrix_helper_live_assist).enabled&&
               controller.field(F::matrix_helper_live_assist).selected=="on",
               "satellite tracking overwrote Console receiver settings");
    check(!controller.transmitting()&&output_attempts==outputs+unsigned(!shared)&&!tx_radio->key_entered&&!keyed(),
          "returning from tracking keyed the radio");
    controller.close();
    wait_for(controller,[&]{return controller.ready_to_close()&&active==0;},"receding station did not close");
    tx_radio.reset();
}

using TxFields=std::map<std::string,std::string>;
std::vector<TxFields> saved_transmissions() {
    const auto root=datapump::satellite::prediction_directory().parent_path()/"matrix-passes";
    std::vector<TxFields> result;
    if(!std::filesystem::is_directory(root))return result;
    for(const auto& entry:std::filesystem::directory_iterator(root)) {
        if(!entry.path().filename().string().starts_with("tx-pass-"))continue;
        std::ifstream in(entry.path()/"tx.tsv");
        std::string comment,header,row;
        check(std::getline(in,comment)&&std::getline(in,header)&&std::getline(in,row)&&
              std::filesystem::file_size(entry.path()/"meters.tsv"),"incomplete scheduled TX journal");
        std::istringstream names(header),values(row);
        TxFields fields;
        for(std::string name,value;std::getline(names,name,'\t');) {
            check(bool(std::getline(values,value,'\t'))&&!value.empty(),"missing TX journal field");
            fields.emplace(name,value);
        }
        result.push_back(std::move(fields));
    }
    return result;
}

void one_click_live_message(ClickStart start,std::size_t index=0) {
    using namespace datapump;
    using namespace datapump::satellite;
    using namespace datapump::gui::matrix_ui;
    tx_radio=std::make_shared<FakeRadio>();
    fixture_usb_available=start!=ClickStart::connecting;
    fixture_discoveries=0;
    nonzero_blocks=0;
    full_drive_block=false;
    const auto initial_outputs=output_attempts.load();
    const bool moving=start==ClickStart::moving;
    auto hardware=fake_hardware(moving);
    const auto utc=std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto& mode=catalog()[index];
    const auto elements=builtin_elements().at(mode.norad);
    const auto point=Orbit(elements.line1,elements.line2).at(utc+5.,{});
    check(point.has_value(),"No live fixture geometry");
    Controller controller([]{return true;},[]{return Crypto::amateur();},false,{},{},hardware);
    controller.selected(true);
    const auto console_power=controller.field(F::matrix_radio_fsk).text;
    const auto console_unit=controller.field(F::matrix_radio_fsk_unit).selected;
    if(moving)controller.select(F::matrix_volume,"50");
    if(start==ClickStart::tracking) {
        controller.edit(F::matrix_carrier_callsign,"K1TEST");
        controller.select(F::matrix_aux_only,"+3dB");
        check(controller.field(F::matrix_carrier_status).text.find("Aux ")!=std::string::npos,
              "missing active Console auxiliary carrier");
    }
    controller.satellite_page(true);
    // Force the designated FM opening for this one-click playback test.
    // AO-7 visibility and stale-orbit rejection have independent fixtures.
    if(start==ClickStart::tracking||mode.matrix_fm())controller.select(F::satellite_courtesy,"100");
    controller.toggle(F::matrix_gpu,false);
    controller.edit(F::satellite_latitude,std::to_string(point->latitude_deg));
    controller.edit(F::satellite_longitude,std::to_string(point->longitude_deg));
    controller.activate(C::satellite_set_site);
    const auto target="mode-"+std::to_string(index);
    if(mode.matrix_fm())controller.select(F::satellite_list,target);
    controller.select(F::satellite_target,target);
    controller.select(F::satellite_gain,mode.matrix_fm()?"13":"6");
    controller.select(F::satellite_margin,"8");
    controller.edit(F::matrix_message_text,"e");
    const auto report=[&] {
        return controller.field(F::matrix_status).text+" / "+controller.field(F::satellite_status).text;
    };
    const auto require=[&](bool ok,const char* message) {
        if(!ok)throw std::runtime_error(std::string(message)+" · "+report());
    };
    require(controller.field(F::satellite_target).selected==target,"Requested satellite is not pinned");
    require(controller.field(F::satellite_operation).selected=="track"&&!controller.transmitting()&&
            !controller.enabled(C::matrix_cancel)&&!keyed()&&!tx_radio->key_entered&&output_attempts==initial_outputs,
            "Satellite did not start in receive-only Matrix tracking");
    const auto projected=std::make_shared<std::atomic<unsigned>>();
    if(start==ClickStart::listening) {
        controller.set_capture_observer([projected](std::span<const float> pcm,std::uint32_t rate){
            if(rate==8000&&std::ranges::any_of(pcm,[](float v){return std::abs(v)>.05f;}))++*projected;
        });
        // A receive-only pin has no DATA calendar. It must not fall
        // through to ordinary audio, or be displaced by the overhead RS-44.
        const auto reference=std::ranges::find_if(catalog(),[](const Mode& m){return m.beacon_only;});
        require(reference!=catalog().end(),"missing a receive-only target");
        const auto ref=std::size_t(reference-catalog().begin());
        controller.select(F::satellite_target,"mode-"+std::to_string(ref));
        wait_for(controller,[&]{return hardware->monitor->tuned(ref)&&receiving_if()&&
            *projected>2&&!hardware->monitor->spectrum().empty();},"pinned reference lost its WideIF receiver");
        require(!controller.station_armed()&&!keyed(),"receive-only tracking armed a transmission");
        const auto reference_opens=opens.load();
        controller.select(F::satellite_target,target);
        wait_for(controller,[&]{return controller.listening()&&opens>reference_opens&&
            hardware->monitor->tuned(index)&&receiving_if()&&controller.scale_windows().matrix.has_value();},
            "linear tracking did not reclaim the Matrix receiver from a receive-only pin");
        controller.select(F::satellite_operation,"maintain");
        require(!controller.enabled(C::matrix_run_operation)&&!controller.enabled(C::satellite_schedule),
                "dedicated survey offered to arm TX");
        wait_for(controller,[&]{return active!=0&&hardware->monitor->tuned(index)&&receiving_if();},
                 "automatic maintenance did not use unsplit USB WideIF");
        wait_for(controller,[&]{return *projected>2&&!hardware->monitor->spectrum().empty();},
                 "maintenance did not project dated IF to the passive detector and AF observer");
        const auto maintenance_opens=opens.load();
        controller.activate(C::matrix_run_operation);
        require(controller.field(F::satellite_operation).selected=="maintain"&&!controller.station_armed(),
                "dedicated survey allowed one-click TX promotion");
        for(const auto* op:{"beacon","scan","listen"}) {
            controller.select(F::satellite_operation,op);
            require(controller.field(F::satellite_operation).selected==op,"survey operation rejected");
            wait_for(controller,[&]{return active!=0&&hardware->monitor->tuned(index)&&receiving_if();},
                     "survey selection did not acquire unsplit USB WideIF");
            const auto previous=projected->load();
            wait_for(controller,[&]{return *projected>previous+2&&!hardware->monitor->spectrum().empty();},
                     "survey handoff stopped projected reception");
            const auto aperture=controller.scale_windows().ft_search_hz;
            require(aperture&&aperture->second-aperture->first==12000.&&
                    (aperture->first+aperture->second)/2.==controller.scale_hz(),
                    "survey tuner lost its WideIF acquisition interval");
            require(opens==maintenance_opens,"survey handoff reopened capture");
            require(!keyed()&&!tx_radio->key_entered&&output_attempts==initial_outputs,
                    "survey handoff keyed the radio or started playback");
        }
    }
    if(start!=ClickStart::connecting) {
        wait_for(controller,[&]{return active!=0;},"IC-7100 capture never opened");
        if(start==ClickStart::tracking||moving) {
            wait_for(controller,[&]{return controller.listening()&&hardware->monitor->tuned(index)&&receiving_if();},
                     "Track Matrix never started receiving USB IF");
            if(moving)wait_for(controller,[]{
                std::lock_guard lock(tx_radio->mutex);
                return std::count_if(tx_radio->commands.begin(),tx_radio->commands.end(),[](const auto& c){
                    // Before the operator requests TX, only the IF receive
                    // dial follows the pass. The split is checked at keying.
                    return c.size()==7&&c[0]==0x25&&c[1]==0;
                })>=3;
            },"moving fixture did not exercise repeated Doppler updates");
        } else if(start==ClickStart::listening) {
            wait_for(controller,[&]{return controller.listening()&&hardware->monitor->tuned(index)&&receiving_if();},
                     "explicit Listen did not acquire with un-split USB WideIF");
        }
    }
    require(controller.enabled(C::matrix_run_operation),"Transmit unavailable before the click");
    require(fixture_discoveries>0&&!keyed()&&!tx_radio->key_entered&&output_attempts==initial_outputs,
            "Listening keyed the radio");
    // Pause the simulated output so the GUI can be inspected during playback.
    struct ReleasePlayback {~ReleasePlayback(){hold_playback=false;}} release_playback;
    if(start==ClickStart::tracking)hold_playback=true;
    reject_open=start==ClickStart::failed_open;
    const auto previous_logs=saved_transmissions().size();
    const bool log_tx=start==ClickStart::tracking||start==ClickStart::failed_open;
    if(log_tx) {
        controller.toggle(F::matrix_record_tx,true);
        require(controller.field(F::matrix_record_tx).checked,"Public TX log toggle rejected");
    }
    controller.activate(C::matrix_run_operation);
    controller.toggle(F::matrix_record_tx,true);
    require(!controller.field(F::matrix_record_tx).checked,"Queued TX retained or accepted new log consent");
    require(controller.field(F::satellite_operation).selected=="track",
            "Transmit did not select Track Matrix");
    const auto draft_locked=[&](std::string_view expected) {
        const auto& field=controller.field(F::matrix_message_text);
        const auto& preview=controller.field(F::satellite_queued_message);
        const bool locked=controller.satellite_owns(F::matrix_message_text);
        return locked&&field.text==expected&&preview.visible&&preview.text==expected&&
               preview.text_tone==ui::TextTone::muted;
    };
    require(draft_locked("e"),
            "Scheduled message disappeared or remained editable");
    // Before polling can launch the queued message, identify its public
    // one-word waveform from the duration shown to the operator. This
    // accepts a shorter calendar when a full target cannot fit.
    const auto plans=pass_receive_plans(mode,mode.uplink_hz+matrix_channel(mode).offset_hz,
                                        SatelliteSettings{.margin_db=8,.fill_pass=true});
    const auto& banner=controller.field(F::satellite_tx_plan).text;
    std::size_t frames=0;
    std::ostringstream calendar_margin;
    for(const auto& plan:plans) {
        std::ostringstream label;
        label<<"duration "<<std::fixed<<std::setprecision(1)<<plan.word_seconds<<" s";
        if(banner.find(label.str())==banner.npos)continue;
        require(!frames,"Ambiguous scheduled DATA duration");
        frames=plan.profile.audio_samples(plan.profile.block_samples());
        calendar_margin<<std::fixed<<std::setprecision(1)<<plan.margin_db<<" dB";
    }
    require(frames>0,"Scheduled DATA does not match a public satellite calendar");
    expected_playback_frames=frames;
    controller.edit(F::matrix_message_text,"changed");
    require(draft_locked("e"),"Scheduled message accepted an edit");
    require(controller.field(F::satellite_ptt).selected=="auto","Default PTT is not Auto");
    if(start==ClickStart::connecting) {
        for(int i=0;i<3;++i) {
            controller.poll(true);
            std::this_thread::sleep_for(20ms);
        }
        require(!keyed()&&!tx_radio->key_entered&&output_attempts==initial_outputs,
                "Radio keyed before USB became available");
        require(controller.using_device()&&controller.radio_audio()==""&&!active&&!unexpected_capture,
                "Unpaired radio released its claim or fell back to host audio");
        fixture_usb_available=true;
    }
    if(start==ClickStart::failed_open) {
        wait_for(controller,[&] {
            return output_attempts==initial_outputs+1&&!controller.transmitting()&&
                   !controller.field(F::satellite_queued_message).visible;
        },"Injected playback failure did not finish");
        reject_open=false;
        require(controller.field(F::matrix_message_text).text=="e"&&
                !controller.satellite_owns(F::matrix_message_text)&&!keyed()&&!tx_radio->key_entered,
                "Failed playback discarded the draft or retained radio ownership");
        controller.close();
        wait_for(controller,[&]{return controller.ready_to_close()&&active==0;},"Failed launch did not close");
        const auto logs=saved_transmissions();
        require(logs.size()==previous_logs+1&&std::ranges::any_of(logs,[](const auto& fields) {
            return fields.at("playback_error")=="1"&&fields.at("keyed")=="0"&&
                   fields.at("data_start_utc_ns")=="-"&&fields.at("waveform_complete")=="0";
        }),"GUI close lost the failed, unkeyed TX record");
        tx_radio.reset();
        return;
    }
    if(start==ClickStart::tracking) {
        wait_for(controller,[]{return playback_held.load();},"Playback did not reach the observation point");
        require(draft_locked("e"),
                "Scheduled message disappeared or became editable during playback");
        // Pass and radio quotes the native reservation minimum. The public
        // waveform calendar for this RS-44 fixture uses a different C/N₀.
        const auto& pass=controller.field(F::satellite_status).text;
        const auto begin=pass.find("min RX margin ");
        const auto end=pass.find(" dB",begin);
        require(begin!=pass.npos&&end!=pass.npos,"Missing booked pass margin during playback");
        const auto minimum=pass.substr(begin,end+3-begin);
        require(minimum!="min RX margin "+calendar_margin.str(),"Pass fixture did not distinguish calendar margin");
        const auto& footer=controller.field(F::matrix_console_status).text;
        require(footer.find(minimum+" est")!=footer.npos,"TX footer did not show the booked minimum RX margin");
        hold_playback=false;
    }
    const auto expected=start==ClickStart::listening?"listen":"track";
    // The fake device still waits on the real UTC grid. After activation
    // the next sparse opening alone can be 12.288 seconds away.
    const auto timeout=mode.norad==27607?std::chrono::ceil<std::chrono::seconds>(
        std::chrono::duration<double>(satellite::so50_launch_slack_seconds)):12s;
    wait_for(controller,[&] {
        return tx_radio->key_entered.load()&&!controller.transmitting()&&
               controller.field(F::satellite_operation).selected==expected;
    },"One-click transmission did not complete",timeout);
    require(output_attempts==initial_outputs+1&&nonzero_blocks>0&&!keyed(),
            "One-click message did not play once and return to RX");
    wait_for(controller,[&] {
        const auto& receipt=controller.field(F::satellite_status).text;
        return receipt.find("Window opens ")!=receipt.npos&&
               receipt.find(" · Audio DATA committed ")!=receipt.npos&&receipt.find(" · delay +")!=receipt.npos&&
               receipt.find(" · DATA address ")!=receipt.npos;
    },"Scheduled playback did not retain its window and committed audio opening");
    if(log_tx) {
        wait_for(controller,[&] {
            return controller.field(F::satellite_status).text.find("TX recording saved")!=std::string::npos;
        },"TX journal did not report its path in Pass and radio");
        const auto logs=saved_transmissions();
        require(logs.size()==previous_logs+1&&std::ranges::any_of(logs,[&](const auto& fields) {
            return fields.at("norad")==std::to_string(mode.norad)&&fields.at("waveform_complete")=="1"&&
                   fields.at("waiting_at_stop")=="-"&&fields.at("data_ordinal")!="-"&&fields.at("keyed")=="1"&&fields.at("keyed_utc_s")!="-"&&
                   fields.at("prepared_utc_s")!="-"&&fields.at("authorized_utc_s")!="-"&&
                   fields.at("automatic_power")=="1"&&fields.at("automatic_courtesy")=="0"&&
                   fields.at("courtesy_percent_preflight")=="100"&&std::stod(fields.at("playback_gain"))==1.&&
                   std::stod(fields.at("grid_seconds"))>0&&
                   fields.at("frames")==std::to_string(frames)&&fields.at("cancelled")=="0"&&
                   std::stoll(fields.at("data_start_utc_ns"))>=std::stoll(fields.at("opening_utc_ns"));
        }),"Scheduled TX journal lost playback timing, address, keying or frame count");
    }
    if(mode.matrix_fm()) {
        // Exercise the real Controller -> SatellitePanel -> Monitor route.
        // Only SO-50 gets a separate timer carrier before the one DATA key.
        using Bytes=FakeRadio::Bytes;
        std::vector<Bytes> commands;
        {
            std::lock_guard lock(tx_radio->mutex);
            commands=tx_radio->commands;
        }
        const Bytes key{0x1c,0,1},rx{0x1c,0,0},wake{0x1b,0,0,7,0x44},access{0x1b,0,0,6,0x70};
        const bool so50=mode.norad==27607;
        require(std::ranges::count(commands,key)==(so50?2:1),
                "One-click FM launch keyed the wrong number of times");
        if(so50) {
            const auto first=std::ranges::find(commands,key);
            const auto off=std::find(first+1,commands.end(),rx);
            const auto second=std::find(first+1,commands.end(),key);
            require(std::find(commands.begin(),first,wake)!=first&&off<second&&
                    std::find(off,second,access)!=second,
                    "One-click SO-50 launch lost the 74.4 Hz, RX, 67 Hz sequence");
        } else require(std::ranges::find(commands,wake)==commands.end(),
                       "SO-50 activation leaked to another FM satellite");
        wait_for(controller,[&]{return controller.radio_audio()=="fake-output"&&active==1&&
            controller.listening();},"FM playback did not return to paired USB capture");
        fixture_usb_available=false;
        wait_for(controller,[&]{return controller.radio_audio()==""&&active==0;},
                 "Disconnected FM radio retained the paired PCM");
        require(controller.using_device()&&!unexpected_capture&&!keyed()&&output_attempts==initial_outputs+1,
                "FM radio disconnect opened host audio or retried TX");
        controller.close();
        wait_for(controller,[&]{return controller.ready_to_close();},"FM test did not close");
        tx_radio.reset();
        return;
    }
    require(controller.field(F::matrix_message_text).text.empty()&&
            !controller.field(F::satellite_queued_message).visible&&controller.field(F::satellite_queued_message).text.empty(),
            "Completed playback retained the scheduled draft");
    if(moving) {
        // A lagging radio may start preparation, but keying still requires
        // independent TX-dial and power readbacks after the last VFO write.
        using Bytes=FakeRadio::Bytes;
        std::lock_guard lock(tx_radio->mutex);
        const auto& commands=tx_radio->commands;
        const auto key=std::find(commands.begin(),commands.end(),Bytes{0x1c,0,1});
        auto begin=key;
        while(begin!=commands.begin()&&!(begin[-1].size()==7&&begin[-1][0]==0x25))--begin;
        require(key!=commands.end()&&begin!=commands.begin()&&
                std::find(begin,key,Bytes{0x1c,3})!=key&&std::find(begin,key,Bytes{0x14,0x0a})!=key,
                "moving split keyed without final frequency and power verification");
    }
    if(start==ClickStart::tracking)
        require(last_tx_gain==1.&&full_drive_block&&controller.field(F::matrix_carrier_status).text.find("Aux ")==std::string::npos,
                "Console auxiliary carrier consumed satellite DATA drive");
    if(moving)require(last_tx_gain==.5&&!full_drive_block,"Auto lost or compounded selected TX volume");
    for(int i=0;i<5;++i)controller.poll(true);
    require(output_attempts==initial_outputs+1&&!keyed(),"Message was transmitted twice");
    require(!unexpected_capture,"Capture used the wrong format or audio endpoint");
    controller.select(F::satellite_operation,"track");
    controller.edit(F::matrix_message_text,"i");
    require(controller.enabled(C::matrix_run_operation)&&!keyed(),
            "Track Matrix did not offer unkeyed Transmit");
    controller.activate(C::matrix_run_operation);
    require(controller.enabled(C::matrix_cancel)&&!controller.enabled(C::matrix_run_operation)&&
            controller.field(F::satellite_operation).selected=="track"&&
            draft_locked("i"),
            "Transmit from Track Matrix did not reserve the message");
    controller.activate(C::matrix_cancel);
    require(controller.field(F::satellite_operation).selected=="track"&&
            controller.field(F::matrix_message_text).text=="i"&&
            !controller.field(F::satellite_queued_message).visible&&
            !controller.satellite_owns(F::matrix_message_text)&&output_attempts==initial_outputs+1&&!keyed(),
            "Cancel changed explicit tracking or sent another message");
    controller.select(F::satellite_ptt,"manual");
    controller.select(F::satellite_operation,"listen");
    controller.select(F::satellite_operation,"track");
    require(controller.field(F::satellite_ptt).selected=="manual"&&!keyed(),
            "Explicit manual PTT did not survive the tracking transition");
    if(start!=ClickStart::connecting&&!moving) {
        shared_receiver(controller,start==ClickStart::tracking);
        controller.satellite_page(false);
        require(controller.field(F::matrix_radio_fsk).text==console_power&&
                controller.field(F::matrix_radio_fsk_unit).selected==console_unit,
                "leaving coordinated tracking did not restore Console power");
        if(start==ClickStart::tracking)
            require(controller.field(F::matrix_aux_only).selected=="+3dB"&&
                    controller.field(F::matrix_carrier_callsign).text=="K1TEST"&&
                    controller.field(F::matrix_carrier_status).text.find("Aux ")!=std::string::npos,
                    "returning to Console lost its auxiliary carrier");
    }
    require(saved_transmissions().size()==previous_logs+unsigned(log_tx),
            "Logging was inherited by a later schedule or ran without consent");
    if(moving) {
        controller.toggle(F::matrix_record_tx,true);
        controller.activate(C::matrix_run_operation);
        require(controller.station_armed()&&!keyed(),"Missing queued close fixture");
    }
    controller.close();
    wait_for(controller,[&]{return controller.ready_to_close()&&active==0;},
             "One-click session failed to close");
    if(moving) {
        const auto logs=saved_transmissions();
        require(logs.size()==previous_logs+1&&std::ranges::any_of(logs,[](const auto& fields) {
            return fields.at("stop_reason")=="closed"&&fields.at("frames")=="0"&&
                   fields.at("keyed")=="0"&&fields.at("data_start_utc_ns")=="-";
        })&&!keyed()&&output_attempts==initial_outputs+1,"Closing a queued TX lost evidence or started playback");
    }
    tx_radio.reset();
}
#endif

void scheduled_live_panel() {
    using namespace datapump;
    using namespace datapump::satellite;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<std::size_t>(f)];};
    tx_radio=std::make_shared<FakeRadio>();
    fixture_usb_available=true;
    auto hardware=fake_hardware();
    // Even an injected weak playback description must never cause native
    // mixer access. This fixture has no physical USB devices.
    hardware->native_mixer=true;
    hardware->playback=[](const gui::matrix_ui::Ic7100Usb&) {
        return gui::matrix_ui::Ic7100Playback{.description="Fixture weak PCM",.weak_drive=true};
    };
    auto owner=hardware->monitor;
    gui::matrix_ui::SatellitePanel panel(fields,*hardware);
    get(F::matrix_source).selected="live";
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    const double epoch=orbit.epoch_utc();
    const auto point=orbit.at(epoch,{});
    check(point.has_value(),"missing scheduled test geometry");
    const auto armed_at=epoch-1800.;
    const auto below=orbit.at(armed_at,{point->latitude_deg,point->longitude_deg});
    check(below&&below->elevation_deg<0,"fixture needs a future pass below the horizon");
    panel.poll(armed_at-1,true,true,false);
    panel.refresh_usb(true);
    get(F::satellite_latitude).text=std::to_string(point->latitude_deg);
    get(F::satellite_longitude).text=std::to_string(point->longitude_deg);
    get(F::satellite_serial).text="test-memory-radio";
    check(panel.activate(C::satellite_set_site),"scheduled station not applied");
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_operation,"track");
    isolate_rs44(panel,get(F::satellite_list));
    // Auto and explicit 0 dBi must book the same vertical station.
    panel.poll(armed_at,true,true,false);
    check(get(F::satellite_gain).selected=="auto"&&get(F::satellite_peer_gain).selected=="same"&&
          get(F::satellite_power).selected=="auto"&&get(F::satellite_margin).selected=="3",
          "unexpected RS-44 live station defaults");
    if(!panel.queue_live(armed_at,1,{},true)||!panel.live_transfer()||keyed())
        throw std::runtime_error("missing default RS-44 reservation "+panel.notice());
    const auto installed=*panel.live_transfer();
    check(installed.broadcast&&installed.power.automatic()&&installed.link.inputs.reserve_db==3.&&
          installed.min_margin_db>=3.&&
          installed.link.relay.uplink_station_loss_db>=3.&&installed.link.relay.downlink_station_loss_db>=3.&&
          !tx_radio->key_entered,"live booking omitted Auto station losses or consumed the reserve");
    panel.finish_transfer();
    check(panel.select(F::satellite_gain,"0")&&panel.queue_live(armed_at,1,{},true)&&panel.live_transfer(),
          "numeric zero lost an automatic vertical reservation");
    const auto& same=*panel.live_transfer();
    check(same.opening==installed.opening&&same.end_utc==installed.end_utc&&
          same.latest_end_utc==installed.latest_end_utc&&same.coverage_fraction==installed.coverage_fraction&&
          same.min_margin_db==installed.min_margin_db&&same.link.cn0_db_hz==installed.link.cn0_db_hz&&
          same.link.relay.uplink_station_loss_db==installed.link.relay.uplink_station_loss_db&&
          same.link.relay.downlink_station_loss_db==installed.link.relay.downlink_station_loss_db&&
          same.power==installed.power&&!keyed()&&!tx_radio->key_entered,
          "numeric zero changed the vertical pass, margin or station losses");
    panel.finish_transfer();
    const auto no_link=[&] {
        if(panel.queue_live(armed_at,1,{},true)||panel.pending()||keyed()||tx_radio->key_entered||
           panel.notice().find("No live pass fits")==std::string::npos)
            throw std::runtime_error("unusable RF path booked or misdiagnosed "+panel.notice());
    };
    check(panel.select(F::satellite_power,"0.000001"),"missing weak uplink setting");
    no_link();
    check(panel.select(F::satellite_power,"auto")&&panel.select(F::satellite_indoor_loss,"70"),
          "missing weak downlink setting");
    no_link();
    check(panel.select(F::satellite_indoor_loss,"0")&&panel.select(F::satellite_gain,"6"),
          "missing directional live timing reference");
    panel.select(F::satellite_margin,"8");
    check(panel.select(F::satellite_courtesy,"auto"),"Scheduled meter fixture could not select automatic courtesy");
    panel.poll(armed_at,true,true,false);
    check(panel.select(F::satellite_ptt,"civ"),"scheduled CI-V choice unavailable");
    const auto& rows=get(F::satellite_list).records;
    const auto range=rows.front().cells.at(2).text;
    check(range.starts_with("R "),"fixture needs a nominal coverage radius");
    const auto local_row=rows.front().cells.at(3).text;
    check(panel.queue_live(armed_at,2,{},true)&&panel.live_transfer()&&!keyed(),
          "missing unkeyed broadcast reservation without a selected destination");
    const auto broadcast=*panel.live_transfer();
    const auto audio=panel.tx_audio_offsets();
    check(broadcast.broadcast&&broadcast.coverage_fraction==.5&&!broadcast.receiver_margin_db&&
          broadcast.link.relay.uplink_station_loss_db==0.&&broadcast.link.relay.downlink_station_loss_db==0.&&
          broadcast.start_utc>armed_at+1200.,
          "missing independent broadcast quote before applying the receiver filter");
    panel.finish_transfer();
    // Place the receiver along the ground track. A scheduler that centers
    // on shared visibility would move this transfer by many UTC openings.
    const auto next=orbit.at(epoch+90.,{}).value();
    const Site tx{point->latitude_deg,point->longitude_deg},rx{next.latitude_deg,next.longitude_deg};
    const auto self=predict_passes(orbit,tx,armed_at,3600.);
    const auto shared=predict_common_passes(orbit,tx,rx,armed_at,3600.);
    check(self.size()==1&&shared.size()==1&&std::abs(self[0].peak_utc-shared[0].peak_utc)>20.&&
          shared[0].start_utc<broadcast.start_utc&&shared[0].end_utc>broadcast.latest_end_utc,
          "fixture needs a displaced common peak with full coverage of the original window");
    const auto same_broadcast=[&] {
        const auto* plan=panel.live_transfer();
        check(plan&&plan->broadcast&&plan->receiver_margin_db&&*plan->receiver_margin_db>=8.&&
              plan->index==broadcast.index&&plan->opening==broadcast.opening&&
              plan->start_utc==broadcast.start_utc&&plan->end_utc==broadcast.end_utc&&
              plan->latest_end_utc==broadcast.latest_end_utc&&plan->quiet==broadcast.quiet&&
              plan->coverage_fraction==broadcast.coverage_fraction&&
              plan->repeats==broadcast.repeats&&plan->min_margin_db==broadcast.min_margin_db&&
              plan->power==broadcast.power&&plan->link.effective_watts==broadcast.link.effective_watts&&
              plan->link.inputs.interruption==broadcast.link.inputs.interruption&&
              plan->link.plan.profile.tone_samples()==broadcast.link.plan.profile.tone_samples()&&
              plan->link.plan.profile.copies==broadcast.link.plan.profile.copies&&
              panel.tx_audio_offsets()==audio&&!keyed()&&!tx_radio->key_entered,
              "advisory receiver changed the broadcast, power, waveform or launch window");
    };
    const auto receiver=[&](double lat,double lon) {
        panel.edit_reception(F::satellite_rx_latitude,std::to_string(lat));
        panel.edit_reception(F::satellite_rx_longitude,std::to_string(lon));
        check(panel.activate(C::satellite_apply_rx),"failed to set live RX center");
    };
    receiver(-point->latitude_deg,std::remainder(point->longitude_deg+180.,360.));
    check(!panel.queue_live(armed_at,2,{},true)&&panel.notice().find("No shared pass")!=std::string::npos&&
          !panel.pending()&&!keyed(),"live schedule ignored the remote receiver");
    receiver(rx.latitude_deg,rx.longitude_deg);
    check(panel.queue_live(armed_at,2,{},true),"an advisory point blocked a suitable broadcast");
    same_broadcast();
    const double point_margin=*panel.live_transfer()->receiver_margin_db;
    panel.finish_transfer();
    check(panel.select(F::satellite_rx_radius,"5000"),"missing wide RX area");
    panel.poll(armed_at,true,true,false);
    // The duration is in the pass detail line. A separate activity rating follows it.
    check(rows.front().cells.at(2).text==range&&rows.front().cells.at(3).text.ends_with("10b no path"),
          "reception area altered the reference footprint or missed the duration diagnostic");
    check(!panel.queue_live(armed_at,2,{},true)&&!panel.pending()&&!keyed()&&
          panel.notice().find("No shared pass")!=std::string::npos,
          "live schedule ignored a reception area larger than the visible Earth cap");
    check(panel.select(F::satellite_rx_radius,"50"),"could not narrow live RX area");
    panel.poll(armed_at,true,true,false);
    check(rows.front().cells.at(3).text==local_row,"a rejected RX disk left a stale duration diagnostic");
    check(panel.queue_live(armed_at,2,{},true),"no automatic future live pass");
    same_broadcast();
    check(*panel.live_transfer()->receiver_margin_db<point_margin,
          "adding receiver radius failed to price the outer edge independently of the broadcast");
    check(!panel.select(F::satellite_rx_radius,"100")&&!panel.select(F::satellite_peer,"nearby")&&
          !panel.activate(C::satellite_pick_rx)&&!panel.activate(C::satellite_apply_rx),
          "scheduled live target changed without cancellation");
    // A publisher may replace the orbit after the panel opens, even
    // after its last render. These changes are below TLE resolution.
    const auto root=prediction_directory();
    auto publish=[&](int id,double increment,double utc) {
        const Orbit source(builtin_elements().at(id));
        // A GP publication can already carry sub-TLE precision. Compare
        // both sides of the test at the same rounded resolution.
        const auto rounded=Orbit(source.tle(id)).gp();
        auto gp=rounded;
        gp.eccentricity+=increment;
        auto updated=Orbit(gp).tle(id);
        check(Orbit(updated).gp()==rounded&&gp!=source.gp(),"refresh fixture lost its sub-TLE change");
        updated.precise=gp;
        Predictions event;
        event.elements.emplace(id,std::move(updated));
        const auto path=save_predictions(root,event,utc);
        const auto saved=load_latest(root).tracking_orbit(id);
        check(path.extension()==".tle"&&saved.epoch_utc()==source.epoch_utc()&&
              saved.gp().eccentricity==gp.eccentricity,"freshness fixture lost its same-epoch precision");
    };
    // Outside preflight the live watcher must recompute the SAME armed
    // payload without requiring a manual reload or another Transmit.
    publish(44909,1.e-8,armed_at);
    const auto started=std::chrono::steady_clock::now();
    const auto replanned=[&] {return panel.notice().find("recalculated")!=std::string::npos;};
    while(!replanned()&&std::chrono::steady_clock::now()-started<6s) {
        const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started);
        panel.poll(armed_at+elapsed.count(),true,true,false);
        check(panel.live_transfer()&&!keyed()&&!tx_radio->key_entered,
              "a fresh orbit dropped the reservation or caused an early transmission");
        if(!replanned())std::this_thread::sleep_for(100ms);
    }
    check(replanned()&&panel.live_transfer()->index==0&&panel.live_transfer()->payload_words==2,
          "a fresh same-epoch prediction did not replan the armed two-word RS-44 message");
    const auto* plan=panel.live_transfer();
    check(plan&&plan->quiet==5&&plan->link.plan.search.quiet_slots==5&&plan->start_utc>armed_at+1200&&!panel.ready(),"live transfer did not wait for future visibility");
    const double opening=plan->start_utc;
    const double expiry=plan->latest_end_utc;
    const auto& banner=get(F::satellite_tx_plan).text;
    const auto time_at_station=[&](double utc,bool date) {
        const auto label=station_time({point->latitude_deg,point->longitude_deg},utc,date);
        return label.substr(0,label.find(" (UTC"));
    };
    std::ostringstream duration;
    duration<<"duration "<<std::fixed<<std::setprecision(1)<<plan->end_utc-opening<<" s";
    check(expiry>plan->end_utc&&banner.starts_with("Live TX scheduled · RS-44")&&
          banner.find(time_at_station(opening,true))!=banner.npos&&banner.find(" · in ")!=banner.npos&&
          banner.find(duration.str())!=banner.npos&&banner.find(time_at_station(plan->end_utc,false))!=banner.npos,
          "missing station-local plan or train confused with launch slack");
    check(!panel.live_transfer_valid(opening-1)&&!panel.live_transfer_valid(expiry+1),
          "live pass accepted an early or expired launch");
    panel.poll(armed_at+7,true,true,false);
    check(get(F::satellite_status).text.find("50 mi radius")!=std::string::npos&&
          get(F::satellite_status).text.find("Broadcast · 50% area reference")!=std::string::npos&&
          get(F::satellite_status).text.find("Other · min margin")!=std::string::npos&&
          get(F::satellite_status).text.find("Word energy · lowest margin")!=std::string::npos&&
          get(F::satellite_status).text.find("Weakest sample ")!=std::string::npos&&
          get(F::satellite_status).text.find("Extra RX loss after reserve")!=std::string::npos&&
          get(F::satellite_status).text.find("Required carrier up to")!=std::string::npos&&
          get(F::satellite_status).text.find("TX loss room")!=std::string::npos&&
          get(F::satellite_status).text.find("TX Doppler")!=std::string::npos&&
          panel.tx_audio_offsets().size()>=2&&
          !get(F::satellite_rx_radius).enabled,"missing scheduled RX extent or edit lock");
    check(panel.channel().has_value()&&panel.effective_watts().has_value()&&!keyed()&&!tx_radio->key_entered,
          "waiting live pass did not configure unkeyed channel and power");
    panel.commit_link(panel.channel());
    auto wait_tuned=[&] {
        const auto deadline=std::chrono::steady_clock::now()+3s;
        while(std::chrono::steady_clock::now()<deadline) {
            if(panel.effective_watts()&&owner->power_ready(plan->index,*panel.effective_watts()))return;
            std::this_thread::sleep_for(5ms);
        }
        throw std::runtime_error("scheduled radio did not verify its tuned power");
    };
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    const Site local{point->latitude_deg,point->longitude_deg};
    const auto passes=predict_passes(orbit,local,armed_at,3600.);
    check(passes.size()==1&&passes.front().start_utc+40.<opening,"missing pre-launch receive interval");
    // Background observation can use the gap before the guarded 5-degree
    // Matrix window. The receiver still has geometric visibility here.
    const double survey_utc=passes.front().start_utc-60.;
    check(orbit.at(survey_utc,local)->elevation_deg>0.,"pre-window survey fixture is below the horizon");
    panel.poll(survey_utc,true,true,false);
    check(panel.maintaining()&&panel.live_transfer()==plan&&plan->start_utc==opening&&
          !panel.begin_transmit(1.)&&!keyed()&&!tx_radio->key_entered,
          "pre-window survey displaced the reservation or allowed early TX");
    panel.poll(passes.front().start_utc+10.,true,true,false);
    check(!panel.maintaining()&&panel.channel()==145969000.&&panel.live_transfer()==plan&&
          plan->start_utc==opening&&!panel.begin_transmit(1.)&&!keyed()&&!tx_radio->key_entered,
          "automatic first-word reception displaced the reservation or allowed early TX");
#endif
    panel.poll(opening-10,true,true,false);
    check(!panel.maintaining()&&panel.live_transfer()==plan&&panel.channel(),
          "survey occupied the radio during scheduled preflight");
    check(banner.find(" · in 10s · ")!=banner.npos,"countdown did not follow station clock");
    panel.commit_link(panel.channel());
    panel.poll(opening-9,true,true,false);
    wait_tuned();
    check(panel.live_transfer_valid(opening-9,false,true)&&
          !panel.live_transfer_valid(opening-9)&&!keyed()&&!tx_radio->key_entered,
          "unkeyed preparation changed the approved transmission opening");
    FakeRadio::Bytes prior_frequency;
    {
        std::lock_guard lock(tx_radio->mutex);
        prior_frequency=tx_radio->frequency[0];
    }
    panel.poll(opening+.3,true,true,false);
    check(banner.starts_with("Live TX plan")&&banner.find(" · in ")==banner.npos,
          "opened window still counting down");
    wait_tuned();
    {
        std::lock_guard lock(tx_radio->mutex);
        check(tx_radio->frequency[0]!=prior_frequency,"scheduled Doppler did not follow the pass");
    }
    check(panel.live_transfer_valid(opening+.3),"scheduled live pass rejected at opening");
    const auto& profile=plan->link.plan.profile;
    check(profile.satellite_channel==matrix::SatelliteChannel::scheduled(orbit.norad()),
          "scheduled live handoff lost its spacecraft identity");
    check(panel.effective_watts().has_value()&&panel.begin_transmit(*panel.effective_watts(),profile)&&!keyed(),
          "scheduled live handoff could not arm unkeyed radio");
    auto power=panel.transmit_power(false,true);
    check(power.ready&&power.ready({})&&keyed()&&power.heartbeat&&power.heartbeat(),
          "scheduled CI-V handoff did not key the verified radio");
    check(get(F::satellite_courtesy).selected=="auto","Scheduled meter fixture needs automatic courtesy");
    // Render on separate normal tracking ticks. A poll less than 200 ms
    // after the previous one intentionally keeps the existing text.
    panel.poll(opening+.6,true,true,true);
    const auto playback_line=[&] {
        const auto& status=get(F::satellite_status).text;
        const auto first=status.find("\nTX USB playback · ");
        check(first!=status.npos,"Post-key poll omitted the playback reference");
        return status.substr(first,status.find('\n',first+1)-first);
    };
    const auto running_reference=playback_line();
    panel.poll(opening+.9,true,true,true);
    check(keyed()&&power.heartbeat()&&playback_line()==running_reference,
          "Automatic-courtesy polling changed the observed playback reference or lost PTT");
    {
        std::lock_guard lock(tx_radio->mutex);
        check(tx_radio->split==1,"scheduled satellite did not configure split");
    }
    for(unsigned wait=0;wait<150&&!owner->meter_peaks().alc;++wait) {
        check(power.heartbeat(),"Scheduled meter evidence lost control");
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    check(owner->meter_peaks().alc==38,"Scheduled playback did not collect sparse meter evidence");
    power.finish();
    check(panel.end_transmit().empty()&&!keyed(),"scheduled handoff did not return to RX");
    panel.poll(opening+1.2,true,true,false);
    const auto completed=get(F::satellite_status).text;
    check(completed.find("Last TX")!=completed.npos&&completed.find("opening RF setting")!=completed.npos&&
          completed.find("RF POWER ")!=completed.npos&&completed.find("USB MOD 128/255")!=completed.npos&&
          completed.find("Fixture weak PCM")!=completed.npos&&completed.find("PO 0/255")!=completed.npos&&
          completed.find("RF watts unmeasured")!=completed.npos&&completed.find(running_reference)!=completed.npos,
          "Matrix did not retain observed TX settings and raw meter evidence");
    panel.finish_transfer("Scheduled test complete");
    check(!panel.pending()&&!panel.live_transfer()&&panel.tx_audio_offsets().empty()&&
          banner=="No TX scheduled","completed live pass remained armed");
    check(panel.select(F::satellite_peer,"nearby")&&get(F::satellite_rx_radius).selected=="0",
          "could not restore default live return geometry");
    const auto queued=expiry+30;
    publish(44909,2.e-8,queued);
    check(panel.queue_live(queued,1),"could not queue a second pass");
    const auto window=panel.live_transfer()->start_utc;
    panel.poll(window,true,true,false);
    publish(43803,1.e-8,window);
    check(panel.live_transfer_valid(window,true)&&!keyed(),
          "queue missed a fresh orbit or an unrelated publication displaced the reservation");
    publish(44909,3.e-8,window);
    check(!panel.live_transfer_valid(window,true)&&!keyed(),
          "final launch check accepted a new precise orbit sharing epoch and rounded TLE");
    panel.finish_transfer("Scheduled test cancelled");
    check(!panel.pending()&&!keyed(),"cancelled live pass remained armed");
    panel.stop();
    check(!keyed()&&tx_radio->split==0,"scheduled pass left radio keyed or split");
    panel.poll(window+1,true,true,false);
    check(get(F::satellite_status).text.find("PO 0/255")!=std::string::npos,
          "Releasing the radio erased the last Matrix TX evidence");
    tx_radio.reset();
}

void controlled_playback() {
    using namespace datapump;
    using namespace datapump::matrix;
    using namespace datapump::satellite;
    std::array<ui::FieldState,static_cast<std::size_t>(F::count)> fields{};
    auto get=[&](F f)->ui::FieldState& {return fields[static_cast<std::size_t>(f)];};
    tx_radio=std::make_shared<FakeRadio>();
    auto owner=std::make_shared<Monitor>([]{return std::make_unique<LocalRadio>(tx_radio);});
    gui::matrix_ui::SatellitePanel panel(fields,{.monitor=owner});
    get(F::matrix_source).selected="live";
    const auto elements=builtin_elements().at(44909);
    const Orbit orbit(elements.line1,elements.line2);
    const auto epoch=orbit.epoch_utc();
    const auto point=orbit.at(epoch,{});
    check(point.has_value(),"missing test geometry");
    panel.poll(epoch,true,true,false);
    get(F::satellite_latitude).text=std::to_string(point->latitude_deg);
    get(F::satellite_longitude).text=std::to_string(point->longitude_deg);
    get(F::satellite_serial).text="test-memory-radio";
    check(panel.activate(C::satellite_set_site),"test radio not selected");
    panel.select(F::satellite_target,"mode-0");
    panel.select(F::satellite_operation,"track");
    panel.poll(epoch+1,true,true,false);
    check(panel.channel().has_value(),"missing test channel");
    panel.commit_link(panel.channel());
    const auto wait_for_if=[&](double offset) {
        panel.poll(epoch+offset,true,true,false);
        const auto deadline=std::chrono::steady_clock::now()+3s;
        while(std::chrono::steady_clock::now()<deadline) {
            if(owner->tuned(0)&&receiving_if())return;
            std::this_thread::sleep_for(5ms);
        }
        throw std::runtime_error("controlled Matrix receiver failed to acquire IF · "+get(F::satellite_status).text);
    };
    wait_for_if(2.);
    check(panel.effective_watts()&&!panel.automatic_ptt(true)&&
          panel.begin_transmit(*panel.effective_watts())&&owner->power_ready(0,*panel.effective_watts())&&
          panel.transmit_power(true).ready&&!keyed()&&!tx_radio->key_entered,
          "unscheduled manual-PTT noise did not prepare an unkeyed AF split from IF");
    check(panel.end_transmit().empty(),"unkeyed noise did not release the split");
    check(panel.select(F::satellite_ptt,"civ")&&panel.effective_watts().has_value(),"CI-V choice unavailable");
    const Profile profile{.copies=1,.address_mode=AddressMode::ordinal,.waveform=Waveform::fast_62,
                          .satellite_channel=SatelliteChannel::scheduled(orbit.norad())};
    constexpr std::array<std::uint16_t,1> words{713};
    expected_playback_frames=profile.audio_samples(profile.block_samples());
    for(bool denied:{true,false}) {
        wait_for_if(denied?3.:4.);
        reject_open=denied;
        check(panel.begin_transmit(*panel.effective_watts())&&owner->power_ready(0,*panel.effective_watts())&&!keyed(),
              "arming from IF lacked a verified split or keyed radio prematurely");
        bool failed=false;
        try {
            transmit(profile,Crypto::temporary(),0,words,"fake-output",.22f,{}, {},{}, {},1.,0,{}, {},panel.transmit_power());
        } catch(const Error&) {failed=true;}
        check(failed==denied&&panel.end_transmit().empty()&&!keyed(),"playback completion or RX verification failed");
        check(tx_radio->key_entered==!denied&&(nonzero_blocks>0)==!denied,"failed open keyed or good playback emitted no PCM");
    }
    wait_for_if(5.);
    const std::string prior_handoff="Satellite control released · Radio state unknown, verify dials and split";
    datapump::gui::matrix_ui::SatellitePanelTestAccess::set_handoff_warning(panel,prior_handoff);
    check(panel.console_notice()==prior_handoff,
          "inactive panel hid the unresolved prior radio handoff warning");
    // Move the fixture clock across the descending 65–60° Matrix ramp
    // while a single CI-V transmit lease holds the VHF uplink.
    using Bytes=FakeRadio::Bytes;
    check(panel.effective_watts()==50.&&panel.begin_transmit(50.,profile),
          "high-elevation Auto did not prepare full VHF drive");
    auto drive=panel.transmit_power();
    check(drive.ready&&drive.ready({})&&drive.heartbeat&&drive.heartbeat()&&keyed()&&
          owner->rf_power_level()==255,"Auto ramp did not start with a keyed, verified 50 W split");
    const auto current_status=owner->status();
    const auto active_notice=panel.console_notice();
    check(!current_status.empty()&&
          active_notice.starts_with(current_status+" · Previous handoff · "+prior_handoff),
          "verified live TX was obscured by the prior handoff warning");
    Bytes rx_power;
    {
        std::lock_guard lock(tx_radio->mutex);
        rx_power=tx_radio->power[1];
        tx_radio->commands.clear();
    }
    const Site site{point->latitude_deg,point->longitude_deg};
    double offset=5.;
    for(double elevation:{62.5,50.}) {
        while(offset<300.&&orbit.at(epoch+offset,site).value().elevation_deg>elevation)offset+=.5;
        check(offset<300.,"fixture did not cross the Matrix ramp");
        panel.poll(epoch+offset,true,true,true,{},0,&profile);
        const auto watts=panel.effective_watts();
        check(watts&&(elevation>60.?*watts>35.&&*watts<50.:*watts==35.),
              "keyed Matrix Auto did not follow transmitter elevation");
        const auto raw=(unsigned(ic7100_power_percent(145969000.,*watts))*255+50)/100;
        const auto deadline=std::chrono::steady_clock::now()+2s;
        while(owner->rf_power_level()!=raw&&std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(5ms);
        check(owner->rf_power_level()==raw&&drive.heartbeat(),"keyed Auto readback or lease lost");
        std::lock_guard lock(tx_radio->mutex);
        const Bytes bcd{std::uint8_t(raw/100),std::uint8_t((raw/10%10)*16+raw%10)};
        check(tx_radio->keyed&&tx_radio->split==1&&tx_radio->power[0]==bcd&&tx_radio->power[1]==rx_power&&
              std::ranges::none_of(tx_radio->commands,[](const Bytes& c) {
                  return c[0]==0x07||(c[0]==0x0f&&c.size()>1)||(c[0]==0x1c&&c.size()>2);
              }),"Matrix ramp rekeyed, swapped VFOs or wrote the wrong split power register");
    }
    drive.finish();
    check(panel.end_transmit().empty()&&!keyed(),"Matrix ramp did not release PTT");
    check(panel.console_notice()==prior_handoff,
          "prior handoff warning disappeared after current verified TX ended");
    wait_for_if(offset+1.);
    {
        std::lock_guard lock(tx_radio->mutex);
        tx_radio->muted_usb_mod=true;
    }
    check(!panel.begin_transmit(*panel.effective_watts())&&!keyed()&&!panel.radio_transmission(),
          "IF handoff relied on the prior AF readback after USB MOD was muted");
    panel.stop();
    check(!keyed()&&!tx_radio->if_output&&tx_radio->split==0,"direct handoff left TX, IF or split active");
    tx_radio.reset();
}
}
#include "matrix_rs44_tx.hpp"
int main(int argc,char** argv) {
    try {
        // Avoid reading an operator's saved prediction files during the test.
        const auto root=(std::filesystem::temp_directory_path()/
            ("datapump-test-satellite-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))).string();
        check(std::filesystem::create_directory(root),"could not isolate live schedule test files");
        struct Cleanup {
            std::filesystem::path root;
            ~Cleanup(){std::error_code ignored;std::filesystem::remove_all(root,ignored);}
        } cleanup{root};
#ifdef _WIN32
        check(_putenv_s("LOCALAPPDATA",root.c_str())==0,"cannot set test data root");
#elif defined(__APPLE__)
        check(setenv("HOME",root.c_str(),1)==0,"cannot set test data root");
#else
        check(setenv("XDG_DATA_HOME",root.c_str(),1)==0,"cannot set test data root");
#endif
        const auto local=datapump::satellite::prediction_directory().lexically_relative(root);
        check(!local.empty()&&*local.begin()!="..","test predictions are outside the isolated root");
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        if(argc==2&&std::string_view(argv[1])=="--rs44-archive") {
            rs44_archived_transmit();
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--fm") {
            for(const auto i:{9u,10u,11u}) {
                check(datapump::satellite::catalog()[i].matrix_fm(),"Missing FM fixture");
                one_click_live_message(ClickStart::connecting,i);
            }
            std::cout<<"FM repeater USB routing and one-click playback passed\n";
            return 0;
        }
#else
        (void)argc;(void)argv;
#endif
        datapump::gui::matrix_ui::Controller controller([]{return true;});
        controller.selected(true);
        // Manual must be selected before any satellite operation is enabled.
        controller.select(F::satellite_rig,"manual");
        check(controller.field(F::satellite_rig).selected=="manual","manual control unavailable");
        controller.edit(F::satellite_latitude,"40");
        controller.edit(F::satellite_longitude,"-90");
        controller.edit(F::satellite_altitude,"0");
        controller.activate(C::satellite_set_site);
        controller.select(F::satellite_target,"mode-0");
        controller.activate(C::satellite_listen);
        check(controller.field(F::satellite_operation).selected=="listen","listen button did not start survey");
        wait_for(controller,[]{return active.load()==1;},"passive capture did not start");
        wait_for(controller,[&] {
            const auto& rows=controller.field(F::satellite_list).records;
            return !rows.empty()&&!rows.front().cells.empty()&&
                rows.front().cells.front().text=="+"&&rows.front().cells.front().tone==ui::TextTone::caution;
        },"synthetic tone did not produce yellow power evidence");
        {
            using namespace datapump::gui;
            constexpr auto waterfall=ui::Bitmap::matrix_waterfall;
            check(controller.bitmap_title(waterfall)=="Passive survey waterfall","wrong survey display");
            BitmapImage image(314,96,PixelFormat::gray8);
            controller.bitmap(waterfall).paint(full_bitmap_request(314,96),
                [&](unsigned x,unsigned y,PixelBlock block){image.blit(x,y,block);});
            // 1550 Hz is bin 198, offset 159 from the first displayed bin.
            check(image.pixels()[159]>200&&image.pixels()[159]>image.pixels()[120]+80,
                  "passive waterfall missed the current 1550 Hz tone");
        }
        check(opens==1&&unexpected_capture==0&&output_attempts==0,"unexpected audio ownership");
        controller.select(F::satellite_operation,"beacon");
        check(controller.field(F::satellite_operation).selected=="beacon"&&active==1&&opens==1,
              "switching between passive modes reopened audio");
        controller.select(F::matrix_source,"simulation");
        wait_for(controller,[&]{return active==0&&!controller.using_device();},"simulation retained capture");
        check(controller.field(F::satellite_operation).selected=="preview"&&
              controller.field(F::satellite_list).records.front().cells.front().text=="X",
              "live tuning or evidence persisted in simulation");
        controller.activate(C::satellite_listen);
        check(controller.bitmap_title(ui::Bitmap::matrix_waterfall)=="Simulated survey waterfall"&&
              opens==1&&active==0&&output_attempts==0,"simulated listening accessed hardware");
        controller.activate(C::satellite_listen);
        check(controller.field(F::satellite_operation).selected=="preview","listen button did not stop");
        controller.select(F::satellite_list,"mode-0");
        const auto& rows=controller.field(F::satellite_list).records;
        check(!rows.empty()&&rows.front().cells.size()>1&&
              rows.front().cells[1].text.find("OFF")!=std::string::npos,"mode did not disable");
        controller.select(F::satellite_operation,"preview");
        controller.selected(false);
        wait_for(controller,[&]{return !controller.using_device()&&active==0;},"deselection retained audio");
        controller.close();
        check(controller.ready_to_close()&&active==0&&output_attempts==0&&unexpected_capture==0,
              "passive survey did not close cleanly");
        controlled_playback();
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        matrix_pass_shoulders();
        receding_live_receiver(true);
        receding_live_receiver(false);
        one_click_live_message(ClickStart::moving);
        one_click_live_message(ClickStart::connecting);
        one_click_live_message(ClickStart::listening);
        one_click_live_message(ClickStart::tracking);
        one_click_live_message(ClickStart::failed_open);
#endif
        // This last fixture publishes incremental orbits in the test root.
        scheduled_live_panel();
        std::cout<<"Satellite passive and controlled playback integration passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
