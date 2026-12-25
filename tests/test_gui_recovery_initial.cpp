#include "../src/gui/recovery/initial.hpp"
#include "../src/gui/recovery/cold_track.hpp"
#include "../src/gui/recovery/plan.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/passes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace datapump::gui::recovery_ui;
using namespace datapump::satellite;
void require(bool b,const char* why) {if(!b)throw std::runtime_error(why);}
void rejection_test() {
    using Hit=datapump::legacy::Ft4Evidence;
    const auto modes=catalog();
    const auto target=std::ranges::find(modes,44881,&Mode::norad)-modes.begin();
    const auto ref=ft_center(target);
    const auto tle=builtin_elements().at(44881);
    Orbit truth(tle.line1,tle.line2);
    Site site{30.503322,-97.801092,275};
    ColdTrack track(target,site),stationary(target,site),partial(target,site);
    auto passes=predict_passes(truth,site,1798070400.,3.*86400.,{},5.);
    std::erase_if(passes,[](const auto& p){return p.peak_elevation_deg<12.;});
    require(passes.size()>=6,"test needs several visible passes");
    auto feed=[&](ColdTrack& bank,int i,bool testing,double error,bool checked,bool fixed) {
        for(int k=-4;k<=4;++k) {
            const double t=passes[i].peak_utc+k*15.;
            const auto pos=truth.at(t,site);
            const double f=fixed?ref:ref*(1.-pos->range_rate_km_s/299792.458)+error;
            Hit sample{t,f,0.,87,1,checked?"CQ K1ABC FN42":""};
            // Duplicate decoder reports cannot supply independent slots.
            const Hit repeated[]{sample,sample};
            bank.observe(repeated,testing);
        }
        bank.advance(passes[i].peak_utc+1300.);
    };
    for(int i=0;i<6;++i) {
        feed(stationary,i,false,0,true,true);
        feed(partial,i,false,0,false,false);
    }
    require(!stationary.progress().passes&&!partial.progress().passes,
            "stationary terrestrial decodes or unchecked fragments trained a fit");
    int i=0;
    while(!track.best()&&i<5) {feed(track,i,false,20,true,false);++i;}
    require(track.best()&&!track.progress().checked&&track.progress().measurements==9u*i,
            "training reused slots as validation");
    auto wrong=track,off_dial=track,expired=track;
    feed(wrong,i,true,900,true,false);
    require(!wrong.progress().checked&&wrong.progress().rejected==1,"late frequency change accepted");
    feed(off_dial,i,false,20,true,false);
    require(!off_dial.progress().checked&&off_dial.progress().rejected==1,"off-forecast arc counted as success");
    expired.advance(expired.progress().frozen_utc+86401.);
    require(!expired.best()&&!expired.progress().next,"expired candidate retained");
    feed(track,i,true,20,true,false);
    require(track.progress().checked==1&&track.progress().checks==9,"later independent readings not counted");
}
void orbit_test(int id,double ref) {
    const auto tle=builtin_elements().at(id);
    Orbit truth(tle.line1,tle.line2);
    Site site{30.503322,-97.801092,275};
    auto passes=predict_passes(truth,site,1798070400.,3.*86400.,{},5.);
    std::erase_if(passes,[](const auto& p){return p.peak_elevation_deg<12.;});
    require(passes.size()>=7,"insufficient arcs in test fixture");
    std::vector<Arc> arcs;
    for(int i=0;i<5;++i) {
        auto& arc=arcs.emplace_back();
        for(int k=-4;k<=4;++k) {
            const double t=passes[i].peak_utc+k*15;
            auto position=truth.at(t,site);
            arc.push_back({t,ref*(1-position->range_rate_km_s/299792.458)+65+std::sin(t)*2.});
        }
    }
    require(fit_initial(id,site,ref,std::span(arcs).first(3)).empty(),"fit without enough passes");
    const auto result=fit_initial(id,site,ref,arcs);
    std::cout<<id<<" candidates "<<result.size()<<std::endl;
    require(!result.empty(),"no blind solution");
    const auto& fit=result.front();
    double worst=0;
    for(int i=5;i<=6;++i)for(int k=-3;k<=3;++k) {
        const auto t=passes[i].peak_utc+k*15.;
        auto p=fit.orbit.at(t,site);
        require(p&&p->elevation_deg>0,"forecast outside footprint");
        worst=std::max(worst,std::abs(ref*(truth.at(t,site)->range_rate_km_s-p->range_rate_km_s)/299792.458+
                                    fit.bias_hz-65));
    }
    std::cout<<"RMS "<<fit.rms_hz<<" Hz, bias "<<fit.bias_hz<<" Hz, period "<<fit.orbit.period_seconds()
             <<" s, later peak error "<<worst<<" Hz\n";
    require(worst<400.,"unusable future RF prediction");
    auto changed=arcs;
    for(auto& p:changed.back())p.hz+=1800.;
    require(fit_initial(id,site,ref,changed).empty(),"retuned last arc accepted");
    changed.front().front().utc=NAN;
    require(fit_initial(id,site,ref,changed).empty(),"invalid epoch");
    std::stop_source stop;stop.request_stop();
    require(fit_initial(id,site,ref,arcs,stop.get_token()).empty(),"cancelled solve");
}
}
int main() try {
    rejection_test();
    for(auto id:{44881,43803,44909})orbit_test(id,id==44909?435612000.:145870000.);
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
