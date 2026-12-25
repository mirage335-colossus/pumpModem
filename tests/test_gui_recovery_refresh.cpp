#include "../src/gui/recovery/initial.hpp"
#include "datapump/satellite/passes.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace datapump::satellite;
using datapump::gui::recovery_ui::refresh_orbit;
constexpr Site site{30.503322,-97.801092,275};
constexpr double day=86400.,c=299792.458;
void check(bool condition,const char* description) {
    if(!condition)throw std::runtime_error(description);
}
void check_recovery(int id,double ref,double bias,double age) {
    const Orbit parent(builtin_elements().at(id));
    const double epoch=parent.epoch_utc()+age*day;
    const auto mean=parent.mean_elements_at(epoch).value();
    auto shifted=[&](double phase,double node,double motion) {
        return Orbit::from_mean_elements(id,epoch,mean.inclination_deg+.012*node,
            std::fmod(mean.node_deg+node+360.,360.),
            mean.eccentricity+(id==44881&&phase?.0002:0.),mean.perigee_deg,
            std::fmod(mean.mean_anomaly_deg+phase+360.,360.),mean.revs_per_day+motion);
    };
    // Propagate the seed without measurements. It should recover the same
    // instantaneous state, even at a new epoch, not turn into an update.
    const auto seed=shifted(0,0,0);
    check(std::abs(seed.at(epoch,site)->range_rate_km_s-parent.at(epoch,site)->range_rate_km_s)<1.e-6,
          "singly averaged seed changed the parent range rate");
    const auto truth=shifted(age>300?47.:1.2,.21,.0016);
    auto passes=predict_passes(truth,site,epoch,7*day);
    std::erase_if(passes,[](const auto& p){return p.peak_elevation_deg<12;});
    check(passes.size()>=7,"missing pass geometry");
    std::vector<std::pair<double,double>> readings;
    for(int i=0;i<6;++i)for(int k=-5;k<=5;++k) {
        const double t=passes[i].peak_utc+12.*k;
        const auto p=truth.at(t,site).value();
        check(p.elevation_deg>0,"observed below the horizon");
        readings.emplace_back(t,ref*(1.-p.range_rate_km_s/c)+bias+.35*std::sin(t));
    }
    const auto result=refresh_orbit(parent,site,ref,readings);
    check(result.has_value(),"later passes failed to confirm the recovered orbit");
    check(!result->orbit.published()&&result->orbit.gp().bstar==0.,"spurious drag or publication");
    check(result->orbit.epoch_utc()<passes[4].start_utc&&result->rms_hz<10.&&
          std::abs(result->bias_hz[0]-bias)<5.,"unreliable orbit or intercept");
    const auto future=passes[6].peak_utc;
    const auto error=[&](const Orbit& o) {
        return ref*std::abs(o.at(future,site)->range_rate_km_s-truth.at(future,site)->range_rate_km_s)/c;
    };
    std::cout<<id<<", parent aged "<<age<<" days, next pass "
             <<error(parent)<<" -> "<<error(result->orbit)<<" Hz\n";
    check(error(result->orbit)<12.&&error(result->orbit)<error(parent),"no next-pass benefit");
    check(!refresh_orbit(truth,site,ref,readings),"replaced an accurate parent");
    // A formerly validated local fit can seed the plane and rate after
    // expiry. It cannot weaken either independent check, or justify a
    // change when the active publication is already preferable.
    const auto resumed=refresh_orbit(parent,site,ref,readings,{},&seed);
    check(resumed&&error(resumed->orbit)<12.&&
          !refresh_orbit(truth,site,ref,readings,{},&seed),
          "search seed replaced the independent validation baseline");
    for(int i:{4,5}) {
        auto changed=readings;
        for(int k=0;k<11;++k)changed[i*11+k].second+=80.;
        check(!refresh_orbit(parent,site,ref,changed),"one bad validation pass was averaged away");
        check(!refresh_orbit(parent,site,ref,changed,{},&seed),"search seed bypassed a bad later pass");
    }
    auto invalid=readings;
    invalid[1].first=invalid[0].first;
    check(!refresh_orbit(parent,site,ref,invalid),"duplicate UTC");
    invalid[1].second=std::numeric_limits<double>::quiet_NaN();
    invalid[1].first=readings[1].first;
    check(!refresh_orbit(parent,site,ref,invalid),"bad RF");
    for(auto& p:invalid)p.second=ref;
    check(!refresh_orbit(parent,site,ref,invalid),"stationary spur");
    readings.resize(44);
    check(!refresh_orbit(parent,site,ref,readings),"too few independent passes");
}

void check_drag(double bstar) {
    // Sparse FO-29 receptions. The seventh pass is reserved to measure
    // extrapolation, beyond the two passes used to validate the update.
    constexpr int id=24278;
    constexpr double ref=435795000.;
    auto gp=Orbit(builtin_elements().at(id)).gp();
    gp.bstar=bstar;
    const Orbit truth(gp);
    const auto parent=Orbit::from_mean_elements(id,gp.epoch_utc,gp.inclination_deg,
        gp.node_deg+.015,gp.eccentricity,gp.perigee_deg,gp.mean_anomaly_deg+.1,gp.revs_per_day);
    std::vector<std::pair<double,double>> readings;
    double future=0.;
    for(int i=0;i<7;++i) {
        const auto passes=predict_passes(truth,site,gp.epoch_utc+2*i*day,day);
        check(!passes.empty(),"missing sparse pass");
        const double peak=std::ranges::max_element(passes,{},&Pass::peak_elevation_deg)->peak_utc;
        if(i==6){future=peak;break;}
        for(int k=-5;k<=5;++k) {
            const double t=peak+12.*k;
            const auto p=truth.at(t,site).value();
            check(p.elevation_deg>0.,"sparse pass below horizon");
            readings.emplace_back(t,ref*(1.-p.range_rate_km_s/c)-37.+.1*std::sin(t));
        }
    }
    auto result=refresh_orbit(parent,site,ref,readings);
    check(result&&!result->orbit.published(),"missing local sparse fit");
    const auto drag=result->orbit.gp().bstar;
    check(bstar==0.?drag==0.:std::abs(drag-bstar)<5.e-6,"unsupported drag estimate");
    const auto error=[&](const Orbit& o) {
        return ref*std::abs(o.at(future,site)->range_rate_km_s-truth.at(future,site)->range_rate_km_s)/c;
    };
    std::cout<<"FO-29, BSTAR "<<bstar<<" estimated "<<drag<<", day 12 "
             <<error(parent)<<" -> "<<error(result->orbit)<<" Hz\n";
    check(error(result->orbit)<2.&&error(parent)>20.,"bad post-validation extrapolation");
    if(bstar==0.)return;
    // A small frequency change on either check favors a simpler model.
    // Both orbits fit inside 15 Hz, so absolute acceptance alone fails.
    for(int i:{4,5}) {
        auto changed=readings;
        for(int k=0;k<11;++k)changed[i*11+k].second+=6.;
        const auto fallback=refresh_orbit(parent,site,ref,changed);
        check(fallback&&fallback->orbit.gp().bstar==0.,"one holdout failed to veto drag");
    }
    for(double invalid:{-1.e-6,Orbit::max_observed_bstar+1.e-6,std::numeric_limits<double>::quiet_NaN()}) {
        bool rejected=false;
        try {Orbit::from_observed_elements(id,gp.epoch_utc,truth.mean_elements(),invalid);}
        catch(const std::invalid_argument&) {rejected=true;}
        check(rejected,"out-of-bound local drag accepted");
    }
}

void check_receive_curve() {
    // A real archived ISS element set with a large negative effective BSTAR.
    // Keep its epoch and mean elements, but remove drag from the public parent.
    // Use only the new element's observations from the early archived replay.
    // Include modest-elevation passes to retain six consecutive independent arcs.
    constexpr int id=25544;
    constexpr double ref=437800000.;
    const Orbit truth(
        "1 25544U 98067A   20212.83262328 -.00164390  00000-0 -30319-2 0  9994",
        "2 25544  51.6425 132.4421 0000250 112.5544 351.4034 15.49071156238788");
    auto parent_gp=truth.gp();
    parent_gp.bstar=0.;
    const Orbit parent(parent_gp);
    auto passes=predict_passes(parent,site,truth.epoch_utc()+.1*day,9*day);
    std::erase_if(passes,[](const Pass& p){return p.peak_elevation_deg<5.;});
    check(passes.size()>=7,"missing spaced ISS curvature test passes");
    std::vector<std::pair<double,double>> readings;
    for(std::size_t i=0;i<6;++i) {
        const auto& pass=passes[i];
        for(int k=-4;k<=4;++k) {
            const double t=pass.peak_utc+14.*k;
            const auto p=truth.at(t,site);
            check(p&&p->elevation_deg>0.,"ISS curvature sample below horizon");
            readings.emplace_back(t,ref*(1.-p->range_rate_km_s/c)-78.);
        }
    }
    const auto error=[&](const Orbit& o,double t) {
        return ref*std::abs(o.at(t,site)->range_rate_km_s-truth.at(t,site)->range_rate_km_s)/c;
    };
    const auto heldout=passes[6].peak_utc;
    std::optional<datapump::gui::recovery_ui::ReceiveCurve> curve;
    const auto ordinary=refresh_orbit(parent,site,ref,readings,{},nullptr,&curve);
    check(!ordinary&&curve.has_value(),"signed curvature did not produce an RX-only hypothesis");
    check(curve->orbit.receive_only()&&!curve->orbit.published()&&curve->expires>curve->verified&&
          curve->expires-curve->verified<=.75*day&&std::abs(curve->bias_hz+78.)<8.,
          "receive hypothesis scope, lifetime or intercept is invalid");
    check(heldout>curve->verified&&heldout<=curve->expires&&
          error(curve->orbit,heldout)<error(parent,heldout)*.7,
          "short receive curve did not improve the independent held-out pass");
    bool export_refused=false;
    try { (void)curve->orbit.tle(id); }
    catch(const std::invalid_argument&) { export_refused=true; }
    check(export_refused,"receive-only curvature could be exported as an orbit");
    std::optional<datapump::gui::recovery_ui::ReceiveCurve> false_seed;
    check(!refresh_orbit(curve->orbit,site,ref,readings)&&
          !refresh_orbit(parent,site,ref,readings,{},&curve->orbit,&false_seed)&&!false_seed,
          "receive-only result was used as a parent or training seed");

    // A constant carrier offset must not generate curvature by itself.
    auto constant_gp=truth.gp();
    constant_gp.bstar=0.;
    const Orbit constant_truth(constant_gp);
    std::vector<std::pair<double,double>> constant;
    for(std::size_t i=0;i<6;++i)for(int k=-4;k<=4;++k) {
        const double t=passes[i].peak_utc+14.*k;
        const auto p=constant_truth.at(t,site);
        constant.emplace_back(t,ref*(1.-p->range_rate_km_s/c)-78.);
    }
    std::optional<datapump::gui::recovery_ui::ReceiveCurve> false_curve;
    const auto constant_fit=refresh_orbit(constant_truth,site,ref,constant,{},nullptr,&false_curve);
    check(!constant_fit&&!false_curve,"constant carrier offset became a recovered orbit");

    // Corrupt a later validation arc. The receive estimate must retain both
    // independent checks and reject the candidate even when its training fit
    // is unchanged.
    auto bad=readings;
    for(std::size_t i=4*9;i<5*9;++i)bad[i].second+=160.;
    std::optional<datapump::gui::recovery_ui::ReceiveCurve> rejected;
    (void)refresh_orbit(parent,site,ref,bad,{},nullptr,&rejected);
    check(!rejected,"a changed held-out pass was accepted as receive curvature");
}
}
int main() try {
    check_recovery(44909,435605000.,-2600.,365.);
    check_recovery(44881,145910000.,57.,28.);
    check_drag(0.);
    check_drag(.0001);
    check_receive_curve();
    const Orbit geo(builtin_elements().at(43700));
    check(!geo.mean_elements_at(geo.epoch_utc()),"deep-space orbit got a local LEO seed");
    check(!Orbit(builtin_elements().at(44909)).mean_elements_at(NAN),"bad seed time");
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
