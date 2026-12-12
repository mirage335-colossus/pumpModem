#pragma once

#include "datapump/matrix/receiver.hpp"
#include "scoring.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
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
    double center_delta_hz = 0; // Wide affine path's midpoint between integer centers.
};

struct CarrierTrajectoryGeometry {
    std::vector<CarrierTrajectoryPath> paths;
    unsigned sections_per_tone = 0;
    std::vector<unsigned> cell_edges;
    std::size_t rows() const { return paths.empty() ? 0 : paths.front().offsets.size(); }
};

struct WideOffsetTrajectory {
    double bin_hz;
    unsigned sections_per_tone;
    int slope_steps;
    double slope_step_hz_per_second;
    double residual_hz;
};

// Bound the daily stress by its derivatives around the middle of a word,
// independent of the absolute frequency and of the simulated oscillator's
// hidden phase. Reject long words whose curvature this linear grid cannot
// cover. Keep the common short holding tier on one power row per tone.
inline std::optional<WideOffsetTrajectory> wide_offset_trajectory(const Profile& profile, const Search& search) {
    if (!profile.wide_offset_pool() || profile.iq_rate() != 8000 ||
        !valid_wide_offset_long_tone_hold(profile.copies, profile.cells_per_tone) ||
        (profile.copies > 1 && profile.waveform != Waveform::wide_125) ||
        !(search.carrier_radius_hz <= wide_offset_iq_edge_hz) ||
        !(search.clock_tolerance_ppm >= 0 && search.clock_tolerance_ppm <= 1000) ||
        !(search.long_carrier_wander_hz > 0 && search.long_carrier_wander_hz <= search.carrier_radius_hz))
        return {};

    const auto bin = double(profile.iq_rate()) / projection_bins;
    // Bound the common line over the entire DATA word, including all visits.
    // Section motion below still uses the duration of an individual tone.
    const auto duration = double(profile.block_samples()) / profile.iq_rate();
    constexpr auto omega = 2. * std::numbers::pi / carrier_wander_period_seconds;
    const auto amplitude = declared_wander_fraction * search.long_carrier_wander_hz;
    const auto clock_scale = 1. / (1. - search.clock_tolerance_ppm * 1.e-6);
    const auto maximum_slope = amplitude * omega * clock_scale;
    const auto curvature = maximum_slope * omega * clock_scale * duration * duration / 8.;
    const auto step = bin / duration;
    const auto checkpoints = profile.tone_samples() / profile.acquisition_step_samples();
    for (unsigned sections : {1u, 2u, 4u}) {
        if (sections > checkpoints) break;
        const auto longest = ((checkpoints + sections - 1) / sections) * profile.acquisition_step_samples();
        const auto within_section = .5 * maximum_slope * double(longest) / profile.iq_rate();
        if (within_section > bin / 6.) continue;
        // Round both carrier endpoints onto the grid. Their interpolant
        // stays within half a bin of the unrounded line. Section midpoint
        // rounding adds at most another half bin. The bound on f'' gives
        // the chord error; motion inside the section is charged separately.
        const auto residual = bin + curvature + within_section;
        // The planner can charge a wider weighted spectrum when the
        // residual crosses the first null of the raw FFT bin.
        if (residual >= 2. * profile.bin_spacing_hz()) continue;
        return WideOffsetTrajectory{bin, sections, int(std::ceil(maximum_slope / step)), step, residual};
    }
    return {};
}

inline double wide_offset_trajectory_residual_hz(const Profile& profile, const Search& search) {
    const auto geometry = wide_offset_trajectory(profile, search);
    return geometry ? geometry->residual_hz : std::numeric_limits<double>::infinity();
}

inline CarrierTrajectoryGeometry wide_offset_carrier_trajectories(const Profile& profile, const Search& search) {
    CarrierTrajectoryGeometry bank;
    const auto geometry = wide_offset_trajectory(profile, search);
    if (!geometry) return bank;

    bank.sections_per_tone = geometry->sections_per_tone;
    bank.cell_edges.resize(bank.sections_per_tone + 1);
    const auto checkpoint_cells = profile.acquisition_step_samples() / cell_samples;
    const auto checkpoints = profile.cells_per_tone / checkpoint_cells;
    for (unsigned part = 0; part <= bank.sections_per_tone; ++part)
        bank.cell_edges[part] = (checkpoints * part / bank.sections_per_tone) * checkpoint_cells;

    const auto bin = geometry->bin_hz;
    const auto shifts = int(std::ceil(search.carrier_radius_hz / bin));
    // A legal real carrier can round just outside its declared endpoints.
    // Retain such a bin only within the proved approximation allowance.
    const auto section_shifts = int(std::floor((search.carrier_radius_hz + geometry->residual_hz) / bin));
    const auto samples = double(profile.block_samples());
    const auto rate = double(profile.iq_rate());
    for (int slope = -geometry->slope_steps; slope <= geometry->slope_steps; ++slope) {
        if (!slope) continue; // Constant paths are in the ordinary center search.
        const auto drift = slope * geometry->slope_step_hz_per_second;
        // Endpoints separated by an odd number of bins lie on opposite
        // sides of a half-integer midpoint. Do not multiply the slope bank
        // by an independent fractional center search.
        const auto fractional_center = slope % 2 ? .5 : 0.;
        CarrierTrajectoryPath path{.drift_hz_per_second = drift, .center_delta_hz = fractional_center * bin};
        path.offsets.reserve(profile.tone_count() * bank.sections_per_tone);
        for (unsigned tone = 0; tone < profile.tone_count(); ++tone) {
            for (unsigned part = 0; part < bank.sections_per_tone; ++part) {
                const auto midpoint = profile.tone_offset(tone) +
                    .5 * cell_samples * (bank.cell_edges[part] + bank.cell_edges[part + 1]);
                const auto time = (midpoint - .5 * samples) / rate;
                // Use translation-invariant half-up ties, so these
                // offsets can be shared across every integer center.
                path.offsets.push_back(int(std::floor(fractional_center + drift * time / bin + .5)));
            }
        }
        const auto [minimum, maximum] = std::ranges::minmax(path.offsets);
        if (minimum == maximum) continue;
        path.first_shift = std::max(-shifts, -section_shifts - minimum);
        path.last_shift = std::min(shifts, section_shifts - maximum);
        if (path.first_shift <= path.last_shift) bank.paths.push_back(std::move(path));
    }
    return bank;
}

// Form the exact bank shared by the planner's work estimate and the receiver.
inline CarrierTrajectoryGeometry carrier_trajectories(const Profile& profile, const Search& search) {
    if (profile.wide_offset_pool()) return wide_offset_carrier_trajectories(profile, search);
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
