#include "application.hpp"
#include "matrix/ic7100_hardware.hpp"
#include "datapump/audio.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
std::atomic<unsigned> streams{},discoveries{},enumerations{};
}

// Nothing in a map → simulated search → map transition should touch USB,
// enumerate host audio, open a stream or key the station.
namespace datapump::audio {
std::vector<Device> devices() {++enumerations;return {};}
void capture(std::uint32_t,const std::string&,const CaptureCallback&,std::stop_token,StreamFormatCallback,Options) {
    ++streams;throw std::runtime_error("Unexpected recovery capture");
}
void capture(std::uint32_t rate,const std::string& id,const CaptureCallback& cb,std::stop_token stop,StreamFormatCallback format) {
    capture(rate,id,cb,stop,std::move(format),{});
}
void playback(std::uint32_t,const std::string&,const PlaybackCallback&,std::stop_token,StreamFormatCallback,ChannelMode,Options) {
    ++streams;throw std::runtime_error("Unexpected recovery playback");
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
using namespace datapump::gui;
using namespace std::chrono_literals;
using F=ui::Field;
using P=ui::Page;
using C=ui::Command;

void check(bool value,const char* reason) {
    if(!value)throw std::runtime_error(reason);
}
const ui::Control& find(auto predicate) {
    const auto& controls=ui::console_screen();
    const auto it=std::ranges::find_if(controls,predicate);
    check(it!=controls.end(),"Missing recovery control");
    return *it;
}
void until(Application& app,auto done,const char* reason) {
    const auto deadline=std::chrono::steady_clock::now()+5s;
    do {
        app.tick();
        if(done())return;
        std::this_thread::sleep_for(5ms);
    } while(std::chrono::steady_clock::now()<deadline);
    throw std::runtime_error(std::string(reason)+" · "+app.field(F::recovery_status).text);
}

void check_layout(const Application& app,int w,int h) {
    std::vector<ui::Rect> occupied;
    for(const auto& c:ui::console_screen()) {
        if(!app.control(c).visible)continue;
        check(c.page==P::recovery||c.slot==ui::Slot::header||c.field==F::fast_mode||
              c.field==F::developer_mode||c.command==C::tunnel_clear_received,
              "Ordinary modem control leaked onto the recovery page");
        const auto geometry=app.control_layout(c,w,h);
        auto frame=geometry.frame;
        if(c.slot==ui::Slot::header&&!frame.w)continue;
        if(geometry.has_label&&geometry.label.y<frame.y) {
            frame.h+=frame.y-geometry.label.y;frame.y=geometry.label.y;
        }
        check(frame.x>=0&&frame.y>=0&&frame.w>0&&frame.h>0&&frame.x+frame.w<=w&&frame.y+frame.h<=h,
              "Recovery widget outside window");
        for(const auto& r:occupied)
            check(frame.x+frame.w<=r.x||r.x+r.w<=frame.x||frame.y+frame.h<=r.y||r.y+r.h<=frame.y,
                  "Recovery controls overlap");
        occupied.push_back(frame);
    }
    if(app.field(F::recovery_source).selected.starts_with("discover_")) {
        // Unknown discovery has separate bounded RX and optional TX windows.
        for(const auto f:{F::recovery_warning,F::recovery_source,F::recovery_range,F::recovery_center,
                          F::recovery_width,F::recovery_tx_center,F::recovery_tx_width,F::recovery_no_hf,
                          F::recovery_power,F::recovery_duty,F::recovery_probe,F::recovery_cq})
            check(app.control(find([&](const auto& c){return c.field==f;})).visible,"Missing discovery control");
        check(occupied.size()>=16,"Missing discovery controls");
    } else check(occupied.size()>=17,"Missing recovery controls");
}
matrix_ui::SatelliteHardware fixture() {
    matrix_ui::SatelliteHardware hardware;
    hardware.discover=[](auto,auto) {++discoveries;return matrix_ui::Ic7100Usb{};};
    return hardware;
}
void developer_route() {
    Application app({},fixture());
    app.start();
    const auto& selector=find([](const auto& c){return c.field==F::fast_mode;});
    const auto& developer=find([](const auto& c){return c.field==F::developer_mode;});
    const auto& map=find([](const auto& c){return c.page==P::recovery&&c.bitmap==ui::Bitmap::legacy_sat_map;});
    const auto& plot=find([](const auto& c){return c.bitmap==ui::Bitmap::recovery_scan;});
    const auto& evidence=find([](const auto& c){return c.field==F::recovery_results;});
    const auto& predictions=find([](const auto& c){return c.field==F::recovery_predictions;});
    const auto& prediction_view=find([](const auto& c){return c.field==F::recovery_prediction_view;});
    const auto& tle_target=find([](const auto& c){return c.field==F::recovery_tle_target;});
    const auto& tle_number=find([](const auto& c){return c.field==F::recovery_tle_number;});
    const auto& tle_text=find([](const auto& c){return c.field==F::recovery_tle_text;});
    const auto& tle_status=find([](const auto& c){return c.field==F::recovery_tle_status;});
    const auto& export_tle=find([](const auto& c){return c.command==C::recovery_export_tle;});
    const auto& save=find([](const auto& c){return c.command==C::recovery_save;});
    const auto& discard=find([](const auto& c){return c.command==C::recovery_discard;});
    const auto& start=find([](const auto& c){return c.command==C::recovery_start;});
    const auto& rows=find([](const auto& c){return c.field==F::recovery_targets;});
    const auto& options=app.field(F::fast_mode).options;
    const auto hidden=[&]{return std::ranges::none_of(options,[](const auto& item){return item.id=="recovery";});};
    check(hidden()&&app.control(developer).visible&&app.control(developer).enabled,"Developer routing unavailable or exposed early");
    app.select(F::fast_mode,"recovery");app.select_page(P::recovery);
    app.activate(C::recovery_start);
    check(app.page()==P::screensaver&&!app.control(start).visible,"Recovery entered without Developer mode");
    app.toggle(developer,true);
    check(options.size()>=2&&options[options.size()-2].id=="predictions"&&
          options[options.size()-2].label=="Satellite Predictions"&&!options[options.size()-2].cycle&&
          options.back().id=="recovery"&&options.back().label=="Satellite Recovery"&&!options.back().cycle,
          "Satellite Predictions must precede Recovery at the end of the deliberate menu");
    app.select(selector,"recovery");
    app.tick();
    check(app.page()==P::recovery&&!app.idle_view()&&!app.audio_allowed()&&app.control(developer).visible&&app.control(developer).enabled&&
          !app.enabled(C::legacy_transmit)&&!app.enabled(C::matrix_start),"Recovery inherited an ordinary controller");
    check(app.field(F::recovery_source).selected=="simulation"&&app.field(F::recovery_range).selected=="amateur"&&
          !app.field(F::recovery_probe).checked&&!app.field(F::recovery_warning).text.empty(),
          "Recovery defaults or warning changed");
    const std::vector<std::string> standard_power_ids={"auto","auto400","auto200","auto150","auto125","auto75","auto50",
        "1500","150","50","40","35","30","25","20","15","10","4","1","0.5","0.35","0.1",
        "0.05","0.01","0.004","0.002","0.001","0.00003","0.000001"};
    std::vector<std::string> visible_power_ids;
    for(const auto& option:app.field(F::recovery_power).options)visible_power_ids.push_back(option.id);
    check(visible_power_ids==standard_power_ids,"Recovery power menu diverged from the shared satellite choices");
    check(tle_text.read_only&&tle_text.copy_selection&&tle_text.multiline&&tle_text.scrollable&&
          !tle_number.read_only&&tle_number.byte_limit==5,
          "TLE preview must be copyable text with an editable bounded identifier");
    for(const auto tab:{C::recovery_show_survey,C::recovery_show_evidence,C::recovery_show_predictions,
                        C::recovery_show_tle,C::recovery_overview}) {
        app.activate(tab);
        check(!app.enabled(tab)&&app.control(map).visible==(tab==C::recovery_overview)&&
              app.control(plot).visible==(tab==C::recovery_show_survey)&&
              app.control(evidence).visible==(tab==C::recovery_overview||tab==C::recovery_show_evidence)&&
              app.control(predictions).visible==(tab==C::recovery_show_predictions)&&
              app.control(prediction_view).visible==(tab==C::recovery_show_predictions)&&
              app.control(save).visible==(tab==C::recovery_show_predictions)&&
              app.control(tle_target).visible==(tab==C::recovery_show_tle)&&
              app.control(tle_number).visible==(tab==C::recovery_show_tle)&&
              app.control(tle_text).visible==(tab==C::recovery_show_tle)&&
              app.control(tle_status).visible==(tab==C::recovery_show_tle)&&
              app.control(export_tle).visible==(tab==C::recovery_show_tle)&&app.control(start).visible,
              "Recovery subtab did not switch content or hid the launch control");
        check(!app.enabled(C::recovery_save)&&predictions.read_only,"Empty simulation allowed writing predictions");
        check(!app.enabled(C::recovery_export_tle),"Unverified simulation allowed TLE export");
        check(app.control(discard).visible==(tab==C::recovery_show_predictions)&&!app.enabled(C::recovery_discard),
              "Unexpected prediction discard control");
        if(tab==C::recovery_show_predictions)
            check(app.control(save).label=="Save predictions"&&app.control_layout(save,880,636).frame.w>=150,
                  "Prediction save action is mislabeled or clipped at minimum size");
        if(tab==C::recovery_show_tle)
            check(app.control(export_tle).label=="Save TLE"&&app.control_layout(export_tle,880,636).frame.w>=140,
                  "TLE export action is mislabeled or clipped at minimum size");
        for(const auto size:{app.window_sizing(),WindowSizing{ui::legacy_min_width,ui::legacy_min_height},WindowSizing{1920,1080}})
            check_layout(app,size.width,size.height);
    }
    app.select(F::recovery_source,"discover_sim");
    for(const auto tab:{C::recovery_overview,C::recovery_show_survey,C::recovery_show_evidence,
                        C::recovery_show_predictions,C::recovery_show_tle}) {
        app.activate(tab);
        check(app.control(map).visible==(tab==C::recovery_overview)&&app.control(rows).visible==(tab==C::recovery_overview)&&
              app.control(save).visible==(tab==C::recovery_show_predictions)&&
              app.control(export_tle).visible==(tab==C::recovery_show_tle)&&
              app.control(plot).visible==(tab==C::recovery_show_survey),"Discovery showed catalog controls");
        for(const auto size:{WindowSizing{ui::legacy_min_width,ui::legacy_min_height},WindowSizing{1920,1080}})
            check_layout(app,size.width,size.height);
    }
    app.select(F::recovery_source,"simulation");
    app.select(F::recovery_projection,"globe");
    const auto scene=app.bitmap(map);
    bool pixels=false;
    scene.source.paint(full_bitmap_request(300,210),[&](unsigned,unsigned,PixelBlock block){
        pixels|=block.pixels&&block.width&&block.height;
    });
    check(pixels&&scene.pannable,"No rotatable recovery prediction map");
    const auto before=app.field(F::recovery_targets).records;
    const auto first=std::ranges::find_if(before,[](const auto& r){return r.enabled;});
    check(first!=before.end(),"No eligible recovery targets");
    app.select(rows,first->id);
    check(app.field(F::recovery_targets).records!=before,"Clicking the target list was ineffective");
    if(!app.enabled(C::recovery_start))app.select(rows,first->id);
    until(app,[&]{return app.control(start).visible&&app.control(start).enabled;},"Recovery was unavailable after handoff");
    app.activate(start);
    app.activate(C::recovery_show_survey);
    check(app.control(start).label.starts_with("Stop")&&app.control(start).visible&&app.control(start).enabled,"Unable to stop search");
    app.toggle(developer,false);
    check(app.page()==P::screensaver&&hidden()&&!app.enabled(C::recovery_start)&&!app.control(rows).visible,
          "Hiding developer controls left recovery active");
    app.activate(start);app.toggle(F::recovery_probe,true);
    app.toggle(developer,true);app.select(selector,"recovery");app.tick();
    check(app.control(rows).visible&&!app.field(F::recovery_probe).checked&&!app.control(start).label.starts_with("Stop"),
          "Delayed callback rearmed or resumed recovery");
    app.select(selector,"screensaver");
    until(app,[&]{return app.idle_view();},"Recovery retained the station");
    check(!streams&&!discoveries&&!enumerations,"Simulated operation used a station device");
    app.close();until(app,[&]{return app.finished();},"Recovery shutdown stalled");
}
void local_cq() {
    Application app({},fixture());
    app.select(F::fast_mode,"legacy");
    app.select_page(P::legacy_templates);
    app.edit(F::legacy_callsign,"ab3pi");
    app.edit(F::legacy_template_grid,"em10");
    app.edit(F::legacy_template_other,"k4yyl");
    app.toggle(F::developer_mode,true);
    app.select(F::fast_mode,"recovery");app.start();app.tick();
    check(app.field(F::recovery_cq).text=="CQ AB3PI EM10"&&app.field(F::recovery_probe).enabled,
          "Legacy Templates CQ did not reach Recovery");
    app.edit(F::recovery_cq,"CQ BAD RX00");
    check(app.field(F::recovery_cq).text=="CQ AB3PI EM10","Probe text must be generated locally");
    app.close();until(app,[&]{return app.finished();},"Template test shutdown stalled");
}
void simulation_only() {
    Application app({.simulation_only=true},fixture());
    app.toggle(F::developer_mode,true);
    app.select(F::fast_mode,"recovery");app.start();app.tick();
    app.select(F::recovery_source,"radio");
    check(app.page()==P::recovery&&app.field(F::recovery_source).selected=="simulation",
          "Simulation-only launch accepted radio recovery");
    const auto& map=find([](const auto& c){return c.page==P::recovery&&c.bitmap==ui::Bitmap::legacy_sat_map;});
    app.bitmap_pointer(map,400,200,800,400,true,app.bitmap(map).revision,false,false,true);
    app.select(F::fast_mode,"tunnel");
    check(app.page()==P::tunnel_satellite&&std::abs(std::stod(app.field(F::tunnel_latitude).text))<1&&
          std::abs(std::stod(app.field(F::tunnel_longitude).text))<1,
          "Station placed on the Recovery map did not reach Tunnel");
    app.close();until(app,[&]{return app.finished();},"Simulation-only shutdown stalled");
    check(!streams&&!discoveries,"Simulation-only operation accessed hardware");
}
}
int main() {
    try {
        developer_route();
        local_cq();
        simulation_only();
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
