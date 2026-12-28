#pragma once

#include "datapump/satellite/vertical.hpp"

namespace datapump::satellite {

// AMSAT's SO-50 description gives PA power, receiver sensitivity and
// antenna mounting. Attitude, efficiency and present output are unknown.
inline constexpr double so50_transmitter_watts=.250;
inline constexpr double so50_sensitivity_dbm=-124.;

// The bottom whip points 45 degrees inward from the opposite vertical.
// Its azimuth is unknown. Assume 1 dB loss on each spacecraft antenna.
struct So50Attitude : VerticalAttitude {
    explicit So50Attitude(std::uint64_t seed):VerticalAttitude(seed,145850000,436795000,135.,1.) {}
};
} // namespace datapump::satellite
