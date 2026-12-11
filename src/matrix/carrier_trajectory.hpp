#pragma once

#include "datapump/matrix/receiver.hpp"
#include "matrix/long_power.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace datapump::matrix::detail {

inline constexpr unsigned carrier_trajectory_sections = 4;
inline constexpr double carrier_wander_period_seconds = 86400.;
inline constexpr double declared_wander_fraction = .85;

struct CarrierTrajectoryPath {
    std::array<int, symbols * carrier_trajectory_sections> offsets{};
    int first_shift = 0, last_shift = 0;
    double amplitude_hz = 0, phase = 0;
    double drift_hz_per_second = 0;
};

struct CarrierTrajectoryGeometry {
    std::vector<CarrierTrajectoryPath> paths;
    std::array<unsigned, carrier_trajectory_sections + 1> cell_edges{};
};

// Supported long holds use the standard sample grid. Form the exact bank
// shared by the planner's work estimate and the receiver's scoring path.
inline CarrierTrajectoryGeometry carrier_trajectories(const Profile& profile, const Search& search) {
    CarrierTrajectoryGeometry bank;
    if (!profile.long_tone_energy() || !(search.long_carrier_wander_hz > 0)) return bank;

    constexpr double tau = 2 * std::numbers::pi;
    constexpr float bin_hz = float(sample_rate) / projection_bins;
    const auto shift_count = int(std::ceil(search.carrier_radius_hz / bin_hz));
    const auto block = profile.block_samples();
    const auto checkpoints = profile.cells_per_tone / LongPower::cells_per_checkpoint;
    for (unsigned part = 0; part <= carrier_trajectory_sections; ++part)
        bank.cell_edges[part] = (checkpoints * part / carrier_trajectory_sections) * LongPower::cells_per_checkpoint;
    std::array<double, symbols * carrier_trajectory_sections> midpoints;
    for (unsigned tone = 0; tone < symbols; ++tone) {
        for (unsigned part = 0; part < carrier_trajectory_sections; ++part) {
            const auto midpoint = profile.tone_offset(tone) +
                .5 * cell_samples * (bank.cell_edges[part] + bank.cell_edges[part + 1]);
            midpoints[tone * carrier_trajectory_sections + part] = midpoint / block;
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
        for (std::size_t row = 0; row < midpoints.size(); ++row)
            path.offsets[row] = int(std::lround(offset_at(midpoints[row]) / bin_hz));
        // A constant integer correction is in the ordinary center search.
        if (std::ranges::all_of(path.offsets, [&](int offset) { return offset == path.offsets.front(); })) return;
        bank.paths.push_back(path);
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

} // namespace datapump::matrix::detail
