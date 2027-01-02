#include "gui/application.hpp"
#include "gui/bitmap_gesture.hpp"
#include "gui/record_interactions.hpp"
#include "gui/tunnel/session.hpp"
#include "gui/tunnel/coverage.hpp"
#include "gui/tunnel/screen.hpp"
#include "gui/tunnel/controller.hpp"
#include "gui/tunnel/plots.hpp"
#include "tunnel_pass_fixture.hpp"
#include "gui/matrix/pointing.hpp"
#include "../src/gui/satellite_power.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/legacy/auth.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

using namespace datapump;
using namespace datapump::gui;
namespace {
using F=ui::Field;
using C=ui::Command;
using P=ui::Page;
using namespace std::chrono_literals;
void check(bool value,const std::string& why) {if(!value)throw std::runtime_error(why);}
struct Temp {
    std::filesystem::path dir=std::filesystem::temp_directory_path()/
        ("datapump-tunnel-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp(){check(std::filesystem::create_directory(dir),"Cannot create test folder");}
    ~Temp(){std::error_code ec;std::filesystem::remove_all(dir,ec);}
};
struct DataHome {
    Temp root;
    std::string variable;
    std::optional<std::string> previous;
    DataHome() {
#ifdef _WIN32
        variable="LOCALAPPDATA";
#elif defined(__APPLE__)
        variable="HOME";
#else
        variable="XDG_DATA_HOME";
#endif
        if(const auto* value=std::getenv(variable.c_str()))previous=value;
#ifdef _WIN32
        check(_putenv_s(variable.c_str(),root.dir.string().c_str())==0,"Could not isolate user data directory");
#else
        check(setenv(variable.c_str(),root.dir.c_str(),1)==0,"Could not isolate user data directory");
#endif
    }
    ~DataHome() {
#ifdef _WIN32
        (void)_putenv_s(variable.c_str(),previous?previous->c_str():"");
#else
        if(previous)(void)setenv(variable.c_str(),previous->c_str(),1);
        else (void)unsetenv(variable.c_str());
#endif
    }
};
void wait(Application& app,bool suite=false) {
    const auto end=std::chrono::steady_clock::now()+(suite?600s:50s);
    while(app.enabled(C::tunnel_cancel)&&std::chrono::steady_clock::now()<end) {
        app.tick();std::this_thread::sleep_for(5ms);
    }
    check(!app.enabled(C::tunnel_cancel),"Timed out · "+app.field(F::tunnel_status).text);
    check(app.take_services().empty(),"Unrequested file or clipboard service");
}
auto request(Application& app,C cmd) {
    check(app.enabled(cmd),"Unavailable file service · "+app.field(F::tunnel_status).text);
    app.activate(cmd);
    auto requests=app.take_services();
    check(requests.size()==1,"Missing or multiple file services");
    return requests.front().id;
}
void layout(Application& app,std::initializer_list<P> pages={P::tunnel_satellite,P::tunnel_live}) {
    for(const auto page:pages) {
        app.select_page(page);
        check(app.page()==page,"Page navigation");
        const bool management=page==P::predictions_tunnel;
        for(const auto w:{ui::min_width,ui::default_width,1920}) {
            const int h=w==ui::min_width?ui::min_height:w==ui::default_width?ui::default_height:1080;
            std::vector<std::pair<ui::Rect,std::string>> cells;
            bool scan=false,probes=false,prior_quiet=false,prior_help=false,clock=false,relays=false;
            for(const auto& c:ui::console_screen())if(c.page==page&&!c.persistent&&app.control(c).visible) {
                const auto box=app.control_layout(c,w,h);
                auto item=box.frame;
                if(c.field==F::tunnel_downlink_loss)
                    check(item.w>=250,"Downlink loss control clips the typical expectation label");
                if(c.field==F::tunnel_acquisition)scan=c.kind==ui::Kind::choice&&item.w>=140;
                if(c.field==F::tunnel_probes)probes=c.kind==ui::Kind::toggle&&item.w>=140;
                if(c.field==F::tunnel_prior_quiet) {
                    prior_quiet=c.kind==ui::Kind::toggle&&item.w>=140&&item.h>=20;
                    prior_help=std::string(c.help).find("three quiet passes")!=std::string::npos&&
                        std::string(c.help).find("Start probes")!=std::string::npos;
                }
                if(c.field==F::tunnel_clock_status)
                    clock=c.read_only&&c.multiline&&c.scrollable&&item.h>=28&&item.w>=440;
                if(c.field==F::tunnel_relays)
                    relays=c.kind==ui::Kind::list&&item.w>=140&&item.h>=20;
                if(box.has_label){item.h+=item.y-box.label.y;item.y=box.label.y;}
                check(item.x>=0&&item.y>=0&&item.x+item.w<=w&&item.y+item.h<=h&&item.w>0&&item.h>0,
                      std::string("Outside window · ")+c.label);
                for(const auto& [other,name]:cells)
                    check(other.x+other.w<=item.x||other.y+other.h<=item.y||
                        item.x+item.w<=other.x||item.y+item.h<=other.y,"Overlap · "+name+" / "+c.label);
                cells.emplace_back(item,c.label);
            }
            if(management)
                check(scan&&probes&&prior_quiet&&prior_help,
                      "Missing, clipped, or unclear prior-quiet confirmation controls");
            else {
                check(cells.size()>=12,"Missing Tunnel controls");
                check(!scan&&!probes&&!prior_quiet,"Prediction controls duplicated in Tunnel");
                check(clock==(app.field(F::tunnel_source).selected=="live"),"Tunnel clock status misplaced or clipped");
                check(relays,"Auto relay list missing or clipped from a Tunnel view");
            }
        }
    }
}
void prediction_settings() {
    // Exercise the real RX worker with a disconnected hardware stub.
    std::atomic_int discoveries=0;
    matrix_ui::SatelliteHardware hw;
    hw.discover=[&](auto,auto){++discoveries;return matrix_ui::Ic7100Usb{.error="Test radio disconnected"};};
    const auto epoch=tunnel::Mission{}.orbit(59112)->epoch_utc();
    hw.satellite_clock=[epoch]{return epoch;};
    Application app({},std::move(hw));
    app.start();
    app.toggle(F::automatic_file_saving,false);
    const auto& controls=ui::console_screen();
    auto field=[&](F id)->const ui::Control& {
        const auto it=std::ranges::find_if(controls,[&](const auto& c) {
            return c.page==P::predictions_tunnel&&c.field==id;
        });
        check(it!=controls.end()&&app.control(*it).visible,"Missing Tunnel prediction setting");
        return *it;
    };
    const auto& choices=app.field(F::fast_mode).options;
    check(!app.field(F::developer_mode).checked&&choices.back().id=="predictions"&&
          choices.back().label=="Satellite Predictions","Satellite Predictions missing for ordinary operators");
    app.select(F::fast_mode,"predictions");
    app.tick();
    check(app.page()==P::predictions_files&&app.page_visible(P::predictions_matrix)&&
          app.page_visible(P::predictions_tunnel)&&!app.page_visible(P::tunnel_satellite),
          "Satellite Predictions did not open the shared Files tab");
    layout(app,{P::predictions_tunnel});
    for(auto id:{F::tunnel_acquisition,F::tunnel_probes,F::tunnel_prior_quiet})
        check(std::ranges::none_of(controls,[&](const auto& c){return c.field==id&&c.page!=P::predictions_tunnel;}),
              "Misplaced prediction control");
    check(field(F::tunnel_status).read_only&&app.control(field(F::tunnel_source)).state.selected=="live",
          "Maintenance status or live profile missing");
    app.select(field(F::tunnel_acquisition),"if");
    app.select(field(F::tunnel_target),"sonate-2");
    app.select(field(F::tunnel_divider),"10");
    app.select(field(F::tunnel_power),"25");
    app.edit(field(F::tunnel_callsign),"AB3PI-15");
    const auto& probes=field(F::tunnel_probes);
    const auto& prior=field(F::tunnel_prior_quiet);
    const auto limit=std::chrono::steady_clock::now()+3s;
    while(!app.control(probes).enabled&&std::chrono::steady_clock::now()<limit) {
        app.tick();std::this_thread::sleep_for(5ms);
    }
    check(app.control(probes).enabled&&!app.control(prior).enabled,"Missing prerequisite for active probes · "+
          app.field(F::tunnel_status).text);
    app.toggle(probes,true);
    app.toggle(prior,true);
    const auto configured=[&]{return app.field(F::tunnel_probes).checked&&app.field(F::tunnel_prior_quiet).checked&&
        app.field(F::tunnel_target).selected=="sonate-2"&&app.field(F::tunnel_acquisition).selected=="if"&&
        app.field(F::tunnel_divider).selected=="10"&&app.field(F::tunnel_power).selected=="25"&&
        app.field(F::tunnel_callsign).text=="AB3PI-15";};
    check(configured()&&!app.enabled(C::tunnel_listen)&&!app.enabled(C::tunnel_transmit),
          "Configuring probes made radio controls available");
    app.select_page(P::predictions_matrix);
    check(app.field(F::prediction_sources).selected=="all","Default survey dropped references");
    app.select(F::prediction_sources,"direct");
    app.toggle(F::satellite_ft_intensive,true);
    check(app.field(F::satellite_ft_intensive).checked&&app.field(F::legacy_historical_search).checked,
          "Intensive search in Predictions diverged from the modems");
    app.toggle(F::tunnel_probes,false);
    app.select(F::tunnel_acquisition,"inv");
    app.select_page(P::predictions_files);
    app.select(F::prediction_sources,"traffic");
    check(app.field(F::prediction_sources).selected=="direct","An inactive survey control changed configuration");
    app.select_page(P::predictions_tunnel);
    app.tick();
    check(configured()&&!discoveries&&!app.audio_allowed(),"Management changed the receiver or lost settings");
    app.select(F::fast_mode,"tunnel");
    app.tick();
    check(app.page()==P::tunnel_satellite&&configured()&&!app.enabled(C::tunnel_transmit)&&
          !app.field(F::tunnel_message).enabled,"Tunnel did not adopt the maintenance settings");
    app.select(F::tunnel_target,"iss-vhf");
    app.toggle(F::tunnel_probes,true);
    app.toggle(prior,true);
    app.select(F::tunnel_acquisition,"usb");
    check(!app.field(F::tunnel_prior_quiet).checked&&!app.field(F::tunnel_probes).checked&&
          app.field(F::tunnel_acquisition).selected=="if","Relay change retained consent or hidden controls accepted edits");
    app.toggle(F::developer_mode,true);
    check(choices.back().id=="recovery"&&choices[choices.size()-2].id=="predictions",
          "Satellite Predictions must immediately precede Satellite Recovery");
    layout(app);
    app.select(F::fast_mode,"predictions");
    app.select_page(P::predictions_tunnel);
    app.tick();
    app.toggle(probes,true);app.toggle(prior,true);
    check(app.field(F::tunnel_prior_quiet).checked,"Could not confirm quiet time for a new relay");
    app.select(F::fast_mode,"screensaver");
    app.select(F::fast_mode,"satellite");
    app.select(F::transceiver_gain,"-3");
    check(app.field(F::transceiver_gain).selected=="-3","Fixture could not establish non-default antenna gain");
    app.select(F::fast_mode,"predictions");
    app.select_page(P::predictions_tunnel);
    app.tick();
    check(!app.field(F::tunnel_probes).checked&&!app.field(F::tunnel_prior_quiet).checked&&
          app.field(F::tunnel_acquisition).selected=="if","Leaving Tunnel retained consent or reset the scan");
    check(app.field(F::prediction_sources).selected=="direct","Survey setting was lost across modems");
    app.toggle(probes,true);app.toggle(prior,true);
    app.select(F::fast_mode,"tunnel");
    check(app.field(F::tunnel_gain).selected=="-3"&&app.field(F::tunnel_prior_quiet).checked&&
          app.field(F::tunnel_probes).checked,"Returning with existing antenna gain lost probe settings");
    check(app.field(F::tunnel_source).selected=="live","Returning from Predictions changed the Live audio default");
    app.select_page(P::tunnel_live);
    check(app.field(F::tunnel_source).selected=="live","Live / Test changed the shared source");
    app.select(F::tunnel_source,"simulation");
    app.select(F::fast_mode,"predictions");
    app.select_page(P::predictions_tunnel);
    check(app.field(F::tunnel_source).selected=="simulation"&&!app.field(F::tunnel_probes).checked,
          "Opening Predictions overrode the explicit simulation source or retained probe consent");
    app.select(F::fast_mode,"tunnel");
    check(app.field(F::tunnel_source).selected=="simulation"&&!app.enabled(C::tunnel_listen),
          "Returning from Predictions silently left Simulation");
    app.close();
}
void continuous_reception() {
    matrix_ui::SatelliteHardware hw;
    const auto ui_thread=std::this_thread::get_id();
    std::atomic_uint attempts=0;
    hw.discover=[&](auto,auto){
        if(std::this_thread::get_id()!=ui_thread)++attempts;
        return matrix_ui::Ic7100Usb{.error="Disconnected fixture"};
    };
    tunnel_ui::Controller panel(hw,true);
    panel.show(true,satellite::Site{30.5,-97.8,0.},"AB3PI");
    panel.poll(false);
    check(!panel.running()&&!attempts,"RX started before the previous station owner drained");
    panel.poll(true);
    check(panel.passive()&&panel.field(F::tunnel_source).enabled&&panel.field(F::tunnel_target).enabled&&
          panel.field(F::tunnel_channel).enabled&&!panel.enabled(C::tunnel_cancel),
          "Automatic passive RX did not start or locked setup");
    auto until=std::chrono::steady_clock::now()+6s;
    while(attempts<2&&std::chrono::steady_clock::now()<until) {
        panel.poll(true);
        std::this_thread::sleep_for(10ms);
    }
    check(attempts==2,"Disconnected receiver failed to retry or spun continuously");
    panel.toggle(F::tunnel_test_to_fail,true);
    panel.activate(C::tunnel_suite_iss);
    check(panel.enabled(C::tunnel_suite_stop),"Passive listening blocked the test suite");
    panel.activate(C::tunnel_suite_stop);
    panel.toggle(F::tunnel_test_to_fail,false);
    const auto summary=panel.field(F::tunnel_status).text;
    check(summary.starts_with("Tests stopped"),"Live source lost the stopped suite summary");
    until=std::chrono::steady_clock::now()+3s;
    while(std::chrono::steady_clock::now()<until) {
        panel.poll(true);
        if(attempts>=3&&!panel.running())break;
        std::this_thread::sleep_for(5ms);
    }
    const auto& resumed=panel.field(F::tunnel_status).text;
    check(attempts>=3&&resumed.starts_with(summary)&&resumed.find("Disconnected fixture")!=std::string::npos,
          "Automatic RX did not resume and preserve the stopped suite summary");
    panel.select(F::tunnel_source,"simulation");
    panel.poll(true);
    check(!panel.running(),"Simulation retained automatic radio ownership");
    panel.select(F::tunnel_source,"live");
    panel.select(F::tunnel_target,"sonate-2");
    panel.toggle(F::tunnel_probes,true);
    panel.toggle(F::tunnel_prior_quiet,true);
    panel.poll(true);
    check(panel.passive()&&panel.field(F::tunnel_prior_quiet).checked&&
          std::string_view(panel.listen_label())=="Start probes",
          "Automatic restart consumed active probe approval");
    panel.show(true,{}, {},false,5,{},true);
    panel.poll(true);
    check(!panel.running()&&!panel.enabled(C::tunnel_listen),"Predictions kept automatic RX running");
    panel.radio_input(true,"default","left",145825000);
    check(!panel.field(F::tunnel_probes).enabled&&!panel.field(F::tunnel_probes).checked&&
          !panel.field(F::tunnel_prior_quiet).checked,"Manual kept automatic probe access");
    panel.show(true);
    check(!panel.enabled(C::tunnel_transmit_noise)&&!panel.field(F::tunnel_monitor_echo).visible,
          "Manual allowed radio output");
    panel.show(false);
}
void station_callsign() {
    DataHome home;
    const auto profile=datapump::satellite::prediction_directory().parent_path();
    std::filesystem::create_directories(profile);
    // An obsolete preference must never override or supply a public identity.
    std::ofstream(profile/"tunnel-callsign.txt")<<"AB3PI\n";
    matrix_ui::SatelliteHardware hw;
    hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{.error="Isolated callsign test"};};
    const auto epoch=tunnel::Mission{}.orbit(59112)->epoch_utc();
    hw.satellite_clock=[epoch]{return epoch;};
    tunnel_ui::Controller panel(hw,true);
    panel.show(true,satellite::Site{30.5052,-97.8203,240.});
    check(panel.field(F::tunnel_callsign).text.empty(),"Tunnel used the old private profile as a default");
    panel.station_callsign("N0ABC");
    check(panel.field(F::tunnel_callsign).text=="N0ABC","Late Legacy identity did not arrive");
    panel.station_callsign("W2XYZ");
    check(panel.field(F::tunnel_callsign).text=="W2XYZ","An inferred identity masked the new selection");
    panel.station_callsign("W2XYZ/P");
    check(panel.field(F::tunnel_callsign).text.empty(),"Incompatible identity left a stale callsign");
    panel.edit(F::tunnel_callsign,"K1ABC-7");
    panel.station_callsign("W2XYZ");
    panel.show(false);
    panel.show(true,{},"N0ABC");
    check(panel.field(F::tunnel_callsign).text=="K1ABC-7","Legacy identity overwrote an explicit SSID");
    panel.edit(F::tunnel_callsign,"");
    panel.station_callsign("N0ABC");
    check(panel.field(F::tunnel_callsign).text.empty(),"An explicit clear was overwritten by inference");
    panel.show(false);

    // Start directly on Tunnel with a real, isolated Web of Trust inventory.
    // A remote public key is never an operator identity.
#ifdef __APPLE__
    const auto keys=home.root.dir/"Library"/"Application Support"/"DataPump"/"legacy-keys";
#else
    const auto keys=profile/"legacy-keys";
#endif
    legacy::auth::Keyring remote(home.root.dir/"remote");
    const auto pub=remote.generate("W4XYZ");
    std::filesystem::create_directories(keys);
    std::filesystem::copy_file(remote.directory()/pub.filename,keys/pub.filename);
    Application app({.page=P::tunnel_satellite},hw);
    app.start();
    const auto wait_for=[&](auto ready) {
        const auto until=std::chrono::steady_clock::now()+10s;
        do {
            app.tick();
            if(ready())return;
            std::this_thread::sleep_for(20ms);
        } while(std::chrono::steady_clock::now()<until);
        throw std::runtime_error("Tunnel did not discover Legacy identities on direct startup");
    };
    wait_for([&]{return !app.field(F::legacy_key_list).records.empty();});
    check(app.page()==P::tunnel_satellite&&!app.field(F::developer_mode).checked&&
          !app.field(F::tunnel_monitor_echo).checked,"Satellite startup enabled echo decoding");
    app.toggle(F::tunnel_monitor_echo,true);
    app.tick();
    check(app.field(F::tunnel_monitor_echo).checked,
          "The ordinary Satellite page lost the operator's echo opt-in on poll");
    app.toggle(F::tunnel_test_to_fail,true);
    check(!app.field(F::tunnel_test_to_fail).checked,"Ordinary Satellite exposed a developer-only test");
    app.toggle(F::tunnel_monitor_echo,false);
    check(app.field(F::tunnel_callsign).text.empty(),"Remote public key populated the packet source");
    legacy::auth::Keyring owner(keys);
    owner.generate("K2OWN");
    wait_for([&]{return app.field(F::tunnel_callsign).text=="K2OWN";});
    check(app.field(F::tunnel_message).text.empty(),"Station identity changed the message");
    owner.generate("N2OWN");
    wait_for([&]{return app.field(F::legacy_identity).options.size()==2;});
    check(app.field(F::tunnel_callsign).text.empty(),"Ambiguous local identities kept an inferred packet source");
    app.close();
}
void shared_map_positions() {
    DataHome home;
    matrix_ui::SatelliteHardware hw;
    hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{.error="Map test"};};
    const auto epoch=tunnel::Mission{}.orbit(59112)->epoch_utc();
    hw.satellite_clock=[epoch]{return epoch;};
    Application app({.simulation_only=true},hw);
    app.start();
    app.select(F::fast_mode,"tunnel");
    app.select(F::tunnel_source,"simulation");
    app.select(F::tunnel_place,"Sydney");
    app.select(F::tunnel_radius,"25");
    app.select(F::tunnel_peer,"London");
    const auto same=[&](F a,F b) {
        const auto& first=app.field(a).text;
        const auto& second=app.field(b).text;
        return !first.empty()&&!second.empty()&&std::abs(std::stod(first)-std::stod(second))<1e-6;
    };
    app.select(F::fast_mode,"satellite");app.tick();
    check(same(F::satellite_latitude,F::tunnel_latitude)&&same(F::satellite_longitude,F::tunnel_longitude)&&
          app.field(F::satellite_radius).selected=="25"&&same(F::satellite_rx_latitude,F::tunnel_rx_latitude)&&
          same(F::satellite_rx_longitude,F::tunnel_rx_longitude),"Tunnel endpoints did not reach Satellite Matrix");
    check(same(F::legacy_sat_latitude,F::tunnel_latitude)&&same(F::legacy_sat_longitude,F::tunnel_longitude)&&
          app.field(F::legacy_sat_radius).selected=="25","Legacy missed the shared Self position and radius");
    app.select(F::satellite_place,"Austin TX");
    app.select(F::satellite_peer,"Sydney");
    app.select(F::satellite_rx_radius,"100");
    app.select(F::fast_mode,"screensaver");app.tick();
    app.select(F::fast_mode,"tunnel");app.tick();
    check(app.field(F::tunnel_place).selected=="Austin TX"&&app.field(F::tunnel_peer).selected=="Sydney"&&
          same(F::tunnel_latitude,F::satellite_latitude)&&same(F::tunnel_rx_longitude,F::satellite_rx_longitude),
          "Matrix endpoints failed to cross Screensaver into Tunnel");
    const auto previous=app.field(F::satellite_rx_latitude).text;
    app.edit(F::tunnel_rx_latitude,"12");
    app.edit(F::tunnel_rx_longitude,"-");
    app.select(F::fast_mode,"satellite");
    check(app.field(F::satellite_rx_latitude).text==previous&&app.field(F::satellite_rx_radius).selected=="100",
          "An incomplete destination edit replaced the applied point or radius");
    app.select(F::fast_mode,"tunnel");
    app.activate(C::tunnel_clear_down);
    app.select(F::fast_mode,"satellite");
    check(app.field(F::satellite_rx_latitude).text.empty()&&app.field(F::satellite_rx_longitude).text.empty()&&
          app.field(F::satellite_peer).selected=="nearby","Cleared destination reappeared on Matrix");
    app.select(F::satellite_peer,"London");
    app.select(F::fast_mode,"tunnel");
    check(app.field(F::tunnel_peer).selected=="London","A newer destination was lost after a clear");
    app.select(F::fast_mode,"satellite");
    app.select(F::satellite_peer,"nearby");
    app.select(F::fast_mode,"tunnel");
    check(app.field(F::tunnel_rx_latitude).text.empty()&&app.field(F::tunnel_peer).selected=="nearby",
          "Matrix clear did not propagate to Tunnel");
    app.select(F::tunnel_place,"Sydney");
    app.select(F::tunnel_radius,"25");
    app.select(F::tunnel_peer,"London");
    const auto dir=satellite::prediction_directory();
    check(!satellite::load_latest(dir).site,"Map editing silently saved a station");
    app.select(F::fast_mode,"predictions");app.tick();
    const auto until=std::chrono::steady_clock::now()+3s;
    while(!app.enabled(C::satellite_save)&&std::chrono::steady_clock::now()<until) {
        app.tick();std::this_thread::sleep_for(5ms);
    }
    check(app.enabled(C::satellite_save),"The shared station cannot be saved from Predictions");
    app.activate(C::satellite_save);
    const auto saved=satellite::load_latest(dir);
    check(saved.site&&saved.radius_miles==25&&
          std::abs(saved.site->latitude_deg-std::stod(app.field(F::tunnel_latitude).text))<1e-6,
          "Save predictions did not store the last Tunnel position · "+app.field(F::prediction_save_status).text);
    app.close();
    Application fresh({.simulation_only=true},hw);
    fresh.start();fresh.select(F::fast_mode,"tunnel");
    check(fresh.field(F::tunnel_place).selected=="Sydney"&&fresh.field(F::tunnel_radius).selected=="25"&&
          fresh.field(F::tunnel_peer).selected=="nearby","Restart lost the saved station or retained a session destination");
    fresh.close();
}
void low_pass_outlook() {
    tunnel::Mission mission;
    mission.station({30.5052,-97.8203,240.});
    const auto epoch=mission.orbit(59112)->epoch_utc();
    for(unsigned day=0;day<7;++day) {
        const auto now=epoch+day*86400.;
        const auto horizon=mission.forecast("sonate-2",now,0,86400);
        if(std::ranges::none_of(horizon.passes,[](const auto& pass){return pass.peak_elevation_deg<5.;}))continue;
        matrix_ui::SatelliteHardware hw;
        hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{.error="Offline forecast"};};
        hw.satellite_clock=[now]{return now;};
        tunnel_ui::Controller panel(hw,true);
        panel.show(true,mission.station(),"K2OWN");
        panel.edit(F::tunnel_message,"ab3pi");
        const auto& text=panel.field(F::tunnel_outlook).text;
        check(text.find("below 5° minimum")!=text.npos,"A low SONATE-2 pass vanished without an explanation");
        check(text.find("TX preview")!=text.npos||!panel.enabled(C::tunnel_transmit),
              "Unmarked horizon pass offered for transmission");
        panel.show(false);
        return;
    }
    throw std::runtime_error("Bundled SONATE-2 week lacks a low pass for the outlook test");
}
void offline_transmit_schedule() {
    const auto epoch=tunnel::Mission{}.orbit(59112)->epoch_utc();
    const auto monotonic=std::chrono::steady_clock::now();
    std::atomic_uint discoveries=0;
    matrix_ui::SatelliteHardware hw;
    hw.satellite_clock=[epoch,monotonic] {
        return epoch+std::chrono::duration<double>(std::chrono::steady_clock::now()-monotonic).count();
    };
    hw.discover=[&](auto,auto) {
        ++discoveries;
        return matrix_ui::Ic7100Usb{.error="Disconnected fixture"};
    };
    tunnel_ui::Controller panel(hw,true);
    panel.show(true,satellite::Site{30.5052,-97.8203,240.},"AB3PI");
    panel.poll(false); // another modem currently owns the shared station
    const auto relay_row=[&](std::string_view id)->const ui::Record& {
        const auto& list=panel.field(F::tunnel_relays).records;
        const auto row=std::ranges::find(list,id,&ui::Record::id);
        check(row!=list.end(),"Missing Auto relay row · "+std::string(id));
        return *row;
    };
    check(panel.field(F::tunnel_relays).visible&&
          relay_row("sonate-2").cells.at(0).text=="ON"&&
          relay_row("iss-vhf").cells.at(0).text=="OFF"&&
          relay_row("iss-uhf").cells.at(0).text=="OFF",
          "Auto relay list defaults or visible field changed");
    check(panel.field(F::tunnel_acquisition).selected=="if"&&
          panel.caption(ui::Bitmap::tunnel_waterfall).starts_with("IF 12 kHz")&&
          std::ranges::any_of(panel.field(F::tunnel_acquisition).options,
              [](const auto& option){return option.id=="usb"&&option.label=="USB-D";}),
          "Live Tunnel did not default to Wide IF while keeping USB-D selectable");
    panel.edit(F::tunnel_callsign,"");
    panel.edit(F::tunnel_message,"ab3pi");
    panel.poll(false);
    check(!panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("Packet callsign")!=std::string::npos,
          "A missing packet callsign did not explain the transmit lockout");
    panel.edit(F::tunnel_callsign,"AB3PI");
    panel.select(F::tunnel_target,"auto");
    check(panel.enabled(C::tunnel_transmit),
          "Valid Auto schedule required an already available radio or explicit target · "+
          panel.field(F::tunnel_rate).text);
    const auto ready=panel.field(F::tunnel_rate).text;
    const auto& outlook=panel.field(F::tunnel_outlook).text;
    bool concrete=false;
    for(const auto& relay:tunnel::relays())
        concrete=concrete||ready.find(relay.name)!=std::string::npos;
    check(concrete&&ready.find("SONATE-2")!=std::string::npos&&ready.find("UTC")!=std::string::npos&&
          outlook.find("TX preview")!=std::string::npos&&outlook.find("ISS")==std::string::npos,
          "Auto transmit offer did not identify its concrete relay and approved UTC window");
    const auto& loss=panel.field(F::tunnel_downlink_loss);
    check(panel.field(F::tunnel_gain).selected=="auto"&&ready.find("Auto vertical · RF min ↑ ")!=ready.npos&&
          ready.find(" ↓ ")!=ready.npos&&loss.selected=="145"&&std::ranges::count_if(loss.options,[](const auto& option) {
              return option.label.find("typical expectation")!=std::string::npos;
          })==1&&std::ranges::any_of(loss.options,[](const auto& option) {
              return option.id=="145"&&option.label=="145 dB (typical expectation)";
          })&&ready.find("Auto → Rapid")!=std::string::npos&&
          ready.find("≥14 clean, nonoverlapping replies")!=std::string::npos&&
          ready.find("expected distinct positions at 50%")!=std::string::npos&&
          panel.field(F::tunnel_margin).selected=="3"&&
          ready.find("43.0 dB-Hz after margin (38.0 dB-Hz required for live TX)")!=std::string::npos,
          "Typical downlink, Auto vertical forecast or scheduled SONATE-2 budget missing · "+ready);
    panel.select(F::tunnel_power,"0.000001");
    check(!panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("RF min ↑ ")!=std::string::npos&&
          panel.field(F::tunnel_outlook).text.find("pass skipped")!=std::string::npos,
          "A 1 µW uplink was offered or its RF rejection was hidden · "+panel.field(F::tunnel_rate).text);
    panel.select(F::tunnel_power,ui::satellite_auto_power_id);
    panel.select(F::tunnel_indoor,"10");
    check(panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("Auto → Balanced")!=std::string::npos&&
          panel.field(F::tunnel_rate).text.find("33.0 dB-Hz after margin (32.0 dB-Hz required")!=std::string::npos,
          "Incorrect SONATE-2 profile after 10 dB indoor loss · "+panel.field(F::tunnel_rate).text);
    panel.select(F::tunnel_margin,"6");
    check(panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("Auto → Sensitive")!=std::string::npos&&
          panel.field(F::tunnel_rate).text.find("30.0 dB-Hz after margin")!=std::string::npos,
          "The explicit 6 dB reserve did not restore Sensitive with 10 dB indoor loss");
    panel.select(F::tunnel_margin,"13");
    check(!panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.starts_with("TX · Next SONATE-2")&&
          panel.field(F::tunnel_rate).text.find("23.0 dB-Hz after margin")!=std::string::npos&&
          panel.field(F::tunnel_outlook).text.find("23.0 dB-Hz after margin")!=std::string::npos&&
          panel.field(F::tunnel_rate).text.find(" · 0/54 positions")!=std::string::npos,
          "Auto lost the separate indoor loss or failed to explain the excluded pass");
    panel.select(F::tunnel_downlink_loss,"135");
    check(!panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find(" · 50/54 positions")!=std::string::npos,
          "An optimistic manual loss bypassed the geometric downlink constraint");
    panel.select(F::tunnel_gain,"0");
    check(!panel.enabled(C::tunnel_transmit)&&panel.field(F::tunnel_gain).selected=="0"&&
          panel.field(F::tunnel_rate).text.find("0 dBi vertical · RF min ↑ ")!=std::string::npos&&
          panel.field(F::tunnel_rate).text.find(" · 50/54 positions")!=std::string::npos&&
          panel.field(F::tunnel_rate).text.find("33.0 dB-Hz after margin")!=std::string::npos,
          "Declaring 0 dBi bypassed the Auto vertical's blocked downlink");
    panel.select(F::tunnel_gain,"-3");
    check(!panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("-3 dBi vertical · RF min ↑ ")!=std::string::npos,
          "Negative antenna gain lost the vertical pattern");
    panel.select(F::tunnel_gain,"5");
    check(panel.enabled(C::tunnel_transmit)&&panel.field(F::tunnel_indoor).selected=="10"&&
          panel.field(F::tunnel_rate).text.find("5 dBi vertical · RF min ↑ ")!=std::string::npos&&
          panel.field(F::tunnel_rate).text.find("38.0 dB-Hz after margin")!=std::string::npos&&
          panel.field(F::tunnel_rate).text.find("Auto → Sensitive")!=std::string::npos,
          "The in-pass downlink did not override an optimistic paired-profile reference");
    panel.select(F::tunnel_gain,"6");
    check(panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("6 dBi directional · RF min ↑ ")!=std::string::npos,
          "The first directional antenna choice retained the vertical pattern");
    panel.select(F::tunnel_gain,"auto");
    panel.select(F::tunnel_indoor,"0");
    panel.select(F::tunnel_downlink_loss,"145");

    panel.select(F::tunnel_relays,"sonate-2");
    check(relay_row("sonate-2").cells.at(0).text=="OFF"&&
          !panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("Enable")!=std::string::npos,
          "An empty Auto relay list did not explain why Transmit was disabled");
    panel.select(F::tunnel_target,"sonate-2");
    check(panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("SONATE-2")!=std::string::npos,
          "Explicit SONATE-2 target did not override the Auto relay list");
    panel.select(F::tunnel_downlink_loss,"155");
    check(!panel.enabled(C::tunnel_transmit)&&panel.field(F::tunnel_rate).text.find(
              "23.0 dB-Hz after margin (24.0 dB-Hz required for live TX)")!=std::string::npos,
          "Insufficient SONATE-2 budget did not explain the blocked schedule");
    panel.select(F::tunnel_gain,"1");
    check(!panel.enabled(C::tunnel_transmit)&&panel.field(F::tunnel_rate).text.find(
              "23.99 dB-Hz after margin")!=std::string::npos,
          "Rejected SONATE-2 estimate rounded up to the live threshold");
    panel.select(F::tunnel_gain,"0");
    panel.select(F::tunnel_margin,"10");
    check(panel.enabled(C::tunnel_transmit)&&panel.field(F::tunnel_downlink_loss).selected=="155"&&
          panel.field(F::tunnel_rate).text.find("0 dBi vertical · RF min ↑ ")!=std::string::npos&&
          panel.field(F::tunnel_rate).text.find("Auto → Sensitive")!=std::string::npos&&
          panel.field(F::tunnel_rate).text.find("26.0 dB-Hz after margin (24.0 dB-Hz required")!=std::string::npos,
          "Changing the reserve did not independently update the scheduled budget");
    panel.select(F::tunnel_sonate_profile,"balanced");
    check(!panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("32.0 dB-Hz required")!=std::string::npos,
          "an explicit Balanced choice silently fell back to the other waveform");
    panel.select(F::tunnel_sonate_profile,"auto");
    panel.select(F::tunnel_downlink_loss,"145");
    panel.select(F::tunnel_margin,"6");
    panel.select(F::tunnel_target,"auto");
    panel.select(F::tunnel_relays,"sonate-2");
    check(relay_row("sonate-2").cells.at(0).text=="ON"&&panel.enabled(C::tunnel_transmit),
          "Auto relay could not be enabled again");

    // An operator-selected input mode persists across a radio-input change.
    panel.select(F::tunnel_acquisition,"usb");
    check(panel.field(F::tunnel_rate).text.find("USB-D")!=std::string::npos&&
          panel.caption(ui::Bitmap::tunnel_waterfall).starts_with("USB-D"),
          "Explicit USB-D choice was not reflected in the preview");
    panel.select(F::tunnel_acquisition,"if");
    panel.activate(C::tunnel_transmit);
    auto until=std::chrono::steady_clock::now()+3s;
    while(std::chrono::steady_clock::now()<until) {
        panel.poll(false);
        if(panel.field(F::tunnel_status).text.find("Waiting for")!=std::string::npos)break;
        std::this_thread::sleep_for(5ms);
    }
    const auto waiting=panel.field(F::tunnel_status).text;
    check(panel.running()&&waiting.find("Waiting for")!=std::string::npos&&
          waiting.find("UTC")!=std::string::npos,
          "Approved Auto pass did not remain armed while the station was unavailable · "+waiting);
    check(!panel.enabled(C::tunnel_transmit)&&!panel.transmit_disabled_reason(C::tunnel_transmit).empty()&&
          panel.enabled(C::tunnel_cancel)&&panel.transmit_disabled_reason(C::tunnel_cancel).empty(),
          "An armed Tunnel pass should explain the transmit lock and allow cancellation");
    const auto armed_profile=panel.field(F::tunnel_sonate_profile).selected;
    check(!panel.field(F::tunnel_sonate_profile).enabled&&!panel.field(F::tunnel_multipass).enabled&&
          !panel.field(F::tunnel_record_pass).enabled,
          "Arming a pass left profile, continuation or recording controls active");
    panel.select(F::tunnel_sonate_profile,"balanced");
    panel.toggle(F::tunnel_multipass,true);
    check(panel.field(F::tunnel_sonate_profile).selected==armed_profile&&
          !panel.field(F::tunnel_multipass).checked&&panel.running(),
          "Armed pass silently accepted a profile or continuation change");
    check(std::ranges::any_of(tunnel::relays(),[&](const auto& relay) {
        return waiting.find(relay.name)!=std::string::npos;
    }),"Waiting TX status lost its approved relay");
    const auto tx_uplink_lat=panel.field(F::tunnel_latitude).text;
    const auto tx_uplink_lon=panel.field(F::tunnel_longitude).text;
    const auto tx_downlink_lat=panel.field(F::tunnel_rx_latitude).text;
    const auto tx_downlink_lon=panel.field(F::tunnel_rx_longitude).text;
    check(panel.field(F::tunnel_map).enabled&&panel.field(F::tunnel_map_projection).enabled,
          "An armed transmission disabled map navigation");
    panel.select(F::tunnel_map_projection,"globe");
    check(panel.field(F::tunnel_map_rotation).enabled,
          "An armed transmission disabled globe rotation");
    panel.select(F::tunnel_map_rotation,"east");
    check(!panel.map_drag(400,200,800,400,false)&&panel.map_drag(480,232,800,400,true),
          "An armed transmission prevented globe dragging");
    panel.select(F::tunnel_map_projection,"sky");
    panel.select(F::tunnel_map_rotation,"zenith");
    check(panel.field(F::tunnel_map_projection).selected=="sky"&&
          panel.field(F::tunnel_map_rotation).selected=="zenith"&&panel.running()&&panel.enabled(C::tunnel_cancel)&&
          panel.field(F::tunnel_latitude).text==tx_uplink_lat&&panel.field(F::tunnel_longitude).text==tx_uplink_lon&&
          panel.field(F::tunnel_rx_latitude).text==tx_downlink_lat&&panel.field(F::tunnel_rx_longitude).text==tx_downlink_lon,
          "Rotating the map while armed changed the station or cancelled the schedule");
    const auto armed_message=panel.field(F::tunnel_message).text;
    panel.select(F::tunnel_relays,"sonate-2");
    panel.edit(F::tunnel_message,"changed during approval");
    check(!panel.field(F::tunnel_relays).enabled&&!panel.field(F::tunnel_message).enabled&&
          relay_row("sonate-2").cells.at(0).text=="ON"&&
          panel.field(F::tunnel_message).text==armed_message,
          "Armed pass allowed its Auto relay set or payload to change");
    panel.activate(C::tunnel_cancel);
    check(!panel.running()&&!panel.enabled(C::tunnel_cancel),
          "Cancelling an offline prepared pass did not release it");

    // With the shared station available but the physical IC-7100 disconnected,
    // the worker still waits under the same approved SONATE-2 schedule.
    panel.poll(true);
    panel.select(F::tunnel_target,"sonate-2");
    panel.activate(C::tunnel_transmit);
    until=std::chrono::steady_clock::now()+3s;
    while(std::chrono::steady_clock::now()<until) {
        panel.poll(true);
        if(panel.field(F::tunnel_status).text.find("Waiting for IC-7100 USB")!=std::string::npos)break;
        std::this_thread::sleep_for(5ms);
    }
    const auto waiting_usb=panel.field(F::tunnel_status).text;
    check(panel.running()&&waiting_usb.find("Waiting for IC-7100 USB")!=std::string::npos&&
          waiting_usb.find("SONATE-2")!=std::string::npos&&waiting_usb.find("UTC")!=std::string::npos,
          "SONATE-2 schedule failed to remain armed while its IC-7100 was disconnected · "+waiting_usb);
    check(discoveries>0,"Disconnected pass never checked paired USB availability");
    panel.activate(C::tunnel_cancel);
    check(!panel.running()&&!panel.enabled(C::tunnel_cancel),
          "Cancelling a disconnected SONATE-2 pass failed");

    panel.select(F::tunnel_source,"simulation");
    panel.select(F::tunnel_target,"auto");
    panel.select(F::tunnel_relays,"sonate-2");
    check(relay_row("sonate-2").cells.at(0).text=="OFF"&&
          !panel.enabled(C::tunnel_transmit)&&
          panel.field(F::tunnel_rate).text.find("Enable")!=std::string::npos,
          "Simulation Auto ignored the empty relay set");
    for(const auto command:{C::tunnel_transmit,C::tunnel_transmit_noise})
        check(!panel.enabled(command)&&panel.transmit_disabled_reason(command).find("Enable a relay")!=std::string::npos,
              "Disabled Tunnel simulation did not explain the empty Auto relay set");
    panel.select(F::tunnel_target,"sonate-2");
    check(panel.enabled(C::tunnel_transmit)&&panel.transmit_disabled_reason(C::tunnel_transmit).empty(),
          "Explicit simulated SONATE-2 target did not override the Auto relay list");

    tunnel_ui::Controller manual(hw,true);
    manual.show(true,satellite::Site{30.5052,-97.8203,240.},"AB3PI");
    manual.radio_input(true,"USB-D fixture","left",0);
    for(const auto command:{C::tunnel_transmit,C::tunnel_transmit_noise})
        check(!manual.enabled(command)&&manual.transmit_disabled_reason(command).find("Manual is receive only")!=std::string::npos,
              "Disabled Tunnel transmission did not identify the Manual radio");
    check(manual.field(F::tunnel_acquisition).selected=="usb",
          "First manual receive did not start in USB-D");
    manual.select(F::tunnel_acquisition,"inv");
    manual.radio_input(false,"","",0);
    check(manual.field(F::tunnel_acquisition).selected=="inv",
          "Explicit IF inversion was discarded after changing audio input mode");
    manual.show(false);
    panel.show(false);
}
void interrupted_send() {
    using namespace tunnel_ui;
    const auto tiny=partial_window({100,700,400,80},100,25,6.,600);
    check(tiny.open==325&&tiny.close==475&&tiny.repetitions==1&&
          exchange_fits(tiny,469,6)&&!exchange_fits(tiny,469.1,6)&&!exchange_fits(tiny,324,6),
          "Turnaround or late PTT escaped the approved window");
    check(!partial_window({100,700,400,80},695,0,6,600).repetitions,"Partial exchange admitted");
    Settings settings;
    settings.divider=1;
    const auto& relay=*tunnel::relay("iss-vhf");
    Memory memory;
    // Use literal text so this still spans exactly five records after packing.
    Bytes source(tunnel::source_cell_size(1)*4+1,'X');
    memory.tx={tunnel::seal_message(settings.keys,settings.channel,source,false,1730112345,1),1,2,0};
    auto& tx=memory.tx;
    check(tx.records.size()==5&&tx.total()==40,"Whole train or public slot reuse geometry");
    unsigned completed=0;
    for(unsigned pass=0;tx.pending();++pass) {
        // Separate operator-approved windows, dropping different complete
        // replies on each sweep. Never assemble across different relays.
        auto& receiver=memory.listen_to(settings,relay,1);
        check(receiver.buffered_samples()==0,"Spliced PCM across passes");
        for(int n=0;n<7&&tx.pending();++n) {
            const auto payload=tx.payload();
            check(payload==tx.payload(),"Preparation advanced the pending cursor");
            const auto index=tx.next++;
            if(index==4||index==29||index==33||index==39)continue;
            auto audio=tunnel::synthesize_payload(payload);
            const auto stripe=tunnel::detect(audio,1);
            check(stripe.has_value(),"Continuation payload detection");
            if(auto got=receiver.push_stripe(*stripe)) {
                check(got->bytes==source,"Reassembled wrong transfer");
                ++completed;
            }
        }
        auto& other=memory.listen_to(settings,*tunnel::relay("sonate-2"),1);
        check(!other.stripes_received(),"Unrelated relay inherited partial reception");
    }
    check(completed==1,"Interrupted multi-record transfer incomplete or duplicated");
}
void dephased_record_schedule() {
    using tunnel_ui::Outgoing;
    Outgoing tx;
    tx.divider=5;
    tx.repetitions=10;
    tx.records.resize(5);
    for(std::size_t r=0;r<tx.records.size();++r)
        for(std::size_t b=0;b<tx.records[r].size();++b)
            tx.records[r][b]=static_cast<std::uint8_t>(r*29+b*7);

    const auto per=tunnel::stripes_per_record(tx.divider,false)*tx.repetitions;
    std::array<unsigned,5> survived{};
    std::array<unsigned,5> erased{};
    std::array<unsigned,5> fixed_order_survived{};
    std::array<std::array<unsigned,4>,4> erased_phase{};
    std::array<bool,4> seen{};
    for(std::size_t i=0;tx.pending();++i) {
        const auto payload=tx.payload();
        const auto base=4*(i/(4*per));
        const auto active=std::min<std::size_t>(4,tx.records.size()-base);
        const auto local=i-base*per;
        const auto cycle=local/active;
        if(local%active==0)seen.fill(false);
        // Identify each emitted packet independently of the slot scheduler.
        unsigned slot=0;
        for(;slot<active;++slot) {
            const auto expected=tunnel::Sender(tx.records[base+slot],tx.divider,
                                                tx.repetitions,slot,false).payload_at(cycle);
            if(payload==expected)break;
        }
        check(slot<active&&!seen[slot],"Dephasing repeated a slot or changed its stripe");
        seen[slot]=true;
        // Model a synchronous outage that erases every fourth exchange. The
        // former fixed order always erased slot 3 in each full group.
        if(i%4==3) {
            ++erased[base+slot];
            if(base==0)++erased_phase[slot][cycle%4];
        }
        else {
            ++survived[base+slot];
            ++fixed_order_survived[base+(local%active)];
        }
        ++tx.next;
    }
    for(unsigned slot=0;slot<4;++slot)
        check(survived[slot]>0&&erased[slot]>0,
              "Periodic outage still targets one multi-record slot permanently");
    check(fixed_order_survived[3]==0,
          "Every-fourth erasure no longer demonstrates the fixed-order failure");
    for(const auto& phases:erased_phase)
        check(std::ranges::all_of(phases,[](unsigned n){return n>0;}),
              "Periodic outage still creates a fixed ordinal phase hole");
    check(survived[4]>0,"Partial final record group lost every exchange");

    // A single record (including a page) keeps the exact prior payload order.
    for(const bool page:{false,true}) {
        Outgoing one;
        one.records.emplace_back();
        one.divider=5;
        one.repetitions=2;
        one.page=page;
        one.page_exchanges=tunnel::stripes_per_record(one.divider,page)*one.repetitions;
        for(std::size_t i=0;i<one.total();++i) {
            one.next=i;
            check(one.payload()==tunnel::Sender(one.records.front(),one.divider,
                  one.repetitions,0,page).payload_at(i),
                  "Single-record/page payload order changed");
        }
    }
}
void automatic_pass_span() {
    using namespace tunnel_ui;
    const auto& relay=*tunnel::relay("iss-vhf");
    Settings s;
    s.live=true;
    s.downlink.loss_db=110;
    s.divider=5;
    const std::array<satellite::Pass,1> full{{{0,600,300,80}}};
    const auto page=schedule(s,relay,full,0,2,false);
    check(page.minimum_span_seconds==300&&page.train.page&&page.window.repetitions==7&&
          page.exchanges()==56&&page.train.seconds(6)<300&&page.train.seconds(7)>=300&&
          std::abs(page.window.close-page.window.open-page.train.seconds(7))<1e-6,
          "A strong 5x link did not reserve seven actual page sweeps for half the pass");
    // Six sweeps still fit at this point, but using half of the *remaining*
    // time would silently drop the minimum promised at the original rise.
    check(!schedule(s,relay,full,300,2,false).window.repetitions,
          "Late readiness reduced the Auto minimum to a fraction of the remaining time");
    const auto noise=schedule(s,relay,full,0,0,false,nullptr,true);
    check(noise.window.repetitions==1&&noise.exchanges()==1&&noise.minimum_span_seconds==0,
          "Auto prolonged a noise test");
    s.sweep_policy=SweepPolicy::page;
    const auto explicit_page=schedule(s,relay,full,300,2,false);
    check(explicit_page.minimum_span_seconds==0&&explicit_page.window.repetitions==3&&
          explicit_page.exchanges()==24,"Explicit Page inherited the Auto duration floor");
    s.sweep_policy=SweepPolicy::pass_budget;
    s.pass_percent=25;
    const auto capped=schedule(s,relay,full,0,2,false);
    check(capped.minimum_span_seconds==0&&capped.window.repetitions&&
          capped.exchanges()*capped.train.exchange<=150.000001,
          "An explicit 25% ceiling was treated as a half-pass minimum");

    s.sweep_policy=SweepPolicy::automatic;
    s.pass_percent=0;
    s.divider=1;
    const auto fast=schedule(s,relay,full,0,1,true);
    check(!fast.train.page&&fast.minimum_span_seconds==300&&fast.window.repetitions>1&&
          fast.exchanges()==fast.window.repetitions*fast.train.stripes&&
          fast.train.seconds(fast.window.repetitions-1)<300&&
          fast.train.seconds(fast.window.repetitions)>=300&&fast.window.close<=600,
          "Auto did not round a small fast file up to whole repeated sweeps");
    // A deliberately long window needs more than the first 80 slow-page
    // exchanges. Additional rotated sweeps carry the same sealed record.
    const std::array<satellite::Pass,1> extended{{{0,1200,600,80}}};
    for(unsigned divider:{50u,100u}) {
        s.divider=divider;
        const auto slow=schedule(s,relay,extended,0,2,false);
        check(slow.minimum_span_seconds==600&&slow.exchanges()==90&&
              slow.window.page_exchanges==90&&slow.train.exchange*89<600&&
              slow.train.exchange*90>=600&&slow.window.close<=1200,
              "A slow page stopped at the first 80 exchanges below the local pass minimum");
    }
}
bool same_broadcast(const tunnel_ui::Schedule& a,const tunnel_ui::Schedule& b) {
    return a.window.repetitions&&a.window.repetitions==b.window.repetitions&&
        a.window.open==b.window.open&&a.window.close==b.window.close&&
        a.window.page_exchanges==b.window.page_exchanges&&a.exchanges()==b.exchanges()&&
        a.divider==b.divider&&a.train.exchange==b.train.exchange&&a.partial==b.partial&&
        a.minimum_span_seconds==b.minimum_span_seconds&&
        a.predicted_pass_start_utc==b.predicted_pass_start_utc&&
        a.predicted_overlap_seconds==b.predicted_overlap_seconds&&
        a.predicted_peak_deg==b.predicted_peak_deg&&a.edge_obstructed_seconds==b.edge_obstructed_seconds&&
        a.sonate_profile==b.sonate_profile&&a.sonate_required==b.sonate_required&&
        a.active_fields==b.active_fields&&a.available_positions==b.available_positions&&
        a.fresh_positions==b.fresh_positions;
}
void expect_rf_rejection(const tunnel_ui::Settings& s,const tunnel_ui::ApprovedPass& approved,bool other) {
    using namespace tunnel_ui;
    // Force a stale approval into the actual worker. The fake station must
    // never open a control or audio transport while rechecking the offer.
    Job changed{s,Action::send,Bytes{'a','b','3','p','i',' ','1',' ','g','o'},false,approved};
    check(planning_bytes(s,changed.data,false)==5,"Worker and forecast use different page classes");
    changed.settings.approved=true;
    Memory memory;
    memory.if_capacity=true;
    matrix_ui::SatelliteHardware offline;
    offline.satellite_clock=[&]{return approved.plan.window.open-3.;};
    offline.discover=[](auto,auto){return matrix_ui::Ic7100Usb{"fixture","fixture","fixture","1",{}};};
    offline.playback=[](const auto&)->matrix_ui::Ic7100Playback {
        throw std::runtime_error("Rejected RF offer opened playback");
    };
    std::string rejection;
    try {
        tunnel_ui::run(std::move(changed),memory,offline,{},{},[]()->std::unique_ptr<satellite::CivTransport> {
            throw std::runtime_error("Rejected RF offer opened CI-V");
        });
    } catch(const Error& e) {rejection=e.what();}
    check(rejection.starts_with("Approved pass no longer meets the RF budget")&&
          rejection.find(other?"Other":"Self")!=std::string::npos,
          "The worker failed to recheck an approved link before radio access · "+rejection);
}
void remote_link_veto(const tunnel::Mission& mission,const tunnel::Relay& relay,double epoch,
                      const satellite::Pass& pass) {
    using namespace tunnel_ui;
    Settings s;
    s.site=mission.station();s.target=relay.id;s.callsign="AB3PI";
    s.live=s.sonate_auto=s.wide_if=s.if_capacity=true;
    s.select_gain(std::nullopt);
    s.downlink.loss_db=110;
    const bool sonate=relay.id=="sonate-2";
    if(sonate) {
        s.sweep_policy=SweepPolicy::pass_budget;s.pass_percent=75;
        s.downlink.margin_db=15;
    } else {
        // Preserve the marginal ISS geometry that isolates the downlink veto.
        s.downlink.margin_db=6;
        s.downlink.indoor_loss_db=23;
    }
    const auto plan=[&] {
        return schedule(s,relay,{&pass,1},epoch+preparation_seconds(s,relay),5,false,nullptr,false,&mission);
    };
    const auto local=plan();
    const auto approved=offer_pass(mission,s,epoch,5,false);
    check(approved&&same_broadcast(local,approved->plan)&&!local.partial&&local.rf&&local.rf->fits(),
          "Missing locally feasible broadcast for a receiver-only RF veto");
    s.destination=sonate?satellite::Site{29.,-100.,0.}:satellite::Site{29.5,-99.,0.};
    const auto remote=broadcast_budget(s,mission,relay,local,5,true);
    check(receiver_covers(s,&mission,relay,{{&pass,1},pass},local)&&
          remote.uplink_margin_db==local.rf->uplink_margin_db&&remote.uplink_margin_db>0&&
          !remote.fits()&&remote.downlink_margin_db<0,
          "The receiver veto fixture lost full horizon, Doppler or uplink coverage");
    const auto veto=plan();
    check(!veto.window.repetitions&&veto.receiver_excluded&&veto.rf&&
          veto.rf->viable==remote.viable&&veto.rf->required==remote.required,
          "A visible receiver failed to veto a broadcast with inadequate return coverage");
    expect_rf_rejection(s,*approved,true);
    if(sonate) {
        s.sonate_auto=false;s.sonate_profile=tunnel::sonate::Profile::sensitive;
        const auto alternate=plan();
        check(local.sonate_profile==tunnel::sonate::Profile::balanced&&
              alternate.window.repetitions&&!alternate.partial&&alternate.rf&&alternate.rf->fits(),
              "Fixture no longer distinguishes a receiver veto from an automatic profile change");
    }
}
void broadcast_link(const tunnel::Mission& mission,const tunnel::Relay& relay,double epoch,
                    const satellite::Pass& pass) {
    using namespace tunnel_ui;
    Settings s;
    s.site=mission.station();s.target=relay.id;s.callsign="AB3PI";
    s.live=s.sonate_auto=s.wide_if=s.if_capacity=true;
    s.select_gain(std::nullopt);
    // An optimistic scalar floor makes geometric losses visible on both legs.
    s.downlink.loss_db=110;
    const auto plan=[&] {
        return schedule(s,relay,{&pass,1},epoch+preparation_seconds(s,relay),5,false,nullptr,false,&mission);
    };
    const auto self=plan();
    check(self.window.repetitions&&self.rf&&self.rf->fits()&&self.rf->required>0,
          "A usable Auto broadcast lost its in-pass RF budget");
    s.destination=s.site;
    s.destination_radius_miles=s.radius_miles;
    const auto both=plan();
    check(same_broadcast(self,both)&&both.rf&&both.rf->fits()&&
          coverage(s,mission,relay,both.divider,both.sonate_required!=0,both.window.open,both.end()).fits(),
          "A co-located listener changed the usable broadcast");
    const auto measure=[&] {return broadcast_budget(s,mission,relay,self,5,true);};
    const auto installed=measure();
    if(relay.id=="iss-vhf") {
        // Same orbit, times and record. UHF pays the frequency-dependent
        // loss twice and the IC-7100's lower power ceiling only on TX.
        const auto& uhf=*tunnel::relay("iss-uhf");
        const auto high=broadcast_budget(s,mission,uhf,self,5,true);
        const double frequency=20*std::log10(double(uhf.downlink_hz)/relay.downlink_hz);
        const double power=10*std::log10(s.planned_radio_watts(relay.uplink_hz)/
                                        s.planned_radio_watts(uhf.uplink_hz));
        check(frequency>9.&&power>0.&&
              std::abs(installed.uplink_margin_db-high.uplink_margin_db-frequency-power)<1.e-6&&
              std::abs(installed.downlink_margin_db-high.downlink_margin_db-frequency)<1.e-6,
              "VHF and UHF shared the wrong path loss or radio power limit");
    }
    const auto curve=[&] {return exchange_margins(s,mission,relay,self,true);};
    const auto automatic=curve();
    s.select_gain(0.);
    const auto declared=plan();
    check(same_broadcast(both,declared)&&declared.rf&&declared.rf->fits()&&
          declared.rf->viable==both.rf->viable&&declared.rf->required==both.rf->required&&
          declared.rf->uplink_margin_db==both.rf->uplink_margin_db&&
          declared.rf->downlink_margin_db==both.rf->downlink_margin_db,
          "Declaring 0 dBi changed the Auto broadcast or its link budget");

    // Keep a flat scientific reference independent of the GUI's 0 dBi choice.
    s.antenna=Antenna::reference;
    const auto flat=curve();
    const auto reference=measure();
    check(!flat.empty()&&flat.size()==automatic.size(),"Missing active pass geometry");
    // Both worst margins occur near the guarded 5° horizon. The vertical
    // projection adds a small positive loss to one 3 dB installation term.
    const auto vertical=[](double delta) {return delta>3.&&delta<3.2;};
    check(vertical(reference.uplink_margin_db-installed.uplink_margin_db)&&
          vertical(reference.downlink_margin_db-installed.downlink_margin_db),
          "The installed vertical loss was omitted or duplicated on a Tunnel leg");
    const double original_margin=s.downlink.margin_db;
    for(double reserve:{0.,13.})for(double gain:{-3.,0.,5.,6.}) {
        s.downlink.margin_db=reserve;
        s.select_gain(gain);
        const auto declared_curve=curve();
        const auto& baseline=gain<=5.?automatic:flat;
        check(declared_curve.size()==baseline.size()&&s.downlink.margin_db==reserve,
              "Declaring antenna gain changed the operator reserve or the number of exchanges");
        for(std::size_t i=0;i<baseline.size();++i) {
            if(!baseline[i].reply_loss_db)continue; // Paired SONATE-2 quiet key.
            check(std::abs(declared_curve[i].up-baseline[i].up-gain)<1.e-6&&
                  std::abs(declared_curve[i].down-baseline[i].down-gain+reserve-original_margin)<1.e-6&&
                  declared_curve[i].reply_loss_db==baseline[i].reply_loss_db,
                  "Antenna gain selected the wrong pattern or spent the independent receive reserve");
        }
    }
    s.select_gain(6.);
    s.downlink.margin_db=original_margin+3;
    const auto calibrated=measure();
    check(std::abs(calibrated.uplink_margin_db-reference.uplink_margin_db-6.)<1.e-6&&
          std::abs(calibrated.downlink_margin_db-reference.downlink_margin_db-3.)<1.e-6,
          "Directional gain or the receive reserve was charged incorrectly");
    s.downlink.indoor_loss_db=10;
    const auto indoor=measure();
    check(std::abs(indoor.downlink_margin_db-calibrated.downlink_margin_db+10.)<1.e-6&&
          indoor.uplink_margin_db==calibrated.uplink_margin_db,
          "Manual indoor loss did not reach the predicted downlink exactly once");

    s.downlink.indoor_loss_db=0;s.downlink.margin_db=original_margin;
    s.select_gain(std::nullopt);
    const auto approved=offer_pass(mission,s,epoch,5,false);
    check(approved&&approved->plan.rf&&approved->plan.rf->fits(),
          "Missing approved broadcast for the station preflight test");
    s.tx_power={1.e-6};
    const auto tx=plan();
    check(!tx.window.repetitions&&!tx.receiver_excluded&&tx.rf&&!tx.rf->fits()&&
          tx.rf->uplink_margin_db<0&&tx.rf->viable==0&&
          !offer_pass(mission,s,epoch,5,false),
          "Geometric overlap admitted a 1 µW uplink");
    expect_rf_rejection(s,*approved,false);
    s.tx_power={};
    s.downlink.noise_density_dbm_hz=-133;
    const auto rx=plan();
    check(tunnel::link_budget(budget(s,relay)).planning_cn0_db_hz>42.&&
          !rx.window.repetitions&&!rx.receiver_excluded&&rx.rf&&!rx.rf->fits()&&
          rx.rf->downlink_margin_db<0&&rx.rf->viable==0&&
          !offer_pass(mission,s,epoch,5,false),
          "An optimistic scalar estimate overrode the in-pass downlink budget");
    s.live=false;
    const auto predicted=plan();
    check(!predicted.window.repetitions&&predicted.rf&&!predicted.rf->fits(),
          "Predicted simulation scheduled a broadcast rejected by the RF model");
}
void broadcast_handoff(const tunnel::Mission& mission,const tunnel::Relay& relay,double epoch,
                       const satellite::Pass& pass) {
    using namespace tunnel_ui;
    Settings s;
    s.site=mission.station();s.target=relay.id;
    s.live=s.sonate_auto=s.wide_if=s.if_capacity=true;
    s.downlink.loss_db=135;
    // Keep the fixed 1× and 5× cases sensitive to timing and handoff constraints.
    s.select_gain(12.);
    const auto plan=[&](std::span<const satellite::Pass> windows) {
        return schedule(s,relay,windows,epoch+preparation_seconds(s,relay),2,false,nullptr,false,&mission);
    };
    const bool sonate=relay.id=="sonate-2";
    if(!sonate) {
        // The five-mile Other disk remains clear past Self's local set.
        // Charging its guard to Self as well would veto this broadcast.
        s.radius_miles=0;
        const auto self=plan({&pass,1});
        s.destination=satellite::Site{29.5,-99.,0.};s.destination_radius_miles=5;
        const auto model=mission.prediction_envelope(relay.norad,pass.start_utc,pass.end_utc);
        check(model&&pass.end_utc-self.end()<1.+(model->displacement_km()+5.*1.609344)/7.5&&
              same_broadcast(self,plan({&pass,1})),"Other's edge guard shortened Self's visibility");
        s.destination.reset();s.destination_radius_miles=0;s.radius_miles=5;
        s.divider=1;
    }
    // Emulate expiry of a correction during one continuous local pass.
    // The earlier segment is too short for half of the parent duration.
    const double duration=pass.end_utc-pass.start_utc;
    const double cut=pass.start_utc+.4*duration;
    std::array pieces{pass,pass};
    pieces[0].end_utc=pieces[0].peak_utc=pieces[1].start_utc=cut;
    const auto later=plan(pieces);
    check(later.window.repetitions&&later.minimum_span_seconds==.5*duration&&
          later.window.open>cut&&later.end()<pass.end_utc&&
          later.exchanges()*later.train.exchange+1.e-6>=later.minimum_span_seconds,
          "A prediction handoff reset the local minimum or let a train cross models");
    // Adjacent floating-point timestamps also describe one pass. With
    // equal halves, neither separately guarded piece can hold the train.
    const double half=pass.start_utc+.5*duration;
    pieces[0].end_utc=pieces[0].peak_utc=half;
    pieces[1].start_utc=pieces[1].peak_utc=std::nextafter(half,pass.end_utc);
    check(!plan(pieces).window.repetitions,"Auto joined two prediction pieces or shrank its minimum");

    // Explicit Page fits in either piece. The remote listener sees only
    // the second page, so it must veto the pass rather than select a sibling.
    s.sweep_policy=SweepPolicy::page;
    if(!sonate)s.divider=5;
    const auto first=plan({&pieces[0],1});
    const auto second=plan({&pieces[1],1});
    check(same_broadcast(first,plan(pieces))&&second.window.repetitions&&
          first.end()<half&&second.window.open>half,"Missing two independently eligible Page windows");
    s.destination=sonate?satellite::Site{31.5,-101.,0.}:satellite::Site{17.5,-104.,0.};
    const auto veto=plan(pieces);
    check(!veto.window.repetitions&&veto.receiver_excluded&&
          same_broadcast(second,plan({&pieces[1],1})),
          "Receiver veto moved a broadcast across a prediction handoff in the same pass");
}
void broadcast_advisory(const tunnel::Mission& mission,const tunnel::Relay& relay,double epoch,
                        std::span<const satellite::Pass> passes) {
    using namespace tunnel_ui;
    // Two consecutive Cedar Park opportunities from the built-in orbits. Auto
    // must choose the same whole ISS exchanges or SONATE UTC keys with Other.
    check(passes.size()>=2,"Missing consecutive local broadcast passes");
    Settings s;
    s.site=mission.station();s.target=relay.id;
    s.live=s.sonate_auto=s.wide_if=s.if_capacity=true;
    s.select_gain(std::nullopt);
    s.downlink.loss_db=135;
    const auto plan=[&](std::span<const satellite::Pass> windows) {
        return schedule(s,relay,windows,epoch+preparation_seconds(s,relay),5,false,nullptr,false,&mission);
    };
    const auto first=plan(passes.first(1));
    const auto second=plan(passes.subspan(1,1));
    check(first.window.repetitions&&second.window.repetitions&&!first.partial&&!second.partial&&
          (first.sonate_required!=0)==(relay.id=="sonate-2")&&
          first.minimum_span_seconds==.5*(passes[0].end_utc-passes[0].start_utc)&&
          second.minimum_span_seconds==.5*(passes[1].end_utc-passes[1].start_utc),
          "Missing complete Auto broadcasts with a local half-pass minimum");
    const auto covers=[&](const Schedule& x) {
        return coverage(s,mission,relay,x.divider,x.sonate_required!=0,x.window.open,x.end()).fits();
    };
    s.destination=satellite::Site{31.,-97.,0.};
    check(covers(first)&&same_broadcast(first,plan(passes.first(1))),
          "A reachable receiver changed the approved broadcast");
    check(!schedule(s,relay,passes,epoch,5,false).window.repetitions,
          "A live receiver was accepted without predictions");
    // Here the peer sees the first pass's center but misses an edge. A
    // shorter/recentered train would fit. The next broadcast fits unchanged.
    s.destination=satellite::Site{29.5,-96.5,0.};
    const auto mid=(first.window.open+first.end())*.5;
    check(!covers(first)&&coverage(s,mission,relay,first.divider,first.sonate_required!=0,mid,mid).fits()&&
          covers(second),"Fixture no longer distinguishes partial from complete coverage");
    const auto veto=plan(passes.first(1));
    check(!veto.window.repetitions&&veto.receiver_excluded,
          "An unsuitable receiver reshaped the first broadcast instead of skipping it");
    const auto offer=offer_pass(mission,s,epoch,5,false);
    check(same_broadcast(second,plan(passes.first(2)))&&offer&&same_broadcast(second,offer->plan),
          "Other changed the next eligible local broadcast or its GUI offer");

    s.live=false;
    s.destination.reset();
    const auto simulated=plan({});
    s.destination=satellite::Site{30.5,-97.8,0.};
    check(simulated.predicted_geometry&&same_broadcast(simulated,plan({})),
          "Other shifted the predicted simulation's Auto window");
}
void pass_planning() {
    using namespace tunnel_ui;
    Settings s;
    check(!s.divider&&s.sweep_policy==SweepPolicy::automatic,"Settings must default to Auto");
    s.live=true;
    const auto& relay=*tunnel::relay("iss-vhf");
    const std::array<satellite::Pass,3> passes{{{0,240,120,10},{600,987,825,24},{1500,2070,1785,75}}};
    check(observation_edge(passes[1],610,false,0) && observation_edge(passes[1],975,false,0) &&
          !observation_edge(passes[1],610,true,0) && !observation_edge(passes[1],975,false,820) &&
          !observation_edge(passes[1],820,false,0) && !observation_edge(passes[0],1,false,0),
          "Observation retunes escaped the idle long-pass shoulders");
    const auto plan_bytes=[&](std::string_view text) {
        return planning_bytes(s,Bytes(text.begin(),text.end()),false);
    };
    check(plan_bytes("ab3pi")==2&&plan_bytes("ab3pi ")==3&&plan_bytes("HEL")==5&&
          plan_bytes("ab3pi 1")==3&&plan_bytes("ab3pi 1 go")==5&&
          plan_bytes("ab3pj")==4&&plan_bytes("ab3pj ")==5&&plan_bytes("ab3pj/p")==6&&
          plan_bytes("ab3pj 1 go")==7&&plan_bytes("ab3pj/p 10")==8,
          "planned page overstates parity for a partial last dictionary byte");
    const Bytes packed(20,'a'),bulk(1601,'a');
    check(planning_bytes(s,packed,false)==10&&train_for(s,100,planning_bytes(s,packed,false),false).page&&
          planning_bytes(s,bulk,true)==bulk.size()&&planning_bytes(s,bulk,false)==801,
          "preview and delivery disagree on shared text packing or file bypass");
    const auto page=train_for(s,100,16,false);
    const auto plan=complete_window(passes,3,0,page);
    check(page.page&&page.sweeps==1&&page.stripes==80&&plan.repetitions==1&&plan.open>=1500&&
          plan.close<=2070&&std::abs(plan.close-plan.open-534.4)<.01,"100x page did not find first complete pass");
    check(!complete_window(passes,1670,0,page).repetitions,"Partial 100x page escaped admission");
    const auto shorter=complete_window(passes,1630,0,page);
    check(shorter.page_exchanges==65&&shorter.repetitions==1,"Short pass did not keep all affordable protection");
    s.sweep_policy=SweepPolicy::pass_budget;
    s.pass_percent=75;
    s.divider=100;
    const Bytes heartbeat{'a','b','3','p','i'};
    const auto heartbeat_bytes=planning_bytes(s,heartbeat,false);
    const auto explicit_page=train_for(s,100,heartbeat_bytes,false);
    const std::array<satellite::Pass,1> long_pass{{{0,600,300,80}}};
    const auto percent_plan=schedule(s,relay,long_pass,0,heartbeat_bytes,false);
    check(explicit_page.page&&explicit_page.minimum_stripes==datapump::tunnel::minimum_slow_page_exchanges&&
          heartbeat_bytes==2&&percent_plan.exchanges()==67&&
          percent_plan.window.close-percent_plan.window.open<=450.001,
          "Explicit pass percentage bypassed the compact 100x page or exceeded its budget");
    s.pass_percent=50;
    check(!schedule(s,relay,long_pass,0,heartbeat_bytes,false).window.repetitions,
          "100x compact page exceeded a 50% pass-use ceiling");
    s.divider=50;
    const auto paired_page=train_for(s,50,heartbeat_bytes,false);
    const auto paired_budget=schedule(s,relay,long_pass,0,heartbeat_bytes,false);
    check(paired_page.page&&paired_budget.exchanges()==44&&
          paired_budget.window.close-paired_budget.window.open<=300.001,
          "Explicit pass percentage did not use the compact 50x page within budget");
    s.divider=0;
    check(!train_for(s,50,planning_bytes(s,Bytes(100,'a'),false),false).page&&
          !train_for(s,50,heartbeat_bytes,true).page,
          "Explicit pass percentage forced bulk text or files into short-page coding");
    s.pass_percent=0;
    check(!train_for(s,50,heartbeat_bytes,false).page,"Shortest lost its explicit bulk sweep");
    s.sweep_policy=SweepPolicy::twice;
    check(!train_for(s,50,heartbeat_bytes,false).page,
          "Explicit bulk sweep choice was overridden by compact page coding");
    s.sweep_policy=SweepPolicy::automatic;
    s.pass_percent=0;
    const auto first=schedule(s,relay,passes,3,16,false);
    check(first.divider==50&&first.exchanges()==57&&first.window.open>=600&&first.window.close<=987,
          "Auto skipped a usable earlier 50x page or failed to add a partial second sweep");
    check(first.exchange_start(0)==first.window.open&&
          std::abs(first.exchange_start(56)+first.train.exchange-first.window.close)<1e-6,
          "Slow page cadence does not cover the scheduled interval");
    const auto late=schedule(s,relay,passes,721,16,false);
    check(late.divider==100&&late.exchanges()==80&&late.window.open>=1500,
          "Auto did not prefer 100x within a long pass");
    for(auto [length,rate]:{std::pair{267.19,0u},{267.2,50u},{400.79,50u},{400.8,50u},{415.,50u},{535.,100u}}) {
        for(double start:{0.,1798200000.}) {
            const satellite::Pass edge{start,start+length,start+length/2,45};
            auto tx=schedule(s,relay,std::span(&edge,1),start,16,false);
            check((tx.window.repetitions?tx.divider:0)==rate,"Auto pass boundary was wrong at "+std::to_string(length));
        }
    }
    const std::array<satellite::Pass,2> obstructed{{{0,415,205,70},{600,1110,855,78}}};
    s.blocked_percent=10;
    const auto live_unmasked=schedule(s,relay,obstructed,0,16,false);
    s.blocked_percent=0;
    const auto live_baseline=schedule(s,relay,obstructed,0,16,false);
    check(live_baseline.divider==50&&live_baseline.extra_repair&&!live_baseline.limited_repair&&
          live_unmasked.divider==live_baseline.divider&&
          live_unmasked.exchanges()==live_baseline.exchanges()&&
          live_unmasked.window.open==live_baseline.window.open&&
          live_unmasked.window.close==live_baseline.window.close,
          "Simulation-only edge obstruction changed live Auto scheduling");
    s.live=false;
    s.blocked_percent=10;
    s.simulation_seconds=415;
    const auto sheltered=schedule(s,relay,{},0,16,false);
    auto longer=s;longer.simulation_seconds=510;
    check(sheltered.divider==50&&sheltered.exchanges()==62&&
          blocked_in_simulation(s,sheltered,0)&&!blocked_in_simulation(s,sheltered,31)&&
          schedule(longer,relay,{},0,16,false).divider==100,
          "Simulation Auto missed a blocked edge or failed to preserve later pass fit");
    s.divider=100;
    check(schedule(s,relay,obstructed,0,16,false).divider==100,"Blockage overrode a manual rate");
    s.divider=0;
    s.blocked_percent=0;
    s.simulation_seconds=0;
    s.live=true;
    Outgoing resume;
    resume.records.resize(1);resume.divider=50;resume.next=145;
    s.sweep_policy=SweepPolicy::pass_budget;
    const auto tail=schedule(s,relay,passes,3,0,false,&resume);
    check(tail.divider==50&&tail.exchanges()==5&&tail.window.repetitions==1,"Auto changed a paused bulk transfer");
    s.sweep_policy=SweepPolicy::automatic;
    const auto auto_tail=schedule(s,relay,passes,3,0,false,&resume);
    check(!auto_tail.minimum_span_seconds&&auto_tail.exchanges()==5&&auto_tail.window.repetitions==1,
          "Auto padded an already approved bulk tail");
    check(!schedule(s,relay,passes,0,17,false).window.repetitions&&
          !schedule(s,relay,passes,0,1,true).window.repetitions,"Auto shortened bulk or chose a fast divider");
    s.downlink.margin_db=6;
    s.downlink.loss_db=164; // 100x meets the 6 dB test reserve, 50x does not
    const auto marginal=schedule(s,relay,obstructed,0,16,false);
    check(marginal.divider==100&&marginal.limited_repair&&marginal.window.close<=415&&
          marginal.window.repetitions,"Lost the only usable rate on an early marginal pass");
    check(schedule(s,relay,passes,0,16,false).window.open>=1500,"Dropped the requested reserve for an early pass");
    s.downlink.margin_db=tunnel::DownlinkConfig::default_margin_db;
    s.downlink.loss_db=140;
    s.divider=1;
    check(schedule(s,relay,passes,0,16,false).divider==1,"Overrode a manual high-speed link");
    s.divider=0;
    tunnel::Mission mission;mission.station({30.5052,-97.8203,240});
    s.site=mission.station();
    for(const auto* id:{"iss-vhf","sonate-2"}) {
        const auto epoch=mission.orbit(tunnel::relay(id)->norad)->epoch_utc();
        const auto initial=mission.forecast(id,epoch,5,86400);
        check(!initial.corrected&&!initial.observed&&initial.valid_until_utc>epoch&&
              mission.reference_current(tunnel::relay(id)->norad,epoch,epoch+60)&&
              !mission.reference_current(tunnel::relay(id)->norad,epoch+8*86400.,epoch+8*86400.+60),
              "Lost the dated maintenance reference");
        const auto norad=tunnel::relay(id)->norad;
        broadcast_advisory(mission,*tunnel::relay(id),epoch,initial.passes);
        broadcast_link(mission,*tunnel::relay(id),epoch,initial.passes.front());
        remote_link_veto(mission,*tunnel::relay(id),epoch,initial.passes.front());
        broadcast_handoff(mission,*tunnel::relay(id),epoch,initial.passes.front());
        Settings geo;
        geo.auto_relays={"iss-vhf","iss-uhf","sonate-2"};
        geo.site=mission.station();geo.divider=1;geo.target=id;
        geo.select_gain(12.); // Reserve enough S/N for the 1× geometry test.
        auto plan_for=[&]{return schedule(geo,*tunnel::relay(id),initial.passes,epoch,5,false,nullptr,false,&mission);};
        const auto local=plan_for();
        check(!geo.simulation_seconds&&local.predicted_geometry&&local.window.repetitions&&
            local.edge_obstructed_seconds>0&&local.predicted_overlap_seconds>0&&local.predicted_pass_start_utc>=epoch,
            "Default pass did not use local geometry and a vegetation mask");
        geo.destination=satellite::Site{31.,-97.,0.};
        const auto both=plan_for();
        check(same_broadcast(local,both),"Nearby site moved a predicted fixed-divider broadcast");
        geo.live=true;
        geo.destination.reset();
        const auto self=plan_for();
        geo.destination=satellite::Site{31.,-97.,0.};
        const auto live=plan_for();
        check(same_broadcast(self,live)&&std::ranges::any_of(initial.passes,[&](const auto& p) {
            return live.window.open>=p.start_utc&&live.window.close<=p.end_utc&&
                   std::abs(live.minimum_span_seconds-.5*(p.end_utc-p.start_utc))<1e-6&&
                   live.exchanges()*live.train.exchange+1e-6>=live.minimum_span_seconds;
        }),"Other changed a fixed divider's live window or reduced the local Auto minimum");
        geo.destination=satellite::Site{-30.5052,82.1797,0.};
        check(!plan_for().window.repetitions,"Opposite sides of Earth had a shared live pass");
        geo.target="auto";
        const auto listening=choose(mission,geo,epoch);
        auto local_rx=geo;local_rx.destination.reset();
        check(listening&&listening==choose(mission,local_rx,epoch),
              "Remote TX destination prevented local listening");
        geo.live=false;
        check(!plan_for().window.repetitions,"Simulation invented common coverage");
        geo.destination.reset();
        geo.divider=0;
        const auto simulated=choose(mission,geo,epoch,5);
        check(simulated,"Auto lost its relay");
        const auto chosen=schedule(geo,*simulated,{},epoch+3,5,false,nullptr,false,&mission);
        for(const auto& candidate:tunnel::relays())if(tunnel::available(candidate,100)) {
            auto alt=schedule(geo,candidate,{},epoch+3,5,false,nullptr,false,&mission);
            check(!alt.window.repetitions||(chosen.window.repetitions&&
                ((!chosen.partial&&alt.partial)||(chosen.partial==alt.partial&&chosen.window.open<=alt.window.open))),
                  "Auto missed an earlier usable local pass");
        }
        const double edge=initial.valid_until_utc;
        check(initial.probe_until_utc>edge+10. &&
              mission.reference_current(norad,edge-60.,edge-.01) &&
              !mission.reference_current(norad,edge-60.,edge) &&
              mission.probe_prediction_valid(norad,edge,edge+6.) &&
              !mission.probe_prediction_valid(norad,initial.probe_until_utc-6.,initial.probe_until_utc),
              "The maintenance reference and probe lifetimes were conflated");
        const auto& p=*std::ranges::max_element(initial.passes,{},[](const auto& p) {
            return p.end_utc-p.start_utc;
        });
        const double guard=mission.page_guard_seconds(norad,p.end_utc);
        const auto guarded=schedule(s,*tunnel::relay(id),std::span(&p,1),epoch,5,false,nullptr,false,&mission);
        check(guard>=1. && mission.page_guard_seconds(norad,edge-1.)>guard &&
              mission.page_guard_seconds(norad,edge+86400.)>mission.page_guard_seconds(norad,edge)&&
              guarded.window.repetitions && guarded.window.open>=p.start_utc+guard &&
              guarded.window.close<=p.end_utc-guard,"Auto did not reserve uncertain pass edges");
        if(norad==59112) {
            auto aged=s;
            aged.wide_if=true;
            aged.if_capacity=true;
            aged.target=id;
            aged.sweep_policy=SweepPolicy::page;
            const auto later=epoch+6*86400.;
            const auto offer=offer_pass(mission,aged,later,5,false);
            check(offer&&!offer->plan.partial&&offer->plan.window.open>edge,
                  "A complete pass within the RF allowance was lost at the old 50 km boundary");
            auto forecast=mission.forecast(id,later,5.,86400.);
            const auto label=prediction_label(forecast,later,offer);
            check(label.find("d old")!=std::string::npos&&label.find("drift can miss uplink")!=std::string::npos,
                  "Unverified aged pass omitted its uplink risk");
            forecast.observed=true;
            forecast.valid_until_utc=offer->plan.window.open+1.;
            check(prediction_label(forecast,later,offer).find("checked orbital fit")!=std::string::npos,
                  "Checked model missing at key");
            forecast.valid_until_utc=offer->plan.window.open;
            check(prediction_label(forecast,later,offer)==label,"Expired fit shown on a future key");
            const auto limit=coverage(aged,mission,*tunnel::relay(id),100,true,offer->plan.window.open,offer->end());
            check(limit.fits()&&limit.downlink_hz>200.&&limit.uplink_hz<1500.,"Missing displaced pass discriminator");
            auto edge_limit=limit;
            check(edge_limit.receiver_hz==4000.,"Wide IF lost its residual error allowance");
            edge_limit.downlink_hz=4000.;
            check(edge_limit.fits(),"Predicted Doppler was charged against the residual search twice");
            edge_limit.downlink_hz=4000.1;
            check(!edge_limit.fits(),"Wide IF exceeded the planned residual limit");
            const auto same=[&]{return coverage(aged,mission,*tunnel::relay(id),100,true,offer->plan.window.open,offer->end());};
            aged.if_capacity=false;
            check(!same().fits(),"A busy IF receiver was credited with unprocessed coverage");
            aged.if_capacity=true;aged.wide_if=false;
            check(!same().fits(),"Sequential USB tiles were treated as simultaneous payload coverage");
            matrix_ui::SatelliteHardware offline;
            offline.satellite_clock=[later]{return later;};
            offline.discover=[](auto,auto){return matrix_ui::Ic7100Usb{.error="Disconnected fixture"};};
            tunnel_ui::Controller panel(offline,true);
            panel.show(true,mission.station(),"AB3PI");
            panel.select(F::tunnel_acquisition,"usb");
            panel.edit(F::tunnel_message,"ab3pi");
            const auto& blocked=panel.field(F::tunnel_outlook).text;
            check(!panel.enabled(C::tunnel_transmit)&&
                  blocked.find("downlink uncertainty exceeds RX search near peak")!=blocked.npos&&
                  blocked.find("vs ±200.0 Hz) · refresh Satellite Predictions")!=blocked.npos&&
                  panel.field(F::tunnel_rate).text.starts_with("TX · Next SONATE-2"),
                  "Aged USB preview omitted the reason or remedy for the unavailable pass · "+blocked);
            panel.show(false);
            aged.wide_if=true;aged.shift_ppm=11.;
            check(!same().fits()&&same().downlink_hz<same().receiver_hz,
                  "A broad downlink search rescued an uplink outside the relay passband");
            aged.shift_ppm=.5;aged.destination=aged.site;aged.destination_radius_miles=500;
            check(!same().fits(),"A large destination uncertainty was ignored");
            std::cout<<"Aged SONATE pass · "<<offer->plan.exchanges()<<" fields · TX "<<limit.uplink_hz
                     <<" Hz · RX "<<limit.downlink_hz<<" Hz · elevation floor "<<limit.elevation_floor_deg<<" deg\n";
        }
        std::size_t opportunities=0,fallback=0,repaired=0;
        double longest=0;
        for(unsigned day=0;day<7;++day) {
            const auto start=epoch+day*86400.;
            const auto forecast=mission.forecast(id,start,5,86400);
            for(const auto& p:forecast.passes) {
                longest=std::max(longest,p.end_utc-p.start_utc);
                const auto fit=complete_window(std::span(&p,1),start+3,0,page);
                const auto automatic=schedule(s,*tunnel::relay(id),std::span(&p,1),start+3,16,false,nullptr,false,
                    id==std::string_view("sonate-2")?&mission:nullptr);
                if(id==std::string_view("sonate-2")) {
                    const auto windows=usable_windows(s,mission,*tunnel::relay(id),100,true,{&p,1});
                    unsigned available=0;
                    for(const auto& window:windows) {
                        const double first=2.+4*std::ceil((std::max(start+3,window.start_utc)-2.-1e-6)/4.);
                        unsigned count=0;
                        while(count<96&&first+(count+1)*4.<=window.end_utc+1e-6)++count;
                        if(count*4.+1e-6<.5*(p.end_utc-p.start_utc))continue;
                        available=std::max(available,count);
                        if(count>=automatic.sonate_required)break;
                    }
                    check((automatic.window.repetitions?automatic.exchanges():0)==
                          (available>=automatic.sonate_required?available:0),
                          "Guarded SONATE-2 opportunity missed in the built-in week");
                    if(automatic.window.repetitions&&!automatic.partial)++opportunities;
                }
                if(automatic.window.repetitions) {
                    check(std::abs(automatic.minimum_span_seconds-.5*(p.end_utc-p.start_utc))<1e-6&&
                          automatic.exchanges()*automatic.train.exchange+1e-6>=automatic.minimum_span_seconds,
                          "Automatic schedule did not span half the original visible pass");
                    if(id==std::string_view("sonate-2")) {
                        check(automatic.sonate_required>0&&automatic.window.close<=p.end_utc&&
                              automatic.window.open>=p.start_utc&&automatic.train.exchange==4.0&&
                              automatic.window.close-automatic.window.open+.001>=automatic.exchanges()*4.0,
                              "SONATE scheduled analog page lacked complete UTC field timing");
                    } else {
                        check(automatic.divider==(fit.repetitions&&!automatic.extra_repair?100u:50u)&&
                              (!automatic.extra_repair||fit.repetitions)&&
                              automatic.window.close<=p.end_utc&&automatic.window.open>=p.start_utc&&
                              automatic.window.close-automatic.window.open+.001>=automatic.exchanges()*automatic.train.exchange,
                              "Auto scheduled a page past the horizon or changed rate without a repair deficit");
                        fallback+=automatic.divider==50;
                        repaired+=automatic.extra_repair;
                    }
                } else if(id==std::string_view("iss-vhf")) check(p.end_utc-std::max(p.start_utc,start+3)<267.2,"Missed an available 50x pass");
                if(!fit.repetitions||id==std::string_view("sonate-2"))continue;
                check(fit.page_exchanges>=60&&fit.page_exchanges<=80&&fit.close<=p.end_utc&&
                      fit.close-fit.open+.001>=fit.page_exchanges*page.exchange,"Invalid real pass page admission");
                ++opportunities;
            }
        }
        std::cout<<id<<" built-in week · "<<opportunities<<(id==std::string_view("sonate-2")?" scheduled windows":" 100x windows")
                 <<" · "<<fallback<<" 50x selections ("<<repaired<<" for repair) · longest "<<longest<<" s\n";
        check(opportunities>0&&(id==std::string_view("sonate-2")||fallback>0),
              "Missing one Auto rate throughout the ISS reference week");
    }
    const auto compact=train_for(s,50,8,false);
    check(complete_window(passes,3,0,compact).page_exchanges==57&&
          complete_window(passes,1051,0,compact).page_exchanges==80,"50x did not adapt protection to pass length");
    check(!train_for(s,100,17,false).page&&!train_for(s,100,8,true).page,"Auto lost source content");
    const auto fast=train_for(s,1,384*22,false);
    check(!fast.page&&fast.sweeps==1&&fast.stripes==88&&fast.seconds(1)<600,"1x throughput or fit regression");
    s.keys.signing=fast::AmateurKey::generate();
    check(!train_for(s,100,1,false).page&&train_for(s,1,184,true).stripes==4&&
          train_for(s,1,185,true).stripes==8,"Signature dropped or misbudgeted");
}
void map_and_row(Application& app) {
    const auto& controls=ui::console_screen();
    auto control=[&](F id)->const auto& {
        const auto where=std::ranges::find(controls,id,&ui::Control::field);
        check(where!=controls.end(),"Missing shared row or Tunnel field");
        return *where;
    };
    for(auto id:{F::tunnel_latitude,F::tunnel_longitude,F::tunnel_rx_latitude,F::tunnel_rx_longitude,
                 F::tunnel_place,F::tunnel_peer,F::tunnel_area,F::tunnel_place_filter})
        check(std::ranges::find(controls,id,&ui::Control::field)==controls.end(),"Coordinate editor outside Full Map and Coordinates");
    for(auto id:{F::transceiver_radio,F::transceiver_mode,F::transceiver_device,F::transceiver_rf_shift,
                 F::transceiver_gain,F::transceiver_baseband,F::transceiver_shift,F::transceiver_tuning})
        check(app.control(control(id)).visible,"Shared Tunnel row hidden");
    check(app.field(F::transceiver_radio).selected=="usb"&&app.field(F::transceiver_mode).selected=="USB-D"&&
          app.field(F::transceiver_device).selected=="Simulation"&&app.field(F::transceiver_baseband).selected=="crystal"&&
          app.field(F::transceiver_shift).selected=="ic-7100"&&!app.field(F::transceiver_rf_shift).text.empty(),
          "Tunnel did not adopt the IC-7100 profile");
    app.select(F::transceiver_gain,"-3");
    check(app.field(F::tunnel_gain).selected=="-3"&&app.field(F::satellite_gain).selected=="-3"&&
          app.field(F::legacy_sat_gain).selected=="-3","Shared gain disconnected");
    app.select(F::transceiver_gain,"auto");
    check(app.field(F::transceiver_gain).selected=="auto"&&app.field(F::tunnel_gain).selected=="auto"&&
          app.field(F::satellite_gain).selected=="auto"&&app.field(F::legacy_sat_gain).selected=="0",
          "Restoring Auto lost the shared vertical model or changed Legacy's numeric baseline");
    app.select(F::transceiver_gain,"0");
    check(app.field(F::tunnel_gain).selected=="0"&&app.field(F::satellite_gain).selected=="0",
          "An explicit 0 dBi selection was replaced with Auto");
    app.select(F::tunnel_divider,"1");
    check(app.field(F::transceiver_mode).selected=="FM-D","Rate changed without updating shared mode");
    app.select(F::tunnel_divider,"auto");
    auto frame=std::ranges::find(controls,ui::Bitmap::satellite_tuning_bar,&ui::Control::bitmap);
    check(frame!=controls.end()&&app.control(*frame).visible,"Fixed channel tuner missing");
    bool painted=false;
    app.bitmap(*frame).source.paint(full_bitmap_request(540,36,false,true),
        [&](unsigned,unsigned,PixelBlock){painted=true;});
    check(painted,"No tuner bar painted");
    const auto& map=control(F::tunnel_map);
    const auto previous=app.field(F::tunnel_latitude).text;
    app.bitmap_pointer(map,400,200,800,400,true,app.bitmap(map).revision,false,false,true);
    check(!map.secondary_pointer&&app.field(F::tunnel_latitude).text==previous,"Compact map changed Self");
    for(auto cmd:{C::tunnel_pick_down,C::tunnel_pick_up,C::tunnel_clear_down})
        check(std::ranges::find(controls,cmd,&ui::Control::command)==controls.end(),"Location control escaped the full map");
    app.activate(C::tunnel_full_map);
    auto overlay=app.overlay();check(bool(overlay),"Full map did not open");
    const auto expanded=std::ranges::find(overlay->controls,ui::Bitmap::tunnel_map,&ui::Control::bitmap);
    check(expanded!=overlay->controls.end()&&expanded->surface&&app.control(*expanded).visible&&app.control(*expanded).enabled,
          "Expanded map is not interactive");
    app.activate(C::tunnel_pick_down);
    auto revision=app.bitmap(*expanded).revision;
    app.bitmap_pointer(*expanded,400,200,800,400,true,revision-1);
    check(app.field(F::tunnel_rx_latitude).text.empty(),"Stale map placed a site");
    app.bitmap_pointer(*expanded,400,200,800,400,true,revision);
    check(app.field(F::tunnel_latitude).text==previous&&!app.field(F::tunnel_rx_latitude).text.empty(),
          "Downlink selection changed the uplink site");
    const auto item=[&](F field)->const ui::Control& {
        const auto c=std::ranges::find(overlay->controls,field,&ui::Control::field);
        check(c!=overlay->controls.end()&&app.control(*c).visible&&app.control(*c).enabled,
              "Missing full map editor");
        return *c;
    };
    check(app.field(F::tunnel_map_projection).selected=="flat"&&
          app.field(F::tunnel_map_projection).options.size()==11,
          "Tunnel full map projection choices are missing");
    app.select(item(F::tunnel_map_projection),"globe");
    check(app.field(F::tunnel_map_projection).selected=="globe"&&
          app.field(F::tunnel_map_rotation).enabled,
          "Tunnel globe projection did not enable rotation");
    const auto map_digest=[&] {
        std::uint64_t digest=1469598103934665603ULL;
        app.bitmap(*expanded).source.paint(full_bitmap_request(320,160,false,true),
            [&](unsigned,unsigned,PixelBlock block) {
                for(std::size_t i=0;i<block.stride_bytes*block.height;++i)
                    digest=(digest^block.pixels[i])*1099511628211ULL;
            });
        return digest;
    };
    // Use the same pan adapter as the desktop. A completed drag emits no
    // release sample, and the next press can be anywhere on the sky.
    BitmapGesture pan;
    const auto send=[&](unsigned x,unsigned y,unsigned w,unsigned h,bool click,
                        std::uint64_t rev,bool dragging,bool right) {
        app.bitmap_pointer(*expanded,x,y,w,h,click,rev,false,dragging,right);
    };
    const auto current=[&] {return app.bitmap(*expanded).revision;};
    const auto before_rotation=map_digest();
    revision=current();
    pan.press(400,200,800,400,revision,send);
    pan.move(480,232,800,400,revision,send);
    const auto after_first_motion=map_digest();
    check(after_first_motion!=before_rotation,"Tunnel globe did not move during a drag");
    // The next motion sample can refer to the same displayed revision.
    pan.move(520,248,800,400,revision,send);
    check(map_digest()!=after_first_motion,"Tunnel globe dropped a captured drag sample after preview");
    pan.release(520,248,800,400,current(),send);
    app.activate(C::tunnel_pick_down);
    app.select(item(F::tunnel_map_projection),"sky");
    app.select(item(F::tunnel_map_rotation),"home");
    check(!app.enabled(C::tunnel_pick_up)&&!app.enabled(C::tunnel_pick_down),
          "Planetarium offered geographic site picking");
    const auto still=current();
    pan.press(284,31,320,160,still,send);
    pan.release(284,31,320,160,still,send);
    app.bitmap_pointer(*expanded,45,122,320,160,true,still,false,false,true);
    check(current()==still&&app.field(F::tunnel_latitude).text==previous,
          "A stationary planetarium click moved the camera or station");
    const auto sweep=[&](unsigned from,unsigned to,unsigned y) {
        const auto rev=current();
        pan.press(from,y,320,160,rev,send);
        check(current()==rev,"Re-grabbing the planetarium rotated it before any motion");
        pan.move(from+1,y+1,320,160,rev,send);
        check(current()==rev,"Sub-threshold pointer jitter rotated the planetarium");
        pan.move((from+to)/2,y,320,160,rev,send);
        check(current()!=rev,"Tunnel planetarium did not move during a drag");
        const auto halfway=current();
        pan.move(to,y,320,160,rev,send);
        check(current()!=halfway,"Tunnel planetarium dropped motion during a repaint");
        pan.release(to,y,320,160,current(),send);
    };
    check(app.bitmap(*expanded).pannable&&640*matrix_ui::Pointing::drag_step(320,160)>360.,
          "Planetarium fixture must pan through a full turn");
    std::array<std::uint64_t,5> sky{map_digest()};
    for(unsigned i=0;i<4;++i) {
        const unsigned start=20+i*30;
        sweep(start,start+160,40+i*16);
        sky[i+1]=map_digest();
        check(sky[i+1]!=sky[i],"An additional sky drag stopped rotating the camera");
    }
    for(unsigned i=4;i>0;--i) {
        sweep(300,140,110);
        check(map_digest()==sky[i-1],"Opposite drags did not recover the same planetarium orientation");
    }
    app.select(item(F::tunnel_map_projection),"globe");
    const auto down=app.field(F::tunnel_rx_latitude).text;
    pan.press(350,180,800,400,current(),send);
    pan.release(350,180,800,400,current(),send);
    check(app.field(F::tunnel_rx_latitude).text==down,"A site pick survived switching to the sky");
    app.activate(C::tunnel_pick_up);
    revision=app.bitmap(*expanded).revision;
    pan.press(350,180,800,400,revision,send);
    pan.release(350,180,800,400,revision,send);
    check(app.field(F::tunnel_latitude).text!=previous&&
          !app.field(F::tunnel_rx_latitude).text.empty(),
          "Globe picking did not preserve independent uplink and downlink sites");
    app.select(item(F::tunnel_map_projection),"sky");
    check(app.field(F::tunnel_map_rotation).options.size()==9,
          "Planetarium rotation controls are missing");
    app.select(item(F::tunnel_map_rotation),"zenith");
    check(app.field(F::tunnel_map_rotation).selected=="zenith",
          "Planetarium rotation selection was not retained");
    app.select(item(F::tunnel_map_projection),"flat");
    check(app.field(F::tunnel_radius).selected=="5"&&app.field(F::tunnel_radius).options.size()==8&&
          app.field(F::tunnel_radius).options.front().id=="0"&&
          app.field(F::tunnel_radius).options.back().id=="500",
          "Tunnel site certainty does not match the shared map radius choices");
    app.select(item(F::tunnel_radius),"25");
    check(app.field(F::tunnel_radius).selected=="25","Could not set uplink site uncertainty");
    app.select(item(F::tunnel_peer),"Sydney");
    app.edit(item(F::tunnel_place_filter),"waterl Ontario");
    app.select(item(F::tunnel_place),"Waterloo");
    check(app.field(F::tunnel_place).selected=="Waterloo"&&app.field(F::tunnel_peer).selected=="Sydney"&&
          app.field(F::tunnel_matches).text.starts_with("1 match "),"City search lost a map endpoint");
    app.edit(item(F::tunnel_place_filter),"");
    for(auto id:{F::tunnel_latitude,F::tunnel_longitude,F::tunnel_rx_latitude,F::tunnel_rx_longitude}) {
        const auto c=std::ranges::find(overlay->controls,id,&ui::Control::field);
        check(c!=overlay->controls.end()&&app.control(*c).visible&&app.control(*c).enabled,
              "Full map coordinates should be editable in ordinary mode");
    }
    check(app.overlay_key({ui::Key::escape}),"Could not leave the standard full map");
    app.toggle(F::developer_mode,true);
    app.activate(C::tunnel_full_map);
    overlay=app.overlay();
    check(bool(overlay),"Could not reopen full map for manual editing");
    app.edit(item(F::tunnel_latitude),"30.125");
    app.edit(item(F::tunnel_longitude),"-97.25");
    app.edit(item(F::tunnel_rx_latitude),"-11.5");
    app.edit(item(F::tunnel_rx_longitude),"60.1");
    check(app.field(F::tunnel_place).selected=="custom"&&app.field(F::tunnel_peer).selected=="map"&&
          app.field(F::tunnel_latitude).text=="30.125"&&app.field(F::tunnel_longitude).text=="-97.25"&&
          app.field(F::tunnel_rx_latitude).text=="-11.5"&&app.field(F::tunnel_rx_longitude).text=="60.1"&&
          app.field(F::tunnel_radius).selected=="25",
          "Developer coordinates lost the selected uncertainty");
    app.tick();
    app.activate(C::tunnel_pick_up);
    const auto& edited_map=item(F::tunnel_map);
    app.bitmap_pointer(edited_map,350,200,800,400,true,app.bitmap(edited_map).revision);
    check(app.field(F::tunnel_latitude).text!="30.125","Expanded map ignored uplink");
    app.activate(C::tunnel_clear_down);
    check(app.field(F::tunnel_rx_latitude).text.empty()&&app.field(F::tunnel_rx_longitude).text.empty()&&
          app.overlay_key({ui::Key::escape})&&!app.overlay(),"Map clear or Escape failed");
    app.toggle(F::developer_mode,false);
}
void display_clock_and_preview() {
    matrix_ui::SatelliteHardware hardware;
    double now=tunnel::Mission{}.orbit(59112)->epoch_utc()+300.;
    hardware.satellite_clock=[&]{return now;};
    tunnel_ui::Controller panel(hardware,false);
    panel.show(true,satellite::Site{30.503322,-97.801092,0.});
    const auto digest=[&] {
        std::uint64_t hash=1469598103934665603ULL;
        panel.bitmap(ui::Bitmap::tunnel_map,true).paint(full_bitmap_request(320,160,false,true),
            [&](unsigned,unsigned,PixelBlock block) {
                for(std::size_t i=0;i<block.stride_bytes*block.height;++i)
                    hash=(hash^block.pixels[i])*1099511628211ULL;
            });
        return hash;
    };
    auto revision=panel.bitmap_revision(ui::Bitmap::tunnel_map);
    const auto before=digest();
    now+=12.;
    std::this_thread::sleep_for(550ms);
    panel.poll(false);
    check(panel.bitmap_revision(ui::Bitmap::tunnel_map)>revision&&digest()!=before,
          "Tunnel map did not refresh from the current clock within one second");
    revision=panel.bitmap_revision(ui::Bitmap::tunnel_map);
    const auto profile=panel.profile();
    check(panel.field(F::tunnel_history).enabled&&panel.seek(3600,true)&&
          panel.field(F::tunnel_history).scroll.position==3600&&
          panel.bitmap_revision(ui::Bitmap::tunnel_map)>revision,
          "Tunnel horizontal timeline did not update map geometry");
    check(panel.profile().mode==profile.mode&&panel.profile().dial==profile.dial,
          "Map time preview changed the operational tuning");
    check(panel.seek(0,false)&&panel.field(F::tunnel_history).scroll.position==0,
          "Tunnel timeline could not return to the live clock");
    panel.show(false);
}
void sky_pointer_continuity() {
    constexpr satellite::Site site{30.503322,-97.801092,0.};
    constexpr unsigned width=800,height=400;
    tunnel::Mission mission;
    mission.station(site);
    const auto forecast=mission.forecast("sonate-2",mission.orbit(59112)->epoch_utc(),5.,86400.);
    check(!forecast.passes.empty(),"No SONATE-2 pass for the planetarium interaction fixture");
    double now=forecast.passes.front().peak_utc;
    matrix_ui::SatelliteHardware hardware;
    hardware.satellite_clock=[&]{return now;};
    tunnel_ui::Controller panel(hardware,false);
    panel.show(true,site);
    panel.select(F::tunnel_target,"sonate-2");
    panel.select(F::tunnel_map_projection,"sky");
    const auto digest=[&](const BitmapSource& source,unsigned paint_width=800,unsigned paint_height=400) {
        std::uint64_t hash=1469598103934665603ULL;
        source.paint(full_bitmap_request(paint_width,paint_height,false,true),
            [&](unsigned,unsigned,PixelBlock block) {
                for(std::size_t i=0;i<block.stride_bytes*block.height;++i)
                    hash=(hash^block.pixels[i])*1099511628211ULL;
            });
        return hash;
    };
    const auto painted=[&]{return digest(panel.bitmap(ui::Bitmap::tunnel_map,true));};
    matrix_ui::MapView following;
    following.projection("sky");following.observer=site;
    std::vector<matrix_ui::MapSatellite> pins;
    const auto reference=tunnel_ui::map(mission,"sonate-2",now,{},true,0,following,&pins);
    const auto before=painted();
    check(before==digest(reference),"Planetarium fixture differs from its public rendered geometry");
    auto revision=panel.bitmap_revision(ui::Bitmap::tunnel_map);
    panel.map_drag(400,200,width,height,false);
    panel.map_click(400,200,width,height,revision,true,false);
    check(painted()==before,"A stationary planetarium click changed its camera");
    const auto anchor=matrix_ui::Pointing::facing(following,pins,width,height);
    panel.map_drag(400,200,width,height,false);
    panel.map_drag(401,201,width,height,true);
    auto expected=anchor;
    expected.drag_from(anchor,1.,1.,matrix_ui::Pointing::drag_step(width,height));
    check(painted()==digest(tunnel_ui::map(mission,"sonate-2",now,{},true,0,expected)),
          "A small planetarium drag jumped away from the displayed following camera");
    now+=2.;
    std::this_thread::sleep_for(550ms);
    panel.poll(false);
    panel.map_drag(403,202,width,height,true);
    expected.drag_from(anchor,3.,2.,matrix_ui::Pointing::drag_step(width,height));
    check(painted()==digest(tunnel_ui::map(mission,"sonate-2",now,{},true,0,expected)),
          "A periodic repaint changed the captured planetarium drag anchor");
    const auto manual=painted();
    revision=panel.bitmap_revision(ui::Bitmap::tunnel_map);
    panel.map_drag(300,150,width,height,false);
    panel.map_click(300,150,width,height,revision,true,false);
    check(painted()==manual,"A manual planetarium click changed its camera");
    panel.select(F::tunnel_map_rotation,"follow");
    pins.clear();
    (void)tunnel_ui::map(mission,"sonate-2",now,{},true,0,following,&pins);
    expected=matrix_ui::Pointing::facing(following,pins,width,height);
    expected.rotate_sky("east");
    panel.select(F::tunnel_map_rotation,"east");
    check(painted()==digest(tunnel_ui::map(mission,"sonate-2",now,{},true,0,expected)),
          "Planetarium rotation control did not start from the displayed following bearing");
    constexpr unsigned resized_width=400,resized_height=600;
    panel.select(F::tunnel_map_rotation,"follow");
    (void)digest(panel.bitmap(ui::Bitmap::tunnel_map,true),resized_width,resized_height);
    // A background compact-map repaint has a separate viewport.
    (void)digest(panel.bitmap(ui::Bitmap::tunnel_map,false),320,160);
    expected=matrix_ui::Pointing::facing(following,pins,resized_width,resized_height);
    expected.rotate_sky("west");
    panel.select(F::tunnel_map_rotation,"west");
    check(digest(panel.bitmap(ui::Bitmap::tunnel_map,true),resized_width,resized_height)==
          digest(tunnel_ui::map(mission,"sonate-2",now,{},true,0,expected),resized_width,resized_height),
          "Resizing or compact-map painting changed the planetarium toolbar's displayed pitch");
    panel.show(false);
}
enum class ReplayInput { balanced, continuous_if, station_windows, round_rock_echo };
void pass_recording_replay(ReplayInput input=ReplayInput::balanced,const std::filesystem::path& rapid_if={}) {
    Temp temp;
    const auto directory=temp.dir/"session";
    auto index=rapid_if;
    if(input==ReplayInput::balanced) {
        write_balanced_pass(directory);
        index=directory/"capture.tsv";
    } else if(input==ReplayInput::round_rock_echo) {
        // Give Replay pass only the IC-7100 samples and timing map. Never
        // place the live journal, message or web observations beside them.
        std::filesystem::create_directory(directory);
        index=directory/"capture.tsv";
        std::filesystem::copy_file(rapid_if,index);
        std::filesystem::copy_file(rapid_if.parent_path()/"capture.f32le",directory/"capture.f32le");
    }
    Application app({.simulation_only=true});
    app.start();app.select(F::fast_mode,"tunnel");app.tick();
    const auto& controls=ui::console_screen();
    const auto replay=std::ranges::find(controls,C::tunnel_replay_pass,&ui::Control::command);
    check(replay!=controls.end()&&replay->page==P::tunnel_satellite&&app.control(*replay).visible&&
          !app.enabled(C::tunnel_replay_pass),"Replay must be visible and locked while Live audio is selected");
    app.activate(C::tunnel_replay_pass);
    check(app.take_services().empty(),"Replay interrupted Live audio");
    app.select(F::tunnel_source,"simulation");
    app.edit(F::tunnel_message,"retain draft");
    const auto& rows=app.field(F::tunnel_received).records;
    const auto& status=app.field(F::tunnel_status).text;
    app.complete_service({request(app,C::tunnel_replay_pass),true,{}});
    check(app.enabled(C::tunnel_replay_pass)&&!app.enabled(C::tunnel_cancel),"Cancelled chooser started replay");
    app.complete_service({request(app,C::tunnel_replay_pass),false,(temp.dir/"capture.tsv").string()});
    wait(app);
    check(rows.empty()&&status.find("Pass replay failed")!=status.npos,
          "Missing recording did not report a replay error · "+status);
    app.complete_service({request(app,C::tunnel_replay_pass),false,index.string()});
    check(app.enabled(C::tunnel_cancel)&&!app.enabled(C::tunnel_transmit)&&!app.enabled(C::tunnel_replay_pass),
          "Active replay did not reserve the receiver");
    app.activate(C::tunnel_cancel);wait(app);
    check(rows.empty()&&status.find("Pass replay cancelled")!=status.npos,"Cancelled replay delivered content · "+status);
    app.complete_service({request(app,C::tunnel_replay_pass),false,index.string()});
    wait(app,input!=ReplayInput::balanced);
    check(status.find("Pass replay complete")!=status.npos,"Replay did not complete · "+status);
    if(input==ReplayInput::balanced) {
        check(status.find("26 gaps")!=status.npos&&
              status.find("Balanced 54 strong / 1 verified")!=status.npos,
              "Replay did not use Auto reception · "+status);
    } else {
        const auto gaps=input==ReplayInput::round_rock_echo?67:input==ReplayInput::station_windows?63:0;
        const auto rapid=status.find(" · Rapid ");
        const auto end=rapid==status.npos?status.npos:status.find(" · ",rapid+1);
        check(status.starts_with("Pass replay complete · "+std::to_string(gaps)+" gaps · ")&&
              rapid!=status.npos&&std::string_view(status).substr(rapid,end-rapid).ends_with(" strong / 1 verified")&&
              status.find("IF carrier tracking")!=status.npos,"Archived Rapid IF replay failed · "+status);
        std::cout<<status<<'\n';
    }
    check(!app.field(F::tunnel_simulated_rx).checked&&rows.size()==1&&!rows.front().activatable&&
          rows.front().cells.at(0).text.starts_with("REPLAY · unsigned")&&rows.front().cells.at(1).text=="ab3pi",
          "Verified replay did not produce a distinct, read-only row");
    if(input==ReplayInput::round_rock_echo)
        check(rows.front().cells.at(0).text=="REPLAY · unsigned · 01-01 23:43:34 UTC",
              "Round Rock replay lost the original message timestamp");
    const auto list=std::ranges::find(controls,F::tunnel_received,&ui::Control::field);
    check(list!=controls.end(),"Received messages list missing");
    const auto id=rows.front().id;
    app.select(*list,id);app.activate_record(*list,id);
    check(!app.enabled(C::tunnel_save)&&app.take_services().empty(),"Replay content was exportable");
    app.toggle(F::tunnel_simulated_rx,true);
    check(rows.size()==1&&app.field(F::tunnel_message).text=="retain draft"&&
          app.field(F::tunnel_source).selected=="simulation","Replay changed the draft, source or simulated inbox");
    app.activate(C::tunnel_clear_received);
    check(rows.empty(),"Clear received left replay results behind");
}
void run(bool all) {
    DataHome isolated;
    pass_recording_replay();
    prediction_settings();
    continuous_reception();
    station_callsign();
    shared_map_positions();
    display_clock_and_preview();
    sky_pointer_continuity();
    low_pass_outlook();
    offline_transmit_schedule();
    // No physical device can be discovered by the disconnected stub.
    {
        matrix_ui::SatelliteHardware hw;
        const double epoch=tunnel::Mission{}.orbit(59112)->epoch_utc();
        hw.satellite_clock=[epoch]{return epoch;};
        hw.discover=[](auto,auto){return matrix_ui::Ic7100Usb{.error="Test radio disconnected"};};
        tunnel_ui::Controller panel(hw,true);
        panel.show(true,satellite::Site{30.5,-97.8,0.},"AB3PI");
        panel.poll(true);
        check(panel.field(F::tunnel_source).selected=="live"&&
              panel.field(F::tunnel_source).options.front().label=="Live audio","Normal Tunnel did not default to Live audio");
        panel.select(F::tunnel_peer,"London");
        panel.select(F::tunnel_place,"Sydney");
        panel.show(false);
        panel.show(true,satellite::Site{30.5,-97.8,0.});
        check(panel.field(F::tunnel_place).selected=="Sydney","Old station replaced a newer map choice");
        panel.show(false);
        panel.show(true,satellite::Site{30.5,-97.8,0.},{},false,5,std::chrono::steady_clock::now());
        check(std::stod(panel.field(F::tunnel_latitude).text)==30.5&&panel.field(F::tunnel_peer).selected=="London",
              "A newer station fix failed to update Self independently");
        panel.activate(C::tunnel_clear_down);
        panel.poll(true);
        panel.select(F::tunnel_target,"sonate-2");
        panel.select(F::tunnel_acquisition,"if");
        check(panel.field(F::tunnel_reply_yield).visible&&panel.field(F::tunnel_reply_yield).enabled,
              "Physical Auto reply-yield assumption was unavailable");
        panel.select(F::tunnel_reply_yield,"10");
        check(panel.field(F::tunnel_reply_yield).selected=="10"&&
              panel.field(F::tunnel_rate).text.find("expected distinct positions at 10% usable replies")!=std::string::npos&&
              panel.field(F::tunnel_rate).text.find(" expected")!=std::string::npos,
              "Physical Auto preview did not state the assumed usable-reply fraction and expected count");
        panel.select(F::tunnel_reply_yield,"50");
        check(panel.field(F::tunnel_monitor_echo).visible&&panel.field(F::tunnel_monitor_echo).enabled&&
              !panel.field(F::tunnel_monitor_echo).checked,
              "Ordinary Satellite page did not expose opt-in live echo decoding");
        panel.toggle(F::tunnel_monitor_echo,true);
        check(panel.field(F::tunnel_monitor_echo).checked&&
              panel.field(F::tunnel_rate).text.find("TX FM-D · echo decode IF 12 kHz")!=std::string::npos,
              "Live echo decoding preview did not update to Wide IF");
        panel.toggle(F::tunnel_monitor_echo,false);
        check(panel.field(F::tunnel_rate).text.find("TX FM-D · echo decode off")!=std::string::npos,
              "Turning off echo decoding left a stale receive preview");
        check(panel.field(F::tunnel_record_pass).visible&&panel.field(F::tunnel_record_pass).enabled,
              "Bounded pass recording was unavailable for live SONATE-2");
        panel.toggle(F::tunnel_record_pass,true);
        check(panel.field(F::tunnel_record_pass).checked&&
              panel.field(F::tunnel_status).text.find("recording enabled")!=std::string::npos,
              "Live pass recording opt-in was not acknowledged");
        panel.toggle(F::tunnel_record_pass,false);
        panel.edit(F::tunnel_message,"separate approval");
        for(auto id:{F::tunnel_sim_pass,F::tunnel_blocked_edges,F::tunnel_spread,F::tunnel_simulated_rx})
            check(!panel.field(id).visible&&!panel.field(id).enabled,"Simulation control leaked into live operation");
        check(!panel.field(F::tunnel_monitor_echo).checked,"Echo decoded by default");
        for(const auto* invalid:{"","N0CALL","NOCALL","AB3PI-16","AB3PI-","A1!","1234","ABCD","a1bc"}) {
            panel.edit(F::tunnel_callsign,invalid);
            check(!panel.field(F::tunnel_probes).enabled&&!panel.enabled(C::tunnel_transmit)&&
                !panel.enabled(C::tunnel_transmit_noise)&&panel.enabled(C::tunnel_listen),
                "Invalid source admitted or receive-only listening blocked");
        }
        panel.edit(F::tunnel_callsign,"AB3PI-15");
        check(panel.field(F::tunnel_rate).text.find("Listen IF 12 kHz")!=std::string::npos,
              "Live preview did not reflect the selected IF scan");
        panel.select(F::tunnel_acquisition,"sonate-fm");
        check(panel.field(F::tunnel_acquisition).selected=="sonate-fm"&&
              panel.field(F::tunnel_rate).text.find("Listen IF")==std::string::npos&&
              panel.field(F::tunnel_rate).text.find("Listen FM-D · TX FM-D · echo decode off")!=std::string::npos&&
              !panel.field(F::tunnel_probes).enabled,
              "SONATE-2 FM-D scan was treated as wide IF or enabled incompatible probes");
        panel.toggle(F::tunnel_monitor_echo,true);
        check(panel.field(F::tunnel_rate).text.find("Listen FM-D · TX FM-D · echo decode IF 12 kHz")!=std::string::npos,
              "Echo decoding incorrectly followed the demodulated listening scan");
        panel.select(F::tunnel_acquisition,"inv");
        check(panel.field(F::tunnel_rate).text.find("echo decode IF inverted")!=std::string::npos,
              "Echo decoding preview omitted IF spectral inversion");
        panel.toggle(F::tunnel_monitor_echo,false);
        panel.select(F::tunnel_acquisition,"if");
        check(!panel.field(F::tunnel_prior_quiet).checked&&!panel.field(F::tunnel_prior_quiet).enabled,
              "Prior silence confirmation was not opt-in");
        panel.toggle(F::tunnel_prior_quiet,true);
        check(!panel.field(F::tunnel_prior_quiet).checked,
              "Prior silence confirmation bypassed probe arming");
        panel.toggle(F::tunnel_probes,true);
        check(panel.field(F::tunnel_probes).checked&&panel.enabled(C::tunnel_listen)&&
              !panel.field(F::tunnel_message).enabled&&!panel.enabled(C::tunnel_transmit)&&
              !panel.enabled(C::tunnel_transmit_noise)&&panel.field(F::tunnel_prior_quiet).enabled,
              "Probe consent was not scoped to Listen");
        const auto valid_channel=panel.field(F::tunnel_channel).text;
        panel.edit(F::tunnel_channel,"!");
        check(!panel.field(F::tunnel_probes).checked,"Changing channel retained probe consent");
        panel.toggle(F::tunnel_probes,true);
        check(std::string_view(panel.listen_label())=="Start probes"&&!panel.enabled(C::tunnel_listen)&&
              panel.transmit_disabled_reason(C::tunnel_listen).find("Channel")!=std::string::npos,
              "Start probes did not explain an invalid channel");
        panel.edit(F::tunnel_channel,valid_channel);
        panel.toggle(F::tunnel_probes,true);
        check(panel.enabled(C::tunnel_listen)&&panel.transmit_disabled_reason(C::tunnel_listen).empty(),
              "Start probes retained an obsolete channel warning");
        panel.toggle(F::tunnel_prior_quiet,true);
        check(panel.field(F::tunnel_prior_quiet).checked,
              "Explicit prior silence confirmation could not be armed");
        panel.select(F::tunnel_target,"iss-vhf");
        check(!panel.field(F::tunnel_prior_quiet).checked&&!panel.field(F::tunnel_probes).checked,
              "Prior silence confirmation carried over to another relay");
        panel.select(F::tunnel_target,"sonate-2");
        panel.toggle(F::tunnel_probes,true);
        check(!panel.field(F::tunnel_prior_quiet).checked,
              "Re-arming probes restored a prior relay confirmation");
        panel.edit(F::tunnel_message,"changed");
        check(!panel.field(F::tunnel_prior_quiet).checked,
              "Message edit retained prior silence confirmation after approval was revoked");
        panel.toggle(F::tunnel_probes,false);
        check(!panel.field(F::tunnel_probes).checked&&panel.field(F::tunnel_message).enabled&&
              panel.field(F::tunnel_message).text=="separate approval",
              "Probe consent leaked to a user job");
        panel.select(F::tunnel_gain,"12"); // Allow the faster 1× FM-D link.
        panel.select(F::tunnel_divider,"1");
        check(panel.enabled(C::tunnel_transmit)&&panel.enabled(C::tunnel_transmit_noise),
              "Valid live draft still required another approval · "+panel.field(F::tunnel_rate).text);
        panel.toggle(F::tunnel_monitor_echo,true);
        check(panel.field(F::tunnel_monitor_echo).checked,"Echo monitoring could not be enabled");
        panel.select(F::tunnel_source,"simulation");
        panel.select(F::tunnel_source,"live");
        check(!panel.field(F::tunnel_monitor_echo).checked,"Live echo persisted across source changes");
    }
    automatic_pass_span();
    pass_planning();
    interrupted_send();
    dephased_record_schedule();
    const satellite::Pass pass{100,700,400,90};
    const auto plan=tunnel_ui::window(pass,0,25,60);
    check(plan.open==325&&plan.close==475&&plan.repetitions==2,"Pass did not center whole sweeps");
    check(!tunnel_ui::window(pass,641,0,60).repetitions&&
          tunnel_ui::window(pass,640,0,60).repetitions==1,"Late train admission");
    // Keep the predicted suite independent of the host date and future
    // orbital aging, including when exercising the full --all grid.
    matrix_ui::SatelliteHardware simulated;
    const auto anchor=tunnel::Mission{}.orbit(25544)->epoch_utc();
    simulated.satellite_clock=[anchor]{return anchor;};
    Application app({.simulation_only=true},simulated);
    app.start();app.select(F::fast_mode,"tunnel");app.tick();
    check(app.page()==P::tunnel_satellite&&!app.page_visible(P::console)&&!app.page_visible(P::tunnel_live),
          "Tunnel navigation");
    check(!app.enabled(C::tunnel_suite_all)&&!app.enabled(C::tunnel_listen),"Hidden command enabled");
    const auto& scan=app.field(F::tunnel_acquisition);
    check(scan.options.size()>=4&&scan.selected=="if"&&
          std::ranges::any_of(scan.options,[](const auto& option){return option.id=="sonate-fm"&&option.label=="SONATE-2 FM-D";}),
          "Tunnel scan needs wide IF by default and an explicit SONATE-2 FM-D option");
    check(!app.field(F::tunnel_probes).checked&&!app.field(F::tunnel_probes).enabled,
          "Simulation allowed active probe arming");
    app.toggle(F::tunnel_probes,true);
    check(!app.field(F::tunnel_probes).checked,"A direct toggle bypassed probe approval");
    check(app.field(F::tunnel_channel).text=="0"&&app.field(F::tunnel_power).selected==ui::satellite_auto_power_id&&
          app.field(F::tunnel_divider).selected=="auto"&&app.field(F::tunnel_gain).selected=="auto"&&
          std::ranges::any_of(app.field(F::transceiver_gain).options,[](const auto& option){
              return option.id=="auto"&&option.label=="Auto";
          })&&
          app.field(F::tunnel_downlink_loss).selected=="145"&&app.field(F::tunnel_indoor).selected=="0"&&
          app.field(F::tunnel_margin).selected=="3"&&app.field(F::tunnel_spread).selected=="hf"&&
          app.field(F::tunnel_sim_pass).selected=="0"&&!app.field(F::tunnel_simulated_rx).checked,
          "Bad defaults");
    check(app.field(F::tunnel_sonate_profile).selected=="auto"&&
          app.field(F::tunnel_reply_yield).selected=="50"&&
          !app.field(F::tunnel_reply_yield).enabled&&
          !app.field(F::tunnel_multipass).checked&&!app.field(F::tunnel_record_pass).checked&&
          app.field(F::tunnel_sonate_profile).visible,
          "SONATE defaults must select Auto and require recording or continuation opt-in");
    check(app.field(F::tunnel_sonate_profile).options.size()==6&&
          app.field(F::tunnel_reply_yield).options.size()==10&&
          std::ranges::any_of(app.field(F::tunnel_reply_yield).options,[](const auto& option){return option.id=="10";})&&
          std::ranges::any_of(app.field(F::tunnel_reply_yield).options,[](const auto& option){return option.id=="25";}),
          "SONATE operating profiles or reply assumptions are missing");
    check(app.field(F::tunnel_source).selected=="live"&&!app.field(F::tunnel_source).options.front().enabled&&
          !app.field(F::tunnel_monitor_echo).enabled&&!app.field(F::tunnel_spread).visible&&
          !app.enabled(C::tunnel_transmit)&&!app.enabled(C::tunnel_transmit_noise)&&
          app.field(F::tunnel_status).text.find("Live audio unavailable")!=std::string::npos,
          "Hardware-disabled session changed the Live audio default or enabled the radio");
    check(app.field(F::tunnel_volume).disabled_text.empty(),"Simulation deviation leaked into live controls");
    app.select(F::tunnel_source,"simulation");
    check(app.field(F::tunnel_source).selected=="simulation"&&app.field(F::tunnel_spread).visible,
          "Explicit local simulation unavailable");
    const auto& controls=ui::console_screen();
    const auto list=std::ranges::find(controls,F::tunnel_relays,&ui::Control::field);
    check(list!=controls.end()&&list->page==P::tunnel_satellite,"Auto schedule missing from the Satellite page");
    for(const auto expected:{"ON","OFF"}) {
        app.select(*list,"iss-uhf");
        const auto& rows=app.field(F::tunnel_relays).records;
        const auto row=std::ranges::find(rows,"iss-uhf",&ui::Record::id);
        check(row!=rows.end()&&row->cells.at(0).text==expected,
              "Repeated clicks on the ISS UHF row did not reach the Tunnel scheduler");
    }
    map_and_row(app);
    app.select(F::tunnel_target,"sonate-2");
    const auto& reply_control=*std::ranges::find_if(controls,[](const auto& c){
        return c.field==F::tunnel_reply_yield&&c.page==P::tunnel_satellite;
    });
    check(reply_control.label=="Usable replies"&&
          std::string(reply_control.help).find("satellite replies that are usable at the ground station")!=std::string::npos,
          "SONATE reply-yield setting must state which fraction is assumed usable");
    check(app.field(F::tunnel_sonate_profile).enabled&&
          !app.field(F::tunnel_record_pass).enabled&&
          app.field(F::tunnel_record_pass).disabled_text=="Live audio recording only",
          "SONATE options were unavailable for the explicit spacecraft");
    app.select(F::tunnel_sonate_profile,"rapid");
    check(app.field(F::tunnel_sonate_profile).selected=="rapid",
          "Rapid was not selectable on the ordinary Satellite page");
    app.select(F::tunnel_sonate_profile,"balanced");
    app.toggle(F::tunnel_multipass,true);
    check(app.field(F::tunnel_sonate_profile).selected=="balanced"&&
          app.field(F::tunnel_reply_yield).selected=="50"&&
          app.field(F::tunnel_multipass).checked,
          "SONATE profile or opt-in continuation did not reach the ordinary Satellite page");
    app.select(F::tunnel_pass_use,"page");
    check(!app.field(F::tunnel_multipass).visible&&!app.field(F::tunnel_multipass).checked,
          "Multi-pass continuation remained armed for one-pass Page mode");
    app.select(F::tunnel_pass_use,"auto");
    app.select(F::tunnel_sonate_profile,"sensitive");
    app.select(F::tunnel_reply_yield,"50");
    app.toggle(F::tunnel_multipass,false);
    app.select(F::tunnel_sim_pass,"sonate-tumble");
    check(app.field(F::tunnel_sim_pass).selected=="sonate-tumble"&&
          app.field(F::tunnel_rate).text.find("conditional on activation")!=std::string::npos&&
          app.field(F::tunnel_rate).text.find("5°/s tumble stress")!=std::string::npos,
          "Predicted SONATE-2 tumble preview omitted its conditional assumptions");
    check(!app.field(F::tunnel_volume).enabled&&
          app.field(F::tunnel_volume).disabled_text.find("nominal AFSK deviation")!=std::string::npos&&
          app.field(F::tunnel_power).enabled,
          "SONATE simulation conflated audio drive and uplink power");
    check(!app.field(F::tunnel_downlink_loss).enabled&&
          app.field(F::tunnel_downlink_loss).disabled_text.find("geometric loss")!=std::string::npos,
          "Predicted SONATE-2 exposed the unrelated manual path-loss control");
    app.select(F::tunnel_sim_pass,"sonate-clear");
    check(app.field(F::tunnel_rate).text.find("above 5°")!=std::string::npos&&
          app.field(F::tunnel_rate).text.find("5°/s tumble stress")!=std::string::npos,
          "SONATE clear-horizon stress lost its attitude or mask");
    app.select(F::tunnel_sim_pass,"0");
    check(app.field(F::tunnel_rate).text.find("steady attitude")!=std::string::npos&&
          app.field(F::tunnel_rate).text.find("5°/s tumble stress")==std::string::npos,
          "Predicted SONATE-2 default was not the steady-attitude model");
    app.select(F::tunnel_target,"iss-vhf");
    check(app.field(F::tunnel_sim_pass).selected=="0"&&app.field(F::tunnel_downlink_loss).enabled&&
          app.field(F::tunnel_downlink_loss).disabled_text.empty(),
          "SONATE-specific simulation controls leaked to another relay");
    app.select(F::tunnel_downlink_loss,"150");
    app.select(F::tunnel_target,"sonate-2");
    check(!app.field(F::tunnel_downlink_loss).enabled&&
          app.field(F::tunnel_rate).text.find("dB-Hz after margin")==std::string::npos,
          "Geometric simulation displayed the manual downlink estimate");
    app.select(F::tunnel_sim_pass,"400");
    check(app.field(F::tunnel_downlink_loss).enabled&&app.field(F::tunnel_downlink_loss).selected=="150"&&
          app.field(F::tunnel_rate).text.find("38.0 dB-Hz after margin")!=std::string::npos,
          "Fixed-duration simulation did not restore the operator's downlink setting");
    app.select(F::tunnel_downlink_loss,"145");
    app.select(F::tunnel_sim_pass,"0");
    app.select(F::tunnel_target,"auto");
    app.select(F::tunnel_source,"live");
    check(app.field(F::tunnel_source).selected=="simulation","Simulation claimed radio");
    app.select(F::tunnel_target,"unsupported-target");
    check(app.field(F::tunnel_target).selected=="auto","Unsupported relay was scheduled");
    app.toggle(F::developer_mode,true);
    app.activate(C::tunnel_full_map);
    const auto coordinates=app.overlay();
    check(bool(coordinates),"Full Map and Coordinates did not open in Developer mode");
    for(const auto& c:coordinates->controls) {
        if(c.field==F::tunnel_latitude)app.edit(c,"30.5052");
        if(c.field==F::tunnel_longitude)app.edit(c,"-97.8203");
    }
    check(app.overlay_key({ui::Key::escape}),"Could not close full map");
    app.tick();
    check(app.field(F::tunnel_latitude).text=="30.5052"&&app.field(F::tunnel_longitude).text=="-97.8203",
          "Developer coordinates did not override the map position");
    layout(app);
    check(!app.field(F::tunnel_monitor_echo).checked,"Developer page armed echo without consent");
    app.toggle(F::tunnel_test_to_fail,true);
    app.activate(C::tunnel_suite_sonate2);
    check(app.enabled(C::tunnel_suite_stop),"Suite did not start");
    const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(90);
    const auto& failures=app.field(F::tunnel_suite_results).text;
    while(app.enabled(C::tunnel_suite_stop)&&std::chrono::steady_clock::now()<limit&&
          failures.find(all?"Round 2 ·":"stripe not received")==std::string::npos) {
        app.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    check(app.enabled(C::tunnel_suite_stop)&&failures.starts_with("Round 1 ·")&&
          failures.find("stripe not received")!=std::string::npos&&
          (!all||failures.find("Round 2 ·")!=std::string::npos),"Continuous test did not accumulate misses · "+app.field(F::tunnel_status).text);
    app.activate(C::tunnel_suite_stop);
    check(!failures.empty()&&failures.find("stripe received")==std::string::npos&&
          failures.find("Pass assumptions")==std::string::npos,"Success diagnostics in failure log");
    check(app.field(F::tunnel_status).text.starts_with("Tests stopped")&&
          app.field(F::tunnel_status).text.find("failed")!=std::string::npos,
          "Stopped suite reported completion or lost counts · "+app.field(F::tunnel_status).text);
    const auto stopped=app.field(F::tunnel_status).text;
    app.toggle(F::tunnel_test_to_fail,false);
    app.tick();
    check(!app.field(F::tunnel_test_to_fail).checked&&app.field(F::tunnel_status).text==stopped,
          "Unchecking after Stop lost the summary · "+app.field(F::tunnel_status).text);
    if(all) {
        app.activate(C::tunnel_suite_all);wait(app,true);
        std::cout<<app.field(F::tunnel_suite_results).text<<'\n';
        const auto& result=app.field(F::tunnel_status).text;
        check(result.starts_with("Tests complete")&&result.find(" failed")!=std::string::npos&&
              result.find(" received")!=std::string::npos,result);
    }
    app.select_page(P::tunnel_satellite);
    check(!app.field(F::tunnel_monitor_echo).checked,"Developer echo leaked");
    app.edit(F::tunnel_message,"ab3pi 1 go");
    const auto first_message=app.field(F::tunnel_message).text;
    check(tunnel::text_layout(Bytes(first_message.begin(),first_message.end())).dictionary_bits==34,
          "Unexpected packed length for callsign with status and text");
    app.edit(F::tunnel_callsign,"");
    check(!app.enabled(C::tunnel_transmit)&&!app.enabled(C::tunnel_transmit_noise),"Unset AX.25 source allowed");
    app.edit(F::tunnel_callsign,"W2XYZ-2");
    check(app.field(F::tunnel_message).text=="ab3pi 1 go","Packet address changed the message");
    app.edit(F::tunnel_channel,"a1");
    check(!app.enabled(C::tunnel_transmit),"Mixed channel accepted");
    const auto combo=std::ranges::find(controls,F::tunnel_channel,&ui::Control::field);
    check(combo!=controls.end(),"Missing editable channel");
    app.preset(*combo,"3");
    check(app.field(F::tunnel_channel).text=="3","Numeric channel preset");
    app.preset(*combo,"suggest");
    check(app.field(F::tunnel_channel).text.size()==5&&app.field(F::tunnel_channel).text[0]!='0'&&
          app.enabled(C::tunnel_transmit),"Suggest failed");
    app.select(F::tunnel_target,"iss-vhf");
    check(app.field(F::tunnel_pass_use).selected=="auto","Missing interleaved default");
    app.select(F::tunnel_sim_pass,"240");
    check(app.field(F::tunnel_rate).text.find("exceeds 240 s")!=std::string::npos,"Short pass appeared usable");
    app.select(F::tunnel_sim_pass,"415");
    const auto check_preview=[&](std::string text,std::string_view parity) {
        app.edit(F::tunnel_message,std::move(text));
        // Draft edits refresh on the next 25 Hz application poll.
        const auto deadline=std::chrono::steady_clock::now()+2s;
        const auto& label=app.field(F::tunnel_rate).text;
        while(label.find(parity)==std::string::npos&&std::chrono::steady_clock::now()<deadline) {
            app.tick();std::this_thread::sleep_for(5ms);
        }
        check(label.find(parity)!=std::string::npos&&label.find("12-bit code")!=std::string::npos,
              "Wrong page protection preview · "+label);
    };
    check_preview("ab3pi","extra parity (10-bit)");
    check_preview("ab3pi 1","extra parity (26-bit)");
    check_preview("ab3pi 1 go","extra parity (34-bit)");
    check_preview("ab3pj 1 go","extra parity (50-bit)");
    check(app.field(F::tunnel_rate).text.find("100× · 12 Hz · Page · 62 frames")!=std::string::npos,
          "Clear pass did not prefer 100x");
    app.select(F::tunnel_blocked_edges,"10");
    check(app.field(F::tunnel_rate).text.find("50× · 24 Hz · Page · 62 frames")!=std::string::npos,
          "Auto did not budget for expected loss at the horizons");
    check_preview("ab3pi","extra parity (10-bit)");
    app.select(F::tunnel_sim_pass,"360");
    check(app.field(F::tunnel_rate).text.find("50× · 24 Hz · Page · 53 frames")!=std::string::npos,
          "Preview missed the intermediate pass budget");
    app.select(F::tunnel_spread,"none");
    app.select(F::tunnel_downlink_loss,"110");
    app.activate(C::tunnel_transmit);
    app.toggle(F::tunnel_simulated_rx,true);
    check(app.field(F::tunnel_simulated_rx).checked,"Simulation display locked during a send");
    app.toggle(F::tunnel_simulated_rx,false);
    check(app.enabled(C::tunnel_cancel),"Hiding a result stopped the send");
    wait(app);
    check(app.field(F::tunnel_status).text.find("53 exchanges · 10 blocked")!=std::string::npos&&
          app.field(F::tunnel_status).text.find("peer decoded")!=std::string::npos&&
          app.field(F::tunnel_received).records.empty(),"Default self delivery or failed peer · "+app.field(F::tunnel_status).text);
    const auto& simulated_rows=app.field(F::tunnel_received).records;
    app.toggle(F::tunnel_simulated_rx,true);
    check(simulated_rows.size()==1&&simulated_rows.front().cells.at(0).text.starts_with("SIM · ")&&
          simulated_rows.front().cells.at(1).text=="ab3pi","Packet callsign leaked into the simulated page");
    app.toggle(F::tunnel_simulated_rx,false);
    check(simulated_rows.empty(),"Simulated row persisted while hidden");
    app.toggle(F::tunnel_simulated_rx,true);
    app.activate(C::tunnel_clear_received);
    app.toggle(F::tunnel_simulated_rx,false);
    app.toggle(F::tunnel_simulated_rx,true);
    check(simulated_rows.empty(),"Clear received left a hidden simulated message");
    app.edit(F::tunnel_message,"CQ TEST");
    app.select(F::tunnel_blocked_edges,"0");
    app.select(F::tunnel_sim_pass,"600");
    app.select(F::tunnel_spread,"hf");
    app.select(F::tunnel_downlink_loss,"135");
    app.select(F::tunnel_divider,"100");
    check(app.field(F::tunnel_rate).text.find("534.4 s")!=std::string::npos&&
          app.field(F::tunnel_rate).text.find("NO PRIVACY OR SIGNATURE")!=std::string::npos,"100x page or warning missing");
    for(const auto* d:{"25","50"}) {
        app.select(F::tunnel_divider,d);
        check(app.field(F::tunnel_divider).selected==d,"Missing intermediate rate");
    }
    app.select(F::tunnel_divider,"100");
    app.select(F::tunnel_pass_use,"double");
    check(app.field(F::tunnel_rate).text.find("2 sweeps")!=std::string::npos,"Explicit sweep policy lost");
    app.select(F::tunnel_pass_use,"auto");
    app.select(F::tunnel_divider,"5");
    check(app.field(F::tunnel_rate).text.find("7 sweeps")!=std::string::npos&&
          app.field(F::tunnel_rate).text.find("50% of local pass")!=std::string::npos,
          "The GUI omitted the actual sweeps or local duration minimum · "+app.field(F::tunnel_rate).text);
    app.activate(C::tunnel_transmit);wait(app);
    const auto& inbox=app.field(F::tunnel_received).records;
    check(inbox.size()==1&&inbox.front().cells.at(1).text=="CQ TEST","Text round trip · "+app.field(F::tunnel_status).text);
    check(app.field(F::tunnel_status).text.find("56 exchanges")!=std::string::npos,
          "The 5x sender did not play the seven sweeps promised by the Auto preview");
    check(inbox.front().cells.at(0).text.find("PUBLIC · UNSIGNED")!=std::string::npos,"Unsigned public page not flagged");
    app.select(F::tunnel_pass_use,"page");
    app.edit(F::tunnel_message,std::string(20,'a'));
    check(app.enabled(C::tunnel_transmit),"Longer text that fits after shared encoding was rejected");
    app.edit(F::tunnel_message,"This exceeds sixteen bytes.");
    check(!app.enabled(C::tunnel_transmit),"Oversized page enabled");
    app.edit(F::tunnel_message,"CQ TEST");
    app.select(F::tunnel_pass_use,"0");
    app.select(F::tunnel_downlink_loss,"110");
    app.select(F::tunnel_spread,"none");
    app.select(F::tunnel_received,inbox.front().id);
    check(!app.enabled(C::tunnel_save),"Unsigned save enabled");
    const auto received_list=std::ranges::find_if(controls,[](const auto& c) {
        return c.kind==ui::Kind::list&&c.field==F::tunnel_received;
    });
    const auto unsigned_id=inbox.front().id;
    check(received_list!=controls.end()&&received_list->activate_record==C::copy_received_text&&
          !received_list->activate_on_select&&!inbox.front().activatable,
          "Unsigned Tunnel text was offered for clipboard export");
    app.activate_record(*received_list,inbox.front().id);
    check(app.take_services().empty(),"Selecting an unsigned Tunnel message requested a clipboard copy");
    app.activate(C::tunnel_clear_received);app.activate(C::tunnel_transmit_noise);wait(app);
    check(inbox.empty()&&app.field(F::tunnel_files).records.empty(),"Noise produced content");
    Temp temp;
    auto key=temp.dir/"sender.key",file=temp.dir/"source",output=temp.dir/"copy";
    fast::AmateurKey::generate().save_pair(key);
    app.complete_service({request(app,C::tunnel_open_key),false,key.string()});
    wait(app);
    check(app.field(F::tunnel_key).selected!="public","Key load · "+app.field(F::tunnel_status).text);
    app.select(F::tunnel_divider,"1");
    const auto body=std::string(164,'A')+"\nCQ!";
    app.edit(F::tunnel_message,body);
    app.activate(C::tunnel_transmit);wait(app);
    check(inbox.size()==1&&inbox.front().activatable,"No eligible verified text · "+app.field(F::tunnel_status).text);
    const auto signed_id=inbox.front().id;
    ui::RecordInteractions clicks(received_list->activate_on_select);
    const auto click=[&](auto at) {
        clicks.apply(app.field(F::tunnel_received));
        clicks.pointer(signed_id,5,5,at).dispatch(
            [&](const auto& row){app.select(*received_list,row);},
            [&](const auto& row){app.activate_record(*received_list,row);});
    };
    const auto first=ui::RecordInteractions::Clock::now();
    click(first);
    app.activate_record(*received_list,unsigned_id);
    check(app.field(F::tunnel_received).selected==signed_id&&app.take_services().empty(),
          "Selection or stale Tunnel activation copied a message");
    click(first+100ms);
    auto copy=app.take_services();
    check(copy.size()==1&&copy.front().kind==ui::ServiceKind::clipboard&&
          copy.front().value==std::string(164,'A')+"\nCQ_"&&app.take_services().empty(),
          "Tunnel double-click did not copy the full filtered body exactly once");
    app.complete_service({copy.front().id,false,{},"platform failure"});
    check(app.field(F::tunnel_status).text=="Could not copy the received message.",
          "Tunnel silently lost a failed clipboard write");
    app.activate_record(*received_list,signed_id);
    copy=app.take_services();
    check(copy.size()==1&&copy.front().valid&&*copy.front().valid,
          "A failed Tunnel clipboard write prevented a new activation");
    app.activate(C::tunnel_clear_received);
    check(copy.front().valid&&!*copy.front().valid,
          "Clearing Tunnel reception did not revoke a dispatched clipboard request");
    app.complete_service({copy.front().id,true,{}});
    app.activate_record(*received_list,signed_id);
    check(inbox.empty()&&app.take_services().empty(),"Cleared Tunnel text was still copyable");
    std::ofstream(file,std::ios::binary).write("AB\0CD",5);
    app.complete_service({request(app,C::tunnel_attach_file),false,file.string()});
    app.select(F::tunnel_divider,"1");
    app.select(F::tunnel_pass_use,"page");
    check(!app.enabled(C::tunnel_transmit),"Signed file allowed in unsigned page");
    app.select(F::tunnel_pass_use,"auto");
    const auto& files=app.field(F::tunnel_files).records;
    auto send=[&] {
        app.activate(C::tunnel_transmit);wait(app);
        check(files.size()==1,"File round trip · "+app.field(F::tunnel_status).text);
        app.select(F::tunnel_files,files.front().id);
    };
    send();
    const auto file_list=std::ranges::find(controls,F::tunnel_files,&ui::Control::field);
    check(file_list!=controls.end()&&
          file_list->activate_record==C::none&&!files.front().activatable,
          "Tunnel file rows received a text-copy action");
    app.activate_record(*file_list,files.front().id);
    check(app.take_services().empty(),"Activating a Tunnel file row requested clipboard text");
    auto id=request(app,C::tunnel_save);
    app.activate(C::tunnel_clear_received);
    app.complete_service({id,false,output.string()});
    check(!std::filesystem::exists(output)&&files.empty(),"Clear failed to revoke pending save");
    send();
    app.complete_service({request(app,C::tunnel_save),false,output.string()});
    std::ifstream saved(output,std::ios::binary);
    check(std::string(std::istreambuf_iterator<char>(saved),{})==std::string("AB\0CD",5),"SQIsign verified save");
    app.close();
}
}
int main(int argc,char** argv) {
    try {
        if(argc==3) {
            DataHome isolated;
            const std::string_view mode=argv[1];
            if(mode=="--sonate-if")pass_recording_replay(ReplayInput::continuous_if,argv[2]);
            else if(mode=="--sonate-station-if")pass_recording_replay(ReplayInput::station_windows,argv[2]);
            else if(mode=="--sonate-echo-if")pass_recording_replay(ReplayInput::round_rock_echo,argv[2]);
            else throw std::runtime_error("Unknown replay option");
        } else run(argc==2&&std::string_view(argv[1])=="--all");
    }
    catch(const std::exception& e){std::cerr<<"Tunnel GUI · "<<e.what()<<'\n';return 1;}
}
