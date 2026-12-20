#include "datapump/satellite/catalog.hpp"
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
}

int main() {
    try {
        clicks();
        containment();
        std::cout<<"Satellite region checks passed\n";
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
