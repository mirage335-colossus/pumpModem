#pragma once

#include "datapump/matrix/modem.hpp"

#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <span>
#include <type_traits>

#if (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
#include <immintrin.h>
#define DATAPUMP_MATRIX_CLOCK_AVX2 1
#endif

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

#if defined(DATAPUMP_MATRIX_CLOCK_AVX2)
struct ClockTapLocation {
    std::size_t first = 0;
    std::size_t phase = interpolation_phases;
};

inline ClockTapLocation clock_tap_location(std::size_t size, double index) {
    if (!(index >= 0) || index >= static_cast<double>(size)) return {};
    auto center = static_cast<std::size_t>(index);
    const double fraction = index - static_cast<double>(center);
    if (fraction == 0) return {};
    const double table_index = fraction * interpolation_phases;
    auto phase = static_cast<std::size_t>(table_index);
    // This is lround for a positive argument, including values immediately
    // below a halfway point that can round up during addition of 0.5.
    phase += table_index - static_cast<double>(phase) >= 0.5;
    if (phase == interpolation_phases) {
        ++center;
        phase = 0;
    }
    if (center < static_cast<std::size_t>(interpolation_left) ||
        size - center <= interpolation_taps - interpolation_left - 1) return {};
    return {center - interpolation_left, phase};
}

template<class Output>
__attribute__((target("avx2")))
inline void sample_bandlimited_clock_avx2(std::span<const Sample> samples, std::uint64_t source_origin,
                                          std::size_t offset, double scale, std::span<Output> output) {
    const auto coordinate = [=](std::size_t i) { return source_origin + (offset + i) * scale; };
    const auto& table = interpolation_table();
    std::size_t i = 0;
    for (; output.size() - i >= 4; i += 4) {
        const auto index = coordinate(i);
        const auto first = clock_tap_location(samples.size(), index);
        if (first.phase != interpolation_phases) {
            bool same_phase = true;
            for (std::size_t j = 1; j < 4; ++j) {
                const auto next = clock_tap_location(samples.size(), coordinate(i + j));
                same_phase &= next.phase == first.phase && next.first == first.first + j;
            }
            if (same_phase) {
                // Each lane accumulates one I/Q component of one output in
                // the scalar tap order. This retains the original rounding.
                auto low = _mm256_setzero_pd();
                auto high = _mm256_setzero_pd();
                const auto* source = samples.data() + first.first;
                const auto& weights = table[first.phase];
                for (std::size_t tap = 0; tap < interpolation_taps; ++tap) {
                    const auto iq = _mm256_loadu_ps(reinterpret_cast<const float*>(source + tap));
                    const auto weight = _mm256_set1_pd(weights[tap]);
                    low = _mm256_add_pd(low, _mm256_mul_pd(_mm256_cvtps_pd(_mm256_castps256_ps128(iq)), weight));
                    high = _mm256_add_pd(high, _mm256_mul_pd(_mm256_cvtps_pd(_mm256_extractf128_ps(iq, 1)), weight));
                }
                if constexpr (std::is_same_v<Output, Sample>) {
                    auto* target = reinterpret_cast<float*>(output.data() + i);
                    _mm_storeu_ps(target, _mm256_cvtpd_ps(low));
                    _mm_storeu_ps(target + 4, _mm256_cvtpd_ps(high));
                } else {
                    auto* target = reinterpret_cast<double*>(output.data() + i);
                    _mm256_storeu_pd(target, low);
                    _mm256_storeu_pd(target + 4, high);
                }
                continue;
            }
        }
        for (std::size_t j = 0; j < 4; ++j)
            output[i + j] = Output(sample_bandlimited(samples, coordinate(i + j)));
    }
    for (; i < output.size(); ++i) output[i] = Output(sample_bandlimited(samples, coordinate(i)));
}
#endif

template<class Output, std::size_t Extent>
inline void sample_bandlimited_clock(std::span<const Sample> samples, std::uint64_t source_origin,
                                     std::size_t offset, double scale, std::span<Output, Extent> output) {
    static_assert(std::is_same_v<Output, Sample> || std::is_same_v<Output, std::complex<double>>);
#if defined(DATAPUMP_MATRIX_CLOCK_AVX2)
    static const bool avx2 = [] {
        __builtin_cpu_init();
        return __builtin_cpu_supports("avx2");
    }();
    // Near nominal clock, most groups of adjacent outputs share one phase
    // table row. Leave less suitable scales on the original interpolator.
    if (avx2 && output.size() >= 4 && scale != 1. && std::abs(scale - 1.) <= .0005) {
        sample_bandlimited_clock_avx2(samples, source_origin, offset, scale, std::span<Output>(output));
        return;
    }
#endif
    for (std::size_t i = 0; i < output.size(); ++i)
        output[i] = Output(sample_bandlimited(samples, source_origin + (offset + i) * scale));
}

#undef DATAPUMP_MATRIX_CLOCK_AVX2

} // namespace datapump::matrix::detail
