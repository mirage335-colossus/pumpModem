#pragma once

#include "datapump/fast/simulation.hpp"
#include "datapump/resampler.hpp"
#include "../channel_perturbation.hpp"

#include <algorithm>

namespace datapump::fast::detail {

inline constexpr unsigned wide_cable_minimum_audio_rate=44100;

inline audio::ResamplingBand wire_resampling_band(const Profile& profile) {
    // The regular converter guarantees 0.42 of the lower sample rate.
    // Use the wider kernels on cabled QAM that can exceed that band at
    // the lowest supported wideband endpoint.
    return profile.channel==Channel::wire&&profile.modulation==ModulationFamily::qam&&
        occupied_upper_hz(profile)>.42*wide_cable_minimum_audio_rate?
        audio::ResamplingBand::wide_audio:audio::ResamplingBand::standard;
}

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
