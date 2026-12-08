#pragma once

#include "datapump/crypto.hpp"
#include "datapump/execution.hpp"
#include "datapump/matrix/modem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <vector>

namespace datapump::matrix::detail::cover {

inline constexpr std::size_t chunk_samples = 4096;
inline constexpr std::size_t radius = 64;
inline constexpr double tau = 2.0 * std::numbers::pi;

inline std::array<double, 2 * radius + 1> filter(double edge, double transition) {
    constexpr unsigned bins = 8192;
    const double stop = edge + transition;
    const double step = stop / sample_rate / bins;
    std::array<double, 2 * radius + 1> result{};
    for (std::size_t tap = 0; tap < result.size(); ++tap) {
        const auto lag = static_cast<int>(tap) - static_cast<int>(radius);
        double integral = 0;
        for (unsigned i = 0; i < bins; ++i) {
            const double f = (i + .5) * step * sample_rate;
            const double shape = f <= edge ? 1.0 :
                (f >= stop ? 0.0 : .5 * (1.0 + std::cos(std::numbers::pi * (f - edge) / transition)));
            integral += shape * std::cos(tau * f * lag / sample_rate);
        }
        const double window = .42 + .5 * std::cos(std::numbers::pi * lag / radius) +
                              .08 * std::cos(2.0 * std::numbers::pi * lag / radius);
        result[tap] = 2.0 * step * integral * window;
    }
    const double sum = std::accumulate(result.begin(), result.end(), 0.0);
    for (auto& value : result) value /= sum;
    return result;
}

inline std::uint32_t read_u32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) |
           (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

inline std::complex<double> gaussian(const std::uint8_t* p) {
    constexpr double unit = 1.0 / 4294967296.0;
    const double u1 = (read_u32(p) + .5) * unit;
    const double u2 = (read_u32(p + 4) + .5) * unit;
    const double r = std::sqrt(-std::log(u1));
    const double a = tau * u2;
    return {r * std::cos(a), r * std::sin(a)};
}

inline Crypto key_for(std::optional<std::uint64_t> seed) {
    if (!seed) return Crypto::temporary();
    std::array<std::uint8_t, 32> bytes{};
    auto x = *seed;
    for (auto& byte : bytes) {
        x += 0x9e3779b97f4a7c15ULL;
        auto z = x;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        z ^= z >> 31;
        byte = static_cast<std::uint8_t>(z);
    }
    return Crypto(bytes);
}

inline double hop_envelope(std::size_t sample) {
    const auto in_hop = sample % hop_samples;
    const auto edge = std::min(in_hop, std::size_t(hop_samples - 1) - in_hop);
    if (edge < hop_quiet_samples) return 0;
    if (edge >= hop_flat_offset) return 1;
    const auto ramp = double(edge - hop_quiet_samples) / (hop_ramp_samples - 1);
    return .5 - .5 * std::cos(std::numbers::pi * ramp);
}

template<class F>
void visit_chunk(const Crypto& key, std::span<const double> h, double center,
                 std::size_t length, std::size_t begin, bool hopping, F&& visit) {
    constexpr std::size_t bytes_per_sample = 8;
    const auto end = std::min(length, begin + chunk_samples);
    const auto halo_begin = begin > radius ? begin - radius : 0;
    const auto halo_end = std::min(length, end + radius);
    const auto sample_count = halo_end - halo_begin;
    auto bytes = key.stream(StreamPurpose::Dsss, 0x4d41545249584356ULL,
                            halo_begin * bytes_per_sample, sample_count * bytes_per_sample);
    std::vector<std::complex<double>> white(sample_count);
    for (std::size_t i = 0; i < sample_count; ++i)
        white[i] = gaussian(bytes.data() + i * bytes_per_sample);
    for (std::size_t n = begin; n < end; ++n) {
        const double ramp = hopping ? hop_envelope(n) : 1;
        if (ramp == 0) continue;
        std::complex<double> value{};
        for (int k = -static_cast<int>(radius); k <= static_cast<int>(radius); ++k) {
            const auto index = static_cast<std::ptrdiff_t>(n) + k;
            if (index >= 0 && static_cast<std::size_t>(index) < length)
                value += h[k + radius] * white[static_cast<std::size_t>(index) - halo_begin];
        }
        double taper = 1.0;
        if (n < radius) taper = .5 - .5 * std::cos(std::numbers::pi * (n + 1) / radius);
        const auto remaining = length - 1 - n;
        if (remaining < radius)
            taper = std::min(taper, .5 - .5 * std::cos(std::numbers::pi * (remaining + 1) / radius));
        if (center != 0) value *= std::polar(1.0, tau * center * static_cast<double>(n) / sample_rate);
        value *= taper * ramp;
        visit(n, value);
    }
}

// Add an independent, shaped cover to active DATA samples in-place. Returns
// its exact finite-realization mean power, before mixing with the DATA source.
// The two deterministic crypto-stream passes permit exact normalization with
// bounded scratch, including chunk overlaps; no cover is added to quiet slots.
inline double add(std::span<Sample> active, const Profile& profile,
                  double power_ratio, std::optional<std::uint64_t> fixture_seed = {}) {
    if (!std::isfinite(power_ratio) || power_ratio < 0 || power_ratio > 16)
        throw std::invalid_argument("Matrix cover power ratio must be finite and between 0 and 16");
    if (power_ratio == 0 || active.empty()) return 0;
    const bool guarded = profile.position_pool == PositionPool::hf_guarded_128;
    const auto pool_begin = profile.hopping ? std::size_t{6} : profile.position_begin();
    const auto pool_count = profile.hopping ? std::size_t{340} : profile.position_count();
    const double center = guarded
        ? (double(first_bin) + pool_begin + (pool_count - 1) / 2.0) * spacing_hz : 0.0;
    const double edge = guarded ? (pool_count - 1) * spacing_hz / 2.0 : 1100.0;
    const auto h = filter(edge, guarded ? 50.0 : 200.0);
    const auto key = key_for(fixture_seed);
    long double sum_power = 0;
    for (std::size_t begin = 0; begin < active.size(); begin += chunk_samples) {
        execution::checkpoint();
        visit_chunk(key, h, center, active.size(), begin, profile.hopping,
                    [&](std::size_t, std::complex<double> value) { sum_power += std::norm(value); });
    }
    if (!(sum_power > 0)) return 0;
    const double scale = std::sqrt(power_ratio * active.size() / static_cast<double>(sum_power));
    for (std::size_t begin = 0; begin < active.size(); begin += chunk_samples) {
        execution::checkpoint();
        visit_chunk(key, h, center, active.size(), begin, profile.hopping, [&](std::size_t n, std::complex<double> value) {
            active[n] += Sample{static_cast<float>(value.real() * scale),
                                static_cast<float>(value.imag() * scale)};
        });
    }
    return power_ratio;
}

} // namespace datapump::matrix::detail::cover
