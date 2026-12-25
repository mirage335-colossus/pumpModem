#include "../src/gui/recovery/cold_track.hpp"
#include "../src/gui/recovery/orbit_export.hpp"
#include "../src/gui/recovery/plan.hpp"
#include "datapump/satellite/catalog.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace datapump;
using namespace gui::recovery_ui;
using namespace satellite;
constexpr double start=1798070400.,day=86400.,light=299792.458;
constexpr Site site{30.503322,-97.801092,275};
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}

// Each mode is heard on its own day, sometimes days apart. The same
// catalog entries and decoded text are used even for unrelated orbits.
constexpr unsigned days[]{0,1,2,4,5,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23};
struct Experiment {
    std::array<unsigned,2> targets{};
    const Orbit primary=Orbit::from_mean_elements(7530,start,102.1,25.,.0015,75.,210.,12.537);
    const Orbit other=Orbit::from_mean_elements(7530,start,55.,155.,.008,18.,40.,14.49);
    Experiment() {
        unsigned n=0;
        const auto modes=catalog();
        for(unsigned i=0;i<modes.size();++i)if(modes[i].norad==7530)targets.at(n++)=i;
        check(n==2,"AO-7 mode pair missing");
    }
    double pass(Acquisition& a,unsigned i,bool distinct,bool mixed,bool brief=false,double retune=0.) const {
        const auto b=i%2,target=targets[b];
        const auto& truth=distinct&&b?other:primary;
        const auto arc=predict_passes(truth,site,start+days[i]*day+1800.,day-3600.,{},8.);
        check(!arc.empty(),"no visible test pass");
        const double peak=std::ranges::max_element(arc,{},&Pass::peak_elevation_deg)->peak_utc;
        const auto& mode=catalog()[target];
        const double ref=ft_center(target);
        // On B a nearby fixed uplink reverses the RF slope. A remains
        // compensated. Each transponder has its own oscillator offset.
        const double slope=mixed&&b ? ref-(mode.uplink_hz-(ref-mode.downlink_hz)) : ref;
        const double bias=(b?-84.:25.)+retune;
        const int count=brief?2:9;
        for(int k=0;k<count;++k) {
            const double t=peak+(k-(count-1)*.5)*30.;
            const auto p=truth.at(t,site);
            check(p&&p->elevation_deg>0.,"hidden observation below horizon");
            a.advance(t);
            const auto forecast=a.aim(target,t);
            const double hz=ref-slope*p->range_rate_km_s/light+bias+.5*std::sin(t);
            const legacy::Ft4Evidence hit{t,hz,0.,87,1,"CQ K1ABC FN42"};
            // A discovery from a blind sweep cannot validate steering.
            a.observe(target,{&hit,1},forecast&&std::abs(*forecast-hz)<=950.);
        }
        const auto now=peak+1400.;
        a.advance(now);
        return now;
    }
    void trial(bool distinct,bool mixed) const {
        Acquisition a(targets[1],site);
        const auto expected=distinct?Relation::different:Relation::compatible;
        double now=0;
        unsigned n=0;
        for(;n<20;++n) {
            now=pass(a,n,distinct,mixed);
            if(n<11)check(a.relation()==Relation::uncertain,"classification before reciprocal holdouts");
            if(n==7&&distinct) {
                // Short arcs can be real decodes, yet two points per
                // pass do not establish independent Doppler trajectories.
                auto weak=a;
                for(unsigned j=8;j<14;++j)pass(weak,j,true,false,true);
                check(weak.relation()==Relation::uncertain,"short arcs decided orbit association");
                check(a.summary(targets[0],now).find("orbit association unresolved")!=std::string::npos,
                      "unresolved association missing in Predictions");
            }
            check(a.relation()==Relation::uncertain||a.relation()==expected,"wrong orbit association");
            if(n>=15&&a.relation()==expected)break;
        }
        std::cout<<"Separate orbits "<<distinct<<", mixed uplinks "<<mixed<<'\n';
        for(unsigned t:targets)std::cout<<a.summary(t,now)<<std::endl;
        check(a.relation()==expected,"no expected association after independent validation");
        std::vector<CheckedOrbit> tracks;
        append_checked(tracks,a,targets);
        const auto choices=export_choices({},tracks,true,now);
        check(choices.size()==(distinct?2:1),"TLE export lost separate fits or duplicated shared AO-7");
        if(distinct)
            check(choices[0].separate&&choices[1].separate&&choices[0].suggested_number!=choices[1].suggested_number,
                  "Two unrelated orbital predictions would overwrite each other");
        check(export_choices({},tracks,true,now+29*day).empty(),"Expired AO-7 orbit offered for export");
        for(unsigned t:targets) {
            const auto* track=a.independent(t);
            check(track&&track->best()&&track->progress().checked>=2,"missing independent checks");
            check(a.summary(t,now).find(distinct?"different orbits supported":"consistent with one orbit")
                  !=std::string::npos,"association missing in Predictions");
            check(a.summary(t,now).find("Across fits")!=std::string::npos,
                  "Confused current fit checks with cross-mode evidence");
        }
        auto stale=a;
        stale.advance(now+29*day);
        check(stale.relation()==Relation::uncertain,"Stale evidence retained a decisive orbit association");
        if(!distinct&&!mixed) {
            // A sudden transponder retune alone cannot establish a new orbit.
            pass(a,21,false,false,false,720.);
            check(a.relation()!=Relation::different,"single offset jump caused an orbit split");
        }
    }
};
}
int main() try {
    Experiment test;
    test.trial(false,false);
    test.trial(true,false);
    test.trial(false,true);
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
