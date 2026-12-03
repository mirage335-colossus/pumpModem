#pragma once

#include "moving_ofdm_schedule.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <stop_token>

namespace datapump::fast::acoustic_ofdm {

// The source clock and tile ordinals belong to the addressed receiver.
// Each call sees only a bounded neighborhood in that established clock.
class ShortBlockEqualizer {
public:
    using Complex = std::complex<double>;

    static constexpr std::size_t tile_samples = MovingOfdmSchedule::samples_per_tile;
    static constexpr std::size_t input_tiles = 8;
    static constexpr std::size_t output_tiles = 4;
    static constexpr std::size_t output_first_tile = 2;
    static constexpr std::size_t receive_radius = 192;
    static constexpr std::size_t transmit_radius = 96;
    // 500 Hz through 18 kHz at the public 48 kHz source clock.
    static constexpr std::size_t minimum_bin = MovingOfdmSchedule::first_bin;
    static constexpr std::size_t maximum_bin = MovingOfdmSchedule::last_occupied_bin;
    static constexpr std::size_t maximum_paths = 16;
    static constexpr std::size_t maximum_anchors = 6;
    // Two samples of estimator tolerance beyond the declared path support.
    static constexpr double maximum_fitted_delay = MovingOfdmSchedule::delay_support + 2.;

    using Tile = std::array<Complex, tile_samples>;
    using Output = std::array<Tile, output_tiles>;
    using TrainingCapture = std::span<const double, tile_samples + 2 * receive_radius>;
    using WindowCapture = std::span<const double, input_tiles * tile_samples + 2 * receive_radius>;
    using TransmitPulse = std::span<const float, transmit_radius + 1>;

    struct Band {
        std::size_t first_bin;
        std::size_t last_bin;
        double transmit_bin_scale;
    };

    struct Anchor {
        std::uint64_t sample;
        std::array<Complex, maximum_paths> gain{};
        std::array<Complex, maximum_paths> slope_per_sample{};
        double residual_variance = 0.;
    };

    // Supply the native transmitter's symmetric pulse, center coefficient first.
    ShortBlockEqualizer(Band, TransmitPulse, std::stop_token = {});
    ~ShortBlockEqualizer();
    ShortBlockEqualizer(const ShortBlockEqualizer&) = delete;
    ShortBlockEqualizer& operator=(const ShortBlockEqualizer&) = delete;

    // PCM index receive_radius is first_sample. known is the full independently
    // addressed, normalized training tile in frequency order. The virtual ADC
    // sampling grid, including the halo, must be identical in the two calls.
    // An anchor estimates the channel; the caller owns addressed verification.
    std::optional<Anchor> fit_training(TrainingCapture, std::uint64_t first_sample,
                                      const Tile& known, std::span<const double> sorted_delays,
                                      double real_noise_variance);

    // PCM index receive_radius is first_sample. Output corresponds to tiles
    // output_first_tile through output_first_tile + output_tiles - 1 and uses
    // the original constellation scale. Outside the occupied band bins are zero.
    // Return false for invalid/cancelled/empty windows and clear the output.
    // The caller schedules each window and classifies any resulting erasure.
    bool equalize(WindowCapture, std::uint64_t first_sample, std::span<const double> sorted_delays,
                  std::span<const Anchor>, double real_noise_variance, Output&);

    std::size_t workspace_bytes() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct ShortBlockEqualizer::Impl {
    using C = Complex;
    using DoublePlan = modem::detail::search_fft::DoublePlan;

    static constexpr auto n = tile_samples;
    static constexpr auto pulse_radius = transmit_radius;
    static constexpr auto paths = maximum_paths;
    static constexpr auto samples = n * input_tiles;
    static constexpr auto convolution_size = std::bit_ceil(samples + 2 * pulse_radius);
    static constexpr auto training_first = static_cast<std::size_t>(maximum_fitted_delay) + pulse_radius + 3;
    static constexpr auto training_end = n - pulse_radius;
    static constexpr auto training_center = (training_first + training_end - 1) / 2;
    static constexpr auto maximum_anchor_gap = 4 * n;
    static constexpr auto minimum_power = 1e-24;
    static constexpr auto iterations = 25;
    static constexpr auto pi = std::numbers::pi;

    using Buffer = std::array<C, samples>;
    using Coefficients = std::array<C, 2 * paths>;
    using NormalMatrix = std::array<std::array<C, 2 * paths + 1>, 2 * paths>;
    using PathGains = std::array<C, paths>;

    static bool finite(C value) noexcept {
        return std::isfinite(value.real()) && std::isfinite(value.imag());
    }

    static bool valid_noise(double real_noise_variance) noexcept {
        return std::isfinite(real_noise_variance) && real_noise_variance >= 0.;
    }

    static bool valid_delay(std::span<const double> delay) {
        if(delay.empty() || delay.size() > paths || delay.front() < 0. ||
           delay.back() > maximum_fitted_delay) return false;
        for(std::size_t ray = 0; ray < delay.size(); ++ray)
            if(!std::isfinite(delay[ray]) || (ray && !(delay[ray] > delay[ray - 1]))) return false;
        return true;
    }

    struct Ray {
        std::size_t first{};
        std::array<double, 4> weights{};

        explicit Ray(double delay = 0.) {
            const auto at = static_cast<std::size_t>(std::floor(delay));
            first = at ? at - 1 : 0;
            for(std::size_t j = 0; j < weights.size(); ++j) {
                weights[j] = 1.;
                for(std::size_t k = 0; k < weights.size(); ++k)
                    if(k != j) weights[j] *= (delay - first - k) / (static_cast<double>(j) - k);
            }
        }

        C at(std::span<const C> input, std::size_t index) const {
            C value{};
            for(std::size_t j = 0; j < weights.size(); ++j) value += weights[j] * input[index - first - j];
            return value;
        }
    };

    using Model = std::array<Ray, paths>;

    static Model make_model(std::span<const double> delays) {
        Model model;
        for(std::size_t ray = 0; ray < delays.size(); ++ray) model[ray] = Ray(delays[ray]);
        return model;
    }

    static double dot(const Buffer& lhs, const Buffer& rhs) {
        double total = 0.;
        for(std::size_t i = 0; i < samples; ++i) total += (std::conj(lhs[i]) * rhs[i]).real();
        return total;
    }

    static bool solve_normal(NormalMatrix& row, std::size_t count, Coefficients& result) {
        for(std::size_t i = 0; i < count; ++i) {
            auto pivot = i;
            for(auto j = i + 1; j < count; ++j)
                if(std::norm(row[j][i]) > std::norm(row[pivot][i])) pivot = j;
            if(pivot != i) std::swap(row[i], row[pivot]);
            const auto divisor = row[i][i];
            if(!finite(divisor) || std::abs(divisor) < minimum_power) return false;
            for(auto j = i; j <= count; ++j) row[i][j] /= divisor;
            for(std::size_t k = 0; k < count; ++k) {
                if(k == i) continue;
                const auto factor = row[k][i];
                for(auto j = i; j <= count; ++j) row[k][j] -= factor * row[i][j];
            }
        }
        for(std::size_t i = 0; i < count; ++i) {
            result[i] = row[i][count];
            if(!finite(result[i])) return false;
        }
        return true;
    }

    static bool valid_anchors(std::span<const Anchor> anchors, std::size_t count, std::uint64_t first) {
        if(anchors.size() < 2 || anchors.size() > maximum_anchors) return false;
        const auto first_output = first + output_first_tile * n;
        const auto last_output = first_output + output_tiles * n - 1;
        if(anchors.front().sample > first_output + n || anchors.back().sample < last_output - n) return false;
        if((anchors.front().sample < first && first - anchors.front().sample > maximum_anchor_gap) ||
           anchors.back().sample > first + samples + maximum_anchor_gap) return false;
        for(std::size_t i = 0; i < anchors.size(); ++i) {
            const auto& anchor = anchors[i];
            if(i && (anchor.sample <= anchors[i - 1].sample ||
                     anchor.sample - anchors[i - 1].sample > maximum_anchor_gap)) return false;
            for(std::size_t ray = 0; ray < count; ++ray)
                if(!finite(anchor.gain[ray]) || !finite(anchor.slope_per_sample[ray])) return false;
        }
        return true;
    }

    const Band band;
    const std::stop_token stop;
    bool valid = true;
    DoublePlan plan{convolution_size};
    ShortTileTransform tile_transform;
    std::array<double, receive_radius / 2> hilbert{};
    std::array<float, pulse_radius + 1> pulse{};
    std::array<C, convolution_size> pulse_response{}, convolution{};
    std::array<PathGains, samples> gains{};
    std::array<double, samples> diagonal{};
    Buffer observed{}, estimate{}, residual{}, step{}, normal{}, shaped{}, adjoint{};

    Impl(Band geometry, TransmitPulse taps, std::stop_token cancel)
        :band(geometry), stop(cancel) {
        valid = band.first_bin >= minimum_bin && band.last_bin >= band.first_bin &&
            band.last_bin <= maximum_bin && std::isfinite(band.transmit_bin_scale) &&
            band.transmit_bin_scale > 0. &&
            std::ranges::all_of(taps, [](float tap) {return std::isfinite(tap);}) &&
            std::ranges::any_of(taps, [](float tap) {return tap != 0.;});
        if(!valid || stop.stop_requested()) return;
        std::copy(taps.begin(), taps.end(), pulse.begin());
        for(std::size_t i = 0; i < hilbert.size(); ++i) {
            const auto k = 2 * i + 1;
            const auto phase = pi * k / receive_radius;
            hilbert[i] = 2. / (pi * k) * (.42 + .5 * std::cos(phase) + .08 * std::cos(2 * phase));
        }
        pulse_response.front() = pulse.front();
        for(std::size_t k = 1; k <= pulse_radius; ++k)
            pulse_response[k] = pulse_response[convolution_size - k] = pulse[k];
        modem::detail::search_fft::fft(pulse_response, false, plan);
    }

    bool front_end(std::span<const double> input, std::size_t count) {
        if(!std::ranges::all_of(input, [](double x) {return std::isfinite(x);})) return false;
        // Compensate the fixed receive filter's group delay after the required
        // halo has arrived. No sample later than the supplied halo is read.
        for(std::size_t t = 0; t < count; ++t) {
            const auto center = t + receive_radius;
            double imaginary = 0.;
            for(std::size_t i = 0; i < hilbert.size(); ++i) {
                const auto k = 2 * i + 1;
                imaginary += hilbert[i] * (input[center - k] - input[center + k]);
            }
            observed[t] = {input[center], imaginary};
        }
        return !stop.stop_requested();
    }

    void apply_pulse(const Buffer& input, Buffer& output) {
        std::copy(input.begin(), input.end(), convolution.begin());
        std::fill(convolution.begin() + samples, convolution.end(), C{});
        modem::detail::search_fft::fft(convolution, false, plan);
        for(std::size_t k = 0; k < convolution_size; ++k) convolution[k] *= pulse_response[k];
        modem::detail::search_fft::fft(convolution, true, plan);
        std::copy_n(convolution.begin(), samples, output.begin());
    }

    std::optional<Anchor> fit(TrainingCapture input, std::uint64_t first, const Tile& known,
                              std::span<const double> delay, double noise) {
        if(!valid || stop.stop_requested() || !valid_delay(delay) || !valid_noise(noise) ||
           first > std::numeric_limits<std::uint64_t>::max() - n ||
           !front_end(input, n)) return {};
        Tile waveform{}, transmitted{};
        for(auto k = band.first_bin; k <= band.last_bin; ++k) {
            if(!finite(known[k])) return {};
            waveform[k] = known[k] * band.transmit_bin_scale;
        }
        tile_transform.apply(waveform, true);
        // Unknown neighboring tiles have no coordinates in the fitting
        // matrix. Use only the interior supported by the full training tile
        // and its largest fitted propagation lag.
        for(std::size_t i = pulse_radius; i < n - pulse_radius; ++i) {
            transmitted[i] = waveform[i] * static_cast<double>(pulse.front());
            for(std::size_t k = 1; k <= pulse_radius; ++k)
                transmitted[i] += (waveform[i - k] + waveform[i + k]) * static_cast<double>(pulse[k]);
        }
        const auto model = make_model(delay);
        const auto count = delay.size();
        NormalMatrix normal{};
        for(auto i = training_first; i < training_end; ++i) {
            const auto z = (static_cast<double>(i) - training_center) / n;
            Coefficients row{};
            for(std::size_t r = 0; r < count; ++r) {
                row[r] = model[r].at(transmitted, i);
                row[count + r] = z * row[r];
            }
            for(std::size_t r = 0; r < 2 * count; ++r) {
                const auto conjugate = std::conj(row[r]);
                for(std::size_t s = 0; s < 2 * count; ++s) normal[r][s] += conjugate * row[s];
                normal[r][2 * count] += conjugate * observed[i];
            }
        }
        if(std::ranges::any_of(std::span(normal).first(count), [](const auto& row) {
            return !std::ranges::all_of(row, finite);
        }) || !(normal[0][0].real() > minimum_power)) return {};
        for(std::size_t r = count; r < 2 * count; ++r)
            normal[r][r] += std::max(10. * noise, minimum_power);
        Coefficients answer{};
        if(!solve_normal(normal, 2 * count, answer) || stop.stop_requested()) return {};
        Anchor anchor{.sample = first + training_center};
        for(std::size_t r = 0; r < count; ++r) {
            anchor.gain[r] = answer[r];
            anchor.slope_per_sample[r] = answer[count + r] / static_cast<double>(n);
        }
        for(auto i = training_first; i < training_end; ++i) {
            C predicted{};
            for(std::size_t r = 0; r < count; ++r)
                predicted += (anchor.gain[r] + (static_cast<double>(i) - training_center) *
                    anchor.slope_per_sample[r]) * model[r].at(transmitted, i);
            anchor.residual_variance += std::norm(observed[i] - predicted);
        }
        anchor.residual_variance /= training_end - training_first;
        if(!std::isfinite(anchor.residual_variance)) return {};
        return anchor;
    }

    bool fit_gains(std::uint64_t first, std::span<const Anchor> anchors, std::size_t count) {
        std::size_t left = 0;
        double total = 0.;
        for(std::size_t i = 0; i < samples; ++i) {
            const auto tick = first + i;
            while(left + 2 < anchors.size() && tick > anchors[left + 1].sample) ++left;
            const auto& a = anchors[left];
            const auto& b = anchors[left + 1];
            const auto gap = static_cast<double>(b.sample - a.sample);
            const auto u = tick <= a.sample ? 0. : tick >= b.sample ? 1. : (tick - a.sample) / gap;
            const auto u2 = u * u;
            const auto u3 = u2 * u;
            for(std::size_t r = 0; r < count; ++r) {
                const auto g = (2 * u3 - 3 * u2 + 1) * a.gain[r] +
                    (u3 - 2 * u2 + u) * gap * a.slope_per_sample[r] +
                    (-2 * u3 + 3 * u2) * b.gain[r] +
                    (u3 - u2) * gap * b.slope_per_sample[r];
                gains[i][r] = g;
                total += std::norm(g);
            }
        }
        return total > minimum_power && std::isfinite(total) && !stop.stop_requested();
    }

    bool solve(const Model& model, std::size_t count, double noise) {
        const auto sample_bin_scale = band.transmit_bin_scale / n;
        const auto signal_power = (band.last_bin - band.first_bin + 1) * sample_bin_scale * sample_bin_scale;
        if(!(signal_power > minimum_power) || !std::isfinite(signal_power)) return false;
        const auto ridge = std::max(2. * (noise / signal_power), minimum_power);
        // Rows that touch the edges depend on unknown samples outside this
        // window. Interior rows need neither cyclical wrapping nor replay.
        const auto first = pulse_radius + model[count - 1].first + 3;
        const auto end = samples - pulse_radius;
        diagonal.fill(ridge);
        adjoint.fill(C{});
        estimate.fill(C{});
        for(auto i = first; i < end; ++i) {
            for(std::size_t r = 0; r < count; ++r) {
                const auto projected = std::conj(gains[i][r]) * observed[i];
                const auto power = std::norm(gains[i][r]);
                for(std::size_t j = 0; j < model[r].weights.size(); ++j) {
                    const auto at = i - model[r].first - j;
                    const auto w = model[r].weights[j];
                    adjoint[at] += w * projected;
                    diagonal[at] += w * w * power;
                }
            }
        }
        apply_pulse(adjoint, residual);
        for(std::size_t i = 0; i < samples; ++i) step[i] = residual[i] / diagonal[i];
        auto cost = dot(residual, step);
        if(!(cost > minimum_power) || !std::isfinite(cost)) return false;
        const auto tiny = cost * 1e-14;
        for(int iteration = 0; iteration < iterations && cost > tiny; ++iteration) {
            if(stop.stop_requested()) return false;
            apply_pulse(step, shaped);
            adjoint.fill(C{});
            for(auto i = first; i < end; ++i) {
                C forward{};
                for(std::size_t r = 0; r < count; ++r)
                    forward += gains[i][r] * model[r].at(shaped, i);
                for(std::size_t r = 0; r < count; ++r) {
                    const auto projected = std::conj(gains[i][r]) * forward;
                    for(std::size_t j = 0; j < model[r].weights.size(); ++j)
                        adjoint[i - model[r].first - j] += model[r].weights[j] * projected;
                }
            }
            apply_pulse(adjoint, normal);
            for(std::size_t i = 0; i < samples; ++i) normal[i] += ridge * step[i];
            const auto curvature = dot(step, normal);
            if(!(curvature > 0.) || !std::isfinite(curvature)) return false;
            const auto alpha = cost / curvature;
            for(std::size_t i = 0; i < samples; ++i) {
                estimate[i] += alpha * step[i];
                residual[i] -= alpha * normal[i];
                shaped[i] = residual[i] / diagonal[i];
            }
            const auto next = dot(residual, shaped);
            if(!std::isfinite(next) || next < 0.) return false;
            const auto beta = next / cost;
            for(std::size_t i = 0; i < samples; ++i) step[i] = shaped[i] + beta * step[i];
            cost = next;
        }
        return !stop.stop_requested();
    }

    bool demodulate(WindowCapture input, std::uint64_t first, std::span<const double> delay,
                    std::span<const Anchor> anchors, double noise, Output& output) {
        for(auto& tile : output) tile.fill(C{});
        if(!valid || stop.stop_requested() || !valid_delay(delay) || !valid_noise(noise) ||
           first > std::numeric_limits<std::uint64_t>::max() - samples - maximum_anchor_gap ||
           !valid_anchors(anchors, delay.size(), first) || !front_end(input, samples) ||
           !fit_gains(first, anchors, delay.size()) || !solve(make_model(delay), delay.size(), noise)) return false;
        for(std::size_t i = 0; i < output.size(); ++i) {
            auto& tile = output[i];
            std::copy_n(estimate.begin() + (i + output_first_tile) * n, n, tile.begin());
            tile_transform.apply(tile, false);
            std::fill(tile.begin(), tile.begin() + band.first_bin, C{});
            std::fill(tile.begin() + band.last_bin + 1, tile.end(), C{});
            for(auto k = band.first_bin; k <= band.last_bin; ++k) tile[k] /= band.transmit_bin_scale;
            if(!std::ranges::all_of(tile, finite) || stop.stop_requested()) {
                for(auto& tile : output) tile.fill(C{});
                return false;
            }
        }
        return true;
    }
};

inline ShortBlockEqualizer::ShortBlockEqualizer(Band band, TransmitPulse pulse, std::stop_token stop)
    :impl_(std::make_unique<Impl>(band, pulse, stop)) {}
inline ShortBlockEqualizer::~ShortBlockEqualizer() = default;

inline std::optional<ShortBlockEqualizer::Anchor> ShortBlockEqualizer::fit_training(
    TrainingCapture input, std::uint64_t first, const Tile& known, std::span<const double> delay, double noise) {
    return impl_->fit(input, first, known, delay, noise);
}

inline bool ShortBlockEqualizer::equalize(WindowCapture input, std::uint64_t first,
    std::span<const double> delay, std::span<const Anchor> anchors, double noise, Output& out) {
    return impl_->demodulate(input, first, delay, anchors, noise, out);
}

inline std::size_t ShortBlockEqualizer::workspace_bytes() const noexcept {
    return sizeof(*this) + sizeof(Impl) + impl_->plan.working_bytes() +
        impl_->tile_transform.working_bytes() - sizeof(Tile) + 2 * sizeof(Tile) + sizeof(Impl::NormalMatrix);
}

}
