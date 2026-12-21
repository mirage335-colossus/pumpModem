#pragma once

#include "datapump/satellite/simulation.hpp"
#include <ostream>
#include <stdexcept>

// At a given epoch, compare a change of elements against simulated
// perturbations of the older orbit. These are individual samples along
// a nonlinear Doppler curve. Their extrema need not occur at the endpoints.
inline void report_stress(std::ostream& out,const datapump::satellite::Orbit& parent,
                          const datapump::satellite::Orbit& reference,double utc,
                          const datapump::satellite::Site& site,double hz) {
    using namespace datapump::satellite;
    const auto p=parent.at(utc,site);
    const auto r=reference.at(utc,site);
    if(!p||!r)throw std::runtime_error("failed to propagate parent or reference");
    const auto delta=[&](const Position& q) {
        return -hz*(q.range_rate_km_s-p->range_rate_km_s)/299792.458;
    };
    out<<','<<delta(*r);
    for(auto scenario:{OrbitScenario::standard,OrbitScenario::early,OrbitScenario::late}) {
        const auto a=simulated_orbit_error(parent,utc,scenario);
        const auto q=adjusted_position(parent,utc,site,a);
        if(!q)throw std::runtime_error("failed to propagate simulated case");
        out<<','<<a.shift_seconds<<','<<delta(*q);
    }
}
inline constexpr auto stress_columns=",reference_minus_parent_hz,standard_s,standard_hz,early_s,early_hz,late_s,late_hz";
