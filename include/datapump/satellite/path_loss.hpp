#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::satellite {
inline double free_space_loss_db(double hz,double km) {
    return 20*std::log10(4*std::numbers::pi*km*hz/299792.458);
}
inline constexpr double polarization_allowance_db=3.;
// Shared illustrative propagation assumptions. A site-specific horizon
// mask and the actual antenna pattern are unknown.
inline double path_loss_db(double hz,double km,double elevation_deg) {
    const double low=std::max(0.,1.-elevation_deg/30.);
    return free_space_loss_db(hz,km)+polarization_allowance_db+6*low*low;
}
}
