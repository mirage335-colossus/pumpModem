#pragma once

#include "datapump/types.hpp"
#include "sample_coordinate.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#define DATAPUMP_FIXED_GAUSSIAN_AVX2 1
#endif

namespace datapump::channel_model::detail {

inline std::uint64_t random_process_mix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
inline double random_process_uniform(std::uint64_t seed, std::int64_t index) {
    const auto bits = random_process_mix(seed ^ random_process_mix(static_cast<std::uint64_t>(index)));
    return (static_cast<double>(bits >> 11) + .5) / 9007199254740992.;
}

struct FixedGaussianKnotWindow {
    double origin, rate;
    std::int64_t first;
    std::array<double, 4> covariance;
    std::span<const double> knots;
};

// fixed-grid-gaussian-v1: a random field in physical seconds, never in receiver
// sample indices. B=2 sigma of the target Gaussian Doppler PSD. A stationary
// 53-tap Gaussian FIR on the fixed 16 B knot clock approximates that spectrum.
// Cardinal cubic interpolation is normalized by its EXACT finite-kernel
// variance, so every queried marginal is N(0,1). Random knot origin removes a
// privileged calendar phase. The finite/interpolated spectrum is not compact;
// the native capture guard uses an engineering tail allowance, not hard support.
// Counter innovations plus small caches make both random access and streaming
// deterministic; no duration-sized arrays or receiver-rate-specific draws.
class FixedGaussianProcess {
    static constexpr int radius = 26, taps = 2 * radius + 1;
    static constexpr std::size_t cache_size = 64;
    struct Cached { std::int64_t index = INT64_MIN; double value = 0; };
    std::uint64_t seed_;
    long double clock_, origin_;
    std::array<double, taps> kernel_{};
    std::array<double, 4> covariance_{};
    double variance_quadratic_, variance_cubic_;
    std::array<Cached, cache_size> innovations_{};
    std::array<Cached, 4> knots_{};

#if defined(DATAPUMP_FIXED_GAUSSIAN_AVX2)
    static constexpr std::size_t avx2_knots = 16;

    __attribute__((target("avx2")))
    static std::size_t convolve_avx2(double* storage, std::size_t count, const double* kernel) {
        std::size_t i = 0;
        for (; count - i >= avx2_knots; i += avx2_knots) {
            auto first = _mm256_setzero_pd();
            auto second = _mm256_setzero_pd();
            auto third = _mm256_setzero_pd();
            auto fourth = _mm256_setzero_pd();
            for (int k = 0; k < taps; ++k) {
                const auto coefficient = _mm256_broadcast_sd(kernel + k);
                const auto* input = storage + i + k;
                first = _mm256_add_pd(first, _mm256_mul_pd(coefficient, _mm256_loadu_pd(input)));
                second = _mm256_add_pd(second, _mm256_mul_pd(coefficient, _mm256_loadu_pd(input + 4)));
                third = _mm256_add_pd(third, _mm256_mul_pd(coefficient, _mm256_loadu_pd(input + 8)));
                fourth = _mm256_add_pd(fourth, _mm256_mul_pd(coefficient, _mm256_loadu_pd(input + 12)));
            }
            _mm256_storeu_pd(storage + i, first);
            _mm256_storeu_pd(storage + i + 4, second);
            _mm256_storeu_pd(storage + i + 8, third);
            _mm256_storeu_pd(storage + i + 12, fourth);
        }
        return i;
    }
#endif

    double innovation(std::int64_t index) {
        auto& cached = innovations_[static_cast<std::uint64_t>(index) % cache_size];
        if (cached.index != index) {
            const double u = random_process_uniform(seed_ ^ 0x5354474155535331ULL, index);
            const double v = random_process_uniform(seed_ ^ 0x5354474155535332ULL, index);
            cached = {index, std::sqrt(-2 * std::log(u)) * std::cos(2 * std::numbers::pi * v)};
        }
        return cached.value;
    }
    double knot(std::int64_t index) {
        auto& cached = knots_[static_cast<std::uint64_t>(index) % knots_.size()];
        if (cached.index != index) {
            double value = 0;
            for (int k = -radius; k <= radius; ++k) value += kernel_[k + radius] * innovation(index + k);
            cached = {index, value};
        }
        return cached.value;
    }
    long double coordinate(long double seconds) const {
        const auto position = seconds * clock_ + origin_;
        if (!(std::isfinite(position) && position > INT64_MIN + 64.L && position < INT64_MAX - 64.L))
            throw Error("fixed-time Gaussian process coordinate overflow");
        return position;
    }
public:
    FixedGaussianProcess(double width_hz, std::uint64_t seed)
        : seed_(seed), clock_(16.L * width_hz),
          origin_(random_process_uniform(seed ^ 0x4b4e4f544f524947ULL, 0)) {
        if (!(std::isfinite(width_hz) && width_hz > 0 && std::isfinite(clock_)))
            throw Error("fixed-time Gaussian process requires positive finite width");
        double energy = 0;
        for (int k = -radius; k <= radius; ++k) {
            const double x = std::numbers::pi * k / 16.;
            const double h = std::exp(-x * x);
            kernel_[k + radius] = h; energy += h * h;
        }
        for (auto& h : kernel_) h /= std::sqrt(energy);
        for (std::size_t lag = 0; lag < covariance_.size(); ++lag)
            for (std::size_t k = 0; k + lag < kernel_.size(); ++k)
                covariance_[lag] += kernel_[k] * kernel_[k + lag];
        // The Catmull-Rom weights give a symmetric variance w^T C w.
        // For t = u(1-u), its nonconstant terms are quadratic and cubic in t.
        const auto lag1 = covariance_[1] - covariance_[0];
        const auto lag2 = covariance_[2] - covariance_[0];
        const auto lag3 = covariance_[3] - covariance_[0];
        variance_quadratic_ = 1.5 * (4 * lag1 - lag2);
        variance_cubic_ = .5 * (15 * lag1 - 6 * lag2 + lag3);
    }
    double value(long double seconds) {
        const auto position = coordinate(seconds);
        const auto [floor, index] = floor_whole(position);
        const double u = static_cast<double>(position - floor);
        // Catmull-Rom cardinal cubic, continuous first derivative at knots.
        const std::array<double, 4> w{-.5*u + u*u - .5*u*u*u,
            1 - 2.5*u*u + 1.5*u*u*u, .5*u + 2*u*u - 1.5*u*u*u,
            -.5*u*u + .5*u*u*u};
        const auto t = u * (1 - u);
        const auto variance = covariance_[0] + t * t * (variance_quadratic_ + t * variance_cubic_);
        double result = 0;
        for (int i = 0; i < 4; ++i) {
            result += w[i] * knot(index + i - 1);
        }
        return result / std::sqrt(variance);
    }
    FixedGaussianKnotWindow knot_window(long double first_seconds, long double last_seconds,
                                        std::size_t maximum_knots, std::vector<double>& storage) {
        if (!(first_seconds <= last_seconds)) throw Error("fixed-time Gaussian window is reversed");
        // Cubic support is [-1, 2] relative to the floor. Include one more
        // knot at either end for an accelerator evaluating the index in FP64.
        const auto first = floor_whole(coordinate(first_seconds)).index - 2;
        const auto last = floor_whole(coordinate(last_seconds)).index + 3;
        const auto difference = static_cast<std::uint64_t>(last) - static_cast<std::uint64_t>(first);
        if (difference >= maximum_knots) throw Error("fixed-time Gaussian window exceeds its knot budget");
        const auto count = static_cast<std::size_t>(difference) + 1;
        if (count <= 2 * knots_.size()) {
            storage.resize(count);
            for (std::size_t i = 0; i < count; ++i) storage[i] = knot(first + static_cast<std::int64_t>(i));
        } else {
            constexpr std::size_t halo = taps - 1;
            const auto capacity = storage.max_size();
            if (count > capacity || capacity - count < halo)
                throw Error("fixed-time Gaussian window exceeds addressable storage");
            storage.resize(count + halo);
            // The coordinate guard covers cubic support and both FIR halos.
            auto source = first - radius;
            for (auto& sample : storage) sample = innovation(source++);

            // Sum each knot in the original tap order, with independent
            // adjacent knots as SIMD lanes. Delay the store until all lanes
            // have used their overlapping input. Later groups start beyond
            // the overwritten innovations.
            constexpr std::size_t lanes = 4;
            std::size_t i = 0;
#if defined(DATAPUMP_FIXED_GAUSSIAN_AVX2)
            if (count >= avx2_knots && __builtin_cpu_supports("avx2"))
                i = convolve_avx2(storage.data(), count, kernel_.data());
#endif
            for (; count - i >= lanes; i += lanes) {
                std::array<double, lanes> values{};
                for (std::size_t k = 0; k < kernel_.size(); ++k)
                    for (std::size_t lane = 0; lane < lanes; ++lane)
                        values[lane] += kernel_[k] * storage[i + lane + k];
                std::copy(values.begin(), values.end(), storage.data() + i);
            }
            for (; i < count; ++i) {
                double value = 0;
                for (std::size_t k = 0; k < kernel_.size(); ++k) value += kernel_[k] * storage[i + k];
                storage[i] = value;
            }
            storage.resize(count);
        }
        return {double(origin_), double(clock_), first, covariance_, storage};
    }
    double bounded_value(long double seconds) {
        // Phi(g)*2-1: exactly uniform[-1,1] marginal for this unit Gaussian.
        return std::erf(value(seconds) / std::sqrt(2.));
    }
    double knot_rate_hz() const { return static_cast<double>(clock_); }
    const auto& coefficients() const { return kernel_; }
};

// Independent proper-complex unit-mean-power field, with the same real-process
// width convention and fixed physical clock. This is diffuse fading, not a
// deterministic sinusoidal path or a measured universal propagation model.
class FixedGaussianRay {
    FixedGaussianProcess real_, imag_;
public:
    FixedGaussianRay(double width_hz, std::uint64_t seed)
        : real_(width_hz, seed ^ 0x5245414c4741494eULL),
          imag_(width_hz, seed ^ 0x494d41474741494eULL) {}
    std::complex<double> value(long double seconds) {
        constexpr double scale = .7071067811865475244;
        return scale * std::complex<double>{real_.value(seconds), imag_.value(seconds)};
    }
    std::array<FixedGaussianKnotWindow, 2> knot_windows(long double first_seconds, long double last_seconds,
            std::size_t maximum_knots, std::span<std::vector<double>, 2> storage) {
        return {real_.knot_window(first_seconds, last_seconds, maximum_knots, storage[0]),
                imag_.knot_window(first_seconds, last_seconds, maximum_knots, storage[1])};
    }
};

} // namespace datapump::channel_model::detail

#undef DATAPUMP_FIXED_GAUSSIAN_AVX2
