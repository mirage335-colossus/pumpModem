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
#include <utility>

namespace matrix_detector_mockup {
namespace {

constexpr double sample_rate_hz = 3200.0;
constexpr std::size_t maximum_samples = 1U << 20;
constexpr std::size_t taper_samples = 64; // 20 ms at 3200 complex samples/s.

using CipherContext = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;
using datapump::modem::detail::search_fft::FloatPlan;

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

double band_gain(double frequency_hz, const NoiseCoverBand& band) {
    const double distance = std::abs(frequency_hz - band.center_hz);
    if (distance <= band.flat_half_width_hz) return 1.0;
    if (distance >= band.flat_half_width_hz + band.transition_hz) return 0.0;
    const double position = (distance - band.flat_half_width_hz) / band.transition_hz;
    return 0.5 * (1.0 + std::cos(std::numbers::pi * position));
}

void shape_band(std::vector<IqSample>& samples, const FloatPlan& plan, const NoiseCoverBand& band) {
    using datapump::modem::detail::search_fft::fft;
    fft(samples, false, plan);
    const auto count = samples.size();
    for (std::size_t bin = 0; bin < count; ++bin) {
        const auto signed_bin = bin <= count / 2
            ? static_cast<std::int64_t>(bin)
            : static_cast<std::int64_t>(bin) - static_cast<std::int64_t>(count);
        const double frequency_hz = static_cast<double>(signed_bin) * sample_rate_hz / count;
        samples[bin] *= static_cast<float>(band_gain(frequency_hz, band));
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
                    const CoverKey& key, const CoverNonce& nonce) {
    samples.resize(count);
    std::vector<unsigned char> zeros(count * 16, 0);
    std::vector<unsigned char> bytes(count * 16, 0);
    CipherContext context(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);

    // EVP's raw ChaCha20 IV places a 64-bit counter before the 64-bit nonce.
    std::array<unsigned char, 16> iv{};
    std::copy(nonce.begin(), nonce.end(), iv.begin() + 8);

    bool ok = context &&
        EVP_EncryptInit_ex(context.get(), EVP_chacha20(), nullptr, key.data(), iv.data()) == 1;
    int produced = 0;
    if (ok) {
        ok = EVP_EncryptUpdate(context.get(), bytes.data(), &produced, zeros.data(),
                               static_cast<int>(zeros.size())) == 1 &&
             produced == static_cast<int>(bytes.size());
    }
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

bool valid_sample_count(std::size_t count, std::string* error) {
    if (count < 4096 || count > maximum_samples || (count & (count - 1)) != 0) {
        set_error(error, "noise cover requires 4096 to 1048576 power-of-two samples");
        return false;
    }
    return true;
}

bool valid_tones(std::span<const IqSample> tones, std::string* error) {
    if (!valid_sample_count(tones.size(), error)) return false;
    if (!finite_samples(tones)) {
        set_error(error, "tone waveform contains a non-finite sample");
        return false;
    }
    return true;
}

bool valid_cover_band(const NoiseCoverBand& band, std::string* error) {
    if (!(band.flat_half_width_hz > 0. && band.transition_hz > 0. &&
          std::abs(band.center_hz) + band.flat_half_width_hz + band.transition_hz <= sample_rate_hz / 2.)) {
        set_error(error, "cover passband and transition must fit inside the Matrix IQ Nyquist interval");
        return false;
    }
    return true;
}

bool shape_reference(std::span<const IqSample> tones, const FloatPlan& plan,
                     double target_power, const NoiseCoverBand& band,
                     CoverWaveforms& result, std::string* error) {
    result.reference.assign(tones.begin(), tones.end());
    shape_band(result.reference, plan, band);
    const double power = mean_power(result.reference);
    if (!(power > 0.0) || !std::isfinite(power)) {
        set_error(error, "tone waveform has no energy in the noise-cover passband");
        return false;
    }
    scale_samples(result.reference, std::sqrt(target_power / power));
    result.reference_mean_power = mean_power(result.reference);
    return true;
}

bool make_shaped_noise(std::size_t count, const FloatPlan& plan, double target_power,
                       const NoiseCoverBand& band, std::vector<IqSample>& noise, std::string* error,
                       const CoverKey& key, const CoverNonce& nonce) {
    if (target_power == 0.0) {
        noise.assign(count, IqSample{});
        return true;
    }
    if (!gaussian_cover(count, noise, key, nonce)) {
        set_error(error, "OpenSSL private ChaCha20 noise generation failed");
        return false;
    }
    shape_band(noise, plan, band);
    const double power = mean_power(noise);
    if (!(power > 0.0) || !std::isfinite(power)) {
        set_error(error, "shaped noise cover has zero or invalid power");
        return false;
    }
    scale_samples(noise, std::sqrt(target_power / power));
    return true;
}

bool finish_cover(CoverWaveforms& result, CoverWaveforms& output, std::string* error) {
    result.combined_mean_power = mean_power(result.combined);
    result.cover_mean_power = mean_power(result.cover);
    result.peak_magnitude = peak_magnitude(result.combined);
    if (!finite_samples(result.reference) || !finite_samples(result.combined) ||
        !finite_samples(result.cover) || !std::isfinite(result.combined_mean_power) ||
        !std::isfinite(result.peak_magnitude) || !std::isfinite(result.tone_mean_power)) {
        set_error(error, "noise-cover construction produced non-finite output");
        return false;
    }
    output = std::move(result);
    if (error) error->clear();
    return true;
}

} // namespace

CoverSession::~CoverSession() {
    OPENSSL_cleanse(key_.data(), key_.size());
    OPENSSL_cleanse(nonce_.data(), nonce_.size());
}

bool new_cover_session(CoverSession& session, std::string* error) {
    if (RAND_priv_bytes(session.key_.data(), static_cast<int>(session.key_.size())) != 1 ||
        RAND_priv_bytes(session.nonce_.data(), static_cast<int>(session.nonce_.size())) != 1) {
        OPENSSL_cleanse(session.key_.data(), session.key_.size());
        OPENSSL_cleanse(session.nonce_.data(), session.nonce_.size());
        session.initialized_ = false;
        set_error(error, "OpenSSL could not generate fresh cover session material");
        return false;
    }
    session.initialized_ = true;
    if (error) error->clear();
    return true;
}

bool new_cover_session(CoverSession& session, const CoverKey& key, const CoverNonce& nonce,
                       std::string* error) {
    session.key_ = key;
    session.nonce_ = nonce;
    session.initialized_ = true;
    if (error) error->clear();
    return true;
}

bool regenerate_cover_reference(std::size_t count, const NoiseCoverBand& band,
                                const CoverSession& session, std::vector<IqSample>& reference,
                                std::string* error) {
    if (!session.initialized_) {
        set_error(error, "cover session has no initialized key and nonce");
        return false;
    }
    if (!valid_sample_count(count, error) || !valid_cover_band(band, error)) return false;
    try {
        const FloatPlan plan(count);
        std::vector<IqSample> regenerated;
        if (!make_shaped_noise(count, plan, 1.0, band, regenerated, error, session.key_, session.nonce_))
            return false;
        reference = std::move(regenerated);
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        set_error(error, exception.what());
        return false;
    }
}

bool make_noise_cover(std::span<const IqSample> tones, double fraction,
                      CoverWaveforms& output, std::string* error,
                      const CoverKey* fixture_key) {
    try {
        if (!std::isfinite(fraction) || fraction < 0.0 || fraction >= 1.0) {
            set_error(error, "noise-cover fraction must be in [0, 1)");
            return false;
        }
        if (!valid_tones(tones, error)) return false;
        const double input_power = mean_power(tones);
        if (!(input_power > std::numeric_limits<double>::min()) || !std::isfinite(input_power)) {
            set_error(error, "tone waveform must have finite, nonzero mean power");
            return false;
        }

        CoverWaveforms result;
        const FloatPlan plan(tones.size());
        const NoiseCoverBand band;
        const double cover_power = fraction * input_power;
        CoverSession session;
        if (cover_power > 0.0 && !(fixture_key ? new_cover_session(session, *fixture_key, {}, error)
                                              : new_cover_session(session, error))) return false;
        if (!shape_reference(tones, plan, input_power, band, result, error) ||
            !make_shaped_noise(tones.size(), plan, cover_power, band, result.cover, error,
                               session.key_, session.nonce_)) return false;

        result.combined = result.reference;
        if (fraction > 0.0) {
            // Allocate the requested powers before accounting for the finite
            // realization's cross-term, then normalize the *sum* to the
            // matched Off reference power. Both components receive the same
            // joint gain, so the returned cover remains exactly additive.
            scale_samples(result.combined, std::sqrt(1.0 - fraction));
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

        for (std::size_t i = 0; i < result.combined.size(); ++i) {
            const auto tone_component = result.combined[i] - result.cover[i];
            result.tone_mean_power += std::norm(tone_component);
        }
        result.tone_mean_power /= result.combined.size();
        return finish_cover(result, output, error);
    } catch (const std::exception& exception) {
        set_error(error, exception.what());
        return false;
    } catch (...) {
        set_error(error, "noise-cover construction failed unexpectedly");
        return false;
    }
}

bool make_calibrated_noise_cover(std::span<const IqSample> tones, double fsk_mw,
                                 double cover_mw, CoverWaveforms& output,
                                 std::string* error, const CoverSession* session,
                                 const NoiseCoverBand& band) {
    try {
        if (!std::isfinite(fsk_mw) || fsk_mw <= 0.0 || !std::isfinite(cover_mw) || cover_mw < 0.0) {
            set_error(error, "calibrated FSK power must be positive and cover power must be nonnegative");
            return false;
        }
        if (!valid_tones(tones, error) || !valid_cover_band(band, error)) return false;

        CoverWaveforms result;
        const FloatPlan plan(tones.size());
        if (!shape_reference(tones, plan, fsk_mw, band, result, error)) return false;
        if (cover_mw > 0.0) {
            CoverSession local;
            if (!session) {
                if (!new_cover_session(local, error)) return false;
                session = &local;
            }
            if (!regenerate_cover_reference(tones.size(), band, *session, result.cover, error)) return false;
            scale_samples(result.cover, std::sqrt(cover_mw / mean_power(result.cover)));
        } else {
            result.cover.resize(tones.size());
        }
        result.combined = result.reference;
        for (std::size_t i = 0; i < result.combined.size(); ++i)
            result.combined[i] += result.cover[i];
        result.tone_mean_power = result.reference_mean_power;
        if (result.reference_mean_power <= 0.0 || (cover_mw > 0.0 && mean_power(result.cover) <= 0.0)) {
            set_error(error, "calibrated component power is below floating-point support");
            return false;
        }
        return finish_cover(result, output, error);
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return false;
    } catch (...) {
        set_error(error, "noise-cover construction failed unexpectedly");
        return false;
    }
}

} // namespace matrix_detector_mockup
