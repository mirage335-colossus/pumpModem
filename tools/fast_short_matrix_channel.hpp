#pragma once

#include "channel_random_process.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include "fast/fsk_parallel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>
#include <vector>

namespace datapump::fast::probe {

// Test-only source-side effects. The canonical simulation still provides
// oscillator, sample clock, receiver AWGN, and its observed quiet interval.
class AcousticMatrixChannel {
    using Sample = std::complex<float>;
    using Complex = std::complex<double>;
    using Source = SimulationChannel::Source;

    class DiffusePath {
        struct Delay {
            std::array<std::size_t, 4> lags{};
            std::array<double, 4> weights{};
            std::size_t count = 1;

            explicit Delay(double samples) {
                const auto integral = static_cast<std::size_t>(std::floor(samples));
                if (samples == std::round(samples)) {
                    lags[0] = integral;
                    weights[0] = 1.;
                    return;
                }
                // Use the canonical simulator's causal cubic delay even
                // when the entire differential support is below one sample.
                count = lags.size();
                const auto first = integral > 0 ? integral - 1 : 0;
                for (std::size_t i = 0; i < count; ++i) {
                    lags[i] = first + i;
                    double coefficient = 1.;
                    for (std::size_t j = 0; j < count; ++j) {
                        if (j == i) continue;
                        const auto other = static_cast<double>(first + j);
                        coefficient *= (samples - other) / (static_cast<double>(lags[i]) - other);
                    }
                    weights[i] = coefficient;
                }
            }

            std::size_t tail() const { return lags[count - 1]; }
        };

    public:
        DiffusePath(const SimulationSettings& effects, std::uint32_t sample_rate,
                    unsigned count)
            : sample_rate_(sample_rate), gain_(1. / std::sqrt(count)) {
            const auto seed = effects.seed.value_or(0);
            const auto maximum_lag = effects.delay_ms * effects.margin * sample_rate / 1000.;
            std::size_t last = 0;
            for (unsigned i = 0; i < count; ++i) {
                const auto& delay = delays_.emplace_back(i * maximum_lag / (count - 1));
                last = std::max(last, delay.tail());
                rays_.emplace_back(effects.doppler_hz * effects.margin,
                    seed ^ ((i + 1) * 0x9e3779b97f4a7c15ULL));
            }
            history_.resize(last + 1);
        }

        std::size_t tail() const { return history_.size() - 1; }
        std::size_t paths() const { return rays_.size(); }

        void apply(std::span<Sample> samples) {
            for (auto& sample : samples) {
                const auto position = tick_ % history_.size();
                history_[position] = sample;
                const auto time = static_cast<long double>(tick_) / sample_rate_;
                Complex mixed{};
                for (std::size_t i = 0; i < rays_.size(); ++i) {
                    const auto& delay = delays_[i];
                    Complex delayed{};
                    for (std::size_t tap = 0; tap < delay.count; ++tap) {
                        const auto lag = delay.lags[tap];
                        const auto past = position >= lag ? position - lag : position + history_.size() - lag;
                        delayed += delay.weights[tap] * static_cast<Complex>(history_[past]);
                    }
                    mixed += rays_[i].value(time) * delayed;
                }
                sample = static_cast<Sample>(gain_ * mixed);
                ++tick_;
            }
        }

    private:
        std::uint32_t sample_rate_;
        std::vector<Sample> history_;
        double gain_;
        std::vector<Delay> delays_;
        std::vector<channel_model::detail::FixedGaussianRay> rays_;
        std::uint64_t tick_ = 0;
    };

    // The same causal Blackman band reject as the Acoustic Worst fixture.
    // The FIR's 192-sample tail is included in the emitted source total.
    class BandReject {
    public:
        static constexpr std::size_t radius = 96;
        static constexpr std::size_t tail = 2 * radius;

        BandReject(double low_hz, double high_hz, std::uint32_t sample_rate) {
            const auto low = low_hz / sample_rate;
            const auto high = high_hz / sample_rate;
            constexpr auto pi = std::numbers::pi;
            for (std::size_t i = 0; i < coefficients_.size(); ++i) {
                const auto tap = static_cast<double>(i) - radius;
                const auto angle = pi * tap / radius;
                const auto window = .42 + .5 * std::cos(angle) + .08 * std::cos(2. * angle);
                const auto pass = tap == 0. ? 2. * (high - low) :
                    (std::sin(2. * pi * high * tap) - std::sin(2. * pi * low * tap)) / (pi * tap);
                coefficients_[i] = static_cast<float>((tap == 0. ? 1. : 0.) - window * pass);
            }
        }

        void apply(std::span<Sample> samples) {
            for (auto& sample : samples) {
                history_[cursor_ + coefficients_.size()] = history_[cursor_] = sample;
                Sample filtered{};
                for (std::size_t i = 0; i < coefficients_.size(); ++i)
                    filtered += history_[cursor_ + 1 + i] * coefficients_[i];
                sample = filtered;
                if (++cursor_ == coefficients_.size()) cursor_ = 0;
            }
        }

    private:
        std::array<float, tail + 1> coefficients_{};
        std::array<Sample, 2 * (tail + 1)> history_{};
        std::size_t cursor_ = 0;
    };

    class ToneReject {
        using Tone = std::array<Complex, fsk::parallel::observation_samples>;

    public:
        ToneReject(const Profile& profile, unsigned lost_groups, double weakest_tone_power,
                   std::uint64_t source_samples)
            : source_samples_(source_samples) {
            namespace bank = fsk::parallel;
            const bank::Schedule schedule(profile);
            const auto add = [&](unsigned group, unsigned label, double removal) {
                auto& tone = basis_.emplace_back();
                const auto bin = schedule.tone(group, label);
                for (std::size_t i = 0; i < tone.size(); ++i)
                    tone[i] = std::polar(1., 2. * std::numbers::pi * bin * i / tone.size());
                removal_.push_back(removal);
            };
            if (schedule.single) {
                add(0, 0, 1. - std::sqrt(weakest_tone_power));
            } else {
                const auto first = (schedule.groups() - lost_groups) / 2;
                for (unsigned group = first; group < first + lost_groups; ++group)
                    for (unsigned label = 0; label < 2; ++label) add(group, label, 1.);
            }
            coefficients_.resize(basis_.size());
        }

        std::size_t read(std::span<Sample> output, const Source& source) {
            namespace bank = fsk::parallel;
            if (sent_ < bank::leading_samples) {
                const auto count = source(output.first(std::min<std::uint64_t>(output.size(),
                    bank::leading_samples - sent_)));
                sent_ += count;
                return count;
            }
            if (cell_offset_ == cell_.size()) {
                const auto count = source(cell_);
                if (!count) return 0;
                if (count != cell_.size()) throw Error("Invalid native FSK cell during matrix tone rejection");
                reject_cell();
                cell_offset_ = 0;
            }
            const auto count = std::min(output.size(), cell_.size() - cell_offset_);
            std::ranges::copy(std::span(cell_).subspan(cell_offset_, count), output.begin());
            cell_offset_ += count;
            sent_ += count;
            return count;
        }

    private:
        void reject_cell() {
            namespace bank = fsk::parallel;
            const auto active_start = sent_ - bank::leading_samples;
            const auto intact = std::span(cell_).subspan(active_start == 0 ? bank::observation_samples : 0,
                bank::observation_samples);
            for (std::size_t k = 0; k < basis_.size(); ++k) {
                Complex coefficient{};
                for (std::size_t i = 0; i < intact.size(); ++i)
                    coefficient += static_cast<Complex>(intact[i]) * std::conj(basis_[k][i]);
                coefficients_[k] = removal_[k] * coefficient / static_cast<double>(intact.size());
            }
            constexpr auto ramp = bank::edge_ramp_seconds * bank::audio_rate;
            for (std::size_t i = 0; i < cell_.size(); ++i) {
                Complex subtraction{};
                for (std::size_t k = 0; k < basis_.size(); ++k)
                    subtraction += coefficients_[k] * basis_[k][i % bank::observation_samples];
                const auto to_start = active_start + i;
                const auto to_end = source_samples_ ? source_samples_ - 1 - (sent_ + i) : to_start;
                const auto edge = std::min(to_start, to_end);
                const auto gain = edge >= ramp ? 1. : .5 - .5 * std::cos(std::numbers::pi * edge / ramp);
                cell_[i] -= static_cast<Sample>(gain * subtraction);
            }
        }

        std::uint64_t source_samples_, sent_ = 0;
        std::array<Sample, fsk::parallel::cell_samples> cell_{};
        std::size_t cell_offset_ = cell_.size();
        std::vector<Tone> basis_;
        std::vector<double> removal_;
        std::vector<Complex> coefficients_;
    };

public:
    AcousticMatrixChannel(const Profile& profile, const SimulationSettings& full_settings,
                       const std::optional<GenerousBudget>& budget, bool many_ray, bool frequency_loss,
                       std::uint64_t source_samples = 0)
        : settings_(full_settings) {
        namespace bank = fsk::parallel;
        if (many_ray && full_settings.doppler_hz > 0.) {
            diffuse_.emplace(full_settings, profile.sample_rate, full_settings.delay_ms > 20. ? 16 : 8);
            settings_.delay_ms = settings_.doppler_hz = 0.;
            settings_.spread_evolution = SpreadEvolution::fixed;
        }
        if (budget && frequency_loss) {
            const auto q = budget->total_carriers ?
                1. - static_cast<double>(budget->lost_carriers) / budget->total_carriers :
                1. - static_cast<double>(budget->bandwidth_loss_percent) / 100.;
            double surviving_power = 1.;
            if (bank::matches(profile)) {
                tones_.emplace(profile, budget->lost_carriers, 1., source_samples);
                surviving_power = q;
                loss_model_ = "centered-removed-fsk-groups";
            } else if (bank::matches_single(profile)) {
                surviving_power = 2. * q - 1.;
                tones_.emplace(profile, 0, surviving_power, source_samples);
                loss_model_ = "weakest-fsk-alternative";
            } else if (profile.acoustic_ofdm) {
                const auto low = occupied_lower_hz(profile);
                const auto high = occupied_upper_hz(profile);
                notch_.emplace(low + q * (high - low), .45 * profile.sample_rate, profile.sample_rate);
                surviving_power = q;
                loss_model_ = "upper-band-fir-notch";
            } else {
                loss_model_ = "noise-equivalent-loss-budget";
            }
            if (settings_.noise_dbm_hz)
                *settings_.noise_dbm_hz += 10. * std::log10(surviving_power);
        } else if (budget) {
            loss_model_ = "noise-equivalent-loss-budget";
        }
        tail_left_ = tail_samples();
    }

    const SimulationSettings& settings() const { return settings_; }
    std::size_t tail_samples() const { return (diffuse_ ? diffuse_->tail() : 0) + (notch_ ? BandReject::tail : 0); }
    std::size_t path_count() const {
        return diffuse_ ? diffuse_->paths() : settings_.delay_ms > 0. || settings_.doppler_hz > 0. ? 2 : 1;
    }
    std::string_view loss_model() const { return loss_model_; }

    std::size_t read(std::span<Sample> output, const Source& source) {
        std::size_t count = 0;
        if (!ended_) {
            count = tones_ ? tones_->read(output, source) : source(output);
            ended_ = count == 0;
        }
        if (ended_) {
            count = std::min(tail_left_, output.size());
            std::ranges::fill(output.first(count), Sample{});
            tail_left_ -= count;
        }
        auto active = output.first(count);
        if (notch_) notch_->apply(active);
        if (diffuse_) diffuse_->apply(active);
        return count;
    }

private:
    SimulationSettings settings_;
    std::optional<DiffusePath> diffuse_;
    std::optional<BandReject> notch_;
    std::optional<ToneReject> tones_;
    std::string_view loss_model_ = "none";
    std::size_t tail_left_ = 0;
    bool ended_ = false;
};

} // namespace datapump::fast::probe
