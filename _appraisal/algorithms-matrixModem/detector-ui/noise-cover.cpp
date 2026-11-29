#include "noise-cover.hpp"

#include "search_fft.hpp"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace matrix_detector_mockup {
namespace {

constexpr double sample_rate_hz = 3200.0;
constexpr double flat_edge_hz = 1100.0;
constexpr double stop_edge_hz = 1300.0;
constexpr std::size_t maximum_samples = 1U << 20;
constexpr std::size_t taper_samples = 64; // 20 ms at 3200 complex samples/s.

using CipherContext = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;

void set_error(std::string* error, const char* message) {
    if (error) *error = message;
}

double mean_power(std::span<const IqSample> samples) {
    long double sum = 0.0L;
    for (const auto sample : samples) {
        sum += static_cast<long double>(sample.real()) * sample.real()
             + static_cast<long double>(sample.imag()) * sample.imag();
    }
    return static_cast<double>(sum / samples.size());
}

double peak_magnitude(std::span<const IqSample> samples) {
    double peak = 0.0;
    for (const auto sample : samples) peak = std::max(peak, static_cast<double>(std::abs(sample)));
    return peak;
}

bool finite_samples(std::span<const IqSample> samples) {
    return std::all_of(samples.begin(), samples.end(), [](IqSample value) {
        return std::isfinite(value.real()) && std::isfinite(value.imag());
    });
}

double band_gain(double frequency_hz) {
    const double absolute = std::abs(frequency_hz);
    if (absolute <= flat_edge_hz) return 1.0;
    if (absolute >= stop_edge_hz) return 0.0;
    const double position = (absolute - flat_edge_hz) / (stop_edge_hz - flat_edge_hz);
    return 0.5 * (1.0 + std::cos(std::numbers::pi * position));
}

void shape_band(std::vector<IqSample>& samples,
                const datapump::modem::detail::search_fft::FloatPlan& plan) {
    using datapump::modem::detail::search_fft::fft;
    fft(samples, false, plan);
    const auto count = samples.size();
    for (std::size_t bin = 0; bin < count; ++bin) {
        const auto signed_bin = bin <= count / 2
            ? static_cast<std::int64_t>(bin)
            : static_cast<std::int64_t>(bin) - static_cast<std::int64_t>(count);
        const double frequency_hz = static_cast<double>(signed_bin) * sample_rate_hz / count;
        samples[bin] *= static_cast<float>(band_gain(frequency_hz));
    }
    fft(samples, true, plan);

    // Take the waveform to zero at the beginning and end of the burst. The
    // raised-cosine edge avoids a hard discontinuity while remaining short
    // compared with an individual FSK tone interval.
    for (std::size_t i = 0; i < taper_samples; ++i) {
        const double phase = std::numbers::pi * (static_cast<double>(i) + 1.0)
                           / (2.0 * static_cast<double>(taper_samples));
        const float gain = static_cast<float>(std::sin(phase) * std::sin(phase));
        samples[i] *= gain;
        samples[count - 1 - i] *= gain;
    }
    samples.front() = {};
    samples.back() = {};
}

bool gaussian_cover(std::size_t count, std::vector<IqSample>& samples,
                    const CoverKey* fixture_key) {
    samples.resize(count);
    std::vector<unsigned char> zeros(count * 16, 0);
    std::vector<unsigned char> bytes(count * 16, 0);
    CipherContext context(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);

    // EVP's raw ChaCha20 IV places a 64-bit counter before the 64-bit nonce.
    // A fixed key and zero IV are reserved for explicit deterministic fixtures.
    CoverKey key{};
    std::array<unsigned char, 16> iv{};
    if (fixture_key) {
        key = *fixture_key;
    } else {
        if (RAND_priv_bytes(key.data(), static_cast<int>(key.size())) != 1 ||
            RAND_priv_bytes(iv.data() + 8, 8) != 1) {
            OPENSSL_cleanse(key.data(), key.size());
            OPENSSL_cleanse(iv.data(), iv.size());
            return false;
        }
    }

    bool ok = context &&
        EVP_EncryptInit_ex(context.get(), EVP_chacha20(), nullptr, key.data(), iv.data()) == 1;
    int produced = 0;
    if (ok) {
        ok = EVP_EncryptUpdate(context.get(), bytes.data(), &produced, zeros.data(),
                               static_cast<int>(zeros.size())) == 1 &&
             produced == static_cast<int>(bytes.size());
    }
    OPENSSL_cleanse(key.data(), key.size());
    OPENSSL_cleanse(iv.data(), iv.size());
    if (!ok) {
        OPENSSL_cleanse(bytes.data(), bytes.size());
        return false;
    }

    auto uniform = [&bytes](std::size_t& cursor) {
        std::uint64_t word = 0;
        for (unsigned i = 0; i < 8; ++i) word = (word << 8) | bytes[cursor++];
        return (static_cast<double>(word >> 12) + 0.5) * 0x1.0p-52;
    };
    std::size_t cursor = 0;
    const double scale = 1.0 / std::sqrt(2.0);
    for (std::size_t i = 0; i < count; ++i) {
        const double u1 = uniform(cursor);
        const double u2 = uniform(cursor);
        const double radius = std::sqrt(-2.0 * std::log(u1)) * scale;
        const double angle = 2.0 * std::numbers::pi * u2;
        samples[i] = {static_cast<float>(radius * std::cos(angle)),
                      static_cast<float>(radius * std::sin(angle))};
    }
    OPENSSL_cleanse(bytes.data(), bytes.size());
    return true;
}

void scale_samples(std::vector<IqSample>& samples, double gain) {
    const float scale = static_cast<float>(gain);
    for (auto& sample : samples) sample *= scale;
}

} // namespace

bool make_noise_cover(std::span<const IqSample> tones, double fraction,
                      CoverWaveforms& output, std::string* error,
                      const CoverKey* fixture_key) {
    try {
        if (tones.size() < 4096 || tones.size() > maximum_samples ||
            (tones.size() & (tones.size() - 1)) != 0) {
            set_error(error, "noise cover requires 4096 to 1048576 power-of-two samples");
            return false;
        }
        if (!std::isfinite(fraction) || fraction < 0.0 || fraction >= 1.0) {
            set_error(error, "noise-cover fraction must be in [0, 1)");
            return false;
        }
        if (!finite_samples(tones)) {
            set_error(error, "tone waveform contains a non-finite sample");
            return false;
        }
        const double input_power = mean_power(tones);
        if (!(input_power > std::numeric_limits<double>::min()) || !std::isfinite(input_power)) {
            set_error(error, "tone waveform must have finite, nonzero mean power");
            return false;
        }

        using datapump::modem::detail::search_fft::FloatPlan;
        CoverWaveforms result;
        result.reference.assign(tones.begin(), tones.end());
        result.cover.assign(tones.size(), IqSample{});
        const FloatPlan plan(tones.size());
        shape_band(result.reference, plan);
        const double shaped_reference_power = mean_power(result.reference);
        if (!(shaped_reference_power > 0.0) || !std::isfinite(shaped_reference_power)) {
            set_error(error, "tone waveform has no energy in the noise-cover passband");
            return false;
        }
        scale_samples(result.reference, std::sqrt(input_power / shaped_reference_power));
        result.reference_mean_power = mean_power(result.reference);

        result.combined = result.reference;
        if (fraction > 0.0) {
            std::vector<IqSample> noise;
            if (!gaussian_cover(tones.size(), noise, fixture_key)) {
                set_error(error, "OpenSSL private ChaCha20 noise generation failed");
                return false;
            }
            shape_band(noise, plan);
            const double noise_power = mean_power(noise);
            if (!(noise_power > 0.0) || !std::isfinite(noise_power)) {
                set_error(error, "shaped noise cover has zero or invalid power");
                return false;
            }

            // Allocate the requested powers before accounting for the finite
            // realization's cross-term, then normalize the *sum* to the
            // matched Off reference power. Both components receive the same
            // joint gain, so the returned cover remains exactly additive.
            const double tone_gain = std::sqrt(1.0 - fraction);
            const double cover_gain = std::sqrt(fraction * input_power / noise_power);
            scale_samples(result.combined, tone_gain);
            scale_samples(noise, cover_gain);
            result.cover = std::move(noise);
            for (std::size_t i = 0; i < result.combined.size(); ++i)
                result.combined[i] += result.cover[i];

            const double sum_power = mean_power(result.combined);
            if (!(sum_power > 0.0) || !std::isfinite(sum_power)) {
                set_error(error, "combined waveform has zero or invalid power");
                return false;
            }
            const double joint_gain = std::sqrt(result.reference_mean_power / sum_power);
            scale_samples(result.combined, joint_gain);
            scale_samples(result.cover, joint_gain);
        }

        result.combined_mean_power = mean_power(result.combined);
        result.cover_mean_power = mean_power(result.cover);
        result.tone_mean_power = 0.0;
        for (std::size_t i = 0; i < result.combined.size(); ++i) {
            const auto tone_component = result.combined[i] - result.cover[i];
            result.tone_mean_power += std::norm(tone_component);
        }
        result.tone_mean_power /= result.combined.size();
        result.peak_magnitude = peak_magnitude(result.combined);
        if (!finite_samples(result.reference) || !finite_samples(result.combined) ||
            !finite_samples(result.cover) || !std::isfinite(result.combined_mean_power) ||
            !std::isfinite(result.peak_magnitude)) {
            set_error(error, "noise-cover construction produced non-finite output");
            return false;
        }
        output = std::move(result);
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return false;
    } catch (...) {
        set_error(error, "noise-cover construction failed unexpectedly");
        return false;
    }
}

} // namespace matrix_detector_mockup
