#include "../src/gui/recovery/cold_track.hpp"
#include "../src/gui/recovery/plan.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/passes.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump;
using namespace gui::recovery_ui;
using namespace satellite;
constexpr double epoch=1798070400.,day=86400.,light=299792.458;
constexpr Site receive_site{30.503322,-97.801092,275.};
constexpr Site uplink_b{35.1495,-90.0490,100.};
const std::string payload="CQ K1ABC EM10";

void check(bool value,const char* text) { if(!value) throw std::runtime_error(text); }
unsigned ao7_b() {
    const auto modes=catalog();
    const auto it=std::ranges::find_if(modes,[](const auto& m) {
        return m.norad==7530&&m.downlink_hz>100.e6&&m.downlink_hz<200.e6;
    });
    check(it!=modes.end(),"AO-7 B mode is absent");
    return static_cast<unsigned>(it-modes.begin());
}
struct Fixture {
    unsigned target=ao7_b();
    double ref=ft_center(target);
    Orbit hidden=Orbit::from_mean_elements(7530,epoch,102.1,25.,.0015,75.,210.,12.537);
    double observed(unsigned uplink,double utc,double bias=65.) const {
        const auto down=hidden.at(utc,receive_site);
        const auto up=hidden.at(utc,uplink?uplink_b:receive_site);
        check(down&&up&&up->elevation_deg>0.,"Synthetic transmitting site is outside the footprint");
        const auto& mode=catalog()[target];
        // The transponder inverts the uplink offset. For an uncorrected
        // station, uplink Doppler is therefore added at the downlink.
        const double uplink_term=uplink?mode.uplink_hz*up->range_rate_km_s/light:0.;
        return ref*(1.-down->range_rate_km_s/light)+uplink_term+bias;
    }
    std::vector<double> pass(unsigned elapsed_day) const {
        auto ps=predict_passes(hidden,receive_site,epoch+elapsed_day*day,day,{},6.);
        check(!ps.empty(),"No synthetic pass in the selected day");
        const auto best=std::ranges::max_element(ps,{},&Pass::peak_elevation_deg);
        check(best->peak_elevation_deg>10.,"Test pass is too low");
        std::vector<double> times;
        for(int k=-4;k<=4;++k)times.push_back(best->peak_utc+15.*k);
        return times;
    }
};
legacy::Ft4Evidence hit(double utc,double hz,double drift,bool ft8=false,bool coherent=true) {
    legacy::Ft4Evidence e;
    e.utc=utc;e.rf_hz=hz;e.drift_hz_s=drift;
    e.symbols=ft8?58:87;e.observations=1;e.message=payload;
    e.ft8=ft8;e.path_consistent=coherent;
    return e;
}
double drift(const Fixture& f,unsigned uplink,double utc) {
    return (f.observed(uplink,utc+.5)-f.observed(uplink,utc-.5));
}
legacy::Ft4Evidence joined(double utc,double first_hz,double last_hz) {
    auto e=hit(utc,last_hz,0.,false,false);
    e.observations=2;e.first_utc=utc-7.5;e.first_rf_hz=first_hz;
    e.first_drift_hz_s=0.;
    return e;
}
void false_join_never_becomes_geometry() {
    const Fixture f;
    ColdTrack all_joined(f.target,receive_site);
    for(unsigned d:{0u,3u,7u,11u}) {
        const auto ts=f.pass(d);
        for(const double t:ts) {
            const auto e=joined(t,f.observed(0,t)-2400.,f.observed(1,t)+3100.);
            all_joined.observe(f.target,{&e,1},false);
        }
        all_joined.advance(ts.back()+1201.);
    }
    check(!all_joined.best()&&all_joined.progress().measurements==0,
          "Payload-only joins from distinct paths supplied orbit measurements");
}

void multisite_payload_does_not_retire_verified_path() {
    const Fixture f;
    ColdTrack track(f.target,receive_site);
    auto feed=[&](unsigned d,bool hold) {
        const auto ts=f.pass(d);
        for(const double t:ts) {
            // Three independent decodes have the same payload and slot.
            // A stationary direct copy and a moving site-B relay arrive
            // before the wanted site-A trajectory.
            auto direct=hit(t,f.ref+65.,0.);
            auto other_site=hit(t,f.observed(1,t),drift(f,1,t));
            auto primary=hit(t,f.observed(0,t),drift(f,0,t));
            const legacy::Ft4Evidence simultaneous[]{direct,other_site,primary};
            track.observe(f.target,simultaneous,hold);
        }
        track.advance(ts.back()+1201.);
        return ts;
    };
    feed(0,false);feed(3,false);feed(7,false);feed(11,false);
    check(track.best()&&!track.progress().checked,
          "Multi-site same-message interference prevented an orbit candidate");
    feed(15,true);
    check(track.progress().checked==1&&track.progress().checked_mask==track.mask(f.target),
          "A later valid path did not verify after same-callsign interference");
    const auto stable=track.best()->orbit;

    // One complete, physically valid moving pass from site B is alone
    // during this holdout. It must not retire site A's accepted orbit.
    const auto hostile=f.pass(17);
    for(const double t:hostile) {
        const auto foreign=hit(t,f.observed(1,t),drift(f,1,t));
        track.observe(f.target,{&foreign,1},true);
    }
    track.advance(hostile.back()+1201.);
    check(track.best()&&stable.same_propagator(track.best()->orbit)&&track.progress().checked==1,
          "An unrelated same-payload site retired the verified trajectory");
    const auto later=f.pass(18);
    for(const double t:later) {
        const auto e=hit(t,f.observed(0,t),drift(f,0,t));
        track.observe(f.target,{&e,1},true);
    }
    track.advance(later.back()+1201.);
    check(track.progress().checked>=2&&stable.same_propagator(track.best()->orbit),
          "The preserved orbit failed a second independent pass");
}

void ft8_evidence_uses_its_own_slot_geometry() {
    const Fixture f;
    ColdTrack track(f.target,receive_site);
    auto feed=[&](unsigned d,bool hold) {
        const auto ts=f.pass(d);
        for(const double t:ts) {
            auto direct=hit(t,f.ref+65.,0.,true);
            auto other_site=hit(t,f.observed(1,t),drift(f,1,t),true);
            auto primary=hit(t,f.observed(0,t),drift(f,0,t),true);
            const legacy::Ft4Evidence alternatives[]{direct,other_site,primary};
            track.observe(f.target,alternatives,hold);
        }
        track.advance(ts.back()+1801.);
        return ts;
    };
    feed(0,false);feed(3,false);feed(7,false);feed(11,false);
    check(track.best(),"Same-call FT8 recovery did not fit an orbit from distinct DATA symbols");
    feed(15,true);
    check(track.progress().checked&&track.progress().checks>=2,
          "FT8 15-second cadence did not pass a later holdout");
    const auto other_pass=f.pass(18);
    for(const double t:other_pass) {
        auto wrong=hit(t,f.observed(1,t),drift(f,1,t),true);
        track.observe(f.target,{&wrong,1},true);
    }
    track.advance(other_pass.back()+1801.);
    check(track.best()&&track.progress().checked,
          "A distinct same-payload FT8 site erased the valid prediction");
}
void alternating_occupancy() {
    const Fixture f;
    ColdTrack track(f.target,receive_site);
    // Both sites now compensate their uplinks, with the same CQ and
    // nearly parallel downlinks. The more complete trajectory changes
    // from pass to pass. The second station uses a different dial.
    for(unsigned day:{0u,3u,7u,11u,15u}) {
        const auto times=f.pass(day);
        for(std::size_t i=0;i<times.size();++i) {
            const auto t=times[i];
            auto wanted=hit(t,f.observed(0,t),drift(f,0,t));
            auto rival=wanted;rival.rf_hz+=1650.;
            if((i+day)%2)std::swap(wanted,rival);
            for(const auto& h:{wanted,rival}) {
                const bool other=h.rf_hz-f.observed(0,t)>500.;
                if((day==3||day==11)==other||i%2==0)
                    track.observe(f.target,{&h,1},day==15);
            }
        }
        track.advance(times.back()+1201.);
    }
    check(track.best()&&track.progress().checked&&track.progress().worst_hz<100.,
          "Alternating stronger sites prevented a consistent later pass");
}
}

int main() try {
    false_join_never_becomes_geometry();
    multisite_payload_does_not_retire_verified_path();
    ft8_evidence_uses_its_own_slot_geometry();
    alternating_occupancy();
    std::cout<<"Satellite recovery multisite checks passed\n";
} catch(const std::exception& e) {
    std::cerr<<"Satellite recovery multisite check failed: "<<e.what()<<'\n';
    return 1;
}
