#include "../src/gui/recovery/run.hpp"
#include "datapump/satellite/illumination.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace datapump::satellite {
std::map<int,Elements> builtin_elements() {
    throw std::logic_error("Solar experiment consulted published elements");
}
}
namespace {
using namespace datapump;
using namespace gui::recovery_ui;
constexpr double start=1798070400.,day=86400.;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
double peak_error(const ColdChannel& channel,const satellite::Pass& pass) {
    double peak=-90.,offset=1e6;
    for(int i=-1200;i<=1200;++i) {
        const auto p=channel.truth(pass.peak_utc+i*.25);
        if(p&&p->elevation_deg>peak) {peak=p->elevation_deg;offset=i*.25;}
    }
    return peak>0.?std::abs(offset):1e6;
}
void trial(Scenario scenario,double watts,Antenna antenna,bool maintain) {
    Settings s;
    const auto modes=satellite::catalog();
    for(unsigned i=0;i<modes.size();++i)if(modes[i].norad==7530)s.targets.push_back(i);
    check(s.targets.size()==2,"AO-7 modes missing");
    s.sky.site={30.503322,-97.801092,275};
    s.scenario=scenario;s.watts=watts;s.antenna=antenna;s.maintain=maintain;
    Budget unused;
    std::stop_source stop;
    ColdProgress result;
    std::optional<satellite::Orbit> candidate;
    bool witnessed=false;
    unsigned first=s.targets.front(),second=s.targets.back();
    std::cout<<modes[first].name<<" + "<<modes[second].name<<" · "<<watts<<" W · scenario "<<int(scenario)
             <<" · antenna "<<int(antenna)<<" · maintain "<<maintain<<std::endl;
    run(s,{},unused,stop.get_token(),[&](const Report& r) {
        const auto& a=r.rows.front();
        const auto& b=r.rows.back();
        const auto& p=r.cold.at(first);
        const double days=(r.simulated_utc-start)/day;
        check(!r.learned&&p.frozen_utc==r.cold.at(second).frozen_utc,"separate or shared-file predictions");
        if(!p.frozen_utc)check(r.recovered.empty(),"leaked channel orbit");
        if(p.last_slot_utc!=result.last_slot_utc||p.frozen_utc!=result.frozen_utc||
           (a.visits+b.visits)%5760==0)
            std::cout<<"d "<<days<<" A/B decoded "<<a.decodes<<"/"<<b.decodes<<" fragments "<<a.partials<<"/"<<b.partials
                     <<" arcs "<<p.passes<<" readings "<<p.measurements<<" trained "<<p.training<<" mask "<<p.training_mask
                     <<" RMS "<<p.training_rms<<" checked "<<p.checked<<" gap "<<p.longest_gap/day
                     <<" d retired "<<p.rejected<<" updates "<<p.updates<<std::endl;
        if(p.frozen_utc&&p.frozen_utc!=result.frozen_utc) {
            if(!maintain)check(!p.checked,"checked on training");
            candidate=r.recovered.at(7530);
        }
        if(p.checked&&p.longest_gap>=3*day) {
            check(candidate&&candidate->same_propagator(r.recovered.at(7530)),"holdout overwritten");
            if(!witnessed||p.updates!=result.updates)std::cout<<r.progress<<std::endl;
            witnessed=true;
            if(maintain&&p.updates&&p.training_mask==3)stop.request_stop();
        }
        result=p;
        if(days>=42.)stop.request_stop();
    });
    check(witnessed&&result.checked&&result.training>=4&&result.checks>=2&&result.worst_hz<=350.,
          "no independent reacquisition after several silent days");
    check(result.training_mask==3,"both modes did not contribute");
    check(!maintain||result.updates,"no improvement was accepted");
    // Only after the receiver stops, consult the withheld trajectory.
    ColdChannel ca(first,s.sky.site,scenario,antenna,watts,1),cb(second,s.sky.site,scenario,antenna,watts,1);
    auto passes=satellite::predict_passes(*candidate,s.sky.site,result.checked_slot_utc-3600.,7200.,{},3.);
    double delta=1e6;
    for(const auto& pass:passes)if(pass.start_utc<=result.checked_slot_utc&&pass.end_utc>=result.checked_slot_utc)
        delta=peak_error(ca,pass);
    const auto next=satellite::predict_passes(*candidate,s.sky.site,result.verified_utc,day,{},3.);
    check(!next.empty(),"no future pass");
    const double future=peak_error(cb,next.front());
    std::cout<<"Verified day "<<(result.verified_utc-start)/day<<" after "<<result.longest_gap/day
             <<" d silence, worst "<<result.worst_hz<<" Hz, held peak "<<delta<<" s, next peak "<<future<<" s"<<std::endl;
    check(delta<=120.&&future<=120.,"inaccurate held or future pass");
    unsigned lit_a=0,lit_b=0,dark=0;
    for(double t=start;t<start+42*day;t+=180) {
        const auto pos=ca.truth(t),other=cb.truth(t);
        check(pos&&other&&std::abs(pos->range_km-other->range_km)<.001,"two spacecraft simulated");
        const bool a=ca.powered(t),b=cb.powered(t);
        check(!a||!b,"A+B active together");
        if(satellite::sunlight_fraction(*pos,t)<.01) {
            check(!a&&!b,"eclipse operation");++dark;
        }
        lit_a+=a;lit_b+=b;
    }
    std::cout<<"3 min samples A "<<lit_a<<" B "<<lit_b<<" dark "<<dark<<std::endl;
    check(lit_a&&lit_b&&dark,"missing mode or eclipse in stress run");
}
}
int main(int argc,char** argv) try {
    const int which=argc>1?std::stoi(argv[1]):0;
    trial(which==1?Scenario::solar_gaps:which==2?Scenario::solar_random:Scenario::solar,
          argc>2?std::stod(argv[2]):150.,argc>3?Antenna(std::stoi(argv[3])):Antenna::omni,argc>4);
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
