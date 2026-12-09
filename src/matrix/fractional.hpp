#pragma once

#include "datapump/matrix/modem.hpp"

#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <span>

namespace datapump::matrix::detail {

inline constexpr std::size_t fractional_support_samples = 24;

inline constexpr std::size_t interpolation_phases = 256;
inline constexpr std::size_t interpolation_taps = 48;
inline constexpr int interpolation_left = 23;
inline constexpr int interpolation_radius = static_cast<int>(fractional_support_samples);

inline double kaiser_i0(double argument) {
    // All table arguments are at most 8.6. The power series converges
    // below double precision in 24 terms over that interval.
    const double squared = argument * argument / 4;
    double term = 1;
    double sum = term;
    for (unsigned k = 1; k <= 24; ++k) {
        term *= squared / (k * k);
        sum += term;
    }
    return sum;
}

inline const auto& interpolation_table() {
    static const auto table = [] {
        std::array<std::array<double, interpolation_taps>, interpolation_phases> weights{};
        const double window_scale = kaiser_i0(8.6);
        for (std::size_t phase = 0; phase < interpolation_phases; ++phase) {
            const double fraction = static_cast<double>(phase) / interpolation_phases;
            double sum = 0;
            for (std::size_t tap = 0; tap < interpolation_taps; ++tap) {
                const double offset = static_cast<int>(tap) - interpolation_left;
                const double distance = offset - fraction;
                const double x = distance / interpolation_radius;
                if (std::abs(x) >= 1) continue;
                const double window =
                    kaiser_i0(8.6 * std::sqrt(1 - x * x)) / window_scale;
                const double sinc = std::abs(distance) < 1.e-12
                    ? 1.0 : std::sin(std::numbers::pi * distance) / (std::numbers::pi * distance);
                weights[phase][tap] = sinc * window;
                sum += weights[phase][tap];
            }
            for (auto& weight : weights[phase]) weight /= sum;
        }
        return weights;
    }();
    return table;
}

inline std::complex<double> sample_bandlimited(std::span<const Sample> samples, double index) {
    if (index < 0 || samples.empty()) return {};
    const double integral = std::floor(index);
    if (integral >= static_cast<double>(samples.size())) return {};
    auto first = static_cast<std::int64_t>(integral);
    const double fraction = index - integral;
    if (fraction == 0) return std::complex<double>(samples[static_cast<std::size_t>(first)]);
    auto phase = static_cast<std::size_t>(std::lround(fraction * interpolation_phases));
    if (phase == interpolation_phases) {
        ++first;
        phase = 0;
    }
    const auto& weights = interpolation_table()[phase];
    std::complex<double> value{};
    const auto center = static_cast<std::size_t>(first);
    // Most clock-search apertures are wholly inside the supplied samples.
    // Check that once so the 48-tap hot loop has no per-tap bounds branch.
    // Keep the edge path below as zero extension, with the same tap order.
    if (center >= static_cast<std::size_t>(interpolation_left) &&
        samples.size() - center > interpolation_taps - interpolation_left - 1) {
        for (std::size_t tap = 0; tap < interpolation_taps; ++tap) {
            const auto sample_index = center + tap - interpolation_left;
            value += std::complex<double>(samples[sample_index]) * weights[tap];
        }
        return value;
    }
    for (std::size_t tap = 0; tap < interpolation_taps; ++tap) {
        const auto sample_index = first + static_cast<int>(tap) - interpolation_left;
        if (sample_index >= 0 && static_cast<std::size_t>(sample_index) < samples.size())
            value += std::complex<double>(samples[static_cast<std::size_t>(sample_index)]) * weights[tap];
    }
    return value;
}

} // namespace datapump::matrix::detail
