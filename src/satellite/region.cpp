#include "datapump/satellite/region.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::satellite {
namespace {
constexpr double rad = std::numbers::pi / 180.;
constexpr double mile_km = 1.609344;
constexpr double a = 6378.137;
constexpr double e2 = 6.6943799901413165e-3;
// Minimum WGS-84 principal radius of curvature, at the equator.
constexpr double min_curvature = a * (1 - e2);
constexpr double mu = 398600.4418; // km^3/s^2
constexpr double omega = 7.29211514670698e-5; // rad/s
constexpr double mean_radius = 6371.0088;

bool coordinates(double lat, double lon) {
    return std::isfinite(lat) && std::isfinite(lon) &&
        std::abs(lat) <= 90 && std::abs(lon) <= 180;
}

// Radial-velocity change over a disk for an Earth-fixed satellite velocity.
// height_spread_km is zero when every receiver shares the center's ellipsoid
// height, or 11 km when receiver height is unknown in [-1, +10] km.
double projected_rate_error(const Position& p,double radius_miles,double height_spread_km) {
    constexpr double inf=std::numeric_limits<double>::infinity();
    const double speed=p.fixed_speed_km_s,radial=p.range_rate_km_s;
    if(!std::isfinite(speed)||speed<0||!std::isfinite(radial)||
       !std::isfinite(p.fixed_up_km_s)||!std::isfinite(p.elevation_deg)||
       std::abs(p.elevation_deg)>90||!std::isfinite(p.range_km)||p.range_km<=0||
       !std::isfinite(radius_miles)||radius_miles<0)return inf;

    // Resolve velocity perpendicular to the sight line into geodetic
    // vertical and horizontal components at the center of the area.
    const double up=p.fixed_up_km_s-radial*std::sin(p.elevation_deg*rad);
    const double horizontal2=speed*speed-radial*radial-up*up;
    if(horizontal2< -1e-10||std::abs(p.fixed_up_km_s)>speed+1e-10)return inf;

    // Bound the WGS-84 path length using a conservative 1.007 scale over the
    // mean-radius Earth. The extra height spread is zero for region_bounds
    // and 11 km for the independent unknown-terrain calibration bound.
    const double arc=1.007*radius_miles*mile_km;
    const double d=arc+height_spread_km;
    if(d>=p.range_km)return 2*speed;
    // A station displacement along the ellipsoid has little vertical
    // component. Retain the tighter terrain-aware bound near the horizon.
    const double nearest=p.range_km-d;
    const double vertical=arc*arc/(2*6334.)+height_spread_km;
    const double horizontal=std::sqrt(std::max(0.,horizontal2));
    const double change=d/nearest;
    const double surface=(horizontal*d+std::abs(up)*vertical)/nearest+
        .5*std::abs(radial)*change*change;
    return std::min(surface,sight_rate_error_km_s(p,d));
}
}

double sight_rate_error_km_s(const Position& p,double d) {
    const double speed=p.fixed_speed_km_s,radial=p.range_rate_km_s;
    if(!std::isfinite(speed)||speed<0||!std::isfinite(radial)||std::abs(radial)>speed+1e-10||
       !std::isfinite(p.range_km)||p.range_km<=0||!std::isfinite(d)||d<0)
        return std::numeric_limits<double>::infinity();
    if(d>=p.range_km)return 2*speed;
    // The sight direction changes by at most asin(d/range). The transverse
    // projection changes by sin(angle), the radial one by 1-cos(angle).
    const double transverse=std::sqrt(std::max(0.,speed*speed-radial*radial));
    const double sine=d/p.range_km;
    return transverse*sine+
        std::abs(radial)*sine*sine/(1+std::sqrt(std::max(0.,1.-sine*sine)));
}

std::optional<Position> reception_bound(const Position& p, Site center, unsigned radius_miles) {
    if (!coordinates(center.latitude_deg,center.longitude_deg) ||
        !coordinates(p.latitude_deg,p.longitude_deg) ||
        !std::isfinite(center.altitude_m) || !std::isfinite(p.altitude_km) ||
        !std::isfinite(p.range_km) || p.range_km<=0 ||
        !std::isfinite(p.elevation_deg) || std::abs(p.elevation_deg)>90)
        return {};
    if (radius_miles==0) return p;
    // A single bound covers ordinary terrestrial stations without needing
    // terrain data for every potential receiver. Refuse unsupported heights.
    if (center.altitude_m < -1000 || center.altitude_m > 10000 || p.altitude_km<10)
        return {};
    const double lat=center.latitude_deg*rad, sublat=p.latitude_deg*rad;
    const double dlon=std::remainder(p.longitude_deg-center.longitude_deg,360.)*rad;
    const double hav=std::clamp(std::pow(std::sin((sublat-lat)*.5),2)+
        std::cos(lat)*std::cos(sublat)*std::pow(std::sin(dlon*.5),2),0.,1.);
    const double separation=2*std::asin(std::sqrt(hav));
    const double theta=std::min(std::numbers::pi,separation+radius_miles*mile_km/mean_radius);

    // WGS-84's largest principal radius of curvature is below 6400 km.
    // Along a great circle of surface normals, the surface displacement has
    // length <= (6400 + g)*theta. Its projection onto the final normal is
    // between 0 and (6400 + g)*(1-cos(theta)). This gives an upper range
    // bound after adding the altitude difference along that normal. Using
    // theta instead of the chord also covers the ellipsoid's varying radii.
    constexpr double r=6400.,gmax=10.,gmin=-1.;
    const double h=p.altitude_km,delta=h-gmin;
    const double arc=(r+gmax)*theta;
    const double range=std::sqrt(delta*delta+arc*arc+
        2*delta*(r+gmax)*(1-std::cos(theta)));
    // Project onto the initial normal. The maximum possible loss in this
    // projection uses the largest curvature radius and the highest observer.
    const double vertical=(r+h)*std::cos(theta)-r-gmax;
    if (!std::isfinite(range) || range<=0 || !std::isfinite(vertical)) return {};
    auto result=p;
    result.range_km=std::max(range,p.range_km);
    // For negative projections use a lower distance bound. Ellipsoidal
    // height is signed distance to the reference surface, so the separation
    // between two such heights is at least h-gmax. This continuous extension
    // also lets the pass finder refine a maximum near the horizon.
    const double divisor=vertical>=0?result.range_km:h-gmax;
    const double elevation=divisor>0?
        std::asin(std::clamp(vertical/divisor,-1.,1.))/rad:-90.;
    result.elevation_deg=std::min(elevation,p.elevation_deg);
    return result;
}

RegionBounds region_bounds(const Position& center, double radius_miles) {
    constexpr double inf = std::numeric_limits<double>::infinity();
    if (!coordinates(center.latitude_deg, center.longitude_deg) ||
        !std::isfinite(center.altitude_km) || center.altitude_km <= -min_curvature ||
        !std::isfinite(center.range_km) || center.range_km <= 0 ||
        !std::isfinite(radius_miles) || radius_miles < 0)
        return {inf, inf};
    if (radius_miles == 0) return {0, 0};

    const double lat = center.latitude_deg * rad;
    const double s = std::sin(lat), c = std::cos(lat);
    const double n = a / std::sqrt(1 - e2*s*s);
    const double h = center.altitude_km;
    const double satellite_r = std::hypot((n+h)*c, (n*(1-e2)+h)*s);
    if (!std::isfinite(satellite_r) || satellite_r <= 0) return {inf, inf};

    const double arc = radius_miles * mile_km;
    // The length of a constant-height curve is at most (1+|h|/Rmin)
    // times its surface length. Round up for the stated 10 km height limit.
    const double displacement = arc * 1.002;
    // A stationary observer sees a projection of the common Earth-fixed
    // velocity. Using its norm avoids a spurious multi-kHz sweep for GEO.
    // For time-warped finite differences allow for orbital motion over
    // the half-second stencil and use a bound on the speed over that arc.
    const bool known = std::isfinite(center.fixed_speed_km_s) && center.fixed_speed_km_s >= 0;
    const double speed = known ? center.fixed_speed_km_s :
        1.003 * std::sqrt(2 * mu / std::max(min_curvature, satellite_r-6.)) + omega * (satellite_r+6.);
    const double range = center.range_km - (known ? 0. : .5*speed);
    const double unit_change = displacement < range ?
        2 * std::sin(.5 * std::asin(displacement / range)) : 2.;
    // An angular change in sight direction is at most asin(d/r) for d<r.
    // The ellipsoid normal rotates by <= surface arc / minimum curvature.
    const double sight_angle = displacement < center.range_km ?
        std::asin(std::clamp(displacement / center.range_km, 0., 1.)) : std::numbers::pi;
    const double elevation = std::min(180., (sight_angle + arc/min_curvature) / rad);
    return {speed * unit_change, elevation};
}

RegionBounds rx_region_bounds(const Position& center, double radius_miles) {
    auto bound=region_bounds(center,radius_miles);
    if(std::isfinite(bound.rate_error_km_s))
        bound.rate_error_km_s=std::min(bound.rate_error_km_s,projected_rate_error(center,radius_miles,0.));
    return bound;
}

double projected_rate_error_km_s(const Position& p, double radius_miles) {
    return projected_rate_error(p,radius_miles,11.);
}

bool same_region_click(Site previous, Site candidate, unsigned width, unsigned height) {
    if (!coordinates(previous.latitude_deg, previous.longitude_deg) ||
        !coordinates(candidate.latitude_deg, candidate.longitude_deg) || width < 2 || height < 2)
        return false;
    const double dlat = candidate.latitude_deg - previous.latitude_deg;
    const double dlon = std::remainder(candidate.longitude_deg - previous.longitude_deg, 360.);
    const double dx = dlon * (width-1) / 360.;
    const double dy = dlat * (height-1) / 180.;
    if (std::hypot(dx, dy) <= 4.) return true;
    const double slat = std::sin(dlat * rad / 2);
    const double slon = std::sin(dlon * rad / 2);
    const double hav = std::clamp(slat*slat +
        std::cos(previous.latitude_deg*rad)*std::cos(candidate.latitude_deg*rad)*slon*slon, 0., 1.);
    const double distance = 2 * mean_radius * std::asin(std::sqrt(hav));
    return distance <= 5 * mile_km;
}

} // namespace datapump::satellite
