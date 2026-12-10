#pragma once

#include "datapump/crypto.hpp"
#include "datapump/execution.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/resampler.hpp"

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
inline constexpr std::uint32_t fast_cover_rate = 4000;

struct Band {
    double center_hz, edge_hz, transition_hz;
};

inline Band band(const Profile& profile) {
    const bool guarded = profile.position_pool == PositionPool::hf_guarded_128;
    if (profile.waveform == Waveform::standard && !guarded) return {0., 1100., 200.};
    const auto low = profile.position_hz(profile.position_begin());
    const auto high = profile.position_hz(profile.position_begin() + profile.position_extent() - 1);
    return {.5 * (low + high), .5 * (high - low), guarded ? 50. : 200.};
}

inline std::array<double, 2 * radius + 1> filter(double edge, double transition,
                                                 std::uint32_t design_rate = sample_rate) {
    constexpr unsigned bins = 8192;
    const double stop = edge + transition;
    const double step = stop / design_rate / bins;
    std::array<double, 2 * radius + 1> result{};
    for (std::size_t tap = 0; tap < result.size(); ++tap) {
        const auto lag = static_cast<int>(tap) - static_cast<int>(radius);
        double integral = 0;
        for (unsigned i = 0; i < bins; ++i) {
            const double f = (i + .5) * step * design_rate;
            const double shape = f <= edge ? 1.0 :
                (f >= stop ? 0.0 : .5 * (1.0 + std::cos(std::numbers::pi * (f - edge) / transition)));
            integral += shape * std::cos(tau * f * lag / design_rate);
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
                 std::size_t length, std::size_t begin, bool hopping, std::uint32_t design_rate, F&& visit) {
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
        if (center != 0) value *= std::polar(1.0, tau * center * static_cast<double>(n) / design_rate);
        value *= taper * ramp;
        visit(n, value);
    }
}

template<class F>
void visit_cover(const Crypto& key, std::span<const double> h, double center, std::size_t length,
                 const Profile& profile, F&& visit) {
    if (profile.waveform == Waveform::standard) {
        for (std::size_t begin = 0; begin < length; begin += chunk_samples) {
            execution::checkpoint();
            visit_chunk(key, h, center, length, begin, profile.hopping, sample_rate, visit);
        }
        return;
    }
    // Generate the physical cover band at a narrow clock even when the FFT
    // runs faster. This preserves the FIR time support and bounded scratch.
    const auto ratio = profile.iq_rate() / fast_cover_rate;
    const auto cover_count = 1 + (length - 1) / ratio;
    audio::Resampler real(fast_cover_rate, profile.iq_rate()), imag(fast_cover_rate, profile.iq_rate());
    std::array<float, chunk_samples> in_real{}, in_imag{}, out_real{}, out_imag{};
    std::size_t target = 0;
    for (std::size_t begin = 0; begin < cover_count; begin += chunk_samples) {
        execution::checkpoint();
        visit_chunk(key, h, center, cover_count, begin, false, fast_cover_rate,
            [&](std::size_t n, std::complex<double> value) {
                in_real[n - begin] = static_cast<float>(value.real());
                in_imag[n - begin] = static_cast<float>(value.imag());
            });
        const auto count = std::min(chunk_samples, cover_count - begin);
        const bool end = count == cover_count - begin;
        std::size_t consumed = 0;
        while (consumed < count || (end && !real.finished())) {
            const auto rp = real.process(std::span(in_real).subspan(consumed, count - consumed), out_real, end);
            const auto ip = imag.process(std::span(in_imag).subspan(consumed, count - consumed), out_imag, end);
            if (rp.consumed != ip.consumed || rp.produced != ip.produced)
                throw std::runtime_error("Matrix cover interpolator lost I/Q alignment");
            consumed += rp.consumed;
            for (std::size_t i = 0; i < rp.produced && target < length; ++i, ++target)
                visit(target, std::complex<double>(out_real[i], out_imag[i]));
            if (!rp.consumed && !rp.produced && !real.finished())
                throw std::runtime_error("Matrix cover interpolator made no progress");
        }
    }
    if (target != length) throw std::runtime_error("Matrix cover interpolator returned an incomplete waveform");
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
    const auto geometry = band(profile);
    const auto design_rate = profile.waveform == Waveform::standard ? sample_rate : fast_cover_rate;
    const auto h = filter(geometry.edge_hz, geometry.transition_hz, design_rate);
    const auto key = key_for(fixture_seed);
    long double sum_power = 0;
    visit_cover(key, h, geometry.center_hz, active.size(), profile,
        [&](std::size_t, std::complex<double> value) { sum_power += std::norm(value); });
    if (!(sum_power > 0)) return 0;
    const double scale = std::sqrt(power_ratio * active.size() / static_cast<double>(sum_power));
    visit_cover(key, h, geometry.center_hz, active.size(), profile,
        [&](std::size_t n, std::complex<double> value) {
            active[n] += Sample{static_cast<float>(value.real() * scale),
                                static_cast<float>(value.imag() * scale)};
        });
    return power_ratio;
}

} // namespace datapump::matrix::detail::cover
