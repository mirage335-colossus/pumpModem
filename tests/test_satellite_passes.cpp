#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/pass_group.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/orbit_error.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace datapump::satellite;
namespace {
void check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}
Orbit orbit(int id) {
    const auto e=builtin_elements().at(id);
    return Orbit(e.line1,e.line2);
}
void leo() {
    const auto o=orbit(44909);
    constexpr double now=1800000000.;
    const auto p=o.at(now+600,{});
    check(p.has_value(),"missing satellite position");
    const Site site{p->latitude_deg,p->longitude_deg,0};
    const auto passes=predict_passes(o,site,now,7200);
    const auto excellent=next_excellent_pass(passes,now);
    check(excellent.has_value(),"missed overhead pass");
    check(!excellent->continuous&&excellent->peak_elevation_deg>85,"incorrect overhead peak");
    check(excellent->start_utc<excellent->peak_utc&&excellent->peak_utc<excellent->end_utc,
          "peak outside pass");
    for(const auto t:{excellent->start_utc,excellent->end_utc}) {
        const auto at=o.at(t,site);
        check(at&&std::abs(at->elevation_deg-5)<.01,"incorrect crossing");
    }
    check(!next_excellent_pass(passes,excellent->peak_utc+1),"past peak returned");
    const auto common=predict_common_passes(o,site,site,now,7200);
    const auto same=next_excellent_pass(common,now);
    check(same&&std::abs(same->peak_utc-excellent->peak_utc)<.1,"same-site common pass");
    const auto far=predict_common_passes(o,site,{-site.latitude_deg,
        std::remainder(site.longitude_deg+180.,360.),0},now,7200);
    check(far.empty(),"opposite sites cannot share this LEO pass");
    const Adjustment later{100.,0,now+600};
    const auto before=predict_common_passes(o,site,site,now,7200,later);
    check(!later.current(now)&&later.current(now+600)&&
          !later.current(now+600+Adjustment::lifetime)&&!before.empty()&&
          std::abs(before.front().peak_utc-excellent->peak_utc)<.1,
          "future validation leaked into earlier planning or survived expiry");
    const double expiry=now+600;
    const Adjustment ending{100.,0,expiry-Adjustment::lifetime};
    const auto split=predict_common_passes(o,site,site,now,7200,ending);
    check(split.size()>=2&&split[0].end_utc<expiry&&split[0].peak_utc<expiry&&
          split[1].start_utc==expiry&&split[1].peak_utc>=expiry,
          "applied an expired correction across a shared pass");
    const auto after=predict_passes(o,site,expiry,7200,ending);
    check(!after.empty()&&std::abs(after[0].peak_utc-excellent->peak_utc)<.1,
          "expired correction changed the next local peak");
}
void estimated_receiver() {
    // First day after each fixed fixture epoch. Count geometrically usable
    // FT4 intervals only, independent of traffic and relay operation.
    constexpr Site site{31.001,-97.5,0};
    for(const auto& m:catalog()) {
        if(m.norad!=44909&&m.norad!=43803)continue;
        const auto o=orbit(m.norad);
        const double t=o.epoch_utc();
        const auto passes=predict_passes(o,site,t,86400);
        const auto slots=[&](AreaVelocity model,bool old=false) {
            unsigned n=0;
            for(const auto& p:passes) {
                const double start=std::ceil((std::max(t,p.start_utc)-.452)/7.5)*7.5+.452;
                for(double slot=start;slot+7.5<=std::min(t+86400,p.end_utc);slot+=7.5) {
                    const auto fits=[&](double utc) {
                        if(old) {
                            // Before projection, even the site term alone
                            // exceeded the screen at the nominal position.
                            auto q=o.at(utc,site).value();
                            q.fixed_speed_km_s=-1;
                            return region_bounds(q,200).rate_error_km_s*m.downlink_hz/299792.458<=250.;
                        }
                        const auto u=pass_uncertainty(o,site,utc,{},5,200,{}, {},model);
                        return u.rate_km_s&&*u.rate_km_s*m.downlink_hz/299792.458<=250.;
                    };
                    if(fits(slot)&&fits(slot+7.5))++n;
                }
            }
            return n;
        };
        const auto before=slots(AreaVelocity::conservative,true);
        const auto common=slots(AreaVelocity::conservative),terrain=slots(AreaVelocity::projected_terrain);
        std::cout<<m.name<<" qualifying regional FT4 intervals "<<before<<" -> "<<common
                 <<" (unknown terrain "<<terrain<<")\n";
        check(!before&&terrain>0&&common>=terrain,"Incorrect FT4 windows for a 200-mile estimate");
        const auto invalid=[&](Site s,Adjustment a) {
            return !pass_uncertainty(o,s,t,{},5,200,a,{},AreaVelocity::projected_terrain).rate_km_s;
        };
        check(invalid({31.,-97.,10001},{})&&invalid(site,{0,.001,t}),
              "Unsupported height or time-warped velocity qualified a projected bound");
    }
}
void reception_region() {
    const auto o=orbit(44909);
    constexpr double now=1800000000.;
    const auto p=o.at(now+600,{});
    check(p.has_value(),"missing satellite position");
    const Site site{p->latitude_deg,p->longitude_deg,0};
    const auto point=predict_common_passes(o,site,site,now,7200);
    const auto explicit_point=predict_common_passes(o,site,site,now,7200,{},5,0);
    check(!point.empty()&&point.size()==explicit_point.size()&&
          point.front().start_utc==explicit_point.front().start_utc&&
          point.front().end_utc==explicit_point.front().end_utc,"point behavior changed");
    const auto area=predict_common_passes(o,site,site,now,7200,{},5,100);
    check(!area.empty()&&area.front().start_utc>point.front().start_utc&&
          area.front().end_utc<point.front().end_utc&&
          area.front().peak_elevation_deg<point.front().peak_elevation_deg,
          "area did not narrow common pass");
    const double expiry=now+600;
    const Adjustment ending{100.,0,expiry-Adjustment::lifetime};
    const auto split=predict_common_passes(o,site,site,now,7200,ending,5,100);
    check(split.size()>=2&&split.front().end_utc<expiry&&split[1].start_utc==expiry,
          "regional forecast crossed correction expiry");
    check(split[1].end_utc<point.front().end_utc,"expired fit lost region constraint");
    const auto clipped=predict_passes(o,site,now,86400,ending);
    check(clipped.size()>=3&&pass_group_size(clipped)==2&&pass_group_size(split)==2&&
          pass_group_size({})==0&&pass_group_size(std::span(clipped).subspan(2))==1,
          "a correction handoff split one overflight or merged the next rise");
    check(predict_common_passes(o,site,site,now,7200,{},5,20000).empty(),
          "whole-globe reception admitted on LEO");
    check(predict_common_passes(o,site,{0,0,10001},now,7200,{},5,100).empty(),
          "unsupported regional altitude accepted");
}
void geo() {
    const auto o=orbit(43700);
    constexpr double now=1800000000.;
    const auto passes=predict_passes(o,{0,26,0},now,86400);
    check(passes.size()==1&&passes.front().continuous,"GEO visibility");
    check(next_excellent_pass(passes,now).has_value(),"GEO excellent");
    check(predict_passes(o,{0,-154,0},now,86400).empty(),"GEO below horizon");
    check(predict_passes(o,{91,0,0},now).empty(),"invalid site");
    check(predict_passes(o,{0,0,0},std::numeric_limits<double>::quiet_NaN()).empty(),
          "invalid time");
}

void uncertainty() {
    const auto o=orbit(44909);
    // Start well beyond the element epoch to exercise the age scenario.
    const double now=o.epoch_utc()+45*86400.;
    const auto overhead=o.at(now+600,{});
    check(overhead.has_value(),"missing aged orbit position");
    const Site site{overhead->latitude_deg,overhead->longitude_deg,0};
    const auto raw=predict_passes(o,site,now,7200);
    check(!raw.empty()&&!raw.front().continuous,"missing aged LEO pass");
    const auto parent=pass_uncertainty(o,site,now,raw.front(),5,0);
    check(parent.source==PassUncertainty::elements&&parent.start_seconds&&
          parent.end_seconds&&parent.rate_km_s&&*parent.start_seconds>1&&*parent.end_seconds>1&&*parent.rate_km_s>0,
          "missing TLE sensitivity");
    const auto area=pass_uncertainty(o,site,now,raw.front(),5,5);
    check(area.start_seconds&&area.rate_km_s&&
          area.end_seconds&&*area.end_seconds>*parent.end_seconds&&
          *area.start_seconds>*parent.start_seconds&&*area.rate_km_s>*parent.rate_km_s,
          "station radius did not expand uncertainty");

    check(area.historical&&area.orbit_rate_km_s==parent.rate_km_s&&parent.site_rate_km_s==0.&&
          area.site_rate_km_s&&*area.site_rate_km_s>0&&
          *area.rate_km_s==*area.orbit_rate_km_s+*area.site_rate_km_s,
          "orbital and station components are not independent");
    const auto guard=pass_uncertainty(o.with_disagreement(3.),site,now,raw.front(),5,0);
    check(guard.rate_km_s&&*guard.rate_km_s>*parent.rate_km_s&&guard.start_seconds&&
          *guard.start_seconds>*parent.start_seconds,"publication disagreement ignored");

    const Adjustment fit{30.,0.,now};
    const auto passes=predict_passes(o,site,now,7200,fit);
    check(!passes.empty(),"missing corrected pass");
    const auto unmeasured=pass_uncertainty(o,site,now,passes.front(),5,0,fit);
    const auto learned=pass_uncertainty(o,site,now,passes.front(),5,0,fit,
                                       Recovery::Spread{0.3,1e-7});
    check(unmeasured.source==PassUncertainty::corrected&&learned.source==PassUncertainty::measured&&
          learned.start_seconds&&learned.end_seconds&&learned.rate_km_s&&unmeasured.start_seconds&&
          *learned.start_seconds<*unmeasured.start_seconds&&
          *learned.rate_km_s<*unmeasured.rate_km_s,
          "validated observations did not narrow the old-element scenario");
    // Independently propagate both perturbed orbits and locate their rises.
    // A 0.3 s phase spread exceeds the one-kilometre floor for RS-44.
    for(double sign:{-1.,1.}) {
        auto perturbed=fit;
        perturbed.shift_seconds+=sign*0.3;
        const auto moved=predict_passes(o,site,now,7200,perturbed);
        check(!moved.empty()&&std::abs(moved.front().start_utc-passes.front().start_utc)
              <=*learned.start_seconds+0.1,"phase perturbation exceeded timing estimate");
        check(std::abs(moved.front().end_utc-passes.front().end_utc)<=*learned.end_seconds+0.1,
              "setting phase perturbation exceeded its own timing estimate");
    }
    auto clipped=passes.front();
    clipped.end_utc=clipped.peak_utc;
    const auto truncated=pass_uncertainty(o,site,now,clipped,5,0,fit,Recovery::Spread{0.3,1e-7});
    check(truncated.start_seconds&&!truncated.end_seconds,
          "a clipped end was treated as a geometric setting crossing");
    // A correction that has expired cannot narrow the raw-element scenario.
    const Adjustment expired{30.,0.,now-Adjustment::lifetime};
    const auto stale=pass_uncertainty(o,site,now,raw.front(),5,0,expired,Recovery::Spread{0.3,1e-7});
    check(stale.source==PassUncertainty::elements&&stale.start_seconds&&
          *stale.start_seconds==*parent.start_seconds,"expired correction affected uncertainty");

    // With a threshold just below the peak, the location envelope can remove
    // the crossing altogether. Avoid displaying a precise rise in that case.
    const double grazing=raw.front().peak_elevation_deg-0.001;
    const auto thin=predict_passes(o,site,now,7200,{},grazing);
    check(!thin.empty(),"missing grazing fixture");
    const auto uncertain=pass_uncertainty(o,site,now,thin.front(),grazing,100);
    check(!uncertain.start_seconds&&!uncertain.end_seconds,"disappearing grazing pass reported a reliable crossing");

    const auto g=orbit(43700);
    const auto continuous=predict_passes(g,{0,26,0},now,86400);
    check(continuous.size()==1&&continuous.front().continuous,"missing continuous fixture");
    const auto geo_error=pass_uncertainty(g,{0,26,0},now,continuous.front(),5,0);
    check(!geo_error.start_seconds&&!geo_error.end_seconds&&geo_error.rate_km_s,
          "continuous GEO should have Doppler sensitivity without a rise");
    const auto invalid=pass_uncertainty(o,{91,0,0},now,raw.front(),5,0);
    check(!invalid.start_seconds&&!invalid.rate_km_s,"invalid site produced uncertainty");
}
}
int main() {
    try {
        leo();
        estimated_receiver();
        reception_region();
        geo();
        uncertainty();
        std::cout<<"Satellite pass checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
