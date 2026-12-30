#include "application.hpp"
#include "matrix/ic7100_hardware.hpp"
#include <atomic>
#include "datapump/virtual_radio/station.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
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
void select_legacy(Application& app) {
    app.select(F::fast_mode,"legacy");
    app.select(F::legacy_profile,"ft8");
    app.edit(F::transceiver_rf_shift,"14074000");
    app.select(F::transceiver_mode,"USB");
}
int exercise(Launch launch) {
    std::atomic_uint physical_opens=0;
    matrix_ui::SatelliteHardware hardware;
    hardware.discover=[&](std::string_view,std::string_view) {
        if(vr::active())return matrix_ui::virtual_ic7100_usb();
        ++physical_opens;
        return matrix_ui::Ic7100Usb{};
    };
    Application app(launch,hardware);
    select_legacy(app);
    if(vr::guest()) {
        check(app.field(F::transceiver_radio).selected=="virtual-guest","Child is not a virtual guest");
        check(!offered(app,F::transceiver_radio,"usb"),"Guest can select a physical device");
        app.select(F::transceiver_radio,"manual");
        check(vr::guest(),"Guest switched to Manual");
        check(!app.field(F::transceiver_time_acceleration).enabled,"Child can alter the shared timeline");
        check(!offered(app,F::fast_mode,"virtual-recording"),"Guest can enter the recorder");
        app.start();
        pump(app,[&]{return app.closing();},10s);
        return 0;
    }
    check(!app.field(F::transceiver_time_acceleration).visible,"Manual shows virtual controls");
    check(!offered(app,F::transceiver_radio,"virtual-guest"),"Guest without host");
    app.select(F::transceiver_radio,"virtual-host");
    check(vr::active(),"Virtual endpoint must own the station before test startup");
    app.start();
    pump(app,[&]{return vr::active()&&app.field(F::transceiver_device).selected==vr::device_id;});
    check(app.field(F::transceiver_radio).selected=="virtual-host","Virtual host selection");
    check(app.field(F::transceiver_time_acceleration).selected=="1"&&
        app.field(F::transceiver_added_noise).selected=="-60","Unexpected initial settings");
    check(app.field(F::transceiver_time_acceleration).options.size()==5&&
        app.field(F::transceiver_added_noise).options.size()==10,"Virtual settings missing");
    for(auto& c:ui::console_screen())if(c.field==F::transceiver_time_acceleration||c.field==F::transceiver_added_noise) {
        check(app.control(c).visible,"Virtual controls hidden");
        for(int w:{ui::legacy_min_width,ui::default_width,1920}) {
            const auto rect=app.control_layout(c,w,900).frame;
            check(rect.w>40&&rect.x>=0&&rect.x+rect.w<=w,"Virtual control outside transceiver row");
        }
    }
    app.select(F::transceiver_time_acceleration,"6");
    pump(app,[&] {
        return app.field(F::legacy_transcript).text.find("K1ABC")!=std::string::npos||
               app.field(F::legacy_labels).text.find("K1ABC")!=std::string::npos;
    },15s);
    app.select(F::transceiver_added_noise,"3");
    app.select(F::transceiver_time_acceleration,"2");
    pump(app,[]{return vr::speed()==2&&vr::noise_db()==3;});
    app.select(F::transceiver_radio,"virtual-guest");
    check(vr::guests()==1,"No guest was launched");
    const double before=vr::utc_now();
    pump(app,[&]{return vr::utc_now()>before+.65;});
    check(vr::guests()==1&&!vr::guest(),"Guest did not stay connected or host was replaced");
    app.select(F::transceiver_radio,"virtual-guest");
    check(vr::guests()==2,"Second guest did not connect");
    app.select(F::transceiver_time_acceleration,"1");
    pump(app,[]{return vr::speed()==1;});
    const double restored=vr::utc_now();
    pump(app,[&]{return vr::utc_now()>restored+.2;});
    check(vr::guests()==2,"Shared clock reset disconnected a guest");
    app.select(F::fast_mode,"virtual-recording");
    check(app.page()==ui::Page::virtual_recording,"Recorder selection did not open its own page");
    check(!app.field(F::virtual_recording_consent).enabled,"Virtual receiver can record");
    for(const auto& c:ui::virtual_recording_screen())
        check(app.control(c).visible&&app.control_layout(c,1280,900).frame.w>0,"Recorder control is missing");
    app.toggle(F::virtual_recording_consent,true);
    check(!app.field(F::virtual_recording_consent).checked,"Ineligible recording consent persisted");
    app.select(F::transceiver_radio,"manual");
    pump(app,[]{return !vr::active();});
    check(vr::guests()==0,"Guest survived host departure");
    check(!app.field(F::transceiver_added_noise).visible,"Virtual noise field remained on Manual");
    app.select(F::transceiver_radio,"usb");
    pump(app,[&] {return app.field(F::virtual_recording_consent).enabled;});
    check(!app.field(F::virtual_recording_consent).checked&&physical_opens==0,
          "Selecting the recorder started physical work without consent");
    app.edit(F::virtual_recording_csv,"invalid");
    app.toggle(F::virtual_recording_consent,true);
    check(!app.field(F::virtual_recording_consent).checked&&physical_opens==0,
          "Invalid CSV reached the physical device");
    app.select(F::fast_mode,"screensaver");
    check(!app.page_visible(ui::Page::virtual_recording),"Recorder page leaked to another modem");
    app.close();
    pump(app,[&]{return app.finished();});
    return 0;
}
}
int main(int argc,char** argv) {
    return gui_main(argc,argv,"virtual-test",exercise);
}
