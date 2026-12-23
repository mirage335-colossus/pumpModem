#include "datapump/satellite/illumination.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::satellite {
namespace {
constexpr double rad = std::numbers::pi / 180.;
constexpr double earth_a = 6378.137;
constexpr double earth_f = 1. / 298.257223563;
constexpr double earth_e2 = earth_f * (2. - earth_f);
constexpr double inverse_b2 = 1. / (1. - earth_e2);
constexpr double au_km = 149597870.7;
constexpr double sun_radius_km = 695700.;

struct Vector {
    double x, y, z;
};
Vector operator-(Vector a, Vector b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vector operator*(Vector a, double b) { return {a.x*b,a.y*b,a.z*b}; }
double dot(Vector a, Vector b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
double norm(Vector a) { return std::sqrt(dot(a,a)); }
double ellipsoid_dot(Vector a, Vector b) {
    return a.x*b.x+a.y*b.y+inverse_b2*a.z*b.z;
}

// USNO approximate apparent solar coordinates of date, rotated by the same
// GMST convention as Orbit. All positions are Earth-fixed, in km.
Vector sun_position(double utc) {
    const double d = (utc - 946728000.) / 86400.;
    const double g = std::remainder(357.529 + .98560028*d, 360.)*rad;
    const double q = std::remainder(280.459 + .98564736*d, 360.);
    const double l = (q + 1.915*std::sin(g) + .020*std::sin(2*g))*rad;
    const double e = (23.439 - .00000036*d)*rad;
    const double distance = au_km*(1.00014-.01671*std::cos(g)-.00014*std::cos(2*g));
    const Vector equatorial{distance*std::cos(l),distance*std::cos(e)*std::sin(l),
                            distance*std::sin(e)*std::sin(l)};
    const double t = (utc - 946728000.) / (36525.*86400.);
    const double sidereal_seconds = 67310.54841 + (876600.*3600.+8640184.812866)*t
                                    + .093104*t*t - 6.2e-6*t*t*t;
    const double angle = std::remainder(sidereal_seconds*(2*std::numbers::pi/86400.),
                                        2*std::numbers::pi);
    const double c = std::cos(angle), s = std::sin(angle);
    return {c*equatorial.x+s*equatorial.y,-s*equatorial.x+c*equatorial.y,equatorial.z};
}

Vector spacecraft_position(const Position& p) {
    const double lat=p.latitude_deg*rad, lon=p.longitude_deg*rad;
    const double s=std::sin(lat), c=std::cos(lat);
    const double n=earth_a/std::sqrt(1.-earth_e2*s*s);
    return {(n+p.altitude_km)*c*std::cos(lon),(n+p.altitude_km)*c*std::sin(lon),
            (n*(1.-earth_e2)+p.altitude_km)*s};
}

// Area of overlap of two apparent circular disks in the tangent plane.
double visible_disk(double earth, double sun, double separation) {
    if (separation >= earth+sun) return 1.;
    if (separation <= earth-sun) return 0.;
    const double d=separation, a=earth, b=sun;
    const double x=std::clamp((d*d+a*a-b*b)/(2*d*a),-1.,1.);
    const double y=std::clamp((d*d+b*b-a*a)/(2*d*b),-1.,1.);
    const double product=(-d+a+b)*(d+a-b)*(d-a+b)*(d+a+b);
    const double overlap=a*a*std::acos(x)+b*b*std::acos(y)
                         -.5*std::sqrt(std::max(0.,product));
    return std::clamp(1.-overlap/(std::numbers::pi*b*b),0.,1.);
}
} // namespace

std::optional<SolarDirection> solar_direction(double utc) {
    if (!std::isfinite(utc) || utc < -2208988800. || utc >= 4133980800.) return {};
    const auto p=sun_position(utc);
    const double length=norm(p);
    return SolarDirection{p.x/length,p.y/length,p.z/length};
}

double sunlight_fraction(const Position& p, double utc) {
    // The approximation is intended for near-Earth satellites. Reject
    // invalid coordinates and dates outside the supported ephemeris interval.
    if (!std::isfinite(utc) || utc < -2208988800. || utc >= 4133980800. ||
        !std::isfinite(p.latitude_deg) || std::abs(p.latitude_deg)>90. ||
        !std::isfinite(p.longitude_deg) || std::abs(p.longitude_deg)>180. ||
        !std::isfinite(p.altitude_km) || p.altitude_km<=0. || p.altitude_km>100000.)
        return 0.;
    const Vector r=spacecraft_position(p);
    const double radius=norm(r);
    const Vector toward_earth=r*(-1./radius);
    const Vector to_sun=sun_position(utc)-r;
    const double distance=norm(to_sun);
    const Vector sun=to_sun*(1./distance);
    const double solar_radius=std::asin(sun_radius_km/distance);
    const double cosine=std::clamp(dot(toward_earth,sun),-1.,1.);
    // Conservative bounds for the WGS-84 limb. Most samples need no
    // occultation calculation.
    const double separation=std::acos(cosine);
    const double outer=std::asin(std::min(1.,earth_a/radius));
    const double inner=std::asin(std::min(1.,earth_a*(1.-earth_f)/radius));
    if (separation>=outer+solar_radius) return 1.;
    if (separation<=inner-solar_radius) return 0.;

    // Solve the ray/ellipsoid tangency equation in the plane containing
    // the spacecraft, geocenter and solar center. For the small solar disk
    // the local limb can be approximated by this apparent circular radius.
    const Vector u=(sun-toward_earth*cosine);
    const double length=norm(u);
    if (length<1e-15) return separation>std::numbers::pi/2 ? 1. : 0.;
    const Vector transverse=u*(1./length);
    const Vector scaled=r*(1./earth_a);
    const double k=ellipsoid_dot(scaled,scaled)-1.;
    const double b0=ellipsoid_dot(scaled,toward_earth);
    const double b1=ellipsoid_dot(scaled,transverse);
    const double d0=b0*b0-ellipsoid_dot(toward_earth,toward_earth)*k;
    const double d1=b0*b1-ellipsoid_dot(toward_earth,transverse)*k;
    const double d2=b1*b1-ellipsoid_dot(transverse,transverse)*k;
    const double denominator=std::sqrt(std::max(0.,d1*d1-d2*d0))-d1;
    if (!(denominator>0.)) return separation>outer ? 1. : 0.;
    const double earth_radius=std::atan(std::max(0.,d0/denominator));
    return visible_disk(earth_radius,solar_radius,separation);
}
} // namespace datapump::satellite
