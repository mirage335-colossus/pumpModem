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
