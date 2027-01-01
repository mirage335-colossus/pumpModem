#pragma once

#include "datapump/satellite/orbit.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::satellite {

// Operator declarations for LEO. Auto resolves to zero. Classify each
// broadside gain before applying losses, never the resulting net gain.
inline constexpr bool uses_vertical_antenna(double gain_dbi) {
    return gain_dbi<=5.;
}

// Planning scenario for an uncharacterized outdoor station. These are
// additional to free space, polarization and low-angle clutter. Do not
// apply the projection again to a simulated vector antenna field.
inline constexpr double installation_allowance_db=3.;
inline constexpr double vertical_loss_cap_db=12.;
inline double installed_loss_db(double elevation_deg) {
    const double field=std::cos(std::clamp(elevation_deg,0.,90.)*std::numbers::pi/180.);
    return installation_allowance_db+
        std::min(vertical_loss_cap_db,-20.*std::log10(std::max(field,1.e-12)));
}

// A disk's distant edge bounds range and low-elevation loss. Its near
// edge may be closer to a vertical's null. Bound the change in line of
// sight and in the ground normal independently, including the -1..10 km
// height interval used by reception_bound(). A point stays exact.
inline double upper_elevation_deg(const Position& center,unsigned radius_miles) {
    if(!radius_miles)return center.elevation_deg;
    constexpr double rad=std::numbers::pi/180.;
    const double arc=radius_miles*1.609344*1.007;
    if(!(center.range_km>arc+11.))return 90.;
    const double angle=std::asin((arc+11.)/center.range_km)+arc/6334.;
    return std::min(90.,center.elevation_deg+angle/rad);
}

} // namespace datapump::satellite
