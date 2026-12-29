#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/courtesy.hpp"
#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/region.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace {
using namespace datapump::satellite;
constexpr double rad = std::numbers::pi / 180.;
constexpr double mile_km = 1.609344;
constexpr double c = 299792.458;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// A spherical great circle with radius 6400 km gives a conservative
// displacement on the WGS-84 ellipsoid, whose principal radii are smaller.
Site within(Site origin, double distance_km, double bearing) {
    const double lat = origin.latitude_deg * rad, lon = origin.longitude_deg * rad;
    const double d = distance_km / 6400.;
    const double next_lat = std::asin(std::clamp(std::sin(lat)*std::cos(d) +
        std::cos(lat)*std::sin(d)*std::cos(bearing), -1., 1.));
    const double next_lon = lon + std::atan2(std::sin(bearing)*std::sin(d)*std::cos(lat),
        std::cos(d)-std::sin(lat)*std::sin(next_lat));
    return {next_lat/rad, std::remainder(next_lon/rad, 360.), origin.altitude_m};
}

// The map's circle is expressed in angles between geodetic normals.
Site reception_site(Site origin,double angle,double bearing,double altitude_m) {
    const double lat=origin.latitude_deg*rad,lon=origin.longitude_deg*rad;
    const double next_lat=std::asin(std::clamp(std::sin(lat)*std::cos(angle)+
        std::cos(lat)*std::sin(angle)*std::cos(bearing),-1.,1.));
    const double next_lon=lon+std::atan2(std::sin(bearing)*std::sin(angle)*std::cos(lat),
        std::cos(angle)-std::sin(lat)*std::sin(next_lat));
    return {next_lat/rad,std::remainder(next_lon/rad,360.),altitude_m};
}

void reception_containment() {
    const auto elements=builtin_elements();
    for(const int id:{44909,43803,7530,43700}) {
        const auto& e=elements.at(id);
        const Orbit orbit(e.line1,e.line2);
        const double t=orbit.epoch_utc();
        const auto overhead=orbit.at(t,{});
        check(overhead.has_value(),"missing satellite position");
        for(const Site center:{Site{overhead->latitude_deg,overhead->longitude_deg,0},
                               Site{30.5,-97.8,200},Site{0,179.9,0},Site{89.8,-179.9,10000},
                               Site{-89.8,50,-1000}}) {
            for(const double dt:{0.,300.,1800.}) {
                const auto point=orbit.at(t+dt,center);
                check(point.has_value(),"missing center position");
                const auto same=reception_bound(*point,center,0);
                check(same&&same->range_km==point->range_km&&
                      same->elevation_deg==point->elevation_deg,"point changed");
                for(const unsigned radius:{5u,50u,200u,500u,5000u}) {
                    const auto bound=reception_bound(*point,center,radius);
                    check(bound.has_value(),"missing regional bound");
                    const auto rate=projected_rate_error_km_s(*point,radius);
                    check(std::isfinite(rate),"Missing projected regional velocity bound");
                    for(const double fraction:{0.,.5,1.})for(int bearing=0;bearing<360;bearing+=45)
                        for(const double altitude:{-1000.,0.,10000.}) {
                            const auto site=reception_site(center,
                                radius*1.609344/6371.0088*fraction,bearing*rad,altitude);
                            const auto actual=orbit.at(t+dt,site);
                            check(actual&&actual->range_km<=bound->range_km+1e-6,
                                  "reception range bound violated");
                            check(actual->elevation_deg>=bound->elevation_deg-1e-6,
                                  "reception elevation bound violated");
                            check(std::abs(actual->range_rate_km_s-point->range_rate_km_s)<=rate+1e-9,
                                  "Projected velocity bound missed an observer in the disk");
                        }
                }
            }
        }
    }
    Position p{};
    p.latitude_deg=0;p.longitude_deg=0;p.altitude_km=600;p.range_km=600;p.elevation_deg=90;
    check(std::isinf(projected_rate_error_km_s(p,200)),"Unknown velocity accepted");
    p.fixed_speed_km_s=7;p.fixed_up_km_s=0;
    check(std::isinf(projected_rate_error_km_s(p,-1))&&projected_rate_error_km_s(p,500)==14,
          "Invalid or near-zero minimum range produced a narrow Doppler bound");
    p.fixed_up_km_s=8;
    check(std::isinf(projected_rate_error_km_s(p,200)),"Inconsistent vertical projection accepted");
    check(reception_bound(p,{0,0,0},5).has_value(),"valid receiver");
    check(!reception_bound(p,{0,0,10001},5)&&!reception_bound(p,{91,0,0},5),
          "unsupported receiver accepted");
    p.range_km=0;
    check(!reception_bound(p,{0,0,0},0),"invalid range accepted");
}

void projected_common_height_bound() {
    const auto elements=builtin_elements();
    const auto& e=elements.at(44909);
    const Orbit orbit(e.line1,e.line2);
    const double t=orbit.epoch_utc()+600.;
    const auto subpoint=orbit.at(t,{});
    check(subpoint.has_value(),"missing projection fixture");
    const Site sub{ subpoint->latitude_deg,subpoint->longitude_deg,0. };
    bool tightened=false;
    for(const double wanted_elevation:{89.,5.,.05}) {
        // Walk east from the sub-satellite point to establish overhead, near
        // horizon, and grazing geometries from actual propagated positions.
        double lo=0.,hi=3000.;
        for(;;) {
            const Site candidate=reception_site(sub,hi/6371.0088,std::numbers::pi/2,0.);
            const auto p=orbit.at(t,candidate);
            check(p.has_value(),"missing elevation bracket position");
            if(p->elevation_deg<=wanted_elevation)break;
            hi*=1.5;
            check(hi<19000.,"could not bracket requested elevation geometry");
        }
        Site center_site=sub;
        for(int i=0;i<55;++i) {
            const double distance=(lo+hi)*.5;
            const Site candidate=reception_site(sub,distance/6371.0088, std::numbers::pi/2,0.);
            const auto p=orbit.at(t,candidate);
            check(p.has_value(),"missing sampled center");
            if(p->elevation_deg>wanted_elevation)lo=distance;else hi=distance;
            center_site=candidate;
        }
        const auto center=orbit.at(t,center_site);
        if(!center||std::abs(center->elevation_deg-wanted_elevation)>=.1)
            throw std::runtime_error("could not form requested elevation geometry: target="+
                std::to_string(wanted_elevation)+" actual="+
                std::to_string(center?center->elevation_deg:-999.));
        for(const double radius:{5.,50.,200.}) {
            const auto bound=rx_region_bounds(*center,radius);
            check(std::isfinite(bound.rate_error_km_s),"common-height bound unavailable");
            const double displacement=radius*mile_km*1.002;
            const double change=displacement<center->range_km?
                2*std::sin(.5*std::asin(displacement/center->range_km)):2.;
            const double old=center->fixed_speed_km_s*change;
            check(bound.rate_error_km_s<=old+1e-12&&
                  std::abs(region_bounds(*center,radius).rate_error_km_s-old)<1e-12,
                  "RX projection changed the conservative uplink bound");
            tightened=tightened||bound.rate_error_km_s<old-1e-8;
            for(const double fraction:{.5,1.})for(int bearing=0;bearing<360;bearing+=15) {
                const Site site=reception_site(center_site,
                    radius*mile_km/6410.*fraction,bearing*rad,center_site.altitude_m);
                const auto actual=orbit.at(t,site);
                check(actual&&std::abs(actual->range_rate_km_s-center->range_rate_km_s)<=
                      bound.rate_error_km_s+1e-9,
                      "common-height projected bound missed a sampled station");
            }
        }
    }
    check(tightened,"actual projections did not tighten any sampled geometry");

    // Warped/missing ECEF velocity remains on the conservative speed-only
    // path. Elevation is independent of that optimization.
    auto fallback=*orbit.at(t,sub);
    const double radius=50.;
    const auto valid=rx_region_bounds(fallback,radius);
    fallback.fixed_speed_km_s=-1.;
    fallback.fixed_up_km_s=std::numeric_limits<double>::quiet_NaN();
    const auto unavailable=rx_region_bounds(fallback,radius);
    const double displacement=radius*mile_km*1.002;
    constexpr double a=6378.137,e2=6.6943799901413165e-3;
    const double lat=fallback.latitude_deg*rad;
    const double n=a/std::sqrt(1-e2*std::sin(lat)*std::sin(lat));
    const double satellite_r=std::hypot((n+fallback.altitude_km)*std::cos(lat),
        (n*(1-e2)+fallback.altitude_km)*std::sin(lat));
    const double min_curvature=a*(1-e2);
    const double speed=1.003*std::sqrt(2*398600.4418/
        std::max(min_curvature,satellite_r-6.))+
        7.29211514670698e-5*(satellite_r+6.);
    const double range=fallback.range_km-.5*speed;
    const double change=displacement<range?
        2*std::sin(.5*std::asin(displacement/range)):2.;
    check(std::abs(unavailable.rate_error_km_s-speed*change)<1e-10,
          "missing velocity did not retain the conservative fallback");
    check(unavailable.elevation_error_deg==valid.elevation_error_deg,
          "velocity availability changed visibility bound");
    check(region_bounds(fallback,0).rate_error_km_s==0,
          "exact site gained a nonzero Doppler uncertainty");
}

void clicks() {
    check(region_miles.front()==5 && region_miles.back()==500, "radius choices");
    check(same_region_click({0,179.99,0},{0,-179.99,100},2000,1000), "date line click");
    check(same_region_click({0,0,0},{0,.07,0},100000,50000), "five-mile minimum");
    check(!same_region_click({0,0,0},{0,.1,0},100000,50000), "outside five miles");
    check(same_region_click({0,0,0},{0,.5,0},2000,1000), "four-pixel tolerance");
    check(!same_region_click({0,0,0},{0,1,0},2000,1000), "outside pixel tolerance");
    check(same_region_click({90,0,0},{90,180,0},2000,1000), "pole click");
    check(!same_region_click({0,0,0},{91,0,0},2000,1000), "invalid latitude");
    check(!same_region_click({0,0,0},{0,0,0},1,1000), "invalid viewport");
    check(!same_region_click({0,0,0},{0,std::numeric_limits<double>::quiet_NaN(),0},2000,1000),
          "NaN coordinate");
}

void containment() {
    const auto elements = builtin_elements();
    for (const auto& [id, el] : elements) {
        (void)id;
        Orbit orbit(el.line1, el.line2);
        for (const Site site : {Site{0,179.95,0}, Site{89.8,-179.9,10000},
                                Site{-89.8,50,-500}, Site{40,-78,0}}) {
            for (const double time_offset : {0., 1200., 3500., 86400.}) {
                const double utc = orbit.epoch_utc()+time_offset;
                for (const Adjustment adj : {Adjustment{}, Adjustment{240,.003,utc}}) {
                    const auto center = adjusted_position(orbit,utc,site,adj);
                    check(center.has_value(), "center propagation");
                    for (const auto radius : region_miles) {
                        const auto bound = region_bounds(*center,radius);
                        check(std::isfinite(bound.rate_error_km_s) &&
                              std::isfinite(bound.elevation_error_deg), "finite bounds");
                        for (const double fraction : {.25,.75,1.}) {
                            for (int bearing=0; bearing<360; bearing+=30) {
                                const auto point = within(site,radius*mile_km*fraction,bearing*rad);
                                const auto other = adjusted_position(orbit,utc,point,adj);
                                check(other.has_value(), "disk propagation");
                                check(std::abs(other->range_rate_km_s-center->range_rate_km_s) <=
                                      bound.rate_error_km_s+1e-6, "range-rate bound violated");
                                check(std::abs(other->elevation_deg-center->elevation_deg) <=
                                      bound.elevation_error_deg+1e-6, "elevation bound violated");
                                // The same bound is usable as a frequency error in Hz.
                                check(std::abs(other->range_rate_km_s-center->range_rate_km_s)*435e6/c <=
                                      bound.rate_error_km_s*435e6/c+1e-3, "Doppler bound violated");
                            }
                        }
                    }
                }
            }
        }
    }
    Position p{};
    p.latitude_deg=0;p.longitude_deg=0;p.altitude_km=400;p.range_km=400;
    check(region_bounds(p,0).rate_error_km_s==0, "zero radius");
    check(std::isinf(region_bounds(p,-1).rate_error_km_s), "negative radius");
    p.range_km=0;
    check(std::isinf(region_bounds(p,5).elevation_error_deg), "zero range");
}

void courtesy() {
    std::map<int,Orbit> orbits;
    for(const auto& [id,e]:builtin_elements()) orbits.emplace(id,Orbit(e.line1,e.line2));
    const Site site{30.5129,-97.8187,0};
    const double t=orbits.at(44909).epoch_utc()+50.;
    // The selected RS-44 uplink is near the AO-7 A band edge only
    // after the offset is applied. Both spacecraft are above the horizon.
    const auto selected=orbits.at(44909).at(t,site),other=orbits.at(7530).at(t,site);
    check(selected&&other&&selected->elevation_deg>5&&other->elevation_deg>5,
          "overlap geometry fixture");
    const auto hit=courtesy_overlap(0,-15000,orbits,site,5,t,t+10);
    check(hit&&hit->index==3&&!hit->uncertain,"actual uplink overlap");
    check(!courtesy_overlap(0,0,orbits,site,5,t,t+10),"offset ignored");
    check(!courtesy_overlap(2,0,orbits,site,5,t,t+10),"unrelated GEO band");
    check(fragile_overlap(0,-15000,orbits,site,5,t-600,t)&&
          !fragile_overlap(0,0,orbits,site,5,t,t+10)&&
          fragile_overlap(0,0,orbits,site,5,t,t+10,{},nullptr,{-20000,500}),
          "AO-7 avoidance missed a partial window or the occupied RF edge");
    check(fragile_overlap(3,0,orbits,site,5,t,t)&&fragile_overlap(4,0,orbits,site,5,t,t)&&
          !fragile_overlap(5,0,orbits,site,5,t,t)&&!fragile_overlap(2,0,orbits,site,5,t,t),
          "AO-7 modes were not isolated from AO-73 and the GEO band");
    check(!fragile_overlap(10,0,orbits,site,5,t,t)&&fragile_overlap(11,0,orbits,site,5,t,t),
          "FM frequencies were not checked against the AO-7 passband");
    check(fragile_overlap(0,0,orbits,site,5,t,t,{},nullptr,{100,-100})&&
          fragile_overlap(0,0,orbits,site,5,t,t,{},nullptr,{0,std::numeric_limits<double>::quiet_NaN()})&&
          fragile_overlap(0,0,orbits,site,5,t,t-1)&&fragile_overlap(999,0,orbits,site,5,t,t),
          "invalid geometry or spectrum incorrectly cleared the AO-7 guard");
    // Just after the nominal AO-7 set, a still-current fit for AO-7
    // alone puts it above the horizon. RS-44's own track is unchanged.
    const double after=1797698132.;
    std::map<int,Adjustment> fits{{7530,{-120,0,after}}};
    const auto& ao7=orbits.at(7530);
    check(ao7.at(after,site)->elevation_deg<0&&
          adjusted_position(ao7,after,site,fits.at(7530))->elevation_deg>0&&
          !courtesy_overlap(0,-24500,orbits,site,5,after,after+.5)&&
          courtesy_overlap(0,-24500,orbits,site,5,after,after+.5,{},&fits)&&
          fragile_overlap(0,-24500,orbits,site,5,after,after+.5,{},&fits),
          "candidate's independent phase correction ignored");
    fits.at(7530).reference_utc-=Adjustment::lifetime+1.;
    check(!courtesy_overlap(0,-24500,orbits,site,5,after,after+.5,{},&fits),
          "expired candidate adjustment changed exposure");
    const auto during=courtesy_overlap(0,-15000,orbits,site,5,t-600,t);
    check(during&&during->index==3,"overlap later in the window missed");
    const auto hidden=courtesy_overlap(0,-15000,orbits,site,5,t+4950,t+4960);
    check(!hidden&&!fragile_overlap(0,-15000,orbits,site,5,t+4950,t+4960),
          "below-horizon spacecraft counted as illuminated");
    check(!courtesy_overlap(0,-15000,orbits,site,5,t+8*86400.,t+8*86400.),
          "stale elements alone triggered attenuation below the horizon");
    check(!courtesy_overlap(0,0,orbits,site,5,t,std::numeric_limits<double>::infinity()),
          "unbounded time accepted as a physical sweep");
    const auto modes=catalog();
    for(std::size_t i=0;i<modes.size();++i) {
        const bool sensitive=i>=3&&i<=6;
        check(power_sensitive(modes[i])==sensitive,"power concern classification");
        const auto& orbit=orbits.at(modes[i].norad);
        const auto p=orbit.at(t,{});
        const Site overhead{p->latitude_deg,p->longitude_deg,0};
        const auto self=courtesy_overlap(i,0,orbits,overhead,5,t,t);
        if(modes[i].receive_only())
            check(!courtesy_overlap(i,145900000,orbits,overhead,5,t,t),
                  "beacon-only target acquired a fictitious uplink");
        if(sensitive)check(self.has_value(),"sensitive target itself was ignored");
        else if(i!=0)check(!self,"unaffected isolated target triggered courtesy");
    }
    const auto late=t+8*86400.;
    const auto p=orbits.at(7530).at(late,{});
    const auto old=courtesy_overlap(4,0,orbits,{p->latitude_deg,p->longitude_deg,0},5,late,late);
    check(old&&old->uncertain,"stale visible mode omitted or treated as certain");
    check(fragile_overlap(0,-15000,orbits,site,5,late,late)&&
          !fragile_overlap(0,4000,orbits,site,5,late,late),
          "stale elements must block only possible AO-7 overlaps");
    orbits.erase(7530);
    check(fragile_overlap(0,-15000,orbits,site,5,t,t)&&
          !fragile_overlap(0,4000,orbits,site,5,t,t),
          "missing elements must block only possible AO-7 overlaps");
    const auto missing=courtesy_overlap(0,-15000,orbits,site,5,t,t);
    check(missing&&missing->index==3&&missing->uncertain,"missing disabled candidate");
    check(!courtesy_overlap(999,0,orbits,site,5,t,t),"invalid target");
}
}

int main() {
    try {
        clicks();
        reception_containment();
        projected_common_height_bound();
        containment();
        courtesy();
        std::cout<<"Satellite region checks passed\n";
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
