#pragma once

#include "fsk_active_stream.hpp"

namespace datapump::fast::fsk::active {

struct StartupToneLimits {
    unsigned maximum_path_ticks;
    long double common_phase_rad_sqrt_s;
    long double sample_resolution;
    long double converter_half_support_seconds;
};

// Confirm positive startup against all possible ordinary DATA phases, without
// moving the provisional clock. The disturbance model uses the measured
// independent white input noise and common phase after the stationary paths.
bool confirm_startup_tones(const StreamStartup&,const AcquisitionConfig&,StartupToneLimits,std::stop_token={});
std::size_t startup_tone_workspace_bound(const AcquisitionConfig&) noexcept;

} // namespace datapump::fast::fsk::active
