#include "datapump/satellite/passes.hpp"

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
}
int main() {
    try {
        leo();
        reception_region();
        geo();
        std::cout<<"Satellite pass checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
