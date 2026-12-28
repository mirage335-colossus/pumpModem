#pragma once

#include "datapump/satellite/recovery.hpp"

namespace datapump::satellite {

// Matrix scheduling policy only. Illumination history is computed from
// the specified ephemeris and UTC. No telemetry or synthetic bus state.
bool ao73_thermal_eligible(const Orbit&,double utc,Adjustment = {});

// Positive RF displacement on the downlink of the inverting transponder
// for a fixed uplink. This is a starting point for acquisition, not an
// uplink trim or a lower bound on the receiver's search interval.
double ao73_acquisition_prior_hz(const Orbit&,double utc,Adjustment = {});

} // namespace datapump::satellite
