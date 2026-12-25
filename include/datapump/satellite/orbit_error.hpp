#pragma once

#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/region.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::satellite {

struct OrbitError {
    double hz;
    bool from_fit;
};

struct Displacement {
    double km;
    bool historical;
    bool spatial=false; // retain the 3-D scenario even past the archive horizon
};

// Forward SGP4 consistency, not a covariance or a correction to the elements.
// See _ref/satellite/Astra-6.3/forecast-aging.md for the dated archive replay.
// Constant mean-motion error gives linear growth and a drag mismatch gives
// approximately quadratic growth. Keep a kilometre of initial uncertainty.
inline Displacement forecast_displacement(const Orbit& orbit,double age_seconds) {
    const double days=std::abs(age_seconds)/86400.;
    const double generic=1.+days;
    if(age_seconds<0||!orbit.published())return {generic,false};
    const auto gp=orbit.gp();
    const auto matches=[&](double motion,double inclination,double eccentricity) {
        return std::abs(gp.revs_per_day-motion)<=.005&&
               std::abs(gp.inclination_deg-inclination)<=.1&&
               std::abs(gp.eccentricity-eccentricity)<=.001&&std::abs(gp.bstar)<=.0002;
    };
    double curvature=0;
    switch(gp.norad) {
    case 7530:  if(matches(12.537,101.98,.0012))curvature=.013;break; // AO-7 A and B
    case 44909: if(matches(12.797,82.52,.0218))curvature=.023;break;  // RS-44
    case 24278: if(matches(13.532,98.51,.0349))curvature=.035;break;  // FO-29
    // The lower orbits showed much larger excursions. Use these only to
    // widen a search. Current drag conditions can be worse than the archive.
    case 27607: curvature=1.;break;  // SO-50
    case 44881: curvature=.5;break;  // TO-108
    case 39444: curvature=1.7;break; // AO-73
    case 43803: curvature=1.7;break; // JO-97
    }
    // Never improve the generic case outside the characterized range.
    // Keep growing beyond the crossover, rather than reverting to a
    // *smaller* error as the ephemeris gets even older.
    double km=curvature?1.+curvature*days*days:generic;
    const bool historical=curvature&&days<=84.;
    if(!historical||curvature>=.5)km=std::max(km,generic);
    // A recent disagreement between two local publications is a one-way
    // guard. A single good update cannot confer greater confidence.
    return {std::max(km,1.+orbit.disagreement_km_day()*days),historical,
            curvature>0||orbit.disagreement_km_day()>0};
}

// Away from culmination a phase shift can have almost no effect on radial
// speed even when an equally large cross-track displacement matters. Allow
// the full sight-line rotation plus a velocity change on the circular-orbit
// scale n*d. The latter is a sensitivity assumption, not a velocity bound.
inline double spatial_rate_error_km_s(const Orbit& orbit,const Position& p,Displacement d) {
    if(!d.spatial)return 0.;
    const double sight=p.fixed_speed_km_s>=0?sight_rate_error_km_s(p,d.km):
        region_bounds(p,d.km/1.609344).rate_error_km_s;
    return sight+2*std::numbers::pi*d.km/orbit.period_seconds();
}

inline double phase_seconds(const Orbit& orbit,double altitude_km,double age_seconds) {
    const double km=forecast_displacement(orbit,age_seconds).km;
    return km*orbit.period_seconds()/(2*std::numbers::pi*(6378.137+altitude_km));
}

// What would be left by raw TLE tracking on the receive leg? A currently
// supported local phase fit can supply a comparison. In its absence TLEs
// have no covariance. Show a labeled orbit sensitivity scenario,
// not an accuracy guarantee or a measurement of an unknown transmitter.
inline std::optional<OrbitError> orbit_error(const Orbit& orbit,Site site,double utc,
                                             double downlink_hz,Adjustment fit={}) {
    if(!(std::isfinite(downlink_hz)&&downlink_hz>0&&std::isfinite(utc)))return {};
    const auto nominal=orbit.at(utc,site);
    if(!nominal)return {};
    const auto delta=[&](Adjustment a)->std::optional<double> {
        const auto p=adjusted_position(orbit,utc,site,a);
        if(!p)return {};
        const double hz=downlink_hz*std::abs(p->range_rate_km_s-nominal->range_rate_km_s)/299792.458;
        if(!std::isfinite(hz))return {};
        return hz;
    };
    if(fit!=Adjustment{}&&fit.current(utc)) {
        if(auto shift=delta(fit))return OrbitError{*shift,true};
    }
    const double seconds=phase_seconds(orbit,nominal->altitude_km,utc-orbit.epoch_utc());
    if(!(seconds>0&&seconds<orbit.period_seconds()/4))return {};
    const auto early=delta({-seconds,0,utc}),late=delta({seconds,0,utc});
    if(!early||!late)return {};
    const double spatial=spatial_rate_error_km_s(orbit,*nominal,
        forecast_displacement(orbit,utc-orbit.epoch_utc()))*downlink_hz/299792.458;
    if(!std::isfinite(spatial))return {};
    return OrbitError{std::max({*early,*late,spatial}),false};
}
} // namespace datapump::satellite
