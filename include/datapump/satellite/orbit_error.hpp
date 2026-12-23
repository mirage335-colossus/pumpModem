#pragma once

#include "datapump/satellite/recovery.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::satellite {

struct OrbitError {
    double hz;
    bool from_fit;
};

// Reference displacement in seconds, using the mean circular speed.
inline double phase_seconds(const Orbit& orbit,double altitude_km,double age_seconds) {
    const double km=1+std::abs(age_seconds)/86400.;
    return km*orbit.period_seconds()/(2*std::numbers::pi*(6378.137+altitude_km));
}

// What would be left by raw TLE tracking on the receive leg? A currently
// supported local phase fit can supply a comparison. In its absence TLEs
// have no covariance. Show a labeled along-track sensitivity scenario,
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
    // Engineering sensitivity only: 1 km at epoch, plus 1 km per
    // elapsed day. Approximate local speed with the mean circular speed.
    const double seconds=phase_seconds(orbit,nominal->altitude_km,utc-orbit.epoch_utc());
    const auto early=delta({-seconds,0,utc}),late=delta({seconds,0,utc});
    if(!early||!late)return {};
    return OrbitError{std::max(*early,*late),false};
}
} // namespace datapump::satellite
