#pragma once
#include "datapump/satellite/orbit.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace datapump::satellite {

// N, the approximate separation of the EGM2008 geoid and WGS-84 ellipsoid
// in metres. The orbit and prediction file use h = H (MSL) + N.
inline double geoid_undulation_m(Site site) {
    static constexpr std::int8_t grid[]{
#include "egm2008.inc"
    };
    static_assert(sizeof(grid)==181*360);
    if(!std::isfinite(site.latitude_deg)||std::abs(site.latitude_deg)>90||
       !std::isfinite(site.longitude_deg)||std::abs(site.longitude_deg)>180)
        return std::numeric_limits<double>::quiet_NaN();
    const double x=180+site.longitude_deg,y=90-site.latitude_deg;
    const auto col=static_cast<unsigned>(x),row=static_cast<unsigned>(y);
    const auto sample=[&](unsigned r) {
        return std::lerp(double(grid[360*r+col%360]),double(grid[360*r+(col+1)%360]),x-col);
    };
    return std::lerp(sample(row),sample(std::min(row+1,180u)),y-row);
}

} // namespace datapump::satellite
