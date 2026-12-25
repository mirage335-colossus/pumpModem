// Fixed archive, native SGP4. See _ref/satellite/Astra-6.3/forecast-aging.md.
// Comparisons with later element sets are consistency tests, not ground truth.
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/passes.hpp"
#include "datapump/satellite/region.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

using namespace datapump::satellite;
namespace {
constexpr double day=86400.;
constexpr double cutoff=1693526400.; // 2023-09-01 UTC
constexpr double recent=1767225600.; // 2026-01-01 UTC
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}

struct Study {
    int pairs=0,inside=0,extended=0,misses=0,rises=0,dopplers=0,geometries=0;
    int samples=0,overruns=0;
    double worst_excess_hz=0;
    std::vector<double> month,zero_drag;
};

double separation(const Orbit& first,double t,Site site,const Position& reference) {
    // Local ENU origin under the later satellite. The reference is vertical.
    const auto p=first.at(t,site).value();
    const auto elevation=p.elevation_deg*std::numbers::pi/180;
    return std::hypot(p.range_km*std::cos(elevation),
                      p.range_km*std::sin(elevation)-reference.range_km);
}

void compare(Study& s,const Orbit& first,const Orbit& later) {
    const double t=later.epoch_utc(),age=t-first.epoch_utc();
    const auto p=later.at(t,{}).value();
    const Site site{p.latitude_deg,p.longitude_deg,0};
    const auto reference=later.at(t,site).value();
    const auto scenario=forecast_displacement(first,age);
    const double km=separation(first,t,site,reference);
    ++s.pairs;
    if(km<=scenario.km)++s.inside;
    if(std::abs(age/day-28)<3.5) {
        s.month.push_back(km);
        auto trial=first.gp();
        trial.bstar=0;
        s.zero_drag.push_back(separation(Orbit(trial),t,site,reference));
    }
    if(age<=7*day||scenario.km>8.)return;
    ++s.extended;
    check(scenario.historical,"extended an uncharacterized forecast");
    if(km>scenario.km)++s.misses;
    // Compare at the old peak and the corresponding 5-degree rise. Also
    // displace the receiver east and west along a great circle, to include
    // off-center tracks. No receiver location enters the historical model.
    for(double offset:{0.,-.32,.32}) {
        constexpr double rad=std::numbers::pi/180.;
        const auto lat=site.latitude_deg*rad;
        const Site station{std::asin(std::sin(lat)*std::cos(offset))/rad,
            std::remainder(site.longitude_deg+
                std::atan2(std::sin(offset),std::cos(offset)*std::cos(lat))/rad,360.),0};
        const auto predicted=predict_passes(first,station,t-900,1800).at(0);
        const auto actual=predict_passes(later,station,t-900,1800).at(0);
        const auto error=pass_uncertainty(first,station,t-900,predicted,5,0);
        check(error.start_seconds&&error.rate_km_s,"missing forecast uncertainty");
        ++s.geometries;
        if(std::abs(actual.start_utc-predicted.start_utc)<=*error.start_seconds+.01)++s.rises;
        const double peak=predicted.peak_utc;
        const double residual=std::abs(first.at(peak,station).value().range_rate_km_s-
                                       later.at(peak,station).value().range_rate_km_s);
        if(residual<=*error.rate_km_s)++s.dopplers;
        // Acquisition and slot screening also use instantaneous geometry
        // away from culmination, where cross-track errors can dominate.
        for(double f:{0.,.1,.25,.5,.75,.9,1.}) {
            const double utc=std::lerp(predicted.start_utc,predicted.end_utc,f);
            const auto instant=pass_uncertainty(first,station,utc,{},5,0);
            const auto raw=orbit_error(first,station,utc,435640000.);
            check(raw&&!raw->from_fit&&instant.rate_km_s&&
                  std::abs(raw->hz-*instant.rate_km_s*435640000./299792.458)<1.e-6,
                  "raw list and instantaneous receiver estimates disagree");
            const double difference=std::abs(first.at(utc,station).value().range_rate_km_s-
                later.at(utc,station).value().range_rate_km_s);
            ++s.samples;
            const double extra=difference-instant.rate_km_s.value();
            if(extra>0)++s.overruns;
            s.worst_excess_hz=std::max(s.worst_excess_hz,extra*435640000./299792.458);
        }
    }
}

double median(std::vector<double> a) {
    std::sort(a.begin(),a.end());
    return a[(a.size()-1)/2];
}

// Keep this station and parent epoch fixed even when the app updates its
// built-ins. Compare the actual peak allowance to the original assumptions.
void example(const Orbit& orbit) {
    constexpr Site station{30.5,-97.8,275};
    constexpr double hz=435640000./299792.458;
    const double start=orbit.epoch_utc()+7*day;
    const auto passes=predict_passes(orbit,station,start,day);
    check(!passes.empty(),"missing Cedar Park test pass");
    const auto& pass=*std::ranges::max_element(passes,{},&Pass::peak_elevation_deg);
    const auto estimate=pass_uncertainty(orbit,station,start,pass,5.,5);
    const double t=pass.peak_utc;
    const auto center=orbit.at(t,station).value();
    const double old_seconds=(1.+(t-orbit.epoch_utc())/day)*phase_seconds(orbit,center.altitude_km,0);
    double old_hz=0;
    for(double sign:{1.,-1.}) {
        auto q=adjusted_position(orbit,t,station,{sign*old_seconds,0,t}).value();
        q.fixed_speed_km_s=-1;
        const double rate=std::abs(q.range_rate_km_s-center.range_rate_km_s);
        old_hz=std::max(old_hz,(rate+region_bounds(q,5.).rate_error_km_s)*hz);
    }
    const double total=estimate.rate_km_s.value()*hz;
    std::cout<<"Cedar Park RS-44 age "<<(t-orbit.epoch_utc())/day<<" d peak "
             <<pass.peak_elevation_deg<<" deg. Old "<<old_hz<<" Hz, new "<<total
             <<" Hz, orbit "<<estimate.orbit_rate_km_s.value()*hz
             <<" Hz, site "<<estimate.site_rate_km_s.value()*hz<<" Hz\n";
    check(old_hz>100&&total>75&&total<80,"unexpected eight-day Doppler allowance");
}

void archive() {
    std::ifstream file(FORECAST_ARCHIVE);
    std::map<int,std::vector<Orbit>> past;
    std::map<std::pair<int,int>,Study> studies;
    const auto block=[](double t){return t<cutoff?0:t<recent?1:2;};
    std::string a,b;
    while(std::getline(file,a)) {
        check(bool(std::getline(file,b)),"missing second TLE line");
        const Orbit next(a,b);
        auto& series=past[next.norad()];
        for(const auto& o:series) {
            const double age=next.epoch_utc()-o.epoch_utc();
            check(age>0,"non-chronological archive");
            if(age>84*day||block(o.epoch_utc())!=block(next.epoch_utc()))continue;
            compare(studies[{next.norad(),block(next.epoch_utc())}],o,next);
        }
        series.push_back(next);
    }
    check(file.eof()&&past.size()==9,"missing forecast archive");
    example(past.at(44909).back());
    for(const auto& [key,s]:studies) {
        std::cout<<key.first<<" block "<<key.second<<" inside "<<s.inside<<"/"<<s.pairs;
        if(!s.month.empty())std::cout<<" 4-week median km "<<median(s.month)
            <<" zero B* "<<median(s.zero_drag)<<" n="<<s.month.size();
        std::cout<<" extended "<<s.extended<<" misses "<<s.misses
                 <<" sites "<<s.geometries<<" rise inside "<<s.rises<<" Doppler inside "<<s.dopplers
                 <<" instantaneous overruns "<<s.overruns<<"/"<<s.samples
                 <<" worst excess Hz "<<s.worst_excess_hz<<'\n';
        check(s.samples==7*s.geometries&&s.overruns==0,
              "instantaneous Doppler exceeded scenario away from the predicted peak");
    }
    for(int id:{7530,44909,24278}) {
        const auto& baseline=studies.at({id,0});
        check(baseline.rises==baseline.geometries&&baseline.dopplers==baseline.geometries,
              "off-center extended window lost the cross-track allowance");
        const auto& s=studies.at({id,1});
        check(s.pairs>=500&&s.extended>=100&&s.misses==0&&s.rises==s.geometries&&
              s.dopplers==s.geometries,"held-out extended listening interval exceeded scenario");
    }
    const auto& rs=studies.at({44909,2});
    check(rs.extended==3&&rs.misses==0&&rs.rises==rs.geometries&&rs.dopplers==rs.geometries,
          "recent RS-44 forecast disagreed with the later solution");
    for(int id:{25544,27607,39444,43700,43803,44881})
        check(studies.at({id,1}).extended==0,"extended a high-variability control");
}

void guards() {
    const auto data=builtin_elements();
    for(int id:{7530,44909,24278}) {
        const Orbit o(data.at(id));
        const auto gp=o.gp();
        const auto blind=Orbit::from_mean_elements(id,gp.epoch_utc,gp.inclination_deg,gp.node_deg,
            gp.eccentricity,gp.perigee_deg,gp.mean_anomaly_deg,gp.revs_per_day);
        auto changed=gp;
        changed.revs_per_day+=.05;
        auto drag=gp;
        drag.bstar=.003;
        check(forecast_displacement(o,14*day).km<=8&&
              forecast_displacement(Orbit(gp),14*day).km==forecast_displacement(o,14*day).km&&
              forecast_displacement(o,-14*day).km==15&&
              forecast_displacement(blind,14*day).km==15&&
              forecast_displacement(Orbit(changed),14*day).km==15&&
              forecast_displacement(Orbit(drag),14*day).km==15,
              "profile escaped its validated direction or orbit family");
        double previous=0;
        for(int i=0;i<=365;++i) {
            const auto s=forecast_displacement(o,i*day);
            check(s.km>=previous&&s.km>=1&&(i<=84||(!s.historical&&s.km>=1+i)),
                  "stale scenario narrowed with age");
            previous=s.km;
        }
    }
    const Orbit jo(data.at(43803));
    check(forecast_displacement(jo,14*day).km>15&&
          !orbit_error(jo,{},jo.epoch_utc()+120*day,145871000),
          "ambiguous phase produced precise tuning");
}
}
int main() try {
    guards();
    archive();
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
