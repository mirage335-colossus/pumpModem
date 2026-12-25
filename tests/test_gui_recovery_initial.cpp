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
    auto passes=predict_passes(truth,site,1798070400.,6.*86400.,{},5.);
    std::erase_if(passes,[](const auto& p){return p.peak_elevation_deg<12.;});
    require(passes.size()>=10,"test needs several visible passes");
    auto feed=[&](ColdTrack& bank,int i,bool testing,double error,bool checked,bool fixed) {
        for(int k=-4;k<=4;++k) {
            const double t=passes[i].peak_utc+k*15.;
            const auto pos=truth.at(t,site);
            const double f=fixed?ref:ref*(1.-pos->range_rate_km_s/299792.458)+error;
            Hit sample{t,f,0.,87,1,checked?"CQ K1ABC FN42":""};
            // Duplicate decoder reports cannot supply independent slots.
            const Hit repeated[]{sample,sample};
            bank.observe(target,repeated,testing);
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
    require(expired.best()&&expired.progress().aged&&!expired.progress().checked,"silence refreshed a fit");
    expired.advance(expired.progress().frozen_utc+28*86400.+1);
    require(!expired.best()&&!expired.progress().next,"expired candidate retained");
    feed(track,i,true,20,true,false);
    require(track.progress().checked==1&&track.progress().checks==9,"later independent readings not counted");
    const auto first_check=track.progress().verified_utc;
    auto confused=track;
    feed(confused,i+1,true,900,true,false);
    feed(confused,i+1,true,900,true,false); // repeated observation of the same arc
    require(confused.best()&&confused.progress().conflicts==1&&
            confused.progress().verified_utc==first_check,"one foreign pass erased or refreshed an orbit");
    auto persistent=confused;
    feed(confused,i+2,true,20,true,false);
    require(confused.progress().checked==2&&!confused.progress().conflicts,
            "valid later pass failed to clear a path conflict");
    feed(persistent,i+2,true,900,true,false);
    require(!persistent.best()&&!persistent.progress().checked&&persistent.progress().rejected==1&&
            !persistent.aim(target,passes[i+3].peak_utc),
            "repeated independent contradictions failed to retire an orbit");
    auto stale=persistent;
    stale.advance(first_check+28*86400.+1.);
    require(!stale.best()&&stale.summary(target,first_check+28*86400.+1.).find("Previous orbit")==std::string::npos,
            "Dormant prediction outlived its original expiry");
    feed(persistent,i+3,false,20,true,false);
    require(persistent.best()&&persistent.best()->orbit.same_propagator(track.best()->orbit)&&
            !persistent.progress().checked&&persistent.progress().frozen_utc==first_check&&
            persistent.progress().verified_utc==0&&persistent.progress().restored==1,
            "Blind reacquisition lost the dormant fit or credited itself as a forecast");
    feed(persistent,i+3,true,20,true,false);
    require(!persistent.progress().checked,"Reused a blind arc to validate the restored orbit");
    feed(persistent,i+4,true,20,true,false);
    require(persistent.progress().checked==1&&persistent.best()->orbit.same_propagator(track.best()->orbit),
            "Valid forecast failed after two unrelated same-call passes");
    feed(track,i+1,false,20,true,false);
    require(track.best()&&track.progress().checked==1&&track.progress().verified_utc==first_check,
            "matching blind sweep refreshed or discarded a verified forecast");
}
void sparse_modes_test() {
    using Hit=datapump::legacy::Ft4Evidence;
    constexpr double start=1798070400.,day=86400.,light=299792.458;
    const auto modes=catalog();
    std::vector<unsigned> targets;
    for(unsigned i=0;i<modes.size();++i)if(modes[i].norad==7530)targets.push_back(i);
    require(targets.size()==2,"missing AO-7 mode");
    const BandsHz ref{ft_center(targets[0]),ft_center(targets[1])},bias{25.,-84.};
    const Site site{30.503322,-97.801092,275};
    const auto truth=Orbit::from_mean_elements(7530,start,102.1,25.,.0015,75.,210.,12.537);
    // One usable pass in each of seven isolated activation periods.
    auto arc=[&](unsigned d,unsigned b) {
        const auto passes=predict_passes(truth,site,start+d*day,day,{},5.);
        require(!passes.empty(),"no synthetic AO-7 pass");
        const auto peak=std::ranges::max_element(passes,{},&Pass::peak_elevation_deg)->peak_utc;
        Arc a;
        for(int i=-4;i<=4;++i) {
            const double t=peak+i*30.;
            const auto p=truth.at(t,site);
            require(p&&p->elevation_deg>0.,"synthetic observation below the horizon");
            a.push_back({t,ref[b]*(1.-p->range_rate_km_s/light)+bias[b]+.5*std::sin(t),b});
        }
        return a;
    };
    auto feed=[&](ColdTrack& bank,const Arc& a,bool forecast,double change=0.) {
        for(const auto& p:a) {
            Hit sample{p.utc,p.hz+change,0.,87,1,"CQ K1ABC FN42"};
            bank.observe(targets[p.band],{&sample,1},forecast);
        }
        bank.advance(a.back().utc+1201.);
    };
    ColdTrack track(targets[1],site);
    std::vector<Arc> arcs;
    for(unsigned d:{0u,3u,7u,11u}) {
        arcs.push_back(arc(d,1));
        feed(track,arcs.back(),false);
    }
    require(track.best()&&track.progress().training_mask==2,"sparse B-only orbit fit failed");
    const auto first_a=arc(15,0);
    track.advance(first_a.front().utc-60.);
    require(track.progress().aged&&!track.progress().checked&&!track.aim(targets[0],first_a[4].utc),
            "silent interval or missing mode treated as confirmation");
    feed(track,first_a,false);
    require(!track.progress().checked&&!track.progress().rejected&&track.best()&&
            track.progress().training_mask==3,"first A pass validated or contradicted the B fit");
    for(unsigned b=0;b<2;++b)
        require(std::abs(track.best()->bias_hz[b]-bias[b])<5.,"lost independent AO-7 frequency offset");
    arcs.push_back(first_a);
    // Give the switched sample a valid frequency for its own band.
    // The switch itself must disqualify the arc.
    auto& switched=arcs.back()[2];
    switched.band=1;
    switched.hz=ref[1]*(1.-truth.at(switched.utc,site)->range_rate_km_s/light)+bias[1];
    require(fit_initial(7530,site,ref,arcs).empty(),"mixed-mode arc accepted");
    arcs.back()=first_a;
    arcs.back().front().band=2;
    require(fit_initial(7530,site,ref,arcs).empty(),"unknown mode accepted");
    const auto frozen=track.best()->orbit;
    for(unsigned b:{1u,0u}) {
        const auto held=arc(b?20:24,b);
        const auto aim=track.aim(targets[b],held[4].utc);
        require(aim&&std::abs(*aim-held[4].hz)<30.,"later AO-7 receiver aim missed");
        if(b==1) {
            auto wrong=track;
            feed(wrong,held,true,750.);
            require(!wrong.progress().checked&&wrong.progress().rejected==1,
                    "unexpected B frequency step validated");
        }
        feed(track,held,true);
        require(track.best()&&frozen.same_propagator(track.best()->orbit),"held arc refit");
    }
    const auto& p=track.progress();
    require(p.checked==2&&p.checked_mask==3&&p.checks==18&&p.longest_gap>4*day,
            "missed independent multi-day checks across AO-7 modes");
    std::cout<<"AO-7 A+B, 24 d, "<<p.checks<<" withheld slots, worst "<<p.worst_hz<<" Hz\n";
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
                                    fit.bias_hz[0]-65));
    }
    std::cout<<"RMS "<<fit.rms_hz<<" Hz, bias "<<fit.bias_hz[0]<<" Hz, period "<<fit.orbit.period_seconds()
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
    sparse_modes_test();
    for(auto id:{44881,43803,44909})orbit_test(id,id==44909?435612000.:145870000.);
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
