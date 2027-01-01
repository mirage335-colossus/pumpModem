#pragma once

// Reproducible impairment preparation for native SONATE-2 recording checks.
// This header lives with the test sources and is not part of the application.
#include "matrix_field_capture.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numbers>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sonate_capture {
namespace fs = std::filesystem;
inline constexpr std::size_t rate = 48000;
inline constexpr std::size_t pass_samples = 384 * rate;
inline constexpr double opening = 1798801514.;
inline constexpr double nm_origin = 1798801092.835583448;
inline constexpr double line_test_center_hz = 13070.;
inline constexpr std::size_t notch_length = 1801;
inline constexpr std::size_t transform_size = 16384;
inline constexpr std::size_t fade_half_period = rate * 80 / 1000;
inline constexpr std::size_t fade_transition = rate * 10 / 1000;

template<class T>
void little_endian(std::span<T> samples) {
    if constexpr (std::endian::native != std::endian::little) {
        for (auto& sample : samples) {
            auto bytes = std::bit_cast<std::array<unsigned char, sizeof(T)>>(sample);
            std::ranges::reverse(bytes);
            sample = std::bit_cast<T>(bytes);
        }
    }
}

// The standalone monitor supplies a capture path at run time. Only the
// recording tests require the configured archive and site lookup.
#ifdef SONATE_IF_ARCHIVE
inline std::vector<std::int16_t> input_pcm(std::string_view site) {
    const fs::path archive = SONATE_IF_ARCHIVE;
    if (site == "nm") {
        const auto whole = matrix_field::read_adpcm(
            archive / "web/nm/SONATEdeck-rtl2-01.adpcm");
        const auto start = std::llround((opening - nm_origin) * rate);
        if (start < 0 || std::uint64_t(start) + pass_samples > whole.size())
            throw std::runtime_error("Alamogordo IF window is outside archived capture");
        return {whole.begin() + start, whole.begin() + start + pass_samples};
    }
    if (site == "fw") {
        std::vector<std::int16_t> whole;
        for (const auto part : {"part00", "part01", "part02"}) {
            const auto path = archive / "web/fw" / (std::string("SONATEdeck-01.s16.") + part);
            std::ifstream input(path, std::ios::binary | std::ios::ate);
            if (!input) throw std::runtime_error("cannot open Fort Worth signed PCM part");
            const auto size = input.tellg();
            if (size <= 0 || size % 2 != 0)
                throw std::runtime_error("invalid Fort Worth signed PCM part length");
            const auto count = static_cast<std::size_t>(size) / 2;
            const auto old = whole.size();
            whole.resize(old + count);
            input.seekg(0);
            if (!input.read(reinterpret_cast<char*>(whole.data() + old), size))
                throw std::runtime_error("short Fort Worth PCM read");
        }
        little_endian(std::span(whole));
        const double origin = 1798800970.353083372;
        const auto start = std::llround((opening - origin) * rate);
        if (start < 0 || std::uint64_t(start) + pass_samples > whole.size())
            throw std::runtime_error("Fort Worth IF window is outside archived capture");
        return {whole.begin() + start, whole.begin() + start + pass_samples};
    }
    throw std::runtime_error("unknown SONATE-2 recording site");
}
#endif

namespace detail {
using C = std::complex<float>;
inline std::vector<float> notch() {
    constexpr double cutoff = 250.;
    const auto mid = static_cast<std::ptrdiff_t>(notch_length / 2);
    std::vector<float> h(notch_length);
    for (std::size_t i = 0; i < notch_length; ++i) {
        const auto m = static_cast<std::ptrdiff_t>(i) - mid;
        const double lowpass = m == 0 ? 2. * cutoff / rate :
            std::sin(2. * std::numbers::pi * cutoff * m / rate) / (std::numbers::pi * m);
        const double blackman = .42 - .5 * std::cos(2. * std::numbers::pi * i / (notch_length - 1)) +
            .08 * std::cos(4. * std::numbers::pi * i / (notch_length - 1));
        const double bandpass = 2. * lowpass * blackman *
            std::cos(2. * std::numbers::pi * line_test_center_hz * m / rate);
        h[i] = static_cast<float>((m == 0 ? 1. : 0.) - bandpass);
    }
    return h;
}

inline std::vector<float> reject_line(std::span<const float> input) {
    if (input.size() != pass_samples)
        throw std::invalid_argument("line rejection expects one 384-second capture");
    using namespace datapump::modem::detail::search_fft;
    constexpr std::size_t overlap = notch_length - 1;
    constexpr std::size_t stride = transform_size - overlap;
    constexpr std::size_t delay = overlap / 2;
    const auto taps = notch();
    FloatPlan plan(transform_size);
    std::vector<C> frequency(transform_size), work(transform_size);
    std::copy(taps.begin(), taps.end(), frequency.begin());
    fft(frequency, false, plan);
    const auto convolution_count = input.size() + delay;
    std::vector<float> convolution(convolution_count);
    for (std::size_t base = 0; base < convolution_count; base += stride) {
        std::fill(work.begin(), work.end(), C{});
        const auto start = static_cast<std::ptrdiff_t>(base) - std::ptrdiff_t(overlap);
        for (std::size_t j = 0; j < transform_size; ++j) {
            const auto sample_index = start + static_cast<std::ptrdiff_t>(j);
            if (sample_index >= 0 && std::size_t(sample_index) < input.size())
                work[j] = input[std::size_t(sample_index)];
        }
        fft(work, false, plan);
        for (std::size_t j = 0; j < transform_size; ++j) work[j] *= frequency[j];
        fft(work, true, plan);
        const auto count = std::min(stride, convolution_count - base);
        for (std::size_t j = 0; j < count; ++j)
            convolution[base + j] = work[overlap + j].real();
    }
    std::vector<float> output(input.size());
    std::copy_n(convolution.begin() + delay, output.size(), output.begin());
    return output;
}

inline double carrier_envelope(std::size_t sample) {
    const auto period = 2 * fade_half_period;
    const auto phase = sample % period;
    const auto ramp = [](double p) {
        return .5 - .5 * std::cos(std::numbers::pi * p);
    };
    // End each transition at the boundary, including the period wrap.
    const auto t=phase%fade_half_period;
    const auto u=t<fade_half_period-fade_transition?0.:
        ramp(double(t-(fade_half_period-fade_transition))/fade_transition);
    return phase<fade_half_period?1.-u:u;
}
} // namespace detail

inline std::vector<float> prepare(std::span<const std::int16_t> input,
        double noise_db, unsigned seed, bool attenuate, bool noise_only = false,
        double residual_carrier_amplitude = 0., bool intermittent_carrier = false,
        std::span<const std::int16_t> continuation = {}) {
    if (input.size() != pass_samples)
        throw std::invalid_argument("SONATE-2 impairment expects one 384-second recording");
    if (!std::isfinite(residual_carrier_amplitude) ||
        residual_carrier_amplitude < 0. || residual_carrier_amplitude > 1.)
        throw std::invalid_argument("residual carrier amplitude must be in [0,1]");
    if (!attenuate && (residual_carrier_amplitude != 0. || intermittent_carrier))
        throw std::invalid_argument("residual-carrier controls require line attenuation");
    if (!continuation.empty() && (attenuate || noise_only))
        throw std::invalid_argument("continuation requires unfiltered recording input");
    std::vector<float> samples(input.size() + continuation.size());
    double power = 0.;
    for (std::size_t i = 0; i < input.size(); ++i) {
        samples[i] = static_cast<float>(input[i]) / 32768.f;
        power += double(samples[i]) * samples[i];
    }
    // A paced monitor needs subsequent real fields to cross the pass boundary.
    // Keep the original 384 s RMS and draw continuously from one generator.
    const double rms = std::sqrt(power / input.size());
    for (std::size_t i = 0; i < continuation.size(); ++i)
        samples[input.size() + i] = static_cast<float>(continuation[i]) / 32768.f;
    if (attenuate) {
        const auto original = samples;
        auto notched = detail::reject_line(original);
        if (residual_carrier_amplitude == 0. && !intermittent_carrier) {
            samples = std::move(notched);
        } else {
            for (std::size_t i = 0; i < samples.size(); ++i) {
                const double envelope = intermittent_carrier ? detail::carrier_envelope(i) : 1.;
                const float residual = original[i] - notched[i];
                samples[i] = notched[i] + static_cast<float>(residual_carrier_amplitude * envelope) * residual;
            }
        }
    }
    if (noise_only) std::ranges::fill(samples, 0.f);
    if (noise_db != -std::numeric_limits<double>::infinity()) {
        if (!std::isfinite(noise_db) || noise_db < -80. || noise_db > 40.)
            throw std::invalid_argument("added noise level must be -inf or in [-80,40] dB");
        std::mt19937 generator(seed);
        std::normal_distribution<float> gaussian;
        const float sigma = static_cast<float>(rms * std::pow(10., noise_db / 20.));
        for (auto& sample : samples) sample += sigma * gaussian(generator);
    }
    return samples;
}
} // namespace sonate_capture
