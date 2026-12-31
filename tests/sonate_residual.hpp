#pragma once

#include "datapump/satellite/recovery.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace sonate_study {
namespace satellite = datapump::satellite;

struct Residual {
    double separation_km;
    double shift_s;
    double transverse_km;
    double velocity_km_s;
};

namespace detail {
struct Vec3 { double x,y,z; };
inline Vec3 operator-(Vec3 a,Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec3 operator*(Vec3 a,double k) { return {a.x*k,a.y*k,a.z*k}; }
inline double dot(Vec3 a,Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline double norm(Vec3 a) { return std::sqrt(dot(a,a)); }

// Convert the subpoint's geodetic latitude, east longitude, and altitude to
// Earth-fixed Cartesian kilometres. WGS-84 is used consistently at both ends.
inline Vec3 ecef(const satellite::Position& p) {
    constexpr double a=6378.137, e2=6.6943799901413165e-3;
    if(!std::isfinite(p.latitude_deg)||!std::isfinite(p.longitude_deg)||
       !std::isfinite(p.altitude_km))
        throw std::runtime_error("invalid SONATE geodetic position");
    const double lat=p.latitude_deg*std::numbers::pi/180.;
    const double lon=p.longitude_deg*std::numbers::pi/180.;
    const double s=std::sin(lat),c=std::cos(lat),n=a/std::sqrt(1.-e2*s*s);
    const double h=p.altitude_km;
    return {(n+h)*c*std::cos(lon),(n+h)*c*std::sin(lon),(n*(1.-e2)+h)*s};
}

inline std::optional<satellite::Position> shifted(const satellite::Orbit& orbit,
        double utc,double seconds) {
    // adjusted_position rotates the observer frame with Earth while applying
    // an orbital phase shift, so returned coordinates remain Earth-fixed at utc.
    return satellite::adjusted_position(orbit,utc,{0,0,0},{seconds,0,utc});
}

inline Vec3 velocity(const satellite::Orbit& orbit,double utc,double shift) {
    // A centred one-second difference is small relative to the orbit while
    // suppressing SGP4 timestamp quantization at the TLE epoch.
    constexpr double h=.5;
    const auto before=shifted(orbit,utc-h,shift).value();
    const auto after=shifted(orbit,utc+h,shift).value();
    return (ecef(after)-ecef(before))*(1./(2*h));
}
} // namespace detail

// Compare two independent element publications at the later epoch. The older
// orbit is phase-aligned by a bounded search over half a revolution. The
// remaining position residual is retained as a transverse error proxy.
inline Residual residual(const satellite::Orbit& first,const satellite::Orbit& later) {
    const double utc=later.epoch_utc();
    const auto target=later.at(utc,{0,0,0});
    if(!target||!std::isfinite(utc))throw std::runtime_error("invalid SONATE comparison epoch");
    const auto reference=detail::ecef(*target);
    const double half=first.period_seconds()*.5;
    if(!(half>0&&std::isfinite(half)))throw std::runtime_error("invalid SONATE orbital period");
    const auto separation=[&](double shift) {
        const auto p=detail::shifted(first,utc,shift);
        if(!p)throw std::runtime_error("invalid phase-shifted SONATE position");
        return detail::norm(detail::ecef(*p)-reference);
    };

    // A coarse global scan avoids assuming the local minimum's location.
    constexpr int pieces=32;
    int best=0;
    double best_distance=std::numeric_limits<double>::infinity();
    for(int i=0;i<=pieces;++i) {
        const double tau=-half+2*half*i/pieces;
        const double d=separation(tau);
        if(d<best_distance) {best=i;best_distance=d;}
    }
    double lo=-half+2*half*std::max(0,best-1)/pieces;
    double hi=-half+2*half*std::min(pieces,best+1)/pieces;
    constexpr double invphi=.6180339887498948482;
    double x1=hi-invphi*(hi-lo),x2=lo+invphi*(hi-lo);
    double f1=separation(x1),f2=separation(x2);
    for(int i=0;i<64;++i) {
        if(f1>f2) {lo=x1;x1=x2;f1=f2;x2=lo+invphi*(hi-lo);f2=separation(x2);}
        else {hi=x2;x2=x1;f2=f1;x1=hi-invphi*(hi-lo);f1=separation(x1);}
    }
    const double original=separation(0);
    const double tau=(lo+hi)*.5;
    const auto aligned=detail::ecef(detail::shifted(first,utc,tau).value());
    const auto delta=aligned-reference;
    const double distance=detail::norm(delta);
    const auto v=detail::velocity(later,utc,0);
    const auto u=detail::velocity(first,utc,tau);
    if(!(std::isfinite(original)&&std::isfinite(distance)&&std::isfinite(tau)&&
         std::isfinite(detail::norm(v))&&std::isfinite(detail::norm(u-v))))
        throw std::runtime_error("non-finite SONATE residual");
    return {original,tau,distance,
            detail::norm(u-v)};
}
} // namespace sonate_study
