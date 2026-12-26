#include "gui/application.hpp"
#include "gui/tunnel/session.hpp"
#include "gui/tunnel/screen.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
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
void layout(Application& app) {
    for(const auto page:{P::tunnel_satellite,P::tunnel_live}) {
        app.select_page(page);
        check(app.page()==page,"Page navigation");
        for(const auto w:{1194,1920}) {
            const int h=w==1194?960:1080;
            std::vector<std::pair<ui::Rect,std::string>> cells;
            for(const auto& c:ui::console_screen())if(c.page==page&&!c.persistent&&app.control(c).visible) {
                const auto box=app.control_layout(c,w,h);
                auto item=box.frame;
                if(box.has_label){item.h+=item.y-box.label.y;item.y=box.label.y;}
                check(item.x>=0&&item.y>=0&&item.x+item.w<=w&&item.y+item.h<=h&&item.w>0&&item.h>0,
                      std::string("Outside window · ")+c.label);
                for(const auto& [other,name]:cells)
                    check(other.x+other.w<=item.x||other.y+other.h<=item.y||
                        item.x+item.w<=other.x||item.y+item.h<=other.y,"Overlap · "+name+" / "+c.label);
                cells.emplace_back(item,c.label);
            }
            check(cells.size()>=12,"Missing Tunnel controls");
        }
    }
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
    Bytes source(tunnel::source_cell_size(1)*4+1,0x35);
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
void pass_planning() {
    using namespace tunnel_ui;
    Settings s;s.sweep_policy=SweepPolicy::automatic;
    const std::array<satellite::Pass,3> passes{{{0,240,120,10},{600,987,825,24},{1500,2070,1785,75}}};
    const auto page=train_for(s,100,16,false);
    const auto plan=complete_window(passes,3,0,page);
    check(page.page&&page.sweeps==1&&page.stripes==80&&plan.repetitions==1&&plan.open>=1500&&
          plan.close<=2070&&std::abs(plan.close-plan.open-534.4)<.01,"100x page did not find first complete pass");
    check(!complete_window(passes,1670,0,page).repetitions,"Partial 100x page escaped admission");
    const auto shorter=complete_window(passes,1630,0,page);
    check(shorter.page_exchanges==65&&shorter.repetitions==1,"Short pass did not keep all affordable protection");
    tunnel::Mission mission;mission.station({30.5052,-97.8203,240});
    for(const auto* id:{"iss-vhf","sonate-2"}) {
        const auto epoch=mission.orbit(tunnel::relay(id)->norad)->epoch_utc();
        std::size_t opportunities=0;
        double longest=0;
        for(unsigned day=0;day<7;++day) {
            const auto start=epoch+day*86400.;
            const auto forecast=mission.forecast(id,start,5,86400);
            for(const auto& p:forecast.passes) {
                longest=std::max(longest,p.end_utc-p.start_utc);
                const auto fit=complete_window(std::span(&p,1),start+3,0,page);
                if(!fit.repetitions)continue;
                check(fit.page_exchanges>=60&&fit.page_exchanges<=80&&fit.close<=p.end_utc&&
                      fit.close-fit.open+.001>=fit.page_exchanges*page.exchange,"Invalid real pass page admission");
                ++opportunities;
            }
        }
        std::cout<<id<<" built-in week · "<<opportunities<<" 100x windows · longest "<<longest<<" s\n";
        check(opportunities>0,"100x unavailable across the entire reference week");
    }
    const auto compact=train_for(s,50,8,false);
    check(complete_window(passes,3,0,compact).repetitions==1&&
          complete_window(passes,1051,0,compact).repetitions==2,"50x did not adapt protection to pass length");
    check(!train_for(s,100,17,false).page&&!train_for(s,100,8,true).page,"Auto lost source content");
    const auto fast=train_for(s,1,384*22,false);
    check(!fast.page&&fast.sweeps==1&&fast.stripes==88&&fast.seconds(1)<600,"1x throughput or fit regression");
    s.keys.signing=fast::AmateurKey::generate();
    check(!train_for(s,100,1,false).page&&train_for(s,1,184,true).stripes==4&&
          train_for(s,1,185,true).stripes==8,"Signature dropped or misbudgeted");
}
void run(bool all) {
    pass_planning();
    interrupted_send();
    const satellite::Pass pass{100,700,400,90};
    const auto plan=tunnel_ui::window(pass,0,25,60);
    check(plan.open==325&&plan.close==475&&plan.repetitions==2,"Pass did not center whole sweeps");
    check(!tunnel_ui::window(pass,641,0,60).repetitions&&
          tunnel_ui::window(pass,640,0,60).repetitions==1,"Late train admission");
    Application app({.simulation_only=true});
    app.start();app.select(F::fast_mode,"tunnel");app.tick();
    check(app.page()==P::tunnel_satellite&&!app.page_visible(P::console)&&!app.page_visible(P::tunnel_live),
          "Tunnel navigation");
    check(!app.enabled(C::tunnel_suite_all)&&!app.enabled(C::tunnel_listen),"Hidden command enabled");
    check(app.field(F::tunnel_channel).text=="0"&&app.field(F::tunnel_power).selected=="100"&&
          app.field(F::tunnel_divider).selected=="5"&&app.field(F::tunnel_gain).selected=="0"&&
          app.field(F::tunnel_margin).selected=="13"&&app.field(F::tunnel_spread).selected=="hf"&&
          app.field(F::tunnel_rate).text.find("240 Hz")!=std::string::npos,"Bad defaults");
    app.select(F::tunnel_source,"live");
    check(app.field(F::tunnel_source).selected=="simulation","Simulation claimed radio");
    app.select(F::tunnel_target,"ao-129");
    check(app.field(F::tunnel_target).selected=="auto","Unsupported relay was scheduled");
    app.toggle(F::developer_mode,true);layout(app);
    check(app.field(F::tunnel_monitor_echo).checked,"Developer echo did not follow page");
    if(all) {
        app.activate(C::tunnel_suite_all);wait(app,true);
        std::cout<<app.field(F::tunnel_suite_results).text<<'\n';
        check(app.field(F::tunnel_status).text.starts_with("Tests complete"),app.field(F::tunnel_status).text);
    }
    app.select_page(P::tunnel_satellite);
    check(!app.field(F::tunnel_monitor_echo).checked,"Developer echo leaked");
    app.edit(F::tunnel_message,"CQ TEST");
    app.edit(F::tunnel_channel,"a1");
    check(!app.enabled(C::tunnel_transmit),"Mixed channel accepted");
    const auto& controls=ui::console_screen();
    const auto combo=std::ranges::find(controls,F::tunnel_channel,&ui::Control::field);
    check(combo!=controls.end(),"Missing editable channel");
    app.preset(*combo,"3");
    check(app.field(F::tunnel_channel).text=="3","Numeric channel preset");
    app.preset(*combo,"suggest");
    check(app.field(F::tunnel_channel).text.size()==5&&app.field(F::tunnel_channel).text[0]!='0'&&
          app.enabled(C::tunnel_transmit),"Suggest failed");
    app.select(F::tunnel_target,"iss-vhf");
    check(app.field(F::tunnel_pass_use).selected=="auto","Missing interleaved default");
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
    app.activate(C::tunnel_transmit);wait(app);
    const auto& inbox=app.field(F::tunnel_received).records;
    check(inbox.size()==1&&inbox.front().cells.at(1).text=="CQ TEST","Text round trip · "+app.field(F::tunnel_status).text);
    check(app.field(F::tunnel_status).text.find("24 exchanges")!=std::string::npos,"Default page did not send three sweeps");
    check(inbox.front().cells.at(0).text.find("PUBLIC · UNSIGNED")!=std::string::npos,"Unsigned public page not flagged");
    app.select(F::tunnel_pass_use,"page");
    app.edit(F::tunnel_message,"This exceeds sixteen bytes.");
    check(!app.enabled(C::tunnel_transmit),"Oversized page enabled");
    app.edit(F::tunnel_message,"CQ TEST");
    app.select(F::tunnel_pass_use,"0");
    app.select(F::tunnel_downlink_loss,"110");
    app.select(F::tunnel_spread,"none");
    app.select(F::tunnel_received,inbox.front().id);
    check(!app.enabled(C::tunnel_save),"Unsigned save enabled");
    app.activate(C::tunnel_clear_received);app.activate(C::tunnel_transmit_noise);wait(app);
    check(inbox.empty()&&app.field(F::tunnel_files).records.empty(),"Noise produced content");
    Temp temp;
    auto key=temp.dir/"sender.key",file=temp.dir/"source",output=temp.dir/"copy";
    fast::AmateurKey::generate().save_pair(key);
    app.complete_service({request(app,C::tunnel_open_key),false,key.string()});
    wait(app);
    check(app.field(F::tunnel_key).selected!="public","Key load · "+app.field(F::tunnel_status).text);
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
    try {run(argc==2&&std::string_view(argv[1])=="--all");}
    catch(const std::exception& e){std::cerr<<"Tunnel GUI · "<<e.what()<<'\n';return 1;}
}
