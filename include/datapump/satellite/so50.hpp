#pragma once

#include "datapump/satellite/vertical.hpp"

namespace datapump::satellite {

// AMSAT's SO-50 description gives PA power, receiver sensitivity and
// antenna mounting. Attitude, efficiency and present output are unknown.
inline constexpr double so50_transmitter_watts=.250;
inline constexpr double so50_sensitivity_dbm=-124.;

// The spacecraft timer is started with two seconds of 74.4 Hz CTCSS.
// Ordinary FM-D DATA then uses 67 Hz. Include the bounded CI-V exchanges,
// verified RX handoff and next public opening in a live launch reservation.
inline constexpr unsigned so50_wake_tone_tenths_hz=744;
inline constexpr unsigned so50_access_tone_tenths_hz=670;
inline constexpr double so50_activation_seconds=2.;
inline constexpr double so50_timer_seconds=600.;
inline constexpr double so50_launch_slack_seconds=25.;

// The bottom whip points 45 degrees inward from the opposite vertical.
// Its azimuth is unknown. Assume 1 dB loss on each spacecraft antenna.
struct So50Attitude : VerticalAttitude {
    explicit So50Attitude(std::uint64_t seed):VerticalAttitude(seed,145850000,436795000,135.,1.) {}
};
} // namespace datapump::satellite
