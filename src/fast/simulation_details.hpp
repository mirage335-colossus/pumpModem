#pragma once

#include "datapump/fast/simulation.hpp"
#include "../channel_perturbation.hpp"

#include <algorithm>

namespace datapump::fast::detail {

inline constexpr double selective_am_rate_hz = 1.;

inline bool selective_am_active(const SimulationSettings& settings) noexcept {
    return settings.selective_slow_depth > 0. || settings.selective_fast_depth > 0.;
}

inline double selective_am_spacing_hz(const Profile& profile) {
    return std::max(occupied_bandwidth_hz(profile) / 3., 10.);
}

inline std::uint64_t selective_am_tail_samples(double physical_sample_rate, double spacing_hz) {
    return modem::detail::DispersiveSelectivePerturbation::tail_samples(physical_sample_rate, spacing_hz);
}

inline double selective_am_sideband_hz(const SimulationSettings& settings) noexcept {
    return settings.selective_fast_depth > 0. ? selective_am_rate_hz :
        settings.selective_slow_depth > 0. ? .1 * selective_am_rate_hz : 0.;
}

} // namespace datapump::fast::detail
