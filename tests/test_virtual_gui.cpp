#include "application.hpp"
#include "matrix/ic7100_hardware.hpp"
#include "spread_presets.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/storage.hpp"
#include <atomic>
#include "datapump/virtual_radio/station.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

using namespace datapump::gui;
namespace vr=datapump::virtual_radio;
using F=ui::Field;
using namespace std::chrono_literals;
namespace {
void check(bool good,const char* what) {if(!good)throw std::runtime_error(what);}
bool offered(Application& app,F field,std::string_view id) {
    auto& state=app.field(field);
    return std::ranges::any_of(state.options,[&](auto& o){return o.id==id&&o.enabled;});
}
void pump(Application& app,auto until,std::chrono::seconds timeout=4s) {
    const auto end=std::chrono::steady_clock::now()+timeout;
    do {
        app.tick();
        if(until())return;
        std::this_thread::sleep_for(10ms);
    } while(std::chrono::steady_clock::now()<end);
    throw std::runtime_error("Station transition timed out. "+app.field(F::legacy_rig_status).text+" / "+
        app.field(F::legacy_status).text+" / "+app.field(F::transceiver_device).selected+" / "+
        app.field(F::transceiver_radio).display_text+" / "+app.field(F::legacy_profile).selected+" / "+
        app.field(F::legacy_transcript).text.substr(0,150));
}
void check_default_dial(Application& app) {
    check(app.field(F::transceiver_rf_shift).text=="1853500"&&
          app.field(F::legacy_dial).text=="1853500"&&
          app.field(F::fast_sim_shift_hz).text=="1853500"&&
          app.field(F::matrix_link_rf_shift).text=="1853500",
          "New virtual station did not share the 1.853500 MHz dial across modems");
}
int psk_exchange(Application& app) {
    using C=ui::Command;
    const bool guest=vr::guest();
    constexpr auto phrase="CQ de N0CALL test 123";
    try {
        if(!guest) {
            app.select(F::fast_mode,"legacy");
            app.select(F::transceiver_radio,"virtual-host");
            // Start at an ordinary +4 dB practice opportunity.
            vr::stop();
            vr::start_host(1.8e9+1320.);
        }
        app.start();
        app.select(F::fast_mode,"legacy");
        app.select(F::legacy_profile,"bpsk31");
        check_default_dial(app);
        if(guest) {
            // Force automatic discovery away from the tuned RX carrier.
            app.edit(F::legacy_carrier,"1000");
            auto next=std::chrono::steady_clock::now();
            pump(app,[&] {
                const auto now=std::chrono::steady_clock::now();
                if(now<next)return false;
                next=now+150ms;
                app.activate(C::legacy_read_labels);
                const auto& labels=app.field(F::legacy_labels);
                const bool found=labels.text.find(phrase)!=std::string::npos;
                app.activate(C::legacy_read_labels);
                return found;
            },25s);
            check(app.field(F::legacy_carrier).text=="1000","waterfall retuned the guest");
        } else {
            app.edit(F::legacy_text,phrase);
            app.select(F::transceiver_radio,"virtual-guest");
            pump(app,[]{return vr::guests()==1;},10s);
            const auto ready=vr::utc_now()+3.;
            pump(app,[&]{return app.enabled(C::legacy_transmit)&&vr::utc_now()>ready;},10s);
            app.activate(C::legacy_transmit);
            pump(app,[&]{return app.field(F::legacy_text).text.empty();},20s);
            pump(app,[]{return !vr::guests();},30s);
        }
        app.close();
        pump(app,[&]{return app.finished();},10s);
        std::cerr<<(guest?"PSK31 guest waterfall copied\n":"PSK31 host played\n")<<std::flush;
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"PSK31 GUI failure: "<<e.what()<<'\n'<<vr::bug_report()<<std::flush;
        throw;
    }
}
// Exercise the production application loop in both processes. In particular
// do not prime the station with a hand-built Radio, selected site or rig plan.
int tunnel_pass(Application& app) {
    using C=ui::Command;
    const bool guest=vr::guest();
    const bool realtime=std::getenv("DATAPUMP_TEST_GUI_TUNNEL_1X")!=nullptr;
    const bool deck=std::getenv("DATAPUMP_TEST_GUI_TUNNEL_DECK")!=nullptr;
    constexpr double old_peak=1798714297.; // 2026-12-31 10:51:37 UTC
    constexpr double deck_start=1798801514.; // 2027-01-01 11:05:14 UTC, archived approval
    constexpr double deck_end=1798801898.; // 2027-01-01 11:11:38 UTC
    constexpr double deck_peak=1798801704.; // 2027-01-01 11:08:24 UTC, archived forecast
    const double peak=deck?deck_peak:old_peak;
    const double window_start=deck?deck_start:peak-323.;
    const double window_end=deck?deck_end:peak+61.;
    const double initial_utc=deck?deck_start-600.:peak-600.;
    const double skip_target=deck?deck_start-110.:peak-300.;
    const auto status=[&]() -> const auto& {return app.field(F::tunnel_status).text;};
    try {
        if(deck) {
#ifdef SONATE_IF_ARCHIVE
            std::ifstream forecast(std::filesystem::path(SONATE_IF_ARCHIVE)/"station/forecast.txt");
            std::ostringstream saved;
            saved<<forecast.rdbuf();
            const auto text=saved.str();
            check(forecast.good()||forecast.eof(),"Cannot read the archived Round Rock forecast");
            const bool window_ok=text.find("05:05:14 CST (UTC-06:00) to 2027-01-01 05:11:38 CST")!=text.npos;
            const bool peak_ok=text.find("el=52.0855")!=text.npos;
            const bool yield_ok=text.find("frac=50")!=text.npos&&text.find("E=89")!=text.npos;
            if(!window_ok||!peak_ok||!yield_ok) {
                throw std::runtime_error("Archived Round Rock forecast mismatch at "+
                    std::string(SONATE_IF_ARCHIVE)+"/station/forecast.txt: window="+
                    (window_ok?"ok":"missing")+" peak="+(peak_ok?"ok":"missing")+
                    " 50%-yield E=89="+(yield_ok?"ok":"missing")+"; first row="+
                    text.substr(0,text.find('\n')));
            }
            std::ifstream orbit(std::filesystem::path(SONATE_IF_ARCHIVE)/"orbit/59112.amsat.kvn",
                                std::ios::binary);
            std::ostringstream contents;
            contents<<orbit.rdbuf();
            check(orbit.good()||orbit.eof(),"Cannot read the archived Round Rock orbit");
            const auto prediction_dir=datapump::satellite::prediction_directory();
            std::filesystem::create_directories(prediction_dir);
            std::ofstream imported(prediction_dir/"2027-01-01-10_30-OMM.kvn",std::ios::binary);
            imported<<contents.str();
            imported.close();
            check(bool(imported),"Cannot seed the isolated GUI with the archived orbit");
#else
            throw std::runtime_error("Deck scenario requires the SONATE_IF_ARCHIVE test definition");
#endif
        }
        if(!guest) {
            app.select(F::fast_mode,"legacy");
            app.select(F::transceiver_radio,"virtual-host");
            check(vr::active(),"No virtual host");
            // Establish the dated test clock before the first application
            // poll, independently of the date of the build machine.
            vr::stop();
            vr::start_host(initial_utc);
        }
        app.start();
        app.select(F::fast_mode,"tunnel");
        check(app.field(F::tunnel_sonate_profile).selected=="auto",
              "Fresh virtual GUI did not default to automatic profile selection");
        if(!deck&&std::getenv("DATAPUMP_TEST_TUNNEL_PAIRED")) {
            app.select(F::tunnel_sonate_profile,"balanced");
            check(app.field(F::tunnel_sonate_profile).selected=="balanced",
                  "GUI station did not accept the matching Balanced calendar");
        }
        if(deck) {
            app.edit(F::tunnel_latitude,"30.510399");
            app.edit(F::tunnel_longitude,"-97.677470");
            // The physical GUI forecast selected Rapid from Auto. The virtual
            // GUI intentionally retains its established Balanced Auto choice,
            // so reproduce the approved Rapid offer explicitly while keeping
            // the ordinary GUI pass planner and all forecast gates active.
            app.select(F::tunnel_sonate_profile,"rapid");
            app.select(F::tunnel_reply_yield,"50");
            app.toggle(F::tunnel_record_pass,true);
            app.toggle(F::tunnel_monitor_echo,true);
            check(app.field(F::tunnel_sonate_profile).selected=="rapid"&&
                  app.field(F::tunnel_divider).selected=="auto"&&app.field(F::tunnel_power).selected=="auto"&&
                  app.field(F::tunnel_downlink_loss).selected=="145"&&app.field(F::tunnel_margin).selected=="6"&&
                  app.field(F::tunnel_indoor).selected=="0"&&app.field(F::tunnel_pass_use).selected=="auto"&&
                  app.field(F::tunnel_reply_yield).selected=="50"&&
                  app.field(F::tunnel_record_pass).checked&&app.field(F::tunnel_monitor_echo).checked,
                  "GUI did not retain the archived Rapid / forecast / Record pass / Decode echoes settings");
        }
        app.edit(F::tunnel_callsign,"AB3PI");
        if(!guest)app.edit(F::tunnel_message,"ab3pi");
        pump(app,[&]{return guest?status().find("listening")!=std::string::npos:
                app.enabled(C::tunnel_transmit);},12s);
        check(app.field(F::tunnel_latitude).text==(deck?"30.510399":"30.503322")&&
              app.field(F::tunnel_longitude).text==(deck?"-97.677470":"-97.801092"),
              "GUI did not retain the expected archived/default station location");
        if(guest&&realtime) {
            // The ALSA null sink accepts writes immediately. For a 1x
            // playout check, request a real 50 ms buffer every 50 ms.
            vr::monitor("default",{[](const auto& next,std::stop_token stop) {
                std::array<float,vr::sample_rate/20> pcm{};
                auto at=std::chrono::steady_clock::now();
                while(!stop.stop_requested()&&next(pcm)==pcm.size())
                    std::this_thread::sleep_until(at+=50ms);
            }});
        }
        if(!guest) {
            if(!deck&&!std::getenv("DATAPUMP_TEST_TUNNEL_PAIRED"))
                check(app.field(F::tunnel_rate).text.find("Auto → Balanced")!=std::string::npos,
                      "Default virtual GUI did not resolve the dated offer to Balanced");
            app.select(F::transceiver_radio,"virtual-guest");
            pump(app,[]{return vr::guests()==1;},8s);
            const auto ready=std::chrono::steady_clock::now()+4s;
            pump(app,[&]{return std::chrono::steady_clock::now()>=ready;},8s);
            app.activate(C::tunnel_transmit);
            pump(app,[&]{return status().find("armed ")!=std::string::npos;},10s);
            app.select(F::transceiver_time_acceleration,"skip");
            pump(app,[&]{return vr::utc_now()>skip_target;},10s);
            app.select(F::transceiver_time_acceleration,realtime?"1":"2");
        }
        if(deck&&!guest) {
            check(status().find("11:05:14–11:11:38 UTC")!=std::string::npos,
                  "Planner did not arm the archived approved UTC window");
            check(app.field(F::tunnel_rate).text.find("Rapid")!=std::string::npos,
                  "Normal GUI planner did not retain the archived Rapid offer");
        }
        const auto& inbox=app.field(F::tunnel_received).records;
        const auto done=[&]{return guest?!inbox.empty()||
                vr::utc_now()>(deck?window_end+220.:peak+220.)||app.closing():
            vr::utc_now()>(deck?window_end+225.:peak+225.)||
            (vr::guests()==0&&app.field(F::tunnel_message).text.empty());};
        pump(app,done,435s);
        if(guest) {
            check(inbox.size()==1&&inbox.front().cells.at(1).text=="ab3pi","GUI guest missed the scheduled page");
            const auto log=vr::bug_report();
            if(realtime) {
                std::cerr<<log<<std::flush;
                check(log.find("speaker=started")!=log.npos&&log.find(" underruns=0 dropped_blocks=0")!=log.npos,
                      "Paced guest monitor starved or dropped audio during reception");
            }
            check(log.find(deck?"profile=Rapid":"profile=Balanced")!=log.npos&&log.find(" marker=pass")!=log.npos&&
                  log.find(" strong_positions=")!=log.npos&&log.find(" candidates=")!=log.npos&&
                  log.find(" profiles_s=")!=log.npos&&log.find(" after_profiles_samples=")!=log.npos&&
                  log.find(" correct=")!=log.npos&&log.find("ab3pi")==log.npos,
                  "Guest Bug report lost the profile, marker, timing or verification boundary");
            std::cerr<<(deck?"Virtual GUI guest displayed the scheduled page (Round Rock deck)\n":
                              "Virtual GUI guest displayed the scheduled page\n");
        } else {
            check(app.field(F::tunnel_message).text.empty(),"GUI host did not finish playback");
            std::cerr<<(deck?"Virtual GUI host completed playback (Round Rock deck)\n":
                              "Virtual GUI host completed playback\n");
        }
    } catch(const std::exception& e) {
        std::cerr<<"Virtual GUI Tunnel failure ("<<(guest?"guest":"host")<<"): "
                 <<e.what()<<"\nStatus: "<<status()<<"\n"<<vr::bug_report()<<std::flush;
        throw;
    }
    app.close();
    pump(app,[&]{return app.finished();},10s);
    return 0;
}
int exercise(Launch launch) {
    const auto initial_monitor=launch.virtual_speaker.empty()?"disabled":launch.virtual_speaker;
    std::atomic_uint physical_opens=0;
    std::atomic_bool playing=false,released=false;
    matrix_ui::SatelliteHardware hardware;
    hardware.discover=[&](std::string_view,std::string_view) {
        if(vr::active())return matrix_ui::virtual_ic7100_usb();
        ++physical_opens;
        return matrix_ui::Ic7100Usb{};
    };
    Application app(launch,hardware);
    if(std::getenv("DATAPUMP_TEST_GUI_PSK31")) {
        const int result=psk_exchange(app);
        check(!physical_opens,"PSK31 GUI failure: physical discovery attempted");
        return result;
    }
    if(std::getenv("DATAPUMP_TEST_GUI_TUNNEL")) {
        const int result=tunnel_pass(app);
        if(physical_opens)throw std::runtime_error("Virtual GUI Tunnel failure: physical discovery attempted");
        return result;
    }
    const auto speaker_released=[&] {
        return vr::monitor_device()=="disabled"&&vr::status().find("speaker unavailable")==std::string::npos;
    };
    if(vr::guest()) {
        check(app.page()==ui::Page::screensaver&&speaker_released(),
              "Guest opened the speaker while constructing Screensaver");
        app.start();
        app.tick();
        check(speaker_released()&&app.field(F::transceiver_device).selected==initial_monitor&&
              !app.field(F::transceiver_device).enabled&&app.field(F::transceiver_device).options.empty(),
              "Starting Screensaver opened a speaker or discarded the guest's audio preference");
    }
    const auto& choices=app.field(F::fast_mode).options;
    const auto recorder_count=[&] {return std::ranges::count(choices,"virtual-recording",&ui::Option::id);};
    const auto& controls=ui::console_screen();
    const auto developer=std::ranges::find(controls,F::developer_mode,&ui::Control::field);
    check(developer!=controls.end()&&!app.field(F::developer_mode).checked&&recorder_count()==0,
          "Recorder should be absent outside Developer mode");
    app.select(F::fast_mode,"virtual-recording");
    check(app.page()!=ui::Page::virtual_recording,"Hidden recorder selection opened a recording page");
    check(vr::Radio{}.rx_hz==1'853'500&&vr::Radio{}.tx_hz==1'853'500,
          "Untuned virtual RX/TX did not start on 1.853500 MHz");
    app.select(F::fast_mode,"legacy");
    if(vr::guest()) {
        check_default_dial(app);
        check(app.field(F::transceiver_radio).selected=="virtual-guest","Child is not a virtual guest");
        check(app.field(F::transceiver_device).selected==initial_monitor,"Guest monitor launch choice lost");
        check(!offered(app,F::transceiver_radio,"usb"),"Guest can select a physical device");
        app.select(F::transceiver_radio,"manual");
        check(vr::guest(),"Guest switched to Manual");
        check(!app.field(F::transceiver_time_acceleration).enabled,"Child can alter the shared timeline");
        app.toggle(*developer,true);
        check(app.field(F::developer_mode).checked&&!offered(app,F::fast_mode,"virtual-recording"),
              "Guest can enter the recorder in Developer mode");
        check(vr::monitor_device()==initial_monitor,"Guest did not apply its output on entering Legacy");
        app.select(F::fast_mode,"screensaver");
        check(app.page()==ui::Page::screensaver&&speaker_released()&&vr::guest(),
              "Guest kept the speaker on Screensaver or disconnected from the host");
        app.select(F::fast_mode,"legacy");
        check(vr::monitor_device()==initial_monitor,"Guest lost its audio selection on resume");
        pump(app,[&]{return app.closing();},25s);
        return 0;
    }
    check(!app.field(F::transceiver_time_acceleration).visible,"Manual shows virtual controls");
    check(!offered(app,F::transceiver_radio,"virtual-guest"),"Guest without host");
    check(!offered(app,F::transceiver_device,"bug")&&vr::bug_report().empty(),
          "Diagnostics present on an ordinary radio");
    app.edit(F::transceiver_rf_shift,"7100000");
    app.select(F::transceiver_radio,"virtual-host");
    check(vr::active(),"Virtual endpoint must own the station before test startup");
    app.start();
    pump(app,[&]{return vr::active()&&app.field(F::transceiver_device).selected=="disabled";});
    check_default_dial(app);
    const auto original_station=vr::endpoint();
    for(unsigned i=0;i<520;++i)
        vr::record(original_station,{vr::Modem::fast,vr::Outcome::incomplete,21,vr::Backend::cpu});
    vr::record(original_station,{vr::Modem::matrix,vr::Outcome::received,40,vr::Backend::mixed,16,12});
    check(offered(app,F::transceiver_device,"bug"),"Virtual speaker menu lacks Bug");
    app.select(F::transceiver_device,"bug");
    auto copies=app.take_services();
    check(copies.size()==1&&copies.front().kind==ui::ServiceKind::clipboard&&
          copies.front().valid&&*copies.front().valid&&app.take_services().empty(),
          "Bug did not request exactly one revocable clipboard copy");
    const auto& metadata=copies.front().value;
    check(metadata.find("Virtual host")!=std::string::npos&&
          metadata.find("events=512 older_discarded=10")!=std::string::npos&&
          metadata.find("RX-incomplete CPU n10=3")!=std::string::npos&&
          metadata.find("CPU_jobs=16 GPU_jobs=12")!=std::string::npos&&
          metadata.size()<100000&&vr::monitor_device()=="disabled",
          "Bug lost the event bound, ten-bit units, route or processing metadata");
    app.complete_service({copies.front().id,false,{},{}});
    check(app.field(F::transceiver_device).display_text=="Copied","Clipboard feedback missing");
    pump(app,[&]{return app.field(F::transceiver_device).display_text!="Copied";});
    check(app.field(F::transceiver_device).selected=="disabled","Bug switched the audio route");
    app.select(F::fast_mode,"tunnel");
    pump(app,[&]{return app.page()==ui::Page::tunnel_satellite&&app.field(F::transceiver_device).enabled;});
    app.select(F::transceiver_device,"bug");
    const auto tunnel_copy=app.take_services();
    check(tunnel_copy.size()==1&&tunnel_copy.front().kind==ui::ServiceKind::clipboard,
          "Tunnel did not dispatch the virtual Bug action");
    app.complete_service({tunnel_copy.front().id,false,{},{}});
    check(app.field(F::transceiver_device).display_text=="Copied","Tunnel clipboard feedback missing");
    pump(app,[&]{return app.field(F::transceiver_device).display_text!="Copied";});
    check(app.field(F::transceiver_device).selected=="disabled","Tunnel Bug changed the audio selection");
    app.select(F::fast_mode,"legacy");
    pump(app,[&]{return app.field(F::fast_mode).selected=="legacy";});
    app.select(F::legacy_profile,"ft8");
    app.edit(F::transceiver_rf_shift,"14074000");
    app.select(F::transceiver_mode,"USB");
    check(offered(app,F::transceiver_device,"default")&&offered(app,F::transceiver_device,"disabled")&&
          !offered(app,F::transceiver_device,vr::device_id),"Audio device does not select the virtual monitor");
    check(app.field(F::transceiver_spread).selected=="none","terrestrial spread must start at None");
    const auto& options=app.field(F::transceiver_spread).options;
    check(options.size()==fast_spread_presets().size(),"missing virtual spread models");
    for(std::size_t i=0;i<options.size();++i)
        check(options[i].id==fast_spread_presets()[i].id&&options[i].label==fast_spread_presets()[i].name,
              "transceiver and Fast spread declarations diverged");
    app.select(F::transceiver_spread,"hf-moderate");
    const auto& spread=app.field(F::transceiver_spread);
    const auto selected=std::ranges::find(spread.options,spread.selected,&ui::Option::id);
    check(spread.display_text=="HF moderate"&&selected!=spread.options.end()&&
          selected->label=="HF moderate 10Hz 6ms","Full spread menu text or compact selection lost");
    app.select(F::transceiver_spread,"hf-best");
    check(app.field(F::transceiver_spread).selected=="hf-best","cannot select HF best");
    check(app.field(F::transceiver_radio).selected=="virtual-host","Virtual host selection");
    check(app.field(F::transceiver_time_acceleration).selected=="1"&&
        app.field(F::transceiver_added_noise).selected=="-60","Unexpected initial settings");
    check(app.field(F::transceiver_time_acceleration).options.size()==7&&
        app.field(F::transceiver_time_acceleration).options.front().id=="reset"&&
        offered(app,F::transceiver_time_acceleration,"skip")&&
        app.field(F::transceiver_added_noise).options.size()==10,"Virtual settings missing");
    for(auto& c:ui::console_screen())if(c.field==F::transceiver_time_acceleration||
            c.field==F::transceiver_added_noise||c.field==F::transceiver_spread) {
        const auto view=app.control(c);
        check(view.visible,"Virtual controls hidden");
        if(c.field==F::transceiver_time_acceleration)
            check(view.label=="Acc"&&view.state.display_text=="1×","Acceleration not compact");
        if(c.field==F::transceiver_added_noise)
            check(view.label=="Noise"&&view.state.display_text=="-60","Noise not compact");
        for(int w:{ui::legacy_min_width,ui::default_width,1920}) {
            const auto rect=app.control_layout(c,w,900).frame;
            check(rect.w>40&&rect.x>=0&&rect.x+rect.w<=w,"Virtual control outside transceiver row");
        }
    }
    app.select(F::transceiver_time_acceleration,"1440");
    pump(app,[]{return vr::speed()==1440;});
    check(app.field(F::transceiver_time_acceleration).display_text=="1440×","Long rate does not fit Acc");
    app.select(F::transceiver_time_acceleration,"6");
    pump(app,[&] {
        return app.field(F::legacy_transcript).text.find("K1ABC")!=std::string::npos||
               app.field(F::legacy_labels).text.find("K1ABC")!=std::string::npos;
    },15s);
    check(app.field(F::transceiver_rf_shift).text=="14074000","Retuning did not survive GUI refresh");
    app.select(F::transceiver_device,"default");
    pump(app,[&]{return app.field(F::transceiver_device).selected=="default";});
    const auto started=vr::utc_now();
    pump(app,[&]{return vr::utc_now()>started+.6;});
    check(vr::status().find("speaker unavailable")==std::string::npos,
          "cannot monitor the virtual receiver through the test sink");
    // Prediction must also work before the operator first opens the map.
    const auto initial_epoch=vr::endpoint()->epoch();
    app.select(F::transceiver_time_acceleration,"skip");
    pump(app,[&]{return vr::endpoint()->epoch()>initial_epoch;},6s);
    check(vr::speed()==6&&vr::time_shifted(),"terrestrial skip failed to retain the current rate");
    check(app.field(F::transceiver_device).selected=="default","skip disconnected the local monitor");
    app.select(F::transceiver_time_acceleration,"60");
    pump(app,[]{return vr::speed()==60;});
    check(app.field(F::transceiver_device).selected=="default"&&
          app.field(F::transceiver_device).display_text=="Muted 60×","muted monitor lost its selected output");
    app.select(F::transceiver_device,"disabled");
    check(vr::monitor_device()=="disabled"&&vr::active(),"disabling monitor disconnected radio");
    app.select(F::transceiver_device,"default");
    app.select(F::transceiver_added_noise,"3");
    app.select(F::transceiver_time_acceleration,"2");
    pump(app,[]{return vr::speed()==2&&vr::noise_db()==3;});
    check(app.field(F::transceiver_device).display_text=="Default","monitor did not return at an audible rate");
    check(app.field(F::transceiver_added_noise).display_text=="+3","Noise lost its positive sign");
    app.select(F::transceiver_radio,"virtual-guest");
    check(vr::guests()==1,"No guest was launched");
    const double before=vr::utc_now();
    pump(app,[&]{return vr::utc_now()>before+.65;});
    check(vr::guests()==1&&!vr::guest(),"Guest did not stay connected or host was replaced");
    app.select(F::transceiver_radio,"virtual-guest");
    check(vr::guests()==2,"Second guest did not connect");
    app.select(F::transceiver_time_acceleration,"1");
    pump(app,[]{return vr::speed()==1;});
    check(vr::time_shifted(),"Selecting 1× reset the shifted simulated clock");
    const auto shifted_epoch=vr::endpoint()->epoch();
    app.select(F::transceiver_time_acceleration,"reset");
    pump(app,[&]{return vr::endpoint()->epoch()>shifted_epoch&&!vr::time_shifted()&&
        std::abs(vr::utc_now()-std::chrono::duration<double>(
            std::chrono::system_clock::now().time_since_epoch()).count())<.5;});
    const double restored=vr::utc_now();
    pump(app,[&]{return vr::utc_now()>restored+.2;});
    check(vr::guests()==2,"Shared clock reset disconnected a guest");
    check(app.field(F::transceiver_rf_shift).text=="14074000","Launching guests reset the host dial");
    // Observe teardown of a running playback callback, independently of
    // what the selector reports. Resume goes back to the private null sink.
    vr::monitor("default",{[&](const auto& next,std::stop_token stop) {
        vr::Samples block{};
        while(next(block)==block.size())playing=true;
        released=stop.stop_requested();
    }});
    pump(app,[&]{return playing.load();});
    app.select(F::fast_mode,"screensaver");
    check(app.page()==ui::Page::screensaver&&released&&speaker_released()&&vr::active(),
          "Returning to Screensaver left the virtual host speaker open");
    const auto paused_epoch=vr::endpoint()->epoch();
    check(vr::skip_to(vr::utc_now()+3600.),"Cannot advance suspended station's clock");
    pump(app,[&]{return vr::endpoint()->epoch()>paused_epoch;});
    check(speaker_released()&&vr::guests()==2,"Clock jump changed audio or guest ownership on Screensaver");
    app.select(F::fast_mode,"legacy");
    check(vr::monitor_device()=="default","Returning to Legacy did not restore the selected speaker");
    app.select(F::transceiver_device,"disabled");
    app.select(F::fast_mode,"screensaver");
    app.select(F::fast_mode,"legacy");
    check(speaker_released(),"Resuming the virtual radio overrode DISABLED");
    app.select(F::transceiver_device,"default");
    app.navigate(ui::Page::legacy_satellite);
    const auto modes=datapump::satellite::catalog();
    const auto rs=std::ranges::find(modes,44909,&datapump::satellite::Mode::norad);
    check(rs!=modes.end(),"RS-44 is missing");
    app.select(F::legacy_sat_target,std::to_string(rs-modes.begin()));
    app.dispatch(ui::Command::legacy_sat_setup);
    app.edit(F::legacy_sat_latitude,"30.50");
    app.edit(F::legacy_sat_longitude,"-97.80");
    app.activate(ui::Command::legacy_sat_apply);
    app.dispatch(ui::Command::legacy_sat_satellites);
    check(!app.field(F::transceiver_spread).visible,"satellite row displaced by spread selector");
    for(int i=0;i<2;++i) {
        const auto epoch=vr::endpoint()->epoch();
        const auto previous=vr::utc_now();
        app.select(F::transceiver_time_acceleration,"skip");
        pump(app,[&]{return vr::endpoint()->epoch()>epoch;},6s);
        check(app.field(F::transceiver_time_acceleration).display_text=="1×*","Shifted UTC indicator lost");
        check(vr::utc_now()>previous&&vr::speed()==1&&vr::guests()==2,
              "repeated satellite skip lost the shared virtual session");
        check(app.field(F::transceiver_device).selected=="default"&&
              vr::status().find("speaker unavailable")==std::string::npos,
              "satellite skip left the speaker unavailable");
        app.select(F::transceiver_device,"default");
    }
    app.select(F::transceiver_time_acceleration,"reset");
    pump(app,[&]{return std::abs(vr::utc_now()-std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count())<.5;});
    app.navigate(ui::Page::console);
    check(app.field(F::transceiver_spread).visible&&app.field(F::transceiver_spread).selected=="hf-best",
          "leaving satellite tuning did not restore terrestrial spread");
    app.select(F::transceiver_device,"bug");
    auto stale_copy=app.take_services();
    check(stale_copy.size()==1&&stale_copy.front().valid&&*stale_copy.front().valid&&
          vr::monitor_device()=="default","Bug interrupted live monitoring");
    app.toggle(*developer,true);
    const auto n=choices.size();
    check(recorder_count()==1&&n>=4&&choices[n-4].id=="legacy-monitor"&&
          choices[n-3].id=="virtual-recording"&&!choices[n-3].cycle&&
          choices[n-2].id=="predictions"&&choices[n-1].id=="recovery",
          "Unexpected Developer mode recorder order or cycling behavior");
    app.select(F::fast_mode,"virtual-recording");
    check(app.page()==ui::Page::virtual_recording,"Recorder selection did not open its own page");
    check(speaker_released(),"Inactive virtual monitor remained open on the recording page");
    check(!app.field(F::virtual_recording_consent).enabled,"Virtual receiver can record");
    for(const auto& c:ui::virtual_recording_screen())
        check(app.control(c).visible&&app.control_layout(c,1280,900).frame.w>0,"Recorder control is missing");
    app.toggle(F::virtual_recording_consent,true);
    check(!app.field(F::virtual_recording_consent).checked,"Ineligible recording consent persisted");
    app.select(F::transceiver_radio,"manual");
    pump(app,[]{return !vr::active();});
    check(vr::guests()==0,"Guest survived host departure");
    check(!*stale_copy.front().valid&&vr::bug_report().empty(),"Bug history or clipboard survived virtual exit");
    vr::start_host();
    vr::record(original_station,{vr::Modem::matrix,vr::Outcome::tx_failed});
    const auto fresh=vr::bug_report();
    check(fresh.find(" Matrix TX-failed")==std::string::npos&&
          fresh.find(" Matrix RX-closed")==std::string::npos&&
          fresh.find("older_discarded=0")!=std::string::npos,
          "Old station contaminated a new Bug report");
    vr::stop();
    check(!app.field(F::transceiver_added_noise).visible,"Virtual noise field remained on Manual");
    app.select(F::transceiver_radio,"usb");
    pump(app,[&] {return app.field(F::virtual_recording_consent).enabled;});
    check(!app.field(F::virtual_recording_consent).checked&&physical_opens==0,
          "Selecting the recorder started physical work without consent");
    app.edit(F::virtual_recording_csv,"invalid");
    app.toggle(F::virtual_recording_consent,true);
    check(!app.field(F::virtual_recording_consent).checked&&physical_opens==0,
          "Invalid CSV reached the physical device");
    check(app.control(*developer).visible&&app.control(*developer).enabled,"Recorder page hid the Developer mode switch");
    app.toggle(*developer,false);
    check(app.page()==ui::Page::screensaver&&recorder_count()==0&&!app.page_visible(ui::Page::virtual_recording)&&
          !app.field(F::virtual_recording_consent).checked,"Developer mode left the recorder accessible");
    app.select(F::fast_mode,"virtual-recording");
    app.toggle(F::virtual_recording_consent,true);
    check(app.page()==ui::Page::screensaver&&physical_opens==0,"Stale recorder input reached the device");
    app.toggle(*developer,true);
    app.select(F::fast_mode,"virtual-recording");
    check(recorder_count()==1&&app.page()==ui::Page::virtual_recording&&
          !app.field(F::virtual_recording_consent).checked&&physical_opens==0,
          "Returning to the recorder duplicated the choice or reused consent");
    app.select(F::fast_mode,"screensaver");
    check(!app.page_visible(ui::Page::virtual_recording),"Recorder page leaked to another modem");
    app.close();
    pump(app,[&]{return app.finished();});
    return 0;
}
}
int main(int argc,char** argv) {
    // Use the native playback path but never the operator's audio routes.
    const auto sink=std::filesystem::path(__FILE__).parent_path()/"fixtures/virtual-null.conf";
    if(!std::filesystem::is_regular_file(sink)||setenv("ALSA_CONFIG_PATH",sink.c_str(),1))return 1;
    std::filesystem::path deck_data;
    if(std::getenv("DATAPUMP_TEST_GUI_TUNNEL_DECK")) {
        const char* xdg=std::getenv("XDG_DATA_HOME");
        const auto base=xdg&&*xdg?std::filesystem::path(xdg):std::filesystem::temp_directory_path();
        deck_data=base/(
            "datapump-round-rock-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(deck_data);
        if(setenv("XDG_DATA_HOME",deck_data.c_str(),1)) {
            std::filesystem::remove_all(deck_data);
            return 1;
        }
    }
    const int result=gui_main(argc,argv,"virtual-test",exercise);
    if(!deck_data.empty())std::filesystem::remove_all(deck_data);
    return result;
}
