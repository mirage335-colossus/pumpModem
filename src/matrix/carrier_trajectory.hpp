#pragma once

#include "datapump/matrix/receiver.hpp"
#include "scoring.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

namespace datapump::matrix::detail {

inline constexpr unsigned carrier_trajectory_sections = 4;
inline constexpr double carrier_wander_period_seconds = 86400.;
inline constexpr double declared_wander_fraction = .85;

struct CarrierTrajectoryPath {
    std::vector<int> offsets{};
    int first_shift = 0, last_shift = 0;
    double amplitude_hz = 0, phase = 0;
    double drift_hz_per_second = 0;
};

struct CarrierTrajectoryGeometry {
    std::vector<CarrierTrajectoryPath> paths;
    unsigned sections_per_tone = 0;
    std::vector<unsigned> cell_edges;
    std::size_t rows() const { return paths.empty() ? 0 : paths.front().offsets.size(); }
};

// Supported long holds use the standard sample grid. Form the exact bank
// shared by the planner's work estimate and the receiver's scoring path.
inline CarrierTrajectoryGeometry carrier_trajectories(const Profile& profile, const Search& search) {
    CarrierTrajectoryGeometry bank;
    if (!valid_long_tone_hold(profile.copies, profile.cells_per_tone) ||
        !(search.long_carrier_wander_hz > 0)) return bank;

    constexpr double tau = 2 * std::numbers::pi;
    constexpr float bin_hz = float(sample_rate) / projection_bins;
    const auto shift_count = int(std::ceil(search.carrier_radius_hz / bin_hz));
    const auto block = profile.block_samples();
    const auto checkpoint_cells = profile.acquisition_step_samples() / cell_samples;
    const auto checkpoints = profile.cells_per_tone / checkpoint_cells;
    // Longer words add sections instead of increasing the time covered by
    // a single midpoint. The section count is independent of the interleave.
    bank.sections_per_tone = carrier_trajectory_sections * profile.long_checkpoint_factor() / profile.copies;
    bank.cell_edges.resize(bank.sections_per_tone + 1);
    for (unsigned part = 0; part <= bank.sections_per_tone; ++part)
        bank.cell_edges[part] = (checkpoints * part / bank.sections_per_tone) * checkpoint_cells;
    std::vector<double> midpoints(profile.tone_count() * bank.sections_per_tone);
    for (unsigned tone = 0; tone < profile.tone_count(); ++tone) {
        for (unsigned part = 0; part < bank.sections_per_tone; ++part) {
            const auto midpoint = profile.tone_offset(tone) +
                .5 * cell_samples * (bank.cell_edges[part] + bank.cell_edges[part + 1]);
            midpoints[tone * bank.sections_per_tone + part] = midpoint / block;
        }
    }

    const auto word_seconds = double(block) / profile.iq_rate();
    const auto aperture_phase = tau * word_seconds / carrier_wander_period_seconds;
    const auto maximum_amplitude = double(search.long_carrier_wander_hz);
    const auto amplitude_count = unsigned(std::ceil(maximum_amplitude / bin_hz));
    // Compare the complete continuous path to the physical capture
    // radius, allowing half a bin to round the unknown center.
    const auto radius = search.carrier_radius_hz + .5 * bin_hz;
    const auto add_path = [&](CarrierTrajectoryPath path, double low, double high, const auto& offset_at) {
        path.first_shift = std::max(-shift_count, int(std::ceil((-radius - low) / bin_hz)));
        path.last_shift = std::min(shift_count, int(std::floor((radius - high) / bin_hz)));
        if (path.first_shift > path.last_shift) return;
        path.offsets.resize(midpoints.size());
        for (std::size_t row = 0; row < midpoints.size(); ++row)
            path.offsets[row] = int(std::lround(offset_at(midpoints[row]) / bin_hz));
        // A constant integer correction is in the ordinary center search.
        if (std::ranges::all_of(path.offsets, [&](int offset) { return offset == path.offsets.front(); })) return;
        bank.paths.push_back(std::move(path));
    };
    for (unsigned step = 1; step <= amplitude_count; ++step) {
        const auto amplitude = std::min(double(bin_hz) * step, maximum_amplitude);
        for (int direction : {-1, 1}) {
            const auto signed_amplitude = direction * amplitude;
            add_path(CarrierTrajectoryPath{.drift_hz_per_second = 2 * signed_amplitude / word_seconds},
                     -amplitude, amplitude, [=](double t) { return signed_amplitude * (2 * t - 1); });
        }
        const auto phase_count = std::max(8u, std::bit_ceil(unsigned(std::ceil(tau * amplitude / bin_hz))));
        for (unsigned trial = 0; trial < phase_count; ++trial) {
            const auto phase = tau * trial / phase_count;
            const auto final_phase = phase + aperture_phase;
            const auto contains = [&](double extremum) {
                return extremum + std::ceil((phase - extremum) / tau) * tau <= final_phase;
            };
            const auto first_value = std::sin(phase);
            const auto last_value = std::sin(final_phase);
            const auto low = amplitude * (contains(-tau / 4) ? -1. : std::min(first_value, last_value));
            const auto high = amplitude * (contains(tau / 4) ? 1. : std::max(first_value, last_value));
            add_path(CarrierTrajectoryPath{.amplitude_hz = amplitude, .phase = phase}, low, high,
                     [=](double t) { return amplitude * std::sin(phase + aperture_phase * t); });
        }
    }
    return bank;
}

// Charge the extra trajectories using a Gaussian-tail union approximation.
// This is a provisional cutoff and has no calibrated false-admission rate.
inline float carrier_trajectory_cutoff(float stationary_cutoff, std::size_t path_count) {
    return std::sqrt(stationary_cutoff * stationary_cutoff + 2.f * std::log1p(float(path_count)));
}

// The coarser blind aperture increases the number of UTC addresses per
// onset by at most its checkpoint factor. Use the same provisional
// Gaussian-tail allowance as for the additional carrier paths.
inline float long_utc_acquisition_cutoff(const Profile& profile, float cutoff) {
    const auto factor = profile.long_checkpoint_factor();
    return profile.address_mode == AddressMode::utc && factor > 1 ?
        carrier_trajectory_cutoff(cutoff, factor - 1) : cutoff;
}

} // namespace datapump::matrix::detail
