#include "../src/gui/matrix/controller.hpp"
#include "../src/gui/launch_command.hpp"
#include "../src/gui/matrix/satellite_calibration.hpp"
#include "datapump/audio.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/utc_timing.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using namespace std::chrono_literals;
namespace matrix = datapump::matrix;
namespace ui = datapump::gui::ui;
using F = ui::Field;
using C = ui::Command;

std::atomic<unsigned> capture_opens{}, capture_active{}, output_attempts{};
using Channels = datapump::audio::ChannelMode;
std::atomic<Channels> input_channels{}, observed_output_channels{};
std::atomic<bool> paired_input{}, paired_output{}, wide_input{};
std::atomic<double> initial_energy{},output_epoch{};
std::atomic<bool> capture_overlap{}, fail_output{}, output_open{}, test_survey{}, hold_capture_end{};
bool finish_output{}, feed_peer{}, fail_capture{},hold_after_drain{},drain_reached{};
std::mutex fixture_mutex;
std::condition_variable_any fixture_changed;
std::optional<matrix::AudioWaveform> peer_wave;
matrix::UtcTime capture_start;
std::size_t peer_offset = 0, capture_length = 0;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class Predicate>
void wait_for(datapump::gui::matrix_ui::Controller& controller, Predicate predicate,
              const char* message, std::chrono::seconds timeout = 25s) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        controller.poll();
        if (predicate()) return;
        std::this_thread::sleep_for(2ms);
    }
    throw std::runtime_error(std::string(message)+" · "+controller.field(F::matrix_status).text+
        " · "+controller.transmit_disabled_reason(C::matrix_transmit));
}
void calibration_binding() {
    using namespace datapump::gui::matrix_ui;
    const SatelliteCalibration measured{"mode/144/1/local-usb","output-1","0","4",.45};
    SatelliteCalibrationBinding binding;
    require(!binding.matches(measured),"new calibration was implicitly confirmed");
    binding.confirm(true,measured,measured);
    require(binding.matches(measured),"verified unchanged setting could not confirm measured PEP");
    for(int field=0;field<5;++field) {
        auto changed=measured;
        if(field==0)changed.context="mode/430/1/another-usb";
        if(field==1)changed.audio_device="output-2";
        if(field==2)changed.gain="3";
        if(field==3)changed.power_limit="1";
        if(field==4)changed.pep_watts=.5;
        require(!binding.matches(changed),"calibration transferred across a changed RF or audio setting");
        binding.confirm(true,measured,changed);
        require(!binding.matches(changed)&&!binding.matches(measured),"Apply silently rebound changed calibration");
        binding.confirm(true,measured,measured);
    }
    binding.confirm(false,measured,measured);
    require(!binding.matches(measured),"invalid station Apply confirmed unrelated calibration");
    binding.confirm(true,{},measured);
    require(!binding.matches(measured),"unverified RF power was affirmed");
}
void device_ownership() {
    const auto key=datapump::Crypto::amateur();
    const auto before=capture_opens.load();
    datapump::gui::matrix_ui::Controller pending([]{return false;},[key]{return key;});
    require(!pending.using_device(),"Idle Matrix controller reserved physical audio");
    pending.selected(true);
    require(pending.using_device(),"Pending Matrix live input did not reserve physical audio");
    pending.activate(C::matrix_run_acoustic_suite);
    require(pending.active()&&!pending.using_device(),"Matrix simulation suite retained an idle live audio reservation");
    pending.activate(C::matrix_cancel_suite);
    pending.select(F::matrix_source,"simulation");
    require(!pending.using_device(),"Idle Matrix simulation reserved physical audio");
    pending.toggle(F::matrix_gpu,false);
    pending.select(F::matrix_link_preset,"acoustic");
    pending.edit(F::matrix_message_text,"e");
    require(pending.enabled(C::matrix_start),"Matrix ownership simulation fixture is unavailable");
    pending.activate(C::matrix_start);
    require(pending.active()&&!pending.using_device(),"Running Matrix simulation reserved physical audio");
    pending.close();
    require(pending.ready_to_close()&&!pending.using_device()&&capture_opens==before,
        "Matrix simulation ownership fixture opened or retained physical audio");
}
void station_hops() {
    using namespace datapump::gui;
    matrix_ui::Controller session([]{return false;},{},true);
    session.selected(true);
    const auto command=[&] {return launch_command::parse_matrix_link(session.field(F::matrix_link_command).text);};
    require(session.field(F::transceiver_fhss_lower).text=="0"&&
            session.field(F::transceiver_fhss_upper).text=="Auto"&&!command().fhss_lower,
            "Unedited hop limits must preserve old declarations");
    session.edit(F::transceiver_fhss_lower,"250");
    session.select(F::matrix_fhss,"fake-eu");
    const auto saved=command();
    require(saved.fhss=="fake-eu"&&saved.fhss_lower=="250"&&saved.fhss_upper=="Auto",
            "Explicit offsets not saved with the Matrix hop plan");
    session.set_radio_audio({},true);
    require(!session.enabled(C::matrix_start)&&!session.enabled(C::matrix_preview)&&
            session.field(F::matrix_link_plan).text.find("waiting for satellite")!=std::string::npos,
            "Unresolved satellite tuning admitted a terrestrial address");
    session.select(F::matrix_fhss,"fake-fcc");
    session.edit(F::transceiver_fhss_upper,"520000");
    require(!session.field(F::transceiver_fhss_lower).enabled&&!session.field(F::matrix_fhss).enabled&&
            session.field(F::matrix_fhss).selected=="off"&&!session.enabled(C::matrix_fhss_apply)&&command()==saved,
            "Legacy satellite control did not suspend Matrix FHSS");
    session.set_radio_audio({},false);
    require(session.field(F::matrix_fhss).selected=="fake-eu"&&session.field(F::transceiver_fhss_lower).enabled&&
            session.field(F::transceiver_fhss_upper).text=="Auto","Terrestrial hop settings not restored");
    session.satellite_page(true);
    require(!session.field(F::matrix_fhss).enabled&&!session.field(F::transceiver_fhss_upper).enabled&&
            !session.enabled(C::matrix_fhss_apply),"Matrix Satellite did not suspend FHSS");
    session.satellite_page(false);
    require(command()==saved&&session.field(F::matrix_fhss).selected=="fake-eu",
            "Matrix Satellite lost terrestrial hop settings");
    session.close();
}
}

namespace datapump::audio {
void playback(std::uint32_t rate, const std::string& device, const PlaybackCallback& next,
              std::stop_token stop, StreamFormatCallback on_format, double, ChannelMode channels) {
    observed_output_channels=channels;
    paired_output=device=="paired-pcm";
    ++output_attempts;
    if (fail_output.load()) throw std::runtime_error("fixture output unavailable");
    StreamFormat format;
    format.logical_rate = format.hardware_rate = rate;
    format.usable_passband_hz = rate / 2.;
    detail::UtcPlaybackScope utc_scope(true);
    if (on_format) on_format(format);
    std::array<float, 4096> samples{};
    const auto frames=next(samples);
    if (!frames) return;
    double energy=0;
    for(std::size_t i=0;i<frames;++i)energy+=double(samples[i])*samples[i];
    initial_energy=energy;
    output_epoch=static_cast<double>(detail::utc_playback_epoch.value_or(0.));
    output_open = true;
    fixture_changed.notify_all();
    // Keep the output owner open while the independent input stream delivers
    // the peer's word. Cancellation must release this owner.
    std::unique_lock lock(fixture_mutex);
    const bool finish = fixture_changed.wait(lock, stop, [] { return finish_output; });
    lock.unlock();
    if (finish) {
        while (!stop.stop_requested() && next(samples)) {}
        lock.lock();
        bool cancelled_drain=false;
        if(hold_after_drain) {
            drain_reached=true;
            fixture_changed.notify_all();
            const bool released=fixture_changed.wait(lock,stop,[] { return !hold_after_drain; });
            cancelled_drain=!released&&stop.stop_requested();
        }
        lock.unlock();
        output_open=false;
        if(cancelled_drain)throw std::runtime_error("fixture drain cancelled after full source production");
    }
    output_open = false;
}
void playback(std::uint32_t rate, const std::string& device, const PlaybackCallback& source,
              std::stop_token stop, StreamFormatCallback format, ChannelMode channels, Options) {
    playback(rate, device, source, stop, std::move(format), 1.0, channels);
}
void capture(std::uint32_t rate, const std::string& device, const CaptureCallback& chunk,
             std::stop_token stop, StreamFormatCallback on_format, Options options) {
    input_channels=options.capture_channels;
    wide_input=options.resampling_band==ResamplingBand::wide_audio;
    paired_input=device=="paired-pcm"&&options.exclusive;
    ++capture_opens;
    if (capture_active.fetch_add(1)) capture_overlap = true;
    struct CloseCapture { ~CloseCapture() { --capture_active; } } close_capture;
    if (test_survey && rate==48000 && options.capture_rate_mode==CaptureRateMode::native && !options.capture_timing) {
        StreamFormat info;
        info.logical_rate=info.hardware_rate=rate;
        if(on_format)on_format(info);
        std::array<float,512> silence{};
        chunk(silence);
        std::unique_lock lock(fixture_mutex);
        fixture_changed.wait(lock,stop,[]{return false;});
        return;
    }
    if (rate != 48000 || !options.capture_timing)
        throw std::runtime_error("fixture needs timestamped 48 kHz capture");
    StreamFormat format;
    format.logical_rate = format.hardware_rate = rate;
    format.usable_passband_hz = rate / 2.;
    format.capture_callback_may_block = true;
    if (on_format) on_format(format);
    {
        std::unique_lock lock(fixture_mutex);
        fixture_changed.wait(lock, stop, [] { return feed_peer || fail_capture; });
        if (fail_capture) throw std::runtime_error("fixture input disconnected");
        if(stop.stop_requested()&&hold_capture_end)
            fixture_changed.wait_for(lock,2s,[]{return !hold_capture_end;});
    }
    std::array<float, 2048> storage{};
    std::mt19937 random(846117);
    std::normal_distribution<float> noise(0.f, .015f);
    std::size_t cursor = 0;
    while (!stop.stop_requested() && cursor < capture_length) {
        const auto count = std::min(storage.size(), capture_length - cursor);
        auto samples = std::span(storage).first(count);
        std::fill(samples.begin(), samples.end(), 0.f);
        const auto first = std::max(cursor, peer_offset);
        const auto last = std::min(cursor + count, peer_offset + peer_wave->size_samples());
        if (first < last) {
            auto part = samples.subspan(first - cursor, last - first);
            if (peer_wave->render(part, first - peer_offset) != part.size())
                throw std::runtime_error("fixture short render");
        }
        for (auto& sample : samples) sample += noise(random);
        const auto seconds = std::chrono::duration<long double>(capture_start.time_since_epoch()).count() +
                             static_cast<long double>(cursor) / rate;
        options.capture_timing({seconds, .0005, 1. / rate, TimingQuality::bounded});
        if(options.capture_monitor)options.capture_monitor(samples,rate);
        if (!chunk(samples)) return;
        cursor += count;
    }
    std::unique_lock lock(fixture_mutex);
    fixture_changed.wait(lock, stop, [] { return false; });
}
}

namespace {
void borrowed_if() {
    using namespace datapump;
    const auto key=Crypto::amateur();
    gui::matrix_ui::Controller session([]{return true;},[key]{return key;});
    session.toggle(F::matrix_gpu,false);
    session.select(F::matrix_link_preset,"acoustic");
    session.set_radio_audio("paired-pcm",false);
    session.selected(true);
    const auto output=output_attempts.load();
    wait_for(session,[&]{return session.listening()&&paired_input&&!wide_input;},
             "Shared fixed-dial Console did not start on AF");
    unsigned bindings=0;
    session.set_console_if_source([&]()->audio::ReceiveTuning {
        ++bindings;
        return [](double t){return audio::TuningSegment{-2800.,0.,t+.5,1,0,true};};
    });
    const auto before=capture_opens.load();
    session.set_radio_audio("paired-pcm",false,true,14076800);
    wait_for(session,[&]{return session.listening()&&capture_opens>before&&wide_input;},
             "IF did not replace AF on the same paired PCM");
    require(bindings==1&&paired_input&&input_channels==Channels::left_mono,
            "IF capture lost the acknowledged dial or USB routing");
    std::uint64_t connection_epoch=1;
    session.set_radio_audio("paired-pcm",true,true,435641000,connection_epoch,44909);
    wait_for(session,[&]{return session.listening()&&bindings==2&&wide_input;},
             "Borrowing the tracked IF did not replace the fixed dial model");
    require(session.field(F::matrix_link_plan).text.find("RS-44/console")!=std::string::npos,
            "Tracked Console receiver retained a terrestrial address");
    const auto tracked=capture_opens.load();
    for(unsigned i=1;i<=10;++i) {
        session.set_radio_audio("paired-pcm",true,true,435641000+10*i,connection_epoch,44909);
        session.poll();
    }
    require(session.listening()&&bindings==2&&capture_opens==tracked,
            "Doppler updates restarted the IF receiver");
    // A serial disconnect/reconnect may complete between GUI polls, leaving
    // the paired PCM and acknowledged dial identical. The connection epoch
    // must still restart Matrix so it reacquires a callback for the new
    // acknowledged radio session instead of retaining an expired callback.
    ++connection_epoch;
    session.set_radio_audio("paired-pcm",true,true,435641100,connection_epoch,44909);
    wait_for(session,[&]{return session.listening()&&bindings==3&&capture_opens>tracked;},
             "Same-dial radio reconnect did not reacquire the borrowed IF callback");
    const auto reconnected=capture_opens.load();
    for(unsigned i=1;i<=10;++i) {
        session.set_radio_audio("paired-pcm",true,true,435641100+10*i,connection_epoch,44909);
        session.poll();
    }
    require(session.listening()&&bindings==3&&capture_opens==reconnected,
            "Post-reconnect Doppler updates restarted the IF receiver");
    // Keep the endpoint, generation and dial identical. Changing only
    // the spacecraft must discard the old keyed history.
    session.set_radio_audio("paired-pcm",true,true,435641200,connection_epoch,43803);
    wait_for(session,[&]{return session.listening()&&bindings==4&&capture_opens>reconnected&&wide_input;},
             "Switching satellites on the same IF route kept the previous receiver");
    require(session.field(F::matrix_link_plan).text.find("JO-97/console")!=std::string::npos,
            "Same-dial handoff kept the previous spacecraft address");
    const auto switched=capture_opens.load();
    session.set_radio_audio("paired-pcm",false);
    wait_for(session,[&]{return session.listening()&&capture_opens>switched&&!wide_input;},
             "Returning to AF kept the old IF owner");
    require(session.field(F::matrix_link_plan).text.find("Hz grid")!=std::string::npos,
            "Leaving satellite tuning did not restore terrestrial channel addressing");
    require(bindings==4&&output_attempts==output&&!capture_overlap,
            "An RX path change started playback or overlapped captures");
    session.close();
}
void borrowed_audio() {
    const auto key=datapump::Crypto::amateur();
    const auto before=capture_opens.load();
    matrix::ReceiveCalibration correction{2.,2000.};
    bool supported=true;
    datapump::gui::matrix_ui::Controller session([]{return true;},[key]{return key;});
    session.selected(true);
    session.toggle(F::matrix_gpu,false);
    session.select(F::matrix_link_preset,"acoustic");
    session.set_station_channels("right");
    session.set_devices({{"console-pcm","Console audio"}});
    session.select(F::matrix_device,"console-pcm");
    session.set_devices({});
    require(session.field(F::matrix_device).selected=="console-pcm",
            "Missing manual device fell back to the system input");
    require(session.manual_input("console-pcm","right")&&!session.manual_input("console-pcm","left")&&
            !session.manual_input("default","right"),"Manual calibration ignored capture device or channel");
    // The positive translation moves the required raw band below 175 Hz.
    // It must reach the manual listener, never the exclusive one.
    session.set_manual_receive_calibration([&](auto,auto,auto,matrix::ReceiveCalibration& next){
        next=correction;return supported;
    });
    session.set_radio_audio("",true,true,0,0,44909);
    session.poll();
    require(session.using_device()&&session.radio_audio()==""&&capture_opens==before&&
            !session.enabled(C::matrix_transmit_noise),"Unpaired external controller fell back to host audio");
    session.set_radio_audio("paired-pcm",true,false,0,0,44909);
    wait_for(session,[&]{return session.listening();},"Paired Console input did not start");
    require(paired_input&&input_channels==Channels::left_mono,"Console did not use exclusive paired radio input");
    session.edit(F::matrix_message_text,"e");
    const auto attempts=output_attempts.load();
    session.activate(C::matrix_transmit);
    session.activate(C::matrix_transmit_noise);
    require(!session.enabled(C::matrix_transmit)&&!session.enabled(C::matrix_transmit_noise)&&
            !session.transmitting()&&output_attempts==attempts&&session.listening()&&
            session.field(F::matrix_console_status).text.find("USB TX unavailable")!=std::string::npos,
            "Microphone or RX-only mode allowed Matrix audio out or lost its listener");
    require(session.transmit_disabled_reason(C::matrix_run_operation).find("receive-only")!=std::string::npos,
            "Matrix did not explain receive-only USB audio");
    session.select(F::matrix_source,"duplex");
    session.set_radio_audio("paired-pcm",true,true,0,0,44909);
    session.activate(C::matrix_transmit_noise);
    wait_for(session,[&]{return output_open.load();},"Paired Console output did not start");
    require(session.enabled(C::matrix_transmit_noise)&&session.transmit_disabled_reason(C::matrix_transmit_noise).empty()&&
            !session.transmit_disabled_reason(C::matrix_transmit).empty(),
            "A transmission in progress blocked Stop noise or failed to explain the busy transmitter");
    require(paired_output&&observed_output_channels==Channels::stereo,"Console did not route both paired outputs");
    session.set_radio_audio("paired-pcm",true,true,0,0,44909);
    session.poll();
    require(output_open&&session.listening()&&capture_opens==before+1,"Unchanged route disturbed duplex audio");
    session.set_radio_audio("paired-pcm",true,false,0,0,44909);
    wait_for(session,[&]{return !session.transmitting()&&!output_open;},"RX-only transition retained output");
    require(session.listening()&&capture_opens==before+1,"Revoking playback interrupted duplex input");
    session.set_radio_audio("paired-pcm",true,true,0,0,44909);
    wait_for(session,[&]{return session.enabled(C::matrix_transmit_noise);},"Paired output did not become available");
    session.activate(C::matrix_transmit_noise);
    wait_for(session,[&]{return output_open.load();},"Paired output did not restart");
    session.set_radio_audio("",true,true,0,0,44909);
    wait_for(session,[&]{return !session.transmitting()&&!output_open&&!capture_active;},
             "Disconnection did not release the old endpoint");
    require(capture_opens==before+1,"Missing radio silently reopened the host microphone");
    session.set_devices({{"console-pcm","Console audio"}});
    session.set_radio_audio({},false);
    wait_for(session,[&]{return session.field(F::matrix_status).text.find("cannot pass both Matrix band edges")!=
        std::string::npos;},"Manual Console listener did not receive the correction");
    correction={};
    wait_for(session,[&]{return session.listening();},"Manual audio did not resume");
    require(!paired_input&&input_channels==Channels::right_mono,"Manual channel selection was not restored");
    const auto resumed=capture_opens.load();
    correction={2.,-3.};
    wait_for(session,[&]{return session.listening()&&capture_opens>resumed;},"Changed correction did not reopen input");
    session.poll();
    require(session.listening()&&capture_opens==resumed+1,"Unchanged correction interrupted the live receiver");
    supported=false;
    wait_for(session,[&]{return !capture_active&&session.field(F::matrix_status).text.find("reception paused")!=
        std::string::npos;},"Obsolete narrow link retained live capture");
    supported=true;
    wait_for(session,[&]{return session.listening();},"A compatible radio could not resume live capture");
    session.close();
}
void scheduled_playback() {
    // Use a moving test site under RS-44. The injected pass clock runs
    // 36 s behind UTC while arming. DATA uses the real UTC reservation
    // machinery and fake audio only, with no special scheduling bypass.
    using datapump::gui::matrix_ui::Controller;
    const auto now=[] {return std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();};
    double wall=now()-36.;
    const auto tle=datapump::satellite::builtin_elements().at(44909);
    const auto point=datapump::satellite::Orbit(tle.line1,tle.line2).at(wall+14.,{});
    require(point.has_value(),"No pass geometry for scheduled playback");
    const auto before=output_attempts.load();
    Controller session([]{return true;},[]{return datapump::Crypto::amateur();},false,{},[&]{return wall;});
    session.selected(true);
    session.select(F::satellite_rig,"manual");
    require(session.field(F::satellite_rig).selected=="manual","Scheduled fixture requires fake audio only");
    session.satellite_page(true);
    session.toggle(F::matrix_gpu,false);
    session.edit(F::satellite_latitude,std::to_string(point->latitude_deg));
    session.edit(F::satellite_longitude,std::to_string(point->longitude_deg));
    session.activate(C::satellite_set_site);
    session.select(F::satellite_target,"mode-0");
    session.select(F::satellite_gain,"18");
    session.select(F::satellite_margin,"8");
    session.edit(F::matrix_message_text,"e");
    require(session.field(F::satellite_operation).selected=="track"&&!session.transmitting()&&
            output_attempts==before,"Satellite entry did not start unarmed Matrix tracking");
    session.select(F::satellite_operation,"listen");
    require(!session.enabled(C::satellite_schedule),"Listen only offered a scheduled transmission");
    require(session.transmit_disabled_reason(C::satellite_schedule).find("Track Matrix")!=std::string::npos,
            "Listen only did not explain how to enable scheduled transmission");
    session.select(F::satellite_operation,"track");
    const auto report=[&] {return session.field(F::matrix_status).text+" / "+
        session.field(F::satellite_status).text;};
    const auto check=[&](bool condition,const char* failure) {
        if(!condition)throw std::runtime_error(std::string(failure)+" · "+report());
    };
    session.select(F::satellite_orbit,"geo");
    session.select(F::satellite_target,"mode-2");
    session.select(F::satellite_bands,"microwave");
    check(!session.enabled(C::satellite_schedule),"GEO offered a future reservation");
    check(session.transmit_disabled_reason(C::satellite_schedule).find("GEO")!=std::string::npos,
          "GEO did not explain its scheduling restriction");
    session.activate(C::satellite_schedule);
    check(!session.enabled(C::matrix_cancel)&&output_attempts==before,"GEO armed deferred TX");
    session.select(F::satellite_orbit,"leo");
    session.select(F::satellite_bands,"amateur");
    check(session.field(F::satellite_target).selected=="mode-0","GEO lost the LEO target");
    const auto arm=[&] {
        check(session.enabled(C::satellite_schedule),"Live scheduling unavailable");
        check(session.transmit_disabled_reason(C::satellite_schedule).empty(),"Allowed scheduling retained a stale reason");
        session.activate(C::satellite_schedule);
        check(session.transmit_disabled_reason(C::matrix_transmit).find("scheduled")!=std::string::npos,
              "A pending satellite pass did not explain its transmitter reservation");
        session.select(F::satellite_orbit,"geo");
        check(session.field(F::satellite_orbit).selected=="leo","queued message changed orbit");
        check(session.station_armed()&&session.enabled(C::matrix_cancel)&&!session.enabled(C::satellite_schedule)&&
              !session.enabled(C::matrix_transmit)&&!session.enabled(C::matrix_transmit_noise)&&
              report().find("Live TX scheduled")!=std::string::npos&&
              session.field(F::satellite_tx_plan).text.starts_with("Live TX scheduled")&&
              !session.satellite_owns(F::satellite_tx_plan),"Live pass was not armed or visible");
    };
    arm();
    session.edit(F::matrix_message_text,"other draft");
    session.select(F::matrix_source,"simulation");
    session.activate(C::matrix_transmit);
    session.activate(C::matrix_transmit_noise);
    check(!session.transmitting()&&session.field(F::matrix_message_text).text=="e"&&
          session.field(F::matrix_source).selected=="live","Armed payload or mode changed");
    session.activate(C::matrix_cancel);
    check(!session.station_armed()&&!session.enabled(C::matrix_cancel)&&session.field(F::satellite_tx_plan).text.starts_with("No TX scheduled"),
          "Pass cancellation left the schedule armed");
    arm();
    session.satellite_page(false);
    check(!session.enabled(C::satellite_schedule)&&!session.transmitting(),"Console kept scheduled authorization");
    session.satellite_page(true);
    session.select(F::satellite_operation,"track");
    arm();
    wall-=3.;
    session.poll(true);
    check(!session.enabled(C::matrix_cancel)&&!session.transmitting(),"Backward clock jump kept schedule");
    arm();
    wall+=600.;
    session.poll(true);
    check(!session.enabled(C::matrix_cancel)&&!session.transmitting(),"Missed pass attempted a catch-up");
    wall=now()-36.;
    arm();
    const auto wait=[&](auto predicate,const char* failure) {
        const auto until=std::chrono::steady_clock::now()+6s;
        do {
            session.poll(true);
            if(predicate())return;
            std::this_thread::sleep_for(5ms);
        } while(std::chrono::steady_clock::now()<until);
        check(false,failure);
    };
    wait([&]{return session.listening();},"No RX while waiting for the pass");
    // Check the idle wait before the 10 s preparation interval. Inside
    // that interval the half-duplex handoff reserves output while unkeyed.
    wall+=18.;
    session.poll(true);
    check(session.field(F::matrix_operation_status).text.find("manual PTT")!=std::string::npos,
          "Scheduled TX hid manual keying");
    check(output_attempts==before&&!session.transmitting(),"Early playback during pass wait");
    wall+=11.;
    session.poll(true);
    check(session.field(F::matrix_operation_status).text.find("manual PTT")!=std::string::npos&&
          output_attempts==before&&!output_open,"Preflight hid manual PTT or played early");
    wall+=4.5; // Include the UTC opening-grid alignment, still within the launch guard.
    fail_output=true;
    wait([&]{return output_attempts>before&&!session.transmitting()&&session.listening();},
         "Scheduled audio failure did not release back to RX");
    fail_output=false;
    session.poll(true);
    check(output_attempts==before+1&&session.enabled(C::satellite_schedule)&&
          report().find("fixture output unavailable")!=std::string::npos,"Failed playback retried or lost its error");

    wall=now()-36.;
    arm();
    wait([&]{return session.listening();},"No RX after rescheduling");
    hold_capture_end=true;
    wall+=29.;
    session.poll(true);
    // A timely launch can take over five simulated seconds to drain
    // capture. Stay within the original 15 s reservation in that case.
    wall+=4.5;
    session.poll(true);
    wall+=4.;
    session.poll(true);
    hold_capture_end=false;
    fixture_changed.notify_all();
    wait([&]{return output_open.load();},"Scheduled message did not reach live PCM");
    check(output_attempts==before+2&&initial_energy>0&&!capture_active,"Bad scheduled half-duplex handoff");
    {
        std::lock_guard lock(fixture_mutex);
        finish_output=true;
    }
    fixture_changed.notify_all();
    wait([&]{return !session.transmitting()&&session.listening();},"Scheduled TX did not release back to RX");
    wall+=2.;
    session.poll(true);
    check(output_attempts==before+2,"Successful live pass retried playback");
    check(report().find("Scheduled TX playback complete")!=std::string::npos,
          "Live pass lost playback outcome");
    // Successful playback consumes the draft. A new contact needs a new
    // message, even though the radio is already listening again.
    check(!session.station_armed()&&!session.enabled(C::satellite_schedule)&&
          session.field(F::matrix_message_text).text.empty()&&
          !session.field(F::satellite_queued_message).visible,
          "Successful live pass left its sent message available for rescheduling");
    session.edit(F::matrix_message_text,"e");
    check(session.enabled(C::satellite_schedule),"A fresh draft did not enable scheduling");

    // Use the same live controller with fake PCM and a manually equipped
    // GEO station. Only the primary action may arm the current opening.
    session.select(F::satellite_operation,"listen");
    session.select(F::satellite_place,"London");
    session.select(F::satellite_orbit,"geo");
    session.select(F::satellite_bands,"microwave");
    session.select(F::satellite_power,"4");
    session.select(F::satellite_qo_reference,"stable");
    session.select(F::satellite_target,"mode-2");
    // The previous LEO transmission still owns its five-slot quiet
    // interval. An attended GEO click must not arm a delayed transmission.
    session.activate(C::matrix_run_operation);
    check(!session.station_armed()&&output_attempts==before+2&&
          report().find("Wait for the TX quiet interval")!=std::string::npos,
          "An attended GEO click bypassed the previous station quiet interval");
    wait([&]{return session.enabled(C::matrix_cancel);},"No operator override after the quiet lockout");
    session.activate(C::matrix_cancel);
    check(!session.transmitting()&&output_attempts==before+2,"Skipping quiet unexpectedly started TX");
    session.select(F::satellite_operation,"listen");
    session.activate(C::matrix_run_operation);
    check(session.enabled(C::matrix_cancel)&&!session.enabled(C::satellite_schedule)&&
          session.field(F::satellite_operation).selected=="track"&&
          report().find("Attended GEO TX")!=std::string::npos,
          "Transmit from Listen only did not arm the current GEO contact");
    session.activate(C::matrix_cancel);
    check(!session.enabled(C::matrix_cancel)&&!session.transmitting()&&output_attempts==before+2,
          "GEO cancellation started playback");
    session.close();
    wait([&]{return session.ready_to_close()&&!capture_active;},"Scheduled session did not close");
}
}

int main(int argc,char** argv) {
    try {
        calibration_binding();
        device_ownership();
        station_hops();
        if(argc==2&&std::string_view(argv[1])=="--device-ownership") {
            std::cout<<"Matrix physical device ownership distinguishes live and simulation work\n";
            return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--satellite-schedule") {
            test_survey=true;
            scheduled_playback();
            return 0;
        }
        require(argc==1,"Unknown Matrix duplex test selector");
        using namespace matrix;
        const auto key = datapump::Crypto::amateur();
        const Profile base{.address_mode = AddressMode::utc};
        const auto plan = plan_link({.transmit_dbm=30., .path_loss_db=4.21,
            .noise_dbm_hz=-73.5, .reserve_db=60., .shift_hz=0.,
            .baseband_oscillator="crystal", .shift_oscillator="crystal", .spread="none"}, base);
        require(plan.fits, "acoustic fixture plan rejected");
        const auto start = utc_data_start_at_or_after(
            UtcTime{std::chrono::seconds{1800000000}}, plan.profile);
        capture_start = start - 370ms;
        peer_offset = 48000 * 370 / 1000;
        const auto schedule = make_utc_opening_schedule(plan.profile, key,
                                                        utc_opening_address(start, plan.profile));
        const std::array<std::uint8_t, 1> peer_text{'t'};
        const auto words = encode_message(MessageKind::text, peer_text);
        require(words.size() == 1, "fixture text must encode to one word");
        peer_wave.emplace(plan.profile, schedule, words.front(), .22f);
        capture_length = peer_offset + peer_wave->size_samples() * 3 + 48000 * 14;

        datapump::gui::matrix_ui::Controller controller([] { return true; }, [key] { return key; });
        std::atomic<std::uint64_t> observer_samples{};
        std::atomic<unsigned> observer_segments{},observer_ends{};
        std::atomic<bool> observer_bad_rate{};
        controller.set_capture_observer([&](std::span<const float> pcm,std::uint32_t rate) {
            if(!rate)++observer_ends;
            else if(rate!=48000)observer_bad_rate=true;
            else if(pcm.empty())++observer_segments;
            else observer_samples.fetch_add(pcm.size());
        });
        require(controller.field(F::matrix_source).selected == "live", "default source changed");
        controller.toggle(F::matrix_gpu, false);
        controller.set_station_channels("right");
        controller.selected(true);
        controller.select(F::matrix_link_preset, "acoustic");
        controller.select(F::matrix_source, "duplex");
        controller.edit(F::matrix_message_text, "e");
        wait_for(controller, [&] { return controller.listening(); }, "duplex capture did not start");
        require(controller.using_device(),"Matrix duplex capture was omitted from physical device ownership");
        require(capture_opens == 1, "capture opened more than once before TX");
        require(input_channels==Channels::right_mono,"Manual Matrix channel did not reach capture");

        fail_output = true;
        require(controller.enabled(C::matrix_transmit), "duplex TX unavailable");
        controller.activate(C::matrix_transmit);
        wait_for(controller, [&] { return output_attempts >= 1 && !controller.transmitting(); },
                 "failed output did not finish");
        require(controller.listening() && capture_opens == 1, "output failure stopped capture");
        require(controller.field(F::matrix_status).text.find("fixture output unavailable") != std::string::npos,
                "output failure was not reported");
        require(controller.field(F::matrix_message_text).text=="e",
                "Matrix cleared a text draft when playback failed before opening");

        fail_output = false;
        wait_for(controller, [&] { return controller.enabled(C::matrix_transmit_noise); },
                 "output failure prevented noise transmission");
        controller.activate(C::matrix_transmit_noise);
        wait_for(controller, [&] { return output_open.load(); }, "noise output did not open");
        require(observed_output_channels==Channels::right_mono,"Manual Matrix channel did not reach playback");
        require(controller.listening() && capture_opens == 1, "noise transmission stopped capture");
        controller.activate(C::matrix_cancel);
        wait_for(controller, [&] { return !controller.transmitting() && !output_open.load(); },
                 "noise cancellation did not release output");
        require(controller.listening() && capture_opens == 1, "noise cancellation restarted capture");

        // Clearing received history may restart the input timeline, but must
        // leave the independent output owner alone.
        controller.activate(C::matrix_transmit_noise);
        wait_for(controller, [&] { return output_open.load(); }, "second noise output did not open");
        require(controller.enabled(C::matrix_clear_received), "clear received unavailable during duplex TX");
        controller.activate(C::matrix_clear_received);
        wait_for(controller, [&] { return capture_opens >= 2 && controller.listening(); },
                 "clear received did not restart capture");
        require(capture_opens == 2 && capture_active == 1 && output_open && controller.transmitting(),
                "clear received disrupted duplex output");

        // Entering simulation must stop both live owners, including a held TX.
        controller.select(F::matrix_source, "simulation");
        wait_for(controller, [&] {
            return !controller.listening() && !controller.transmitting() && !output_open && capture_active == 0;
        }, "switching to simulation left live audio open");

        // Ordinary Live audio retains its pause-before-TX behavior.
        controller.select(F::matrix_source, "live");
        wait_for(controller, [&] { return controller.listening(); }, "ordinary live capture did not start");
        const auto half_duplex_capture = capture_opens.load();
        controller.activate(C::matrix_transmit_noise);
        wait_for(controller, [&] { return output_open.load(); }, "ordinary live output did not open");
        require(!controller.listening() && capture_active == 0 && capture_opens == half_duplex_capture,
                "ordinary live TX did not pause capture");
        controller.activate(C::matrix_cancel);
        wait_for(controller, [&] { return controller.listening() && !controller.transmitting() && !output_open; },
                 "ordinary live capture did not resume");
        require(capture_opens == half_duplex_capture + 1 && capture_active == 1,
                "ordinary live capture did not reopen exactly once");

        controller.select(F::matrix_source, "duplex");
        require(controller.listening(), "switching to duplex stopped capture");
        controller.activate(C::matrix_transmit_noise);
        wait_for(controller, [&] { return output_open.load(); }, "noise did not start before input loss");
        {
            std::lock_guard lock(fixture_mutex);
            fail_capture = true;
        }
        fixture_changed.notify_all();
        wait_for(controller, [&] {
            return controller.field(F::matrix_status).text.find("fixture input disconnected") != std::string::npos;
        }, "capture failure during playback was lost");
        require(!controller.listening() && output_open && controller.transmitting() &&
                controller.field(F::matrix_header_status).text_tone == ui::TextTone::negative,
                "input loss ended playback or the header still implied reception");
        controller.activate(C::matrix_cancel);
        wait_for(controller, [&] { return !controller.active() && !output_open; },
                 "playback could not be stopped after input loss");
        {
            std::lock_guard lock(fixture_mutex);
            fail_capture = false;
        }
        controller.select(F::matrix_source, "simulation");
        controller.select(F::matrix_source, "duplex");
        wait_for(controller, [&] { return controller.listening(); }, "duplex input could not reopen");
        const auto duplex_capture = capture_opens.load();
        wait_for(controller, [&] { return controller.enabled(C::matrix_transmit); },
                 "output failure prevented retry");
        controller.activate(C::matrix_transmit);
        wait_for(controller, [&] { return output_open.load(); }, "duplex output did not open");
        require(controller.listening() && controller.transmitting() && capture_opens == duplex_capture,
                "capture did not remain active during TX");
        controller.poll();
        require(controller.field(F::matrix_header_status).text.find("receiving") != std::string::npos,
                "duplex status did not indicate reception");
        require(controller.field(F::matrix_scope_view).selected == "transmit",
                "duplex TX did not initially show transmit scope");
        controller.select(F::matrix_scope_view, "tones");
        require(controller.field(F::matrix_scope_view).selected == "tones",
                "duplex scope could not switch to receive");
        {
            std::lock_guard lock(fixture_mutex);
            feed_peer = true;
        }
        fixture_changed.notify_all();
        wait_for(controller, [&] {
            const auto& detail = controller.field(F::matrix_signal_detail).text;
            return detail.find("Bits: 1100001111") != std::string::npos &&
                   detail.find("UTC addresses") != std::string::npos;
        }, "peer word was not decoded during local TX", 40s);
        require(controller.processing().scored_through > 0, "receiver made no scoring progress");
        require(controller.listening() && output_open && capture_opens == duplex_capture, "RX/TX overlap lost");
        require(controller.using_device(),"Matrix RX/TX overlap was omitted from device ownership");
        require(observer_samples>0&&!observer_bad_rate,
                "Matrix did not share native capture with its passive observer during TX");
        {
            std::lock_guard lock(fixture_mutex);
            feed_peer = false;
            finish_output = true;
        }
        fixture_changed.notify_all();
        wait_for(controller, [&] { return !controller.transmitting() && !output_open.load(); },
                 "completed TX did not release output");
        require(controller.field(F::matrix_status).text == "Transmission completed", "TX completion was not reported");
        require(controller.field(F::matrix_message_text).text.empty(),
                "Matrix retained the submitted text after local playback completed");
        require(controller.listening() && capture_opens == duplex_capture, "TX completion restarted capture");
        require(controller.field(F::matrix_scope_view).selected == "tones",
                "TX completion lost the chosen receive scope");
        require(!controller.enabled(C::matrix_transmit) && !controller.enabled(C::matrix_transmit_noise) &&
                controller.command_label(C::matrix_cancel).starts_with("Cancel ("),
                "duplex completion bypassed the TX quiet wait");
        {
            std::lock_guard lock(fixture_mutex);
            finish_output = false;
        }
        wait_for(controller, [&] { return controller.enabled(C::matrix_transmit_noise); },
                 "quiet wait did not finish");
        controller.edit(F::matrix_message_text,"t");
        const auto open_text_output=[&] {
            // The fixture consumes PCM without waiting for the scheduled
            // sound-card presentation. Never ask the same key to reuse
            // that reserved UTC opening, even after a cancelled first block.
            const auto previous=output_epoch.load();
            wait_for(controller,[&] {
                const auto now=std::chrono::system_clock::now().time_since_epoch();
                return std::chrono::duration<double>(now).count()>previous;
            },"preceding UTC opening did not pass");
            controller.activate(C::matrix_transmit);
            wait_for(controller,[&]{return output_open.load()||!controller.transmitting();},
                     "text output startup timed out");
            if(!output_open)throw std::runtime_error("text output failed to start · "+
                controller.field(F::matrix_status).text);
        };
        open_text_output();
        // Without finish_output the provider returns normally after just one
        // source block when cancelled. A normal return alone isn't a drain.
        controller.activate(C::matrix_cancel);
        wait_for(controller,[&]{return !controller.transmitting()&&!output_open.load();},
                 "partial playback did not release the output");
        require(controller.field(F::matrix_message_text).text=="t"&&
                controller.field(F::matrix_status).text=="Transmission cancelled",
                "Matrix consumed a draft after playing only the first block");
        wait_for(controller,[&]{return controller.enabled(C::matrix_transmit);},
                 "partial playback did not finish its quiet wait");
        open_text_output();
        {
            std::lock_guard lock(fixture_mutex);
            finish_output=true;
            hold_after_drain=true;
            drain_reached=false;
        }
        fixture_changed.notify_all();
        const auto drain_deadline=std::chrono::steady_clock::now()+25s;
        while(true) {
            controller.poll();
            std::unique_lock lock(fixture_mutex);
            if(drain_reached)break;
            fixture_changed.wait_for(lock,100ms,[&]{return drain_reached;});
            require(std::chrono::steady_clock::now()<drain_deadline,
                    "audio fixture did not reach the interrupted drain after source production");
        }
        controller.activate(C::matrix_cancel);
        wait_for(controller,[&]{return !controller.transmitting()&&!output_open.load();},
                 "cancelled post-production drain did not release output");
        {
            std::lock_guard lock(fixture_mutex);
            finish_output=false;
            hold_after_drain=false;
            drain_reached=false;
        }
        fixture_changed.notify_all();
        require(controller.field(F::matrix_status).text=="Transmission cancelled",
                "cancelled provider drain was reported as complete");
        require(controller.field(F::matrix_message_text).text=="t",
                "Matrix consumed the draft when the provider drain failed after production");
        wait_for(controller, [&] { return controller.enabled(C::matrix_transmit_noise); },
                 "cancelled playback did not finish its quiet wait");
        controller.activate(C::matrix_transmit_noise);
        wait_for(controller, [&] { return output_open.load(); }, "final duplex output did not open");
        require(controller.listening() && capture_active == 1, "final duplex input was not open");
        controller.close();
        wait_for(controller, [&] {
            return controller.ready_to_close() && !output_open && capture_active == 0;
        }, "duplex shutdown did not release both audio owners");
        require(!capture_overlap, "capture owners overlapped");
        require(!controller.using_device(),"Closed Matrix duplex retained physical device ownership");
        require(observer_segments==capture_opens&&observer_ends==observer_segments,
                "Matrix passive observer lost a capture boundary during duplex handoff");
        // Entering Satellite while Console TX owns the hardware defers
        // passive capture. Leaving before TX ends cancels the deferred start.
        {
            std::lock_guard lock(fixture_mutex);
            feed_peer=false;
        }
        test_survey=true;
        datapump::gui::matrix_ui::Controller handoff([] {return true;},[key]{return key;},false,{},
                                                     []{return 1797690692.;});
        handoff.selected(true);
        handoff.select(F::matrix_link_preset,"acoustic");
        handoff.select(F::satellite_rig,"manual");
        double console_energy=0;
        enum class Action { leave, opt_out, stay };
        for(auto action:{Action::leave,Action::opt_out,Action::stay}) {
            wait_for(handoff,[&]{return handoff.listening()&&handoff.enabled(C::matrix_transmit_noise);},
                     "handoff live input did not open");
            handoff.activate(C::matrix_transmit_noise);
            wait_for(handoff,[&]{return output_open.load();},"handoff TX unavailable");
            if(action==Action::leave)console_energy=initial_energy;
            require(console_energy>0&&std::abs(initial_energy/console_energy-1.)<.08,
                    "Satellite control leaked into new Console output");
            handoff.satellite_page(true);
            require(handoff.transmitting()&&!capture_active&&handoff.field(F::satellite_operation).selected=="preview",
                    "entering Satellite disturbed TX");
            if(action==Action::leave)handoff.satellite_page(false);
            if(action==Action::opt_out)handoff.select(F::satellite_operation,"preview");
            handoff.activate(C::matrix_cancel);
            wait_for(handoff,[&]{return handoff.listening()&&!handoff.transmitting();},
                     action==Action::leave?"Console handoff did not reopen audio":
                     action==Action::opt_out?"Map-only handoff did not reopen audio":
                     "Deferred satellite tracking did not reopen audio");
            require(handoff.field(F::satellite_operation).selected==(action==Action::stay?"track":"preview"),
                    "deferred passive start lost or applied after cancellation");
            if(action==Action::opt_out) {
                require(handoff.field(F::matrix_link_plan).text.find("Hz grid")!=std::string::npos,
                        "Map-only reception did not restore the terrestrial channel display");
                // Manual preview has no guaranteed TX band. AO-7 is up
                // at Cedar Park and should affect only the Satellite TX.
                handoff.select(F::satellite_place,"Cedar Park TX");
                handoff.poll(true);
                for(const auto& [choice,fraction]:{std::pair{"auto",.2},{"10",.1}}) {
                    handoff.select(F::satellite_courtesy,choice);
                    wait_for(handoff,[&]{return handoff.enabled(C::matrix_transmit_noise);},
                             "manual Satellite TX unavailable");
                    handoff.activate(C::matrix_transmit_noise);
                    wait_for(handoff,[&]{return output_open.load();},"Satellite noise did not reach audio");
                    require(std::abs(initial_energy/console_energy/fraction-1.)<.15,
                            "Satellite courtesy did not reach controller playback");
                    handoff.activate(C::matrix_cancel);
                    wait_for(handoff,[&]{return handoff.listening()&&!handoff.transmitting();},
                             "manual Satellite noise did not release playback");
                }
                handoff.satellite_page(false);
            }
        }
        // Never discover a real radio on this test host. Selecting an
        // unpaired direct radio must not keep the Console microphone.
        handoff.edit(F::satellite_serial,"/tmp/not-a-radio");
        handoff.activate(C::satellite_set_site);
        handoff.select(F::satellite_rig,"auto");
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        wait_for(handoff,[&]{return !capture_active&&!handoff.listening();},
                 "unpaired USB selection retained the Console microphone");
        const auto before_unpaired=capture_opens.load();
        handoff.poll(true);
        require(handoff.using_device()&&handoff.radio_audio()==std::optional<std::string>{""},
                "unpaired automatic radio released the input to a standalone monitor");
        require(handoff.field(F::satellite_status).text.find("IC-7100 A port unavailable")!=std::string::npos,
                "unpaired USB selection did not identify the missing radio");
#else
        require(handoff.listening(),"manual audio endpoint unexpectedly closed");
#endif
        // Rejecting an automatic request without a powered split must
        // preserve the current input state and must not start playback.
        const bool before_noise=handoff.listening();
        handoff.activate(C::matrix_transmit_noise);
        require(!handoff.transmitting()&&!output_open&&handoff.listening()==before_noise,
                "unverified satellite noise interrupted RX or entered TX");
        // A Console PEP measured at another RF POWER setting must not be
        // reused when Satellite takes over the radio. A failed/unconfigured
        // Apply cannot confirm the new setting or interrupt live capture.
        handoff.select(F::matrix_radio_mode,"calibrated");
        handoff.select(F::satellite_operation,"track");
        handoff.edit(F::matrix_radio_reference,"100");
        handoff.poll(true);
        require(handoff.command_label(C::satellite_set_site)=="Apply + PEP",
                "automatic calibrated station apply did not identify its confirmation");
        handoff.activate(C::satellite_set_site);
        const auto listening_before_calibration=handoff.listening();
        handoff.activate(C::matrix_transmit);
        const bool calibration_blocked=!handoff.transmitting()&&!output_open&&
            handoff.listening()==listening_before_calibration&&
            handoff.field(F::matrix_status).text.find("PEP reference is unconfirmed")!=std::string::npos;
        require(calibration_blocked,"unverified automatic setting reused the Console PEP reference");
        require(handoff.field(F::satellite_status).text.find("Radio PEP unconfirmed")!=std::string::npos,
                "unconfirmed PEP setting was hidden from Satellite status");
        handoff.select(F::satellite_gain,"3");
        handoff.edit(F::satellite_serial,"/tmp/not-a-second-radio");
        handoff.activate(C::satellite_set_site);
        handoff.activate(C::matrix_transmit);
        require(!handoff.transmitting()&&!output_open&&
                handoff.field(F::matrix_status).text.find("PEP reference is unconfirmed")!=std::string::npos,
                "port or gain apply silently confirmed calibration");
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        require(capture_opens==before_unpaired,"unpaired USB fell back to default capture");
#endif
        handoff.select(F::satellite_rig,"manual");
        require(!handoff.radio_audio(),"manual station retained exclusive USB routing");
        require(handoff.command_label(C::satellite_set_site)!="Apply + PEP",
                "manual radio retained automatic PEP acknowledgment");
        handoff.select(F::matrix_radio_mode,"off");
        handoff.close();
        wait_for(handoff,[&]{return handoff.ready_to_close()&&!capture_active;},"satellite handoff remained active");
        borrowed_if();
        borrowed_audio();
        scheduled_playback();
        require(!capture_overlap,"capture overlap during satellite handoff");
        std::cout << "Matrix duplex capture, peer decode, output failure and cancellation passed\n";
    } catch (const std::exception& e) {
        std::cerr << "Matrix duplex fixture: " << e.what() << '\n';
        return 1;
    }
}
