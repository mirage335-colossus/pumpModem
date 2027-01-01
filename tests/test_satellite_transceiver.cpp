#include "application.hpp"
#include "fast/controller.hpp"
#include "legacy/controller.hpp"
#include "matrix/controller.hpp"
#include "matrix/ic7100_hardware.hpp"
#include "satellite_scale.hpp"
#include "transceiver.hpp"
#include "fixture_satellite_radio.hpp"
#include "datapump/audio.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
std::atomic<unsigned> captures{},playbacks{},enumerations{};
}
// Even an erroneous ownership change cannot open the host sound card.
namespace datapump::audio {
std::vector<Device> devices() {++enumerations;return {{"fixture","Fixture audio"}};}
void capture(std::uint32_t,const std::string&,const CaptureCallback&,std::stop_token,StreamFormatCallback,Options) {
    ++captures;
    throw std::runtime_error("Unexpected capture without a paired radio");
}
void capture(std::uint32_t rate,const std::string& id,const CaptureCallback& cb,std::stop_token stop,StreamFormatCallback format) {
    capture(rate,id,cb,stop,std::move(format),{});
}
void playback(std::uint32_t,const std::string&,const PlaybackCallback&,std::stop_token,StreamFormatCallback,ChannelMode,Options) {
    ++playbacks;
    throw std::runtime_error("Unexpected playback from a simulated transmission");
}
void playback(std::uint32_t rate,const std::string& id,const PlaybackCallback& cb,std::stop_token stop,
              StreamFormatCallback format,ChannelMode channels) {
    playback(rate,id,cb,stop,std::move(format),channels,{});
}
void playback(std::uint32_t rate,const std::string& id,const PlaybackCallback& cb,std::stop_token stop,
              StreamFormatCallback format,double,ChannelMode channels) {
    playback(rate,id,cb,stop,std::move(format),channels,{});
}
}

namespace {
using namespace datapump;
using namespace datapump::gui;
using namespace std::chrono_literals;
using F=ui::Field;
using P=ui::Page;
using C=ui::Command;
void check(bool ok,const std::string& why) {if(!ok)throw std::runtime_error(why);}
const ui::Control& declaration(auto predicate) {
    const auto& screen=ui::console_screen();
    const auto found=std::ranges::find_if(screen,predicate);
    check(found!=screen.end(),"Missing transceiver control");
    return *found;
}
const ui::Control& row(F field) {
    return declaration([&](const auto& c){return c.field==field&&c.persistent;});
}
const ui::Control& scale() {
    return declaration([](const auto& c){return c.bitmap==ui::Bitmap::satellite_tuning_bar;});
}
void satellite_clock_layout(const Application& app) {
    const auto& toggle=row(F::satellite_auto_clock);
    check(std::ranges::count(ui::console_screen(),F::satellite_auto_clock,&ui::Control::field)==1&&
          toggle.kind==ui::Kind::toggle&&std::string_view(toggle.help).find("Clear received")!=std::string_view::npos&&app.control(toggle).visible&&
          app.control(toggle).enabled&&app.field(toggle.field).checked,
          "Auto clock should have a single default-on control on Screensaver");
    for(const int width:{880,1040,1130,1131,1244,1700,1920,1999,2000}) {
        const auto frame=[&](const auto& c){return app.control_layout(c,width,760).frame;};
        const auto saving=frame(row(F::automatic_file_saving)),box=frame(toggle);
        const auto simple=frame(row(F::simple_mode)),mode=frame(row(F::fast_mode)),developer=frame(row(F::developer_mode));
        check(simple.x>=mode.x+mode.w&&simple.w>=114&&
              (simple.y+simple.h<=developer.y||simple.x+simple.w<=developer.x),
              "Simple mode overlaps the selector or Developer mode");
        check(box.y==saving.y&&box.x>saving.x+saving.w&&box.w>=110&&
              box.x+box.w<=width-ui::margin&&box.y+box.h<app.page_bounds(width,760).y,
              "Auto clock overlaps automatic saving or the map");
        for(const auto& c:ui::console_screen())if(c.page==P::screensaver&&app.control(c).visible) {
            const auto other=frame(c);
            check(simple.y+simple.h<=other.y||other.y+other.h<=simple.y||
                  simple.x+simple.w<=other.x||other.x+other.w<=simple.x,"Simple mode overlaps the map controls");
            check(box.y+box.h<=other.y||other.y+other.h<=box.y||
                  box.x+box.w<=other.x||other.x+other.w<=box.x,
                  "Auto clock overlaps a Screensaver control");
        }
    }
    for(const auto page:{P::legacy_satellite,P::matrix_satellite}) {
        const bool legacy=page==P::legacy_satellite;
        const auto find=[&](F field)->const ui::Control& {
            return declaration([&](const auto& c){return c.page==page&&c.field==field;});
        };
        const auto& caption=declaration([&](const auto& c) {
            return c.page==page&&c.kind==ui::Kind::label&&std::string_view(c.label)=="Auto clock";
        });
        const auto& status=find(F::satellite_clock_status);
        const auto& map=declaration([&](const auto& c){
            return c.page==page&&c.bitmap==(legacy?ui::Bitmap::legacy_sat_map:ui::Bitmap::matrix_satellite_map);
        });
        check(status.kind==ui::Kind::label&&!app.control(caption).visible&&!app.control(status).visible,
              "Satellite clock notices should stay on the satellite tabs");
        for(const int width:{legacy?ui::legacy_min_width:ui::min_width,1920}) {
            const auto frame=[&](const auto& c) {
                return app.control_layout(c,width,legacy?ui::legacy_min_height:ui::matrix_min_height).frame;
            };
            const auto prior=frame(find(legacy?F::legacy_sat_operation:F::satellite_operation));
            const auto box=frame(caption),text=frame(status),image=frame(map);
            check(box.w>=78&&text.w>=350&&box.x+box.w<text.x&&text.x+text.w<=width&&
                  box.y==text.y&&prior.y+prior.h<=box.y&&box.y+box.h<=image.y&&text.y+text.h<=image.y,
                  "Satellite clock notice overlaps tuning or map");
        }
    }
}
void check_header(const Application& app,bool satellite) {
    const auto& bar=scale();
    const auto& tuning=row(F::transceiver_tuning);
    check(bar.persistent&&bar.scope==ui::ScreenScope::shared&&bar.slot!=ui::Slot::none&&
          std::ranges::count(ui::console_screen(),ui::Bitmap::satellite_tuning_bar,&ui::Control::bitmap)==1,
          "Both satellite modems must share a single header scale");
    check(app.control(bar).visible==satellite&&app.control(tuning).visible,
          "Scale visibility did not follow satellite tuning");
    check(app.control(row(F::transceiver_gain)).visible==satellite,
          "Station gain did not follow satellite tuning");
    for(auto f:{F::transceiver_fhss_lower,F::transceiver_fhss_upper})
        check(app.control(row(f)).visible==(!satellite&&app.field(F::developer_mode).checked),
              "FHSS visibility disagrees with the tuning owner or Developer mode");
    for(auto f:{F::transceiver_baseband,F::transceiver_shift})
        check(app.control(row(f)).visible,"Station lost its oscillator controls");
    if(!satellite)return;
    const auto window=app.window_sizing();
    const auto left=app.control_layout(tuning,window.min_width,window.min_height).frame;
    const auto strip=app.control_layout(bar,window.min_width,window.min_height).frame;
    check(strip.w>0&&strip.h>0&&strip.x>=0&&strip.x+strip.w<=window.min_width&&
          left.w>=140&&left.h>0&&left.y+left.h<=strip.y,
          "Satellite Tuning should be on the selector row above the scale");
}
void poll_until(Application& app,auto done,const char* message) {
    const auto deadline=std::chrono::steady_clock::now()+5s;
    do {
        app.tick();
        if(done())return;
        std::this_thread::sleep_for(5ms);
    } while(std::chrono::steady_clock::now()<deadline);
    throw std::runtime_error(std::string(message)+" · "+app.field(F::matrix_status).text+
        " / "+app.field(F::legacy_status).text);
}
void simple_mode(const matrix_ui::SatelliteHardware& hardware) {
    Application app({.simulation=true,.simulation_only=true},hardware);
    const auto& simple=row(F::simple_mode);
    const auto& developer=row(F::developer_mode);
    const auto console=[&](F id)->const ui::Control& {
        return declaration([=](const auto& c){return c.page==P::console&&c.field==id;});
    };
    const auto has=[&](F field,std::string_view id) {
        const auto& options=app.field(field).options;
        return std::ranges::find(options,id,&ui::Option::id)!=options.end();
    };
    app.start();
    check(!app.field(F::simple_mode).checked&&!app.control(simple).visible&&app.page_visible(P::matrix_satellite),
          "Simple mode changed the normal Matrix launch");
    app.edit(F::matrix_clock_accuracy,"10ms");
    app.select(F::matrix_carrier_power,"100");
    check(app.field(F::matrix_clock_accuracy).text=="10ms"&&app.field(F::matrix_carrier_power).selected=="100",
          "Simple mode fixture did not activate advanced settings");
    const auto y=app.control_layout(console(F::matrix_message_text),1244,920).frame.y;
    app.select(F::fast_mode,"screensaver");
    app.toggle(developer,true);
    check(app.control(simple).visible&&app.control(simple).enabled&&has(F::fast_mode,"recovery"),
          "Screensaver cannot switch to Simple mode");
    app.toggle(simple,true);
    app.toggle(F::developer_mode,true);
    check(!app.control(developer).visible&&!app.field(F::developer_mode).checked&&app.field(F::simple_mode).checked,
          "Simple mode retained or accepted Developer mode");
    for(auto id:{"satellite","tunnel","predictions","recovery"}) {
        check(!has(F::fast_mode,id),"Advanced modem remained in Simple mode");
        app.select(F::fast_mode,id);
        check(app.page()==P::screensaver,"A stale modem choice bypassed Simple mode");
    }
    for(auto id:{"screensaver","fast","matrix","legacy","legacy-satellite","legacy-monitor"})
        check(has(F::fast_mode,id),"Simple mode removed an ordinary modem");
    app.select(F::fast_mode,"matrix");
    app.select_page(P::matrix_satellite);
    check(app.page()==P::console&&!app.page_visible(P::matrix_satellite)&&!has(F::transceiver_tuning,"matrix"),
          "Matrix satellite navigation remained available");
    app.edit(F::matrix_clock_accuracy,"10ms");
    app.select(F::matrix_carrier_power,"100");
    for(auto f:{F::matrix_clock_accuracy,F::matrix_clock_region,F::matrix_clock_offset,F::matrix_audio_error})
        check(!app.control(console(f)).visible&&app.field(f).text=="Default","Hidden clock policy still active");
    for(auto f:{F::matrix_carrier_power,F::matrix_carrier_ratio,F::matrix_carrier_callsign,
                F::matrix_aux_only,F::matrix_carrier_status})
        check(!app.control(console(f)).visible,"Helper row leaked into Simple mode");
    check(app.field(F::matrix_carrier_power).selected=="0"&&app.field(F::matrix_aux_only).selected=="Off"&&
          app.field(F::matrix_link_command).text.find("--helper-power")==std::string::npos&&
          app.field(F::matrix_link_command).text.find("--clock-sync")==std::string::npos&&
          app.control_layout(console(F::matrix_message_text),1244,920).frame.y<y,
          "Hidden Helper or Clock sync survived in the link or layout");
    app.select(F::fast_mode,"screensaver");
    app.toggle(simple,false);
    check(app.control(developer).visible&&!app.field(F::developer_mode).checked&&
          !has(F::fast_mode,"recovery")&&has(F::fast_mode,"tunnel")&&has(F::fast_mode,"predictions")&&
          has(F::fast_mode,"satellite"),"Simple mode did not restore the standard selector");
    app.select(F::fast_mode,"matrix");
    check(app.page_visible(P::matrix_satellite)&&app.control(console(F::matrix_clock_accuracy)).visible&&
          app.control(console(F::matrix_carrier_power)).visible,"Simple mode exit lost standard controls");
    app.close();
    poll_until(app,[&]{return app.finished();},"Simple mode did not close");
}
void screensaver(matrix_ui::SatelliteHardware hardware) {
    int usb=0;
    hardware.discover=[&](auto,auto) {++usb;return matrix_ui::Ic7100Usb{};};
    Application app({},std::move(hardware));
    app.start();
    satellite_clock_layout(app);
    const auto& clock=row(F::satellite_auto_clock);
    const auto& map=declaration([](const auto& c){return c.page==P::screensaver&&c.bitmap==ui::Bitmap::legacy_sat_map;});
    const auto& list=declaration([](const auto& c){return c.page==P::screensaver&&c.field==F::legacy_sat_passes;});
    check(app.page()==P::screensaver&&app.idle_view()&&app.control(map).visible&&app.control(list).visible&&
          !app.control(scale()).visible&&!app.control(row(F::transceiver_radio)).visible&&
          !app.control(row(F::transceiver_gain)).visible,"Not a map-only startup");
    app.tick();
    const auto scene=app.bitmap(map).revision;
    for(int i=0;i<4;++i) {
        std::this_thread::sleep_for(42ms);
        check(!app.tick()&&app.bitmap(map).revision==scene,"Idle map repainted at modem cadence");
    }
    const auto& terrain=declaration([](const auto& c){return c.page==P::screensaver&&c.field==F::screensaver_terrain;});
    check(app.field(F::legacy_sat_projection).options.size()==11&&!app.control(terrain).visible&&
          list.list_row_height==40,"Incomplete Screensaver views or expanded forecast rows");
    for(const std::string_view projection:{"globe","sky","N","NE","E","SE","S","SW","W","NW","flat"}) {
        app.select(F::legacy_sat_projection,std::string(projection));
        check(app.tick()&&app.field(F::legacy_sat_projection).selected==projection&&
              app.bitmap(map).pannable==(projection=="globe"||projection=="sky")&&
              app.control(terrain).visible==(projection=="globe"),
              "Screensaver did not apply the projection");
        if(projection=="globe") {
            satellite_clock_layout(app);
            const auto revision=app.bitmap(map).revision;
            app.select(terrain,"50");
            check(app.field(terrain.field).selected=="50"&&app.bitmap(map).revision!=revision,
                  "Terrain control did not repaint the globe");
            app.tick();
            const auto press=app.bitmap(map).revision,initial=app.revision();
            app.bitmap_pointer(map,160,110,320,220,false,press,false,true);
            app.bitmap_pointer(map,180,110,320,220,true,press,false,true);
            check(app.tick()&&app.revision()!=initial&&app.bitmap(map).revision!=press,
                  "Globe drag waited for the idle orbit refresh");
            const auto drag=app.bitmap(map).revision;
            app.bitmap_pointer(map,194,116,320,220,true,drag,false,true);
            check(app.tick()&&app.bitmap(map).revision!=drag,"Second drag frame was throttled");
            const auto preview=app.bitmap(map).revision,moving=app.revision();
            // A drag need not generate a release click. The final sample
            // alone must trigger one full-detail frame, then return to idle.
            std::this_thread::sleep_for(170ms);
            check(app.tick()&&app.bitmap(map).revision!=preview&&app.revision()!=moving&&!app.tick(),
                  "Globe did not settle to one detailed frame after motion");
        }
        for(const auto size:{app.window_sizing(),WindowSizing{ui::legacy_min_width,ui::legacy_min_height}}) {
            const auto image=app.control_layout(map,size.width,size.height).frame;
            const auto passes=app.control_layout(list,size.width,size.height).frame;
            check(image.h>300&&passes.h>100&&passes.w>=380&&
                  (image.x+image.w<passes.x||image.y+image.h<passes.y),"Map or passes obscured");
        }
    }
    const auto& scrub=declaration([](const auto& c){return c.page==P::screensaver&&c.field==F::legacy_sat_history;});
    app.select(F::legacy_sat_projection,"sky");
    app.scroll(scrub,7200,true);
    app.scroll(scrub,7200,false);
    app.tick();
    const auto released=app.bitmap(map);
    std::this_thread::sleep_for(1050ms);
    check(app.tick()&&app.bitmap(map).revision!=released.revision&&app.bitmap(map).caption!=released.caption,
          "Screensaver planetarium did not play after a scrub release with the receiver clock stopped");
    app.scroll(scrub,0,false);
    app.tick();
    app.toggle(clock,false);
    check(!app.field(clock.field).checked,"Screensaver could not disable automatic clock updates");
    const auto& rows=app.field(list.field).records;
    const auto pass=std::ranges::find_if(rows,[](const auto& r){return r.enabled;});
    check(pass!=rows.end(),"Missing Screensaver forecast");
    app.select(list,pass->id);
    app.select(F::transceiver_radio,"usb");
    app.select(F::transceiver_tuning,"legacy");
    app.activate(C::legacy_sat_listen);
    app.tick();
    check(!app.poll_count()&&!enumerations&&!usb&&!captures&&!playbacks&&
          app.field(F::transceiver_tuning).selected=="auto"&&app.idle_view(),
          "Screensaver polled a modem or attempted hardware discovery");
    // Apply a station in the QO-100 footprint without saving a prediction
    // file. Leave another coordinate uncommitted to check which is copied.
    app.select(F::fast_mode,"legacy-satellite");
    app.activate(C::legacy_clear_received);
    app.toggle(clock,true);
    check(!app.control(clock).visible&&!app.field(clock.field).checked&&
          app.field(F::satellite_clock_status).text.starts_with("Off"),"Legacy lost Screensaver clock opt-out");
    app.toggle(F::developer_mode,true);
    app.activate(C::legacy_sat_setup);
    app.edit(F::legacy_sat_latitude,"51.50");
    app.edit(F::legacy_sat_longitude,"-0.12");
    app.activate(C::legacy_sat_apply);
    app.edit(F::legacy_sat_longitude,"-97.80");
    app.select(F::fast_mode,"screensaver");
    check(app.control(clock).visible&&!app.field(clock.field).checked,"Screensaver forgot clock opt-out");
    app.select(F::satellite_orbit,"geo");
    check(std::ranges::any_of(app.field(list.field).records,[](const auto& r){
        return r.enabled&&r.cells.front().text.starts_with("QO-100")&&r.cells[1].text=="Continuous";
    })&&!usb&&!captures&&!playbacks,"GEO view did not use the applied London station");
    app.select(F::fast_mode,"satellite");
    app.toggle(F::satellite_auto_clock,true);
    check(app.page()==P::matrix_satellite&&!app.control(clock).visible&&!app.field(clock.field).checked&&
          app.field(F::satellite_clock_status).text.starts_with("Off"),"Matrix lost Screensaver clock opt-out");
    app.select(F::fast_mode,"screensaver");
    app.toggle(clock,true);
    check(app.field(clock.field).checked,"Screensaver could not re-enable automatic clock updates");
    app.close();
    poll_until(app,[&]{return app.finished();},"Screensaver did not close");
}
void tunnel_manual_row(const matrix_ui::SatelliteHardware& hardware) {
    const auto no_audio=[] {return false;};
    fast_ui::Controller fast(no_audio);
    legacy_ui::Controller legacy(no_audio,{},hardware);
    matrix_ui::Controller matrix(no_audio);
    Transceiver row(fast,legacy,matrix,false);
    row.view("tunnel",P::tunnel_satellite,false);
    row.tunnel_profile("USB-D","145823400","paired",false,true);
    constexpr auto radio=F::transceiver_radio,device=F::transceiver_device;
    constexpr auto channels=F::transceiver_channels,dial=F::transceiver_rf_shift;
    check(row.field(radio).selected=="usb"&&row.field(radio).enabled&&
          !row.field(device).enabled&&!row.field(dial).enabled,"Tunnel needs an editable IC-7100 default");
    const auto previous=legacy.field(F::legacy_dial).text;
    row.select(radio,"manual");
    row.set_tunnel_devices({{"external","External receiver"}});
    check(row.tunnel_manual()&&row.field(device).enabled&&row.field(channels).enabled&&
          row.field(dial).enabled&&row.tunnel_input()=="default"&&row.tunnel_shift()==0,
          "Manual Tunnel receiver lacks an independent audio input or fixed dial");
    row.select(device,"external");
    row.select(channels,"right");
    row.edit(dial,"145.8235M");
    row.view("screensaver",P::predictions_tunnel,false);
    row.view("tunnel",P::tunnel_live,false);
    row.tunnel_profile("FM-D","145825200","paired",false,true);
    check(row.tunnel_manual()&&row.tunnel_input()=="external"&&row.tunnel_channels()=="right"&&
          row.tunnel_shift()==145823500&&row.field(dial).text=="145.8235M"&&
          legacy.field(F::legacy_dial).text==previous&&!row.radio_audio(),
          "Updated prediction/profile overwrote Manual tuning or handed off radio ownership");
    row.tunnel_profile("FM-D","145825200","paired",true,true);
    row.select(radio,"usb");
    row.edit(dial,"0");
    check(row.tunnel_manual()&&row.tunnel_shift()==145823500,"Locked Tunnel profile accepted edits");
    row.tunnel_profile("FM-D","145825200","paired",false,true);
    row.select(radio,"usb");
    check(!row.tunnel_manual()&&row.field(device).selected=="paired"&&row.field(dial).text=="145825200",
          "IC-7100 selection did not restore automatic Tunnel tuning");
    row.select(radio,"manual");
    row.edit(dial,"not a frequency");
    check(row.tunnel_shift()==0,"Invalid Manual dial reused an old frequency");
}
void preset(const matrix_ui::SatelliteHardware& hardware) {
    // Use an independent Console so the preset's link assumptions cannot
    // influence the fixed pass geometry checks below.
    Application app({.simulation=true},hardware);
    app.start();
    app.select(row(F::transceiver_baseband),"off");
    app.select(row(F::transceiver_shift),"off");
    app.select(row(F::matrix_link_preset),"vhf");
    check(launch_command::parse_matrix_rf_shift(app.field(F::transceiver_rf_shift).text)==144000000.&&
          app.field(F::legacy_dial).text=="144000000"&&app.field(F::fast_sim_shift_hz).text=="144000000"&&
          app.field(F::transceiver_baseband).selected=="crystal"&&app.field(F::transceiver_shift).selected=="ic-7100"&&
          app.field(F::fast_sim_baseband_oscillator).selected=="crystal"&&
          app.field(F::fast_sim_shift_oscillator).selected=="ic-7100",
          "VHF preset did not immediately synchronize the dial and oscillator declarations");
    app.close();
    poll_until(app,[&]{return app.finished();},"Preset application did not close");
}
void oscillator_limits(matrix_ui::SatelliteHardware hardware) {
    auto now=std::chrono::steady_clock::time_point{}+1h;
    hardware.elapsed_clock=[&]{return now;};
    Application app({.simulation=true},std::move(hardware));
    app.start();
    constexpr auto base=F::transceiver_baseband,rf=F::transceiver_shift;
    const auto& prior=declaration([](const auto& c){return c.field==F::legacy_oscillator_prior;});
    const auto allowed=[&](F id,std::string_view model) {
        const auto& choices=app.field(id).options;
        const auto it=std::ranges::find(choices,model,&ui::Option::id);
        check(it!=choices.end(),"Missing oscillator choice "+std::string(model));
        return it->enabled;
    };
    check(allowed(base,"off")&&allowed(rf,"gpsdo-ocxo")&&allowed(rf,"baseband-clock"),
          "Manual station inherited a hardware limit");
    const auto& path=row(F::transceiver_receive_path);
    check(!app.control(path).visible&&app.field(path.field).selected=="auto",
          "Manual input inherited the IC-7100 receive selector");
    app.select(base,"gpsdo-xo");
    app.select(rf,"cb-ssb");
    app.select(F::transceiver_radio,"usb");
    check(app.control(path).visible&&app.control(path).enabled&&app.field(path.field).options.size()==2&&
          allowed(path.field,"auto")&&allowed(path.field,"wide"),
          "IC-7100 Console lacks the shared receive policy");
    app.select(path,"wide");
    app.select(path,"invalid");
    check(app.field(path.field).selected=="wide","An invalid selection replaced Force WideIF");
    check(app.field(base).selected=="crystal"&&app.field(rf).selected=="ic-7100"&&
          !allowed(base,"off")&&!allowed(base,"gpsdo-xo")&&allowed(rf,"crystal")&&
          allowed(rf,"cb-ssb")&&allowed(rf,"ic-7100")&&!allowed(rf,"baseband-clock")&&
          !allowed(rf,"gpsdo-tcxo"),"Hardware selection did not load and limit both clocks");
    app.select(rf,"cb-ssb");
    app.select(rf,"gpsdo-ocxo");
    app.select(F::matrix_link_shift_oscillator,"off");
    app.tick();
    check(app.field(rf).selected=="cb-ssb","Direct selection bypassed a grey option or lost peer allowance");
    app.select(F::fast_mode,"legacy");
    check(app.control(path).visible&&app.field(path.field).selected=="wide","Legacy lost the Matrix receive policy");
    app.select(path,"auto");
    app.navigate(P::legacy_map);
    check(!app.control(prior).visible,"Prior calibration leaked outside Developer mode");
    app.select(prior.field,"ic-7100");
    check(app.field(prior.field).selected=="auto","A hidden prior control changed the hardware model");
    app.toggle(F::developer_mode,true);
    check(app.control(prior).visible&&app.control(prior).enabled&&app.field(prior.field).options.size()==2,
          "Developer choices differ from available hardware classes");
    app.select(prior,"gpsdo-shared");
    check(app.field(prior.field).selected=="auto","Unsupported class was declared");
    app.select(prior,"ic-7100");
    check(app.field(prior.field).selected=="ic-7100"&&app.field(base).selected=="crystal"&&
          !allowed(base,"gpsdo-xo")&&!allowed(rf,"baseband-clock")&&!allowed(rf,"gpsdo-tcxo")&&
          app.field(rf).selected=="cb-ssb","Prior exceeded IC-7100 accuracy or replaced a wider model");
    now+=30min-1s;
    app.tick();
    check(app.field(prior.field).selected=="ic-7100","Valid prior expired early");
    app.toggle(F::developer_mode,false);
    app.select(F::fast_mode,"fast");
    check(!app.control(path).visible,"Fixed-frequency Fast exposed the satellite receive selector");
    now+=1s;
    app.tick();
    check(app.field(base).selected=="crystal"&&app.field(rf).selected=="cb-ssb"&&
          !allowed(rf,"gpsdo-ocxo"),"Unexpected hardware models after modem handoff");
    app.select(F::fast_mode,"legacy");
    check(app.field(path.field).selected=="auto","Fast changed the shared receiver selection");
    app.navigate(P::legacy_map);app.toggle(F::developer_mode,true);
    app.tick();
    check(app.field(prior.field).selected=="auto","Expired declaration still displayed");
    app.select(prior,"ic-7100");
    app.activate(C::legacy_reset_calibration);
    check(app.field(prior.field).selected=="auto"&&app.field(rf).selected=="cb-ssb",
          "Reset retained the prior or dropped a looser model");
    app.select(F::transceiver_radio,"manual");
    check(allowed(base,"off")&&allowed(rf,"gpsdo-xo"),"Manual lost access to the full menu");
    app.close();
    poll_until(app,[&]{return app.finished();},"Oscillator fixture did not close");
}
void manual_ats(matrix_ui::SatelliteHardware hardware) {
    auto now=std::chrono::steady_clock::time_point{}+1h;
    hardware.elapsed_clock=[&]{return now;};
    Application app({.simulation=true},std::move(hardware));
    app.start();
    constexpr auto radio=F::transceiver_radio,rf=F::transceiver_shift,base=F::transceiver_baseband;
    const auto allowed=[&](F field,std::string_view id) {
        return std::ranges::any_of(app.field(field).options,[&](const auto& o){return o.enabled&&o.id==id;});
    };
    const auto check_menu=[&](bool developer) {
        for(auto id:{radio,F::legacy_rig}) {
            const auto& options=app.field(id).options;
            const auto ats=std::ranges::find(options,"ats",&ui::Option::id);
            check(developer?(ats!=options.end()&&ats->label=="ATS Mini V4 (unsupported)"&&ats->enabled):
                            ats==options.end(),"ATS radio option did not follow Developer mode");
            check(allowed(id,"manual")&&allowed(id,"usb"),"Supported radio choices disappeared");
        }
    };
    check_menu(false);
    app.select(row(radio),"ats");
    check(app.field(radio).selected=="manual","Hidden ATS choice accepted by radio bar");
    app.toggle(F::developer_mode,true);
    check_menu(true);
    poll_until(app,[&]{return allowed(F::transceiver_device,"fixture");},"No manual ATS audio option");
    app.edit(row(F::transceiver_rf_shift),"14.074M");
    app.select(row(radio),"ats");
    app.select(row(F::transceiver_device),"fixture");
    app.select(row(F::transceiver_channels),"right");
    app.select(row(F::transceiver_mode),"LSB");
    check(app.field(radio).selected=="ats"&&app.field(F::legacy_rig).selected=="ats"&&
          app.field(F::matrix_device).selected=="fixture"&&app.field(F::legacy_device).selected=="fixture"&&
          app.field(F::legacy_mono).selected=="right"&&app.field(F::legacy_sideband).selected=="LSB"&&
          app.field(F::legacy_dial).text=="14074000"&&app.field(F::transceiver_rf_shift).enabled,
          "ATS Mini V4 did not retain manual tuning and audio routing");
    app.select(rf,"ic-7100");
    check(app.field(base).selected=="crystal"&&app.field(rf).selected=="cb-ssb"&&
          !allowed(base,"off")&&!allowed(rf,"ic-7100")&&!allowed(rf,"baseband-clock")&&allowed(rf,"crystal"),
          "Uncalibrated ATS accepted an unsupported oscillator declaration");
    app.select(F::fast_mode,"legacy");
    app.navigate(P::legacy_map);
    app.select(F::legacy_oscillator_prior,"ic-7100");
    app.select(rf,"ic-7100");
    check(app.field(rf).selected=="ic-7100"&&!allowed(rf,"gpsdo-tcxo")&&
          app.field(F::fast_sim_shift_oscillator).selected=="cb-ssb","ATS prior leaked to Fast or allowed GPSDO");
    app.select(F::fast_mode,"fast");
    check(app.field(rf).selected=="cb-ssb"&&!allowed(rf,"ic-7100"),"Fast used corrected ATS limits");
    app.select(F::fast_mode,"matrix");
    check(app.field(rf).selected=="ic-7100","ATS qualification lost on return to Console");
    app.select(F::transceiver_channels,"left");
    check(!allowed(rf,"ic-7100")&&app.field(rf).selected=="cb-ssb","ATS prior followed a different input");
    app.select(F::fast_mode,"legacy");
    app.navigate(P::legacy_map);
    app.select(F::legacy_oscillator_prior,"ic-7100");
    app.select(rf,"ic-7100");
    check(app.field(rf).selected=="ic-7100","New ATS input could not declare its own prior");
    now+=30min;
    app.select(F::fast_mode,"matrix");
    check(!allowed(rf,"ic-7100")&&app.field(rf).selected=="cb-ssb","Expired ATS prior did not widen RF");
    app.select(rf,"crystal");
    app.select(F::fast_mode,"legacy");
    app.navigate(P::legacy_map);
    app.activate(C::legacy_reset_calibration);
    check(app.field(rf).selected=="crystal","ATS reset narrowed the user's wider allowance");
    app.select(F::fast_mode,"satellite");
    check(!allowed(radio,"ats")&&app.field(radio).selected!="ats","ATS offered as a satellite controller");
    app.toggle(F::developer_mode,false);
    app.select(F::fast_mode,"matrix");
    check_menu(false);
    check(app.field(radio).selected=="manual"&&allowed(rf,"off"),
          "Leaving Developer mode retained a hidden ATS profile after satellite operation");
    app.select(F::fast_mode,"legacy");
    app.navigate(P::legacy_map);
    app.select(F::legacy_rig,"ats");
    check(app.field(F::legacy_rig).selected=="manual","Legacy accepted a hidden ATS choice");
    app.toggle(F::developer_mode,true);
    app.select(radio,"ats");
    app.activate(C::legacy_time_scan);
    check(app.command_label(C::legacy_time_scan)=="Tuned · listen","ATS guide did not start");
    app.toggle(F::developer_mode,false);
    check_menu(false);
    check(app.field(radio).selected=="manual"&&app.command_label(C::legacy_time_scan)=="Scan time · IC-7100",
          "Leaving Developer mode kept the manual ATS guide active");
    app.toggle(F::developer_mode,true);
    check_menu(true);
    check(app.field(radio).selected=="manual","Re-enabling Developer mode silently selected ATS");
    app.close();
    poll_until(app,[&]{return app.finished();},"ATS station did not close");
}
void settings(Application& app) {
    check_header(app,false);
    check(!app.control(row(F::transceiver_channels)).visible,"Channels exposed outside Developer mode");
    app.toggle(F::developer_mode,true);
    for(auto f:{F::transceiver_radio,F::transceiver_mode,F::transceiver_device,F::transceiver_channels,
            F::transceiver_rf_shift,F::transceiver_baseband,F::transceiver_shift,F::transceiver_tuning,
            F::transceiver_fhss_lower,F::transceiver_fhss_upper})
        check(app.control(row(f)).visible,"A shared field was hidden on the Console");
    check(app.field(F::transceiver_tuning).selected=="auto"&&app.field(F::transceiver_fhss_lower).text=="0"&&
          app.field(F::transceiver_fhss_upper).text=="Auto","Wrong transceiver defaults");
    poll_until(app,[&] {
        const auto& options=app.field(F::transceiver_device).options;
        return std::ranges::find(options,"fixture",&ui::Option::id)!=options.end();
    },"Shared row did not enumerate the fixture audio device");
    app.select(row(F::transceiver_device),"fixture");
    app.select(row(F::transceiver_channels),"right");
    app.toggle(F::developer_mode,false);
    check(!app.control(row(F::transceiver_channels)).visible&&app.field(F::transceiver_channels).selected=="right",
          "Hiding Channels changed the selected channel");
    app.select(row(F::transceiver_mode),"LSB");
    app.select(row(F::transceiver_baseband),"off");
    app.select(row(F::transceiver_shift),"off");
    app.edit(row(F::transceiver_rf_shift),"14.074M");
    for(auto f:{F::fast_device,F::legacy_device,F::matrix_device})
        check(app.field(f).selected=="fixture","Device choice did not reach every modem");
    check(app.field(F::legacy_mono).selected=="right"&&app.field(F::fast_mono).selected=="right"&&
          app.field(F::legacy_sideband).selected=="LSB","Shared channel or sideband not applied");
    check(app.field(F::legacy_dial).text=="14074000"&&
          launch_command::parse_matrix_rf_shift(app.field(F::matrix_link_rf_shift).text)==14074000.&&
          launch_command::parse_matrix_rf_shift(app.field(F::fast_sim_shift_hz).text)==14074000.,
          "RF shift units differed across modems");
    for(auto f:{F::matrix_link_baseband,F::matrix_link_shift_oscillator,
            F::fast_sim_baseband_oscillator,F::fast_sim_shift_oscillator})
        check(app.field(f).selected=="off","Shared oscillator choice was not applied");
    app.toggle(F::developer_mode,true);
    const auto& lower=row(F::transceiver_fhss_lower);
    const auto& upper=row(F::transceiver_fhss_upper);
    check(lower.kind==ui::Kind::text&&upper.kind==ui::Kind::text&&
          app.field(lower.field).options.size()==1&&app.field(lower.field).options.front().id=="0"&&
          app.field(upper.field).options.size()==2&&app.field(upper.field).options.front().id=="Auto"&&
          app.field(upper.field).options.back().id=="0","Wrong editable FHSS preset choices");
    app.edit(lower,"-100");app.preset(upper,"0");
    check(app.field(upper.field).text=="0"&&app.field(lower.field).text=="-100",
          "Could not end the hop range at RF shift");
    app.preset(upper,"Auto");app.preset(lower,"0");
    check(app.field(upper.field).text=="Auto"&&app.field(lower.field).text=="0",
          "Dropdown presets did not restore default FHSS offsets");
    app.edit(lower,"100");
    app.edit(upper,"20100");
    app.toggle(F::developer_mode,false);
    app.select(F::fast_mode,"fast");
    check_header(app,false);
    check(app.field(F::transceiver_device).selected=="fixture"&&app.field(F::transceiver_channels).selected=="right",
          "Modem switch lost the station settings");
    app.preset(row(F::transceiver_tuning),"matrix");
    check(app.field(F::transceiver_tuning).selected=="auto","Fast accepted Matrix satellite scheduling");
    app.preset(row(F::transceiver_tuning),"legacy");
    check_header(app,true);
    check(app.field(F::transceiver_tuning).selected=="legacy"&&!app.control(row(F::transceiver_fhss_upper)).enabled,
          "Fast could not borrow Legacy tuning or allowed hopping during tracking");
    app.select(F::fast_mode,"matrix");
    check_header(app,true);
    check(app.field(F::transceiver_tuning).selected=="legacy"&&!app.control(row(F::transceiver_fhss_lower)).enabled,
          "Matrix Console discarded explicit Legacy tuning");
    app.select(F::matrix_fhss,"fake-fcc");
    check(app.field(F::matrix_fhss).selected=="off","Forced satellite tuning allowed frequency hopping");
    app.preset(row(F::transceiver_tuning),"auto");
    check_header(app,false);
    app.preset(row(F::transceiver_tuning),"matrix");
    check(app.field(F::transceiver_tuning).selected=="auto","Console accepted its own satellite scheduler");
    check(app.field(F::transceiver_fhss_lower).text=="100"&&app.field(F::transceiver_fhss_upper).text=="20100",
          "Returning to terrestrial operation lost custom FHSS bounds");
}
constexpr unsigned width=842,height=40;
constexpr ScaleWindows usb_scale{.wide_if=true};
void matrix_satellite_address(Application& app) {
    // With no paired device, a manual radio can still tune a pinned
    // spacecraft. The logical channel must come through the shared bar.
    const auto& tuning=row(F::transceiver_tuning);
    const auto plan_has=[&](std::string_view text) {
        return app.field(F::matrix_link_plan).text.find(text)!=std::string::npos;
    };
    app.select(F::fast_mode,"legacy-satellite");
    app.select(F::legacy_sat_target,"0");
    app.select(F::legacy_sat_operation,"ft4");
    app.select(F::fast_mode,"matrix");
    app.preset(tuning,"legacy");
    app.select(row(F::transceiver_radio),"manual");
    check(plan_has("Active channel RS-44/console · FEC channel 0"),
          "Manual Matrix Console lost the selected satellite · "+app.field(F::matrix_link_plan).text);
    app.edit(tuning,"-1325");
    check(app.submit(tuning,false,false)&&app.field(tuning.field).text=="-1325"&&plan_has("RS-44/console"),
          "Fine tuning rekeyed the satellite Console");
    app.preset(tuning,"auto");
    check(plan_has("Hz grid")&&!plan_has("/console"),"Terrestrial Matrix retained the satellite address");
}
unsigned marker(ScaleMark kind,std::size_t index=0) {
    const auto& target=satellite::catalog()[index];
    for(unsigned x=0;x<width;++x)
        if(const auto pick=satellite_scale_pick(target,x,width,usb_scale);pick&&pick->mark==kind)return x;
    throw std::runtime_error("Satellite tuning marker absent");
}
// The advisory belongs to the last cursor position, but must not obscure
// either tuning handle while the operator is pointing at the scale.
std::string departed_hint(Application& app) {
    const auto& bar=scale();
    const auto view=[&]{return app.bitmap(bar,width,height);};
    check(view().caption.empty(),"Scale advisory covered an active tuning gesture");
    app.bitmap_pointer(bar,width,height,width,height,false,view().revision);
    check(view().caption.empty(),"Scale advisory appeared immediately on departure");
    std::this_thread::sleep_for(440ms);
    return view().caption;
}
void fast_satellite_tuner(Application& app) {
    // Fast borrows Legacy's selected satellite. The shared header must expose
    // the same wide receive-only shoulder geometry without advertising a
    // reciprocal uplink or changing the satellite's transmit controls.
    app.select(F::fast_mode,"legacy-satellite");
    app.select(F::legacy_sat_target,"0"); // RS-44
    app.select(F::legacy_sat_operation,"ft4");
    app.select(F::fast_mode,"fast");
    app.preset(row(F::transceiver_tuning),"legacy");
    check(app.control(scale()).visible&&app.field(F::transceiver_tuning).selected=="legacy",
          "Fast could not borrow the Legacy satellite tuning bar");
    const auto& path=row(F::transceiver_receive_path);
    check(app.control(path).visible&&app.control(path).enabled&&app.control(path).label=="Satellite RX"&&
          app.field(path.field).selected=="auto"&&app.field(path.field).options.size()==2,
          "Fast satellite tracking did not expose the Auto/Force WideIF selector");
    const auto& bar=scale();
    const auto view=[&]{return app.bitmap(bar,width,height);};
    const auto shoulder_x=marker(ScaleMark::receive,0);
    const auto shoulder=satellite_scale_pick(satellite::catalog()[0],shoulder_x,width,usb_scale);
    check(shoulder&&shoulder->mark==ScaleMark::receive&&shoulder->uplink_hz==0,
          "Fast's outer satellite acquisition region must be receive-only");
    app.bitmap_pointer(bar,shoulder_x,10,width,height,false,view().revision);
    const auto advice=departed_hint(app);
    check(advice.find("RX only")!=std::string::npos&&
          advice.find("Fast IF search")==std::string::npos&&
          view().caption.find("FT search")==std::string::npos,
          "Unconfirmed satellite IF must not be presented as an active Fast search");
    app.bitmap_pointer(bar,shoulder_x,10,width,height,true,view().revision);
    const auto first=app.field(F::transceiver_tuning).text;
    check(app.field(F::legacy_sat_operation).selected=="ft4"&&!first.empty()&&
          std::abs(std::stod(first))>satellite::catalog()[0].bandwidth_hz/2&&
          !app.enabled(C::legacy_transmit),
          "Fast could not tune the outer receive-only satellite shoulder safely");
    for(const auto choice:{"wide","auto"}) {
        app.select(path,choice);
        check(app.field(path.field).selected==choice&&app.field(F::transceiver_tuning).text==first&&
              app.field(F::legacy_sat_operation).selected=="ft4"&&!app.enabled(C::legacy_transmit),
              "Changing the Fast satellite input changed the selected receive-only channel");
        app.bitmap_pointer(bar,shoulder_x,10,width,height,false,view().revision);
        check(departed_hint(app).find("RX only")!=std::string::npos&&
              view().caption.find("IF search")==std::string::npos,
              "Changing the Fast input displayed a search without a live receiver");
    }
    const auto before=std::stod(first);
    app.bitmap_wheel(bar,1,view().revision,width,10,height);
    const auto after=std::stod(app.field(F::transceiver_tuning).text);
    check(std::abs(after-before-100.)<1.&&app.field(F::legacy_sat_operation).selected=="ft4"&&
          !app.enabled(C::legacy_transmit),
          "Fast shoulder wheel did not move by 100 Hz while remaining receive-only");
    app.edit(row(F::transceiver_tuning),"+30001");
    check(app.submit(row(F::transceiver_tuning),false,false)&&
          app.field(F::transceiver_tuning).text=="30001"&&
          app.field(F::legacy_sat_operation).selected=="ft4"&&!app.enabled(C::legacy_transmit),
          "Fast shoulder frequency entry armed a paired uplink");
}
void shared_gain(Application& app) {
    const auto& gain=row(F::transceiver_gain);
    const auto verify=[&](const char* value) {
        for(auto id:{F::transceiver_gain,F::satellite_gain,F::legacy_sat_gain})
            check(app.field(id).selected==value,"Satellite modems disagree on antenna gain");
    };
    app.select(F::fast_mode,"legacy-satellite");
    const auto check_clock=[&](P page) {
        const auto& status=declaration([&](const auto& c){return c.page==page&&c.field==F::satellite_clock_status;});
        check(!app.control(row(F::satellite_auto_clock)).visible&&app.control(status).visible,
              "Satellite pages need clock status with preferences only on Screensaver");
    };
    check_clock(P::legacy_satellite);
    check(app.control(gain).visible&&app.control(gain).enabled,"Missing Legacy gain control");
    const auto legacy_reference=[&] {
        const auto& visible=app.field(F::transceiver_gain);
        check(visible.selected=="0"&&std::ranges::find(visible.options,"auto",&ui::Option::id)==visible.options.end()&&
              app.field(F::legacy_sat_gain).selected=="0"&&app.field(F::satellite_gain).selected=="auto",
              "Legacy must retain a numeric reference without disabling the Matrix vertical model");
    };
    legacy_reference();
    app.select(gain,"11");
    verify("11");
    app.select(F::fast_mode,"satellite");
    check_clock(P::matrix_satellite);
    verify("11");
    app.select(gain,"auto");
    check(app.field(F::transceiver_gain).selected=="auto"&&app.field(F::satellite_gain).selected=="auto"&&
          app.field(F::legacy_sat_gain).selected=="0",
          "Auto retained the previous manual antenna gain or leaked a text control into Legacy");
    app.select(F::fast_mode,"legacy-satellite");
    // The Legacy page initially observes the pinned Matrix tuner. Hand
    // tuning back to Legacy before checking its numeric-only gain menu.
    check(app.field(F::transceiver_tuning).selected=="matrix"&&app.field(F::transceiver_gain).selected=="auto",
          "Legacy observer lost the Matrix antenna selection");
    app.preset(row(F::transceiver_tuning),"auto");
    legacy_reference();
    app.select(F::fast_mode,"satellite");
    check(app.field(F::transceiver_gain).selected=="auto","Legacy visit cleared the Auto antenna selection");
    app.select(gain,"-5");
    app.select(gain,"41");
    verify("-5");
    app.select(F::fast_mode,"legacy");
    verify("-5");
    app.select(gain,"0");
    verify("0");
}
void sweep(Application& app) {
    app.select(F::fast_mode,"satellite");
    const auto& tuning=row(F::transceiver_tuning);
    const auto readout=[&] {
        const auto& state=app.field(F::transceiver_tuning);
        const auto it=std::ranges::find(state.options,"offset",&ui::Option::id);
        check(tuning.kind==ui::Kind::text&&it!=state.options.end()&&!it->enabled,
              "The satellite offset must be an informational row in an editable menu");
        return it->label;
    };
    check_header(app,true);
    check(app.page()==P::matrix_satellite&&app.field(F::transceiver_tuning).selected=="matrix"&&
          app.field(F::satellite_operation).selected=="track"&&!app.enabled(C::matrix_cancel),
          "Satellite shortcut did not assign unarmed Matrix tracking");
    app.preset(row(F::transceiver_tuning),"legacy");
    check(app.field(F::transceiver_tuning).selected=="matrix"&&app.field(F::satellite_operation).selected=="track"&&
          !app.control(row(F::transceiver_fhss_lower)).enabled,
          "Satellite page permitted a second radio owner or FHSS");
    app.select(F::satellite_target,"mode-0");
    const auto& bar=scale();
    check(bar.pointer_coordinates&&bar.bitmap_wheel&&app.control(bar).visible,"Missing Matrix tuning gestures");
    const auto view=[&]{return app.bitmap(bar,width,height);};
    const auto point=[&](ScaleMark mark,bool click) {
        app.bitmap_pointer(bar,marker(mark),10,width,height,click,view().revision);
    };
    point(ScaleMark::ft,false);
    const auto hint=departed_hint(app);
    check(hint.find("435.")!=hint.npos&&hint.find("145.")!=hint.npos&&hint.find("FT4")!=hint.npos,
          "FT hover omitted the uplink, downlink or mode · "+hint);
    point(ScaleMark::ft,false);
    check(view().caption.empty(),"Re-entry failed to hide the tuner advisory");
    app.bitmap_pointer(bar,marker(ScaleMark::ft),10,width,height,false,view().revision,false,false,false,BitmapPhase::press);
    app.bitmap_pointer(bar,marker(ScaleMark::ft),10,width,height,false,view().revision,false,false,false,BitmapPhase::release);
    std::this_thread::sleep_for(350ms);app.tick();
    check(app.field(F::satellite_operation).selected=="listen","Single click did not recall the FT survey");
    // The platform double-click interval may exceed our fallback window.
    app.bitmap_pointer(bar,marker(ScaleMark::ft),10,width,height,false,view().revision,false,false,false,BitmapPhase::reset);
    check(app.field(F::satellite_operation).selected=="track"&&app.field(F::satellite_offset).text=="Auto"&&
          readout()=="Offset frequency -4000 Hz","Late platform double-click retained an intermediate FT survey");
    point(ScaleMark::ft,true);
    app.edit(tuning,"-4100");
    check(app.submit(tuning,false,false),"Matrix listen offset rejected");
    app.bitmap_wheel(bar,1,view().revision,width,10,height);
    check(readout()=="Offset frequency -4000 Hz"&&app.field(F::satellite_operation).selected=="listen",
          "Landing on the Matrix marker switched from listening to tracking");
    point(ScaleMark::beacon,true);
    check(app.field(F::satellite_operation).selected=="beacon"&&readout()=="Offset frequency -35000 Hz",
          "Wide reception must show the selected beacon's downlink offset");
    app.edit(tuning,"+1237 Hz");
    check(app.submit(tuning,false,false)&&readout()=="Offset frequency 1237 Hz"&&
          app.field(F::satellite_operation).selected=="listen","Exact entry from a beacon must only move RX");
    point(ScaleMark::matrix,true);
    check(app.field(F::satellite_operation).selected=="track"&&app.field(F::satellite_offset).text=="Auto"&&
          readout()=="Offset frequency -4000 Hz","RS-44 Matrix preset must show its downlink offset");
    const auto start=view().revision;
    app.preset(tuning,"offset");
    app.preset(tuning,"auto");
    for(const auto* text:{"-","12hz3","+-1","1.5","50001","-50001","999999999999999999999"}) {
        app.edit(tuning,text);
        check(app.submit(tuning,false,false)&&app.field(F::transceiver_tuning).selected=="matrix"&&
              app.field(F::satellite_offset).text=="Auto"&&view().revision==start,
              "Incomplete, invalid or out-of-band entry displaced the Matrix preset");
    }
    app.edit(tuning,"-1.237 kHz");
    check(!app.submit(tuning,true,false)&&!app.submit(tuning,false,true)&&
          view().revision==start&&app.field(F::transceiver_tuning).text=="-1.237 kHz",
          "Typing or a modified Enter applied the draft");
    check(app.submit(tuning,false,false)&&app.field(F::satellite_offset).text=="1237"&&
          readout()=="Offset frequency -1237 Hz","RS-44 must invert only the paired uplink offset");
    app.edit(tuning,"0");
    app.submit(tuning,false,false);
    check(readout()=="Offset frequency 0 Hz","Zero did not tune the transponder center");
    app.bitmap_wheel(bar,1,view().revision,width,10,height);
    check(readout()=="Offset frequency 100 Hz"&&app.field(F::satellite_offset).text=="0",
          "Top wheel moved the RS-44 uplink");
    constexpr unsigned large=3800;
    app.bitmap_wheel(bar,1,app.bitmap(bar,large,height).revision,large,10,height);
    check(readout()=="Offset frequency 200 Hz"&&app.field(F::satellite_offset).text=="0",
          "Wide scale did not advance only the downlink by 100 Hz");
    // A wheel burst retains its initial path as the pointing hand moves.
    app.bitmap_wheel(bar,1,view().revision,width,height-1,height);
    check(readout()=="Offset frequency 300 Hz"&&app.field(F::satellite_offset).text=="0",
          "A continuing burst switched to the other side of the needle");
    std::this_thread::sleep_for(210ms);
    app.bitmap_wheel(bar,1,view().revision,width,height-1,height);
    check(readout()=="Offset frequency 300 Hz"&&app.field(F::satellite_offset).text=="-100",
          "Bottom wheel failed to move only the inverted RS-44 uplink");

    const auto raw=[&](unsigned x,unsigned y,BitmapPhase phase,bool drag=false) {
        app.bitmap_pointer(bar,x,y,width,height,drag,view().revision,false,drag,false,phase);
    };
    const auto ft=marker(ScaleMark::ft),matrix=marker(ScaleMark::matrix);
    const auto target=satellite_scale_pick(satellite::catalog()[0],ft,width,usb_scale);
    const auto ft_offset=std::llround(target->downlink_hz-satellite::catalog()[0].downlink_hz);
    // The downlink is 200 Hz to the right of the uplink's
    // position on the bar. The very first press must put RX on the FT mark.
    const auto split_frame=view().revision;
    raw(ft,20,BitmapPhase::press);
    check(app.field(F::transceiver_tuning).text==std::to_string(ft_offset)&&
          app.field(F::satellite_offset).text==std::to_string(200-ft_offset)&&
          app.field(F::satellite_operation).selected=="track"&&view().revision!=split_frame,
          "Middle press did not immediately put the split downlink on the FT snap");
    app.bitmap_pointer(bar,matrix,30,width,height,true,split_frame,false,true);
    app.bitmap_pointer(bar,matrix,30,width,height,false,split_frame,false,false,false,BitmapPhase::release);
    check(readout()=="Offset frequency -4000 Hz"&&app.field(F::satellite_offset).text=="4200"&&
          app.field(F::satellite_operation).selected=="track",
          "Middle drag lost the downlink anchor or the 200 Hz correction after crossing thirds");
    const auto reset=[&] {
        for(unsigned i=0;i<2;++i) {
            raw(ft,10,BitmapPhase::press);
            raw(ft,10,BitmapPhase::release);
            check(app.field(F::satellite_operation).selected=="track","Double-click recalled the FT survey");
        }
        check(app.field(F::satellite_offset).text=="Auto"&&readout()=="Offset frequency -4000 Hz",
              "Double-click did not restore the paired Matrix Auto channel");
    };
    reset();
    app.bitmap_wheel(bar,1,view().revision,width,20,height);
    check(readout()=="Offset frequency -3900 Hz"&&app.field(F::satellite_offset).text=="3900"&&
          app.field(F::satellite_operation).selected=="track",
          "Center-band wheel did not move the Matrix pair together");
    app.bitmap_wheel(bar,1,view().revision,width,10,height);
    check(readout()=="Offset frequency -3800 Hz"&&app.field(F::satellite_offset).text=="3800"&&
          app.field(F::satellite_operation).selected=="track",
          "Center-band wheel burst lost its coordinated path");
    reset();
    const auto painted=view().revision;
    raw(matrix,10,BitmapPhase::press);
    raw((ft+matrix)/2,10,BitmapPhase::sample,true);
    check(view().revision!=painted,"Drag did not advance the scale before repaint");
    app.bitmap_pointer(bar,ft,30,width,height,true,painted,false,true);
    app.bitmap_pointer(bar,ft,30,width,height,false,painted,false,false,false,BitmapPhase::release);
    check(app.field(F::transceiver_tuning).text==std::to_string(ft_offset)&&
          app.field(F::satellite_offset).text=="Auto"&&app.field(F::satellite_operation).selected=="track",
          "Top drag across the midpoint changed uplink or switched into a survey");
    raw(matrix,30,BitmapPhase::press);
    raw(ft,10,BitmapPhase::sample,true);
    raw(ft,10,BitmapPhase::release);
    check(app.field(F::transceiver_tuning).text==std::to_string(ft_offset)&&
          app.field(F::satellite_offset).text==std::to_string(-ft_offset)&&
          app.field(F::satellite_operation).selected=="track","Bottom drag failed to align on the same FT snap");
    reset();
    const auto side=marker(ScaleMark::receive);
    raw(matrix,10,BitmapPhase::press);
    raw(side,10,BitmapPhase::sample,true);
    raw(side,10,BitmapPhase::release);
    check(app.field(F::satellite_operation).selected=="track"&&app.field(F::satellite_offset).text=="Auto"&&
          std::stod(app.field(F::transceiver_tuning).text)<-30000,"RX correction discarded a valid Matrix uplink");
    reset();
    // A receiver can listen beyond either relay edge. Hover, click, exact
    // entry and wheel must use the same pre-lock geometry, without split TX.
    point(ScaleMark::matrix,true);
    point(ScaleMark::receive,false);
    const auto side_hint=departed_hint(app);
    check(side_hint.find("RX only")!=side_hint.npos&&side_hint.find("UL ")==side_hint.npos,
          "Acquisition shoulder advertised a paired uplink · "+side_hint);
    app.tick();
    std::this_thread::sleep_for(2050ms);app.tick();
    check(view().caption.empty(),"Scale advisory remained after its brief display interval");
    point(ScaleMark::receive,true);
    check(app.field(F::satellite_operation).selected=="listen"&&
          std::stod(app.field(F::transceiver_tuning).text)<-30000&&app.field(F::satellite_offset).text=="Auto",
          "Clicking below the RS-44 edge changed a paired channel");
    app.edit(tuning,"+30001");
    check(app.submit(tuning,false,false)&&readout()=="Offset frequency 30001 Hz",
          "Exact entry rejected the upper acquisition shoulder");
    app.bitmap_wheel(bar,1,view().revision,width,10,height);
    check(readout()=="Offset frequency 30101 Hz"&&app.field(F::satellite_operation).selected=="listen",
          "Wheel step on the receiving shoulder did not preserve the exact starting offset");
    app.bitmap_wheel(bar,-2,view().revision,width,10,height);
    check(readout()=="Offset frequency 29901 Hz"&&app.field(F::satellite_operation).selected=="listen",
          "Crossing into the passband armed a paired channel");
    point(ScaleMark::matrix,true);
    const auto& path=row(F::transceiver_receive_path);
    // Satellite reception always retains IF acquisition, regardless of the
    // shared Console path preference. Each selection preserves the shoulder
    // geometry and the operator's exact frequency draft.
    for(const auto choice:{"wide","auto"}) {
        app.edit(tuning,"+30001");
        app.select(path,choice);
        check(app.field(path.field).selected==choice,
              "RX path selection was not retained during satellite reception");
        check(app.submit(tuning,false,false)&&app.field(F::satellite_operation).selected=="listen"&&
              readout()=="Offset frequency 30001 Hz",
              "Satellite path preference discarded the WideIF frequency draft");
        point(ScaleMark::receive,true);
        check(app.field(path.field).selected==choice&&
              app.field(F::satellite_operation).selected=="listen"&&
              std::stod(app.field(F::transceiver_tuning).text)<-30000,
              "Satellite receive shoulder or pointer was lost for "+std::string(choice));
    }
    point(ScaleMark::matrix,true);
    const auto usb_revision=view().revision;
    app.edit(tuning,"1234");
    const auto& radio=row(F::transceiver_radio);
    app.select(radio,"manual");
    app.submit(tuning,false,false);
    app.bitmap_pointer(bar,marker(ScaleMark::receive),10,width,height,true,usb_revision);
    app.edit(tuning,"30001");
    check(app.submit(tuning,false,false)&&view().revision!=usb_revision&&
          app.field(F::satellite_operation).selected=="track"&&readout()=="Offset frequency -4000 Hz",
          "Manual dials inherited wide geometry, a USB draft or a stale click");
    app.select(radio,"usb");
    check(app.field(F::transceiver_tuning).text=="-4000","Radio change retained invalid offset text");
    app.edit(tuning,"4321");
    const auto history=app.field(F::transceiver_tuning).text_history_revision;
    const auto stale=view().revision;
    app.select(F::satellite_target,"mode-1");
    const auto next=readout();
    app.submit(tuning,false,false);
    check(readout()==next&&app.field(F::transceiver_tuning).text!="4321"&&
          app.field(F::transceiver_tuning).text_history_revision!=history,"Draft crossed a relay change");
    app.bitmap_pointer(bar,marker(ScaleMark::beacon),10,width,height,true,stale);
    check(app.field(F::satellite_operation).selected=="track","Old relay click retuned a newly selected relay");
    app.select(F::satellite_target,"mode-3"); // AO-7 A is non-inverting.
    app.edit(tuning,"+1237 Hz");
    check(app.submit(tuning,false,false)&&readout()=="Offset frequency 1237 Hz"&&
          app.field(F::satellite_offset).text=="1237","AO-7 A should move both legs in the same direction");
    app.select(F::satellite_target,"mode-0");
    point(ScaleMark::matrix,true);
}
void reservation(Application& app) {
    const auto& cancel=declaration([](const auto& c){return c.command==C::matrix_cancel&&c.persistent;});
    const auto& editor=declaration([](const auto& c){return c.page==P::matrix_satellite&&c.field==F::matrix_message_text;});
    const auto& queued=declaration([](const auto& c){return c.field==F::satellite_queued_message;});
    const auto review=[&] {
        const auto view=app.control(queued);
        return view.visible&&view.enabled&&queued.read_only&&queued.multiline&&queued.scrollable&&
               view.state.text=="Hi"&&view.state.text_tone==ui::TextTone::muted&&!app.control(editor).visible;
    };
    app.select(F::satellite_place,"Cedar Park TX");
    app.select(row(F::transceiver_gain),"0");
    app.select(F::satellite_margin,"13");
    app.select(F::satellite_speed,"1");
    app.select(F::satellite_operation,"listen");
    app.edit(F::matrix_message_text,"Hi");
    check(app.control(editor).visible&&!app.control(queued).visible,"Unexpected scheduled preview before arming");
    app.dispatch(C::matrix_run_operation);
    const auto plan=app.field(F::satellite_tx_plan).text;
    check(plan.starts_with("Sim TX scheduled")&&app.enabled(C::matrix_cancel)&&!app.control(cancel).visible,
          "Did not arm a simulation at the fixture epoch · "+plan+" / "+app.field(F::matrix_status).text);
    check(review(),"Missing scrollable read-only preview of scheduled message");
    app.select(F::transceiver_receive_path,"wide");
    check(!app.control(row(F::transceiver_receive_path)).enabled&&app.field(F::transceiver_receive_path).selected=="auto",
          "An armed Matrix pass allowed changing the receiver route");
    app.edit(F::satellite_queued_message,"changed");
    check(review(),"Scheduled preview accepted edits");
    const auto observe=[&] {
        app.select(F::fast_mode,"legacy");
        check_header(app,true);
        const auto before=app.poll_count();
        poll_until(app,[&]{return app.poll_count()>=before+3;},"Legacy observation timed out");
        check(app.field(F::transceiver_tuning).selected=="matrix"&&app.control(cancel).visible&&app.control(cancel).enabled&&
              app.field(F::satellite_tx_plan).text.starts_with("Sim TX scheduled")&&!app.enabled(C::legacy_transmit),
              "Legacy dropped the scheduled pass, hid Cancel or permitted another sender");
        app.navigate(P::legacy_satellite);
        check_header(app,true);
        check(!app.field(F::legacy_sat_target).enabled&&!app.field(F::legacy_sat_operation).enabled&&
              !app.enabled(C::legacy_sat_listen),"Legacy activated a second satellite tuner during observation");
        app.select(row(F::transceiver_gain),"10");
        check(!app.control(row(F::transceiver_gain)).enabled&&app.field(F::satellite_gain).selected=="0"&&
              app.field(F::legacy_sat_gain).selected=="0","Legacy changed gain during an armed Matrix plan");
        const auto& bar=scale();
        const auto image=app.bitmap(bar,width,height);
        const auto& tuning=row(F::transceiver_tuning);
        const auto offset=app.field(F::satellite_offset).text;
        app.edit(tuning,"-217");
        app.submit(tuning,false,false);
        app.preset(tuning,"auto");
        check(!app.control(tuning).enabled&&app.field(F::satellite_offset).text==offset&&
              app.field(F::transceiver_tuning).selected=="matrix","Editor displaced an armed pass");
        app.bitmap_wheel(bar,1,image.revision,width,10,height);
        app.bitmap_pointer(bar,marker(ScaleMark::beacon),10,width,height,true,image.revision);
        check(app.field(F::satellite_operation).selected=="track"&&app.control(cancel).enabled,
              "Legacy gestures displaced the reserved Matrix pass");
    };
    observe();
    app.select(F::fast_mode,"satellite");
    check(app.page()==P::matrix_satellite&&app.enabled(C::matrix_cancel)&&!app.control(cancel).visible&&
          app.field(F::satellite_tx_plan).text.starts_with("Sim TX scheduled")&&review(),
          "Returning to Matrix Satellite via the shortcut cancelled the pending message");
    observe();
    app.activate(cancel);
    check(!app.control(cancel).visible&&app.field(F::satellite_tx_plan).text.starts_with("No TX scheduled"),
          "Observer's header action failed to cancel the Matrix message");
    app.select(F::fast_mode,"satellite");
    check(app.control(editor).visible&&app.control(editor).enabled&&!app.control(queued).visible&&
          app.field(F::matrix_message_text).text=="Hi","Cancellation failed to restore the editable draft");
    app.dispatch(C::matrix_run_operation);
    check(app.field(F::satellite_tx_plan).text.starts_with("Sim TX scheduled"),"Unable to rearm");
    app.select(F::fast_mode,"legacy-satellite");
    app.select(F::fast_mode,"screensaver");
    poll_until(app,[&]{return app.idle_view();},"Screensaver did not release the station");
    check(!app.detached_monitor()&&app.field(F::satellite_tx_plan).text.starts_with("No TX scheduled")&&
          app.field(F::transceiver_tuning).selected=="auto"&&app.field(F::matrix_message_text).text=="Hi",
          "Screensaver kept the scheduled send or lost the draft");
    app.select(F::fast_mode,"legacy-satellite");
    app.preset(row(F::transceiver_tuning),"auto");
    check_header(app,true);
    app.select(F::legacy_sat_target,"0");
    const auto before=app.poll_count();
    poll_until(app,[&]{return app.poll_count()>before;},"Legacy did not resume its satellite view");
    const auto& bar=scale();
    const auto image=app.bitmap(bar,width,height);
    app.bitmap_pointer(bar,marker(ScaleMark::ft),10,width,height,true,image.revision);
    check(app.field(F::legacy_sat_operation).selected.starts_with("ft"),
          "Legacy tuning was not restored after ending Matrix observation");
    const auto& tuning=row(F::transceiver_tuning);
    const auto operation=app.field(F::legacy_sat_operation).selected;
    check(app.field(F::transceiver_tuning).text=="-25600"&&app.field(F::legacy_sat_offset).text.empty(),
          "Legacy FT marker bypassed automatic placement or used the uplink sign");
    app.bitmap_pointer(bar,marker(ScaleMark::matrix),10,width,height,false,app.bitmap(bar,width,height).revision);
    const auto forecast=departed_hint(app);
    check(forecast.find("Matrix forecast")!=forecast.npos&&forecast.find("FSK ")!=forecast.npos,
          "Legacy omitted the Matrix carrier and tone preview · "+forecast);
    const auto previous_profile=app.field(F::legacy_profile).selected;
    const auto previous_carrier=app.field(F::legacy_carrier).text;
    const auto beacon=[&](BitmapPhase phase) {
        app.bitmap_pointer(bar,marker(ScaleMark::beacon),10,width,height,false,
                           app.bitmap(bar,width,height).revision,false,false,false,phase);
    };
    beacon(BitmapPhase::press);beacon(BitmapPhase::release);
    std::this_thread::sleep_for(350ms);app.tick();
    check(app.field(F::legacy_sat_operation).selected=="beacon","Legacy single click did not recall beacon");
    beacon(BitmapPhase::reset);
    check(app.field(F::legacy_sat_operation).selected==operation&&
          app.field(F::legacy_profile).selected==previous_profile&&app.field(F::legacy_carrier).text==previous_carrier&&
          app.field(F::transceiver_tuning).text=="-25600","Late double-click changed the active Legacy FT preset · "+
          app.field(F::legacy_sat_operation).selected+" "+app.field(F::legacy_profile).selected+" "+
          app.field(F::legacy_carrier).text+" "+app.field(F::transceiver_tuning).text);
    app.edit(tuning," +1777 Hz ");
    check(app.submit(tuning,false,false)&&app.field(F::transceiver_tuning).text=="1777"&&
          app.field(F::legacy_sat_offset).text=="28277"&&
          app.field(F::legacy_sat_operation).selected==operation&&app.field(F::transceiver_tuning).selected=="auto",
          "Legacy did not translate the downlink offset relative to the FT preset");
    // Compare the two user gestures for every relay, including the two
    // AO-7 passbands. A manual sweep must never survive a preset recall.
    for(std::size_t i=0;i<satellite::catalog().size();++i) {
        const auto& m=satellite::catalog()[i];
        if(m.receive_only())continue;
        app.select(F::legacy_sat_target,std::to_string(i));
        if(m.norad==43803) {
            const auto& path=row(F::transceiver_receive_path);
            const auto receive=marker(ScaleMark::receive,i);
            app.select(F::legacy_sat_operation,"ft4");
            app.bitmap_pointer(bar,receive,10,width,height,true,app.bitmap(bar,width,height).revision);
            const auto pinned=app.field(F::transceiver_tuning).text;
            check(std::abs(std::stod(pinned))>m.bandwidth_hz/2,"Missing JO-97 acquisition shoulder");
            for(const auto choice:{"auto","wide"}) {
                app.select(path,choice);
                check(app.field(path.field).selected==choice,
                      "Legacy satellite did not retain the selected Console receive preference");
                check(app.field(F::legacy_sat_operation).selected=="ft4"&&
                      app.field(F::transceiver_tuning).text==pinned,
                      "Legacy satellite lost its WideIF receive-only search shoulder for "+std::string(choice));
            }
            app.bitmap_pointer(bar,marker(ScaleMark::ft,i),10,width,height,true,app.bitmap(bar,width,height).revision);
        }
        const auto x=marker(ScaleMark::ft,i);
        for(const auto* op:{"ft4","ft8"}) {
            app.select(F::legacy_sat_operation,op);
            const auto automatic=app.field(F::transceiver_tuning).text;
            const auto downlink=satellite_scale_pick(m,x,width,usb_scale)->downlink_hz;
            check(automatic==std::to_string(std::lround(downlink-m.downlink_hz))&&
                  app.field(F::legacy_sat_offset).text.empty(),"FT operation and bar disagree on "+std::string(m.name));
            app.bitmap_wheel(bar,-1,app.bitmap(bar,width,height).revision,width,10,height);
            check(app.field(F::transceiver_tuning).text==std::to_string(std::lround(downlink-m.downlink_hz)-100),
                  "FT wheel step missed the neighboring channel on "+std::string(m.name));
            app.bitmap_wheel(bar,1,app.bitmap(bar,width,height).revision,width,10,height);
            check(app.field(F::legacy_sat_operation).selected==op&&!app.field(F::legacy_sat_offset).text.empty()&&
                  app.field(F::transceiver_tuning).text==automatic,"Wheel recalled an FT preset on "+std::string(m.name));
            const auto manual=m.geostationary()?"-12345":"-1234";
            app.edit(tuning,manual);
            check(app.submit(tuning,false,false)&&app.field(F::transceiver_tuning).text==manual,
                  "Legacy manual sweep failed on "+std::string(m.name));
            app.bitmap_pointer(bar,x,10,width,height,true,app.bitmap(bar,width,height).revision);
            check(app.field(F::legacy_sat_operation).selected==op&&app.field(F::legacy_sat_offset).text.empty()&&
                  app.field(F::transceiver_tuning).text==automatic,"FT recall changed search on "+std::string(m.name));
        }
    }
    // Fixed FM and beacon channels also have a tunable, receive-only
    // neighborhood in the IC-7100 view.
    for(std::size_t i=0;i<satellite::catalog().size();++i) {
        const auto& m=satellite::catalog()[i];
        if(!m.receive_only())continue;
        app.select(F::legacy_sat_target,std::to_string(i));
        app.edit(tuning,"-1173");
        check(app.submit(tuning,false,false)&&app.field(F::transceiver_tuning).text=="-1173",
              "Missing receive-only offset on "+std::string(m.name));
        app.bitmap_wheel(bar,1,app.bitmap(bar,width,height).revision,width,10,height);
        check(app.field(F::transceiver_tuning).text=="-1073"&&!app.enabled(C::legacy_transmit),
              "Wheel lost the fixed-channel receive preview on "+std::string(m.name));
    }
    app.select(F::fast_mode,"satellite");
    app.navigate(P::console);
    check_header(app,false);
    check(app.field(F::transceiver_tuning).selected=="auto","Matrix Console retained Matrix satellite ownership");
}
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
void live_reservation(Application& app,double& wall) {
    // Exercise the distinct live scheduler with an unpaired, entirely
    // in-memory station. Its short discovery deadline is a convenient
    // witness that the scheduler is still progressing behind Legacy.
    app.navigate(P::matrix_satellite);
    app.select(F::matrix_source,"live");
    app.select(row(F::transceiver_radio),"usb");
    app.select(F::satellite_target,"mode-0");
    app.select(F::satellite_margin,"8");
    app.edit(F::matrix_message_text,"Hi");
    app.dispatch(C::matrix_run_operation);
    const auto& cancel=declaration([](const auto& c){return c.command==C::matrix_cancel&&c.persistent;});
    const auto& plan=app.field(F::satellite_tx_plan).text;
    check(plan.starts_with("Live TX scheduled"),"Failed to reserve a future pass · "+plan+
          " / "+app.field(F::matrix_status).text+" / "+app.field(F::satellite_status).text);
    app.select(F::fast_mode,"legacy");
    wall+=2;
    const auto before=app.poll_count();
    poll_until(app,[&]{return app.poll_count()>before;},"Live scheduler did not poll");
    // With this geometry the opening has arrived by the second tick. The
    // reservation stays armed, but without USB the modem cannot start TX.
    check(app.control(cancel).visible&&app.control(cancel).enabled&&plan.starts_with("Live TX plan")&&
          !app.control(row(F::transceiver_device)).enabled&&!app.control(row(F::transceiver_tuning)).enabled,
          "Legacy observation lost the live reservation or allowed changing its endpoint · "+plan+
          " · "+app.field(F::matrix_status).text+" · "+app.field(F::satellite_status).text+
          " · cancel "+std::to_string(app.control(cancel).visible)+"/"+std::to_string(app.control(cancel).enabled)+
          " · device "+std::to_string(app.control(row(F::transceiver_device)).enabled)+
          " · tuning "+std::to_string(app.control(row(F::transceiver_tuning)).enabled));
    wall+=10;
    poll_until(app,[&]{return !app.control(cancel).visible&&plan.starts_with("No TX scheduled");},
               "USB pairing timeout did not disarm a live reservation while observing");

    // Search bands updates the displayed frequency with time. A new needle
    // position on the same satellite must not eat the operator's keystrokes.
    app.select(F::fast_mode,"satellite");
    app.select(F::satellite_target,"mode-0");
    app.select(F::satellite_operation,"scan");
    const auto& tuning=row(F::transceiver_tuning);
    const auto& bar=scale();
    const auto previous=app.bitmap(bar,width,height).revision;
    check(app.field(F::satellite_operation).selected=="scan"&&app.control(tuning).enabled,
          "The disconnected receiver did not enter Search bands");
    app.edit(tuning,"-1733");
    const auto history=app.field(F::transceiver_tuning).text_history_revision;
    wall+=8;
    poll_until(app,[&]{return app.bitmap(bar,width,height).revision!=previous;},
               "Passive scan did not move the displayed tuning needle");
    check(app.field(F::transceiver_tuning).text=="-1733"&&
          app.field(F::transceiver_tuning).text_history_revision==history,
          "Passive scan discarded an unfinished offset");
    check(app.submit(tuning,false,false)&&app.field(F::satellite_target).selected=="mode-0"&&
          app.field(F::satellite_operation).selected=="listen"&&
          app.field(F::transceiver_tuning).options.back().label=="Offset frequency -1733 Hz",
          "Enter during Search bands did not pin the exact receive channel");
}
#endif
}
int main() {
    try {
        const auto radio=std::make_shared<satellite::fixture::FakeRadio>();
        matrix_ui::SatelliteHardware hardware;
        hardware.monitor=std::make_shared<satellite::Monitor>([radio] {
            return std::make_unique<satellite::fixture::LocalRadio>(radio);
        });
        hardware.discover=[](auto,auto) {return matrix_ui::Ic7100Usb{.error="Fixture radio disconnected"};};
        hardware.playback=[](const auto&) {return matrix_ui::Ic7100Playback{"Fixture",false};};
        double wall=1797778800.;
        hardware.satellite_clock=[&] {return wall;};
        screensaver(hardware);
        simple_mode(hardware);
        tunnel_manual_row(hardware);
        preset(hardware);
        oscillator_limits(hardware);
        manual_ats(hardware);
        Application app({.simulation=true},std::move(hardware));
        app.start();
        settings(app);
        matrix_satellite_address(app);
        fast_satellite_tuner(app);
        shared_gain(app);
        sweep(app);
        reservation(app);
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
        live_reservation(app,wall);
#endif
        app.close();
        poll_until(app,[&]{return app.finished();},"Transceiver did not close");
        check(!captures&&!playbacks&&!radio->key_entered,
            "Unpaired tracking or simulation opened audio or keyed the radio");
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
