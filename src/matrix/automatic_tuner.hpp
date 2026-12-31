#pragma once

#include "datapump/matrix/session.hpp"
#include "matrix/observation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <stop_token>
#include <utility>
#include <vector>

namespace datapump::matrix::detail {

// The tuner knows the public frequency allowance and what arrives at its
// selected IF. It does not observe RF source frequencies or transmit timing.
// A power hit is a tentative tuning proposal. DATA from the ordinary keyed
// receiver confirms it, with a timeout for a tone from another source.
class AutomaticTuner {
public:
    static constexpr unsigned sample_rate = 32000;
    static constexpr std::size_t look_samples =
        static_cast<std::size_t>(sample_rate * simulation_tuning_look_seconds);

    AutomaticTuner(double half_range_hz, std::size_t word_samples, double receive_radius_hz,
                   double one_word_budget_hz, std::stop_token stop)
        : half_range_hz_(half_range_hz),
          scan_steps_(1 + static_cast<unsigned>(std::ceil(2. * half_range_hz / simulation_tuning_step_hz))),
          confirmation_samples_(2 * word_samples + 2 * sample_rate),
          midstream_recenter_hz_(std::max(recenter_hz, receive_radius_hz - one_word_budget_hz)),
          plan_(look_samples, stop), fft_(look_samples) {
        tune_to_scan_step();
    }

    double offset_hz() const { return report_.offset_hz; }
    bool settling() const { return settling_; }
    bool dispatching_data() const { return !settling_ && mode_ != Mode::scan; }
    bool confirmation_due(std::uint64_t through) const {
        return mode_ == Mode::candidate && !settling_ && through >= confirmation_deadline_;
    }
    const SimulationTuningReport& report() const { return report_; }
    std::size_t working_bytes() const { return fft_.capacity() * sizeof(Sample) + plan_.working_bytes(); }
    void account_gap(std::size_t samples) {
        report_.skipped_samples += samples;
        ++report_.input_gaps;
    }

    void observe(std::span<const Sample> input, std::uint64_t through, std::span<const Receipt> receipts,
                 std::stop_token stop) {
        if (mode_ == Mode::confirmed) {
            track(receipts, through);
            return;
        }
        if (settling_) {
            settling_ = false;
            return;
        }
        if (mode_ == Mode::candidate) {
            if (std::ranges::any_of(receipts, [](const Receipt& receipt) {
                return receipt.decision == Decision::data;
            })) {
                mode_ = Mode::confirmed;
                report_.confirmed = true;
                report_.confirmed_sample = through;
            } else if (confirmation_due(through)) {
                tune_next();
            }
            return;
        }
        if (input.size() != look_samples) return;
        const auto peak = spectral_peak(input, stop);
        if (look_ == 0) {
            first_peak_ = peak;
            ++look_;
        } else if (peak && first_peak_ && std::abs(*peak - *first_peak_) <= maximum_tone_separation_hz) {
            // Individual FSK tones need not be at the IF center. Center on
            // two observed peaks; the keyed receiver still searches the
            // residual offset, including the uncertainty of the tone indices.
            const auto offset = offset_hz() + (*peak + *first_peak_) / 2.;
            try_offset(offset, through);
        } else {
            tune_next();
        }
    }

private:
    enum class Mode { scan, candidate, confirmed };
    static constexpr double search_half_width_hz = 3200.;
    static constexpr double maximum_tone_separation_hz = 2100.;
    static constexpr double recenter_hz = 1700.;

    void track(std::span<const Receipt> receipts, std::uint64_t through) {
        std::optional<double> correction;
        for (const auto& receipt : receipts) {
            if (receipt.decision == Decision::data) {
                const auto residual = receipt.carrier_hz;
                if (std::abs(residual) < recenter_hz) {
                    pending_correction_.reset();
                    correction.reset();
                } else {
                    // Give the next slot a chance to close this burst before
                    // changing the LO. Retune during an episode only when
                    // another word of declared motion and fit uncertainty
                    // could leave the admitted search.
                    if (pending_correction_ && std::abs(residual) >= midstream_recenter_hz_)
                        correction = residual;
                    pending_correction_ = residual;
                }
            } else if (receipt.decision == Decision::quiet) {
                correction.reset();
            } else if (receipt.decision == Decision::complete) {
                correction = std::exchange(pending_correction_, std::nullopt);
            }
        }
        if (correction) {
            ++report_.recenter_commands;
            try_offset(offset_hz() + *correction, through);
        }
    }

    void tune(double offset) {
        look_ = 0;
        first_peak_.reset();
        pending_correction_.reset();
        // A new spectral look or promotion to a DATA candidate can keep
        // the current LO. Only initial setup or a changed dial loses input.
        if (report_.commands && offset == report_.offset_hz) return;
        report_.offset_hz = offset;
        ++report_.commands;
        settling_ = true;
    }

    void tune_to_scan_step() {
        const auto last_step = scan_steps_ - 1u;
        const auto step = std::min(scan_step_, 2 * last_step - scan_step_);
        const auto offset = last_step == 0 ? 0. :
            2. * half_range_hz_ * step / last_step - half_range_hz_;
        tune(offset);
    }

    void tune_next() {
        mode_ = Mode::scan;
        // Reverse without repeating the edge dwell. Changing when a dial
        // position is revisited can keep an outage from masking both passes.
        if (scan_steps_ > 1u) scan_step_ = (scan_step_ + 1u) % (2 * (scan_steps_ - 1u));
        tune_to_scan_step();
    }

    void try_offset(double offset, std::uint64_t through) {
        mode_ = Mode::candidate;
        report_.confirmed = false;
        tune(offset);
        confirmation_deadline_ = through + (settling_ ? look_samples : 0) + confirmation_samples_;
    }

    std::optional<double> spectral_peak(std::span<const Sample> input, std::stop_token stop) {
        for (std::size_t i = 0; i < look_samples; ++i) fft_[i] = input[i] * window_[i];
        modem::detail::search_fft::fft(fft_, false, plan_, stop);
        constexpr auto bin_hz = double(sample_rate) / look_samples;
        constexpr auto detector_width = static_cast<int>(search_half_width_hz / bin_hz);
        const auto power = [&](int bin) {
            return static_cast<double>(std::norm(fft_[static_cast<unsigned>(bin) & (look_samples - 1)]));
        };
        double floor_sum = 0., peak = 0.;
        int peak_bin = 0;
        for (int bin = -detector_width; bin <= detector_width; ++bin) {
            const auto value = power(bin);
            floor_sum += value;
            if (value > peak) {
                peak = value;
                peak_bin = bin;
            }
        }
        const auto threshold = floor_sum * (simulation_tuning_peak_to_floor / (2 * detector_width + 1));
        if (!(peak > threshold)) return {};
        // On the wide EME IF the two Matrix pilots straddle DATA by
        // 1250 Hz each. A single strong pilot is a poor center estimate.
        // Only use a second, distinct peak with the expected separation
        // and relative level. Both looks and keyed DATA confirmation remain.
        constexpr auto separation = static_cast<int>(2500. / bin_hz);
        static_assert(separation * bin_hz == 2500.);
        for (int delta = -1; delta <= 1; ++delta) {
            const int lower = peak_bin - separation + delta;
            const auto companion = power(lower);
            if (companion > threshold && companion >= .25 * peak && companion <= .85 * peak &&
                companion >= power(lower - 1) && companion >= power(lower + 1))
                return .5 * (peak_bin + lower) * bin_hz;
        }
        return peak_bin * bin_hz;
    }

    static inline const auto window_ = [] {
        std::array<float, look_samples> result;
        for (std::size_t i = 0; i < look_samples; ++i)
            result[i] = static_cast<float>(.5 - .5 * std::cos(2 * std::numbers::pi * i / look_samples));
        return result;
    }();
    const double half_range_hz_;
    const unsigned scan_steps_;
    const std::size_t confirmation_samples_;
    const double midstream_recenter_hz_;
    modem::detail::search_fft::FloatPlan plan_;
    std::vector<Sample> fft_;
    std::optional<double> first_peak_, pending_correction_;
    SimulationTuningReport report_;
    std::uint64_t confirmation_deadline_ = 0;
    unsigned scan_step_ = 0, look_ = 0;
    Mode mode_ = Mode::scan;
    bool settling_ = false;
};

} // namespace datapump::matrix::detail
