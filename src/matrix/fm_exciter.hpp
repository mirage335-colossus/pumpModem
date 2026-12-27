#pragma once

#include "datapump/matrix/modem.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

namespace datapump::matrix::detail {

// Turns the ordinary keyed MFSK audio waveform into an FM-D-compatible
// asymmetric deviation signal. The payload, tone schedule, keyed phase
// transitions and all FEC remain those of AudioWaveform; this class only
// changes the final audio presented to a radio configured for FM-D.
//
// Calling render in adjacent chunks is equivalent to rendering one large
// chunk. Scratch is retained by the instance, so one instance should be
// reused throughout one transmission and discarded before the next one.
class FmExciter {
public:
    explicit FmExciter(bool asymmetric = true) : asymmetric_(asymmetric) {}

    std::size_t render(const AudioWaveform& waveform, std::span<float> output,
                       std::size_t first_frame, float amplitude) {
        if (output.empty() || first_frame >= waveform.size_samples()) return 0;
        if (!std::isfinite(amplitude) || amplitude < 0.f || amplitude > 1.f)
            return 0;

        // One sample of context on the left and two on the right make both
        // phase and the frequency-dependent phase-warp coefficients independent of audio
        // callback boundaries. At a word edge, use a one-sided estimate.
        const std::size_t source_first = first_frame ? first_frame - 1 : first_frame;
        const std::size_t base = first_frame - source_first;
        const auto capacity = std::min(output.size() + base + std::size_t{2},
                                       waveform.size_samples() - source_first);
        in_phase_.resize(capacity);
        quadrature_.resize(capacity);
        phase_shift_.assign(capacity, -std::numbers::pi_v<double> / 2.0);
        const auto in_count = waveform.render(in_phase_, source_first);
        const auto q_count = waveform.render(quadrature_, source_first, phase_shift_);
        const auto available = std::min(in_count, q_count);
        const auto count = std::min(output.size(), available > base ? available - base : 0);
        if (!count) return 0;

        const auto theta_at = [&](std::size_t i) {
            return std::atan2(static_cast<double>(quadrature_[i]),
                              static_cast<double>(in_phase_[i]));
        };
        const auto wrap = [](double x) {
            return std::remainder(x, 2.0 * std::numbers::pi_v<double>);
        };
        constexpr double sample_rate = 48000.0;
        constexpr double max_reference_deviation = 2500.0;
        constexpr double tau = 2.0 * std::numbers::pi_v<double>;
        const auto phase_warp = [&](double theta, double frequency) {
            const double second = asymmetric_ ? second_harmonic(frequency) : 0.0;
            const double first = std::min(1.30, 2300.0 /
                std::max(1.0, frequency * (1.0 + 2.0 * std::abs(second))));
            return first * std::sin(theta) + second * std::sin(2.0 * theta);
        };
        const auto frequency_at = [&](std::size_t i) {
            double phase_step = 0.0;
            if (i > 0 && i + 1 < available) {
                phase_step = wrap(theta_at(i + 1) - theta_at(i - 1)) * .5;
            } else if (i + 1 < available) {
                phase_step = wrap(theta_at(i + 1) - theta_at(i));
            } else if (i > 0) {
                phase_step = wrap(theta_at(i) - theta_at(i - 1));
            }
            return std::abs(phase_step) * sample_rate / tau;
        };

        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t source_index = base + i;
            if (amplitude == 0.f) {
                output[i] = 0.f;
                continue;
            }
            const double magnitude = std::hypot(static_cast<double>(in_phase_[source_index]),
                                                static_cast<double>(quadrature_[source_index]));
            if (magnitude < 1e-5) {
                output[i] = 0.f;
                continue;
            }

            std::size_t left, right;
            if (source_index + 1 < available) {
                left = source_index;
                right = source_index + 1;
            } else if (source_index > 0) {
                left = source_index - 1;
                right = source_index;
            } else {
                // A one-sample tail cannot provide a derivative. Keeping it
                // quiet avoids inventing a frequency impulse at completion.
                output[i] = 0.f;
                continue;
            }
            const double frequency0 = frequency_at(left);
            const double frequency1 = frequency_at(right);
            if (!std::isfinite(frequency0) || !std::isfinite(frequency1) ||
                frequency0 < 1.0 || frequency1 < 1.0 ||
                frequency0 > 6000.0 || frequency1 > 6000.0) {
                output[i] = 0.f;
                continue;
            }
            const double warped0 = phase_warp(theta_at(left), frequency0);
            const double warped1 = phase_warp(theta_at(right), frequency1);
            // The modulation-index rule limits steady tones to 2300 Hz.
            // A keyed coefficient/phase transition can add a short derivative
            // term; cap the actual PCM to the radio's ±2500 Hz deviation
            // reference so it cannot request more than full-scale FM-D.
            constexpr double max_deviation_hz = max_reference_deviation;
            const double deviation = std::clamp(wrap(warped1 - warped0) * sample_rate / tau,
                                                -max_deviation_hz, max_deviation_hz);
            const double scaled = deviation / max_reference_deviation * static_cast<double>(amplitude);
            output[i] = static_cast<float>(scaled);
        }
        return count;
    }

private:
    static double second_harmonic(double frequency) {
        // Give low and midband symbols the asymmetric spectral boost while
        // tapering it to zero before the upper edge of the Matrix audio band.
        const double blend = std::clamp((1350.0 - frequency) / 200.0, 0.0, 1.0);
        return -0.20 * blend;
    }

    bool asymmetric_;
    std::vector<float> in_phase_;
    std::vector<float> quadrature_;
    std::vector<double> phase_shift_;
};

} // namespace datapump::matrix::detail
