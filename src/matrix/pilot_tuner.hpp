#pragma once

#include "datapump/matrix/receiver.hpp"
#include "pilot_measurement.hpp"

namespace datapump::matrix::detail {

// Feedback from the receiver's selected IF. Neither a decoded callsign
// nor a DATA decision is required to tune. Only the keyed scorer admits DATA.
class PilotTuner {
    static constexpr double pair_radius = 350.; // both pilots inside ±1650 Hz
    static constexpr double scan_step = 600.;
    const unsigned rate_;
    const double radius_, lower_, upper_;
    const unsigned positive_, negative_;
    PilotMeasurement spectral_;
    std::vector<Sample> look_;
    std::size_t filled_ = 0;
    std::uint64_t samples_ = 0, last_pair_ = 0;
    std::uint64_t hold_until_ = 0;
    double offset_ = 0;
    unsigned scan_ = 0, dwell_ = 0;
    std::optional<double> candidate_;
    double dial_ = 0, reference_ = 0, measurement_ = 0;
    // Fit error versus dial, retaining a proportional prior until the dial
    // span distinguishes slope from IF, clock and common Doppler offset.
    double mean_x_ = 0, mean_y_ = 0, variance_ = 0, covariance_ = 0;
    HelperTuningReport state_{};

    static unsigned steps(double range) {
        return range > pair_radius ? unsigned(std::ceil((range - pair_radius) / scan_step)) : 0;
    }
    void next_view() {
        if (!positive_ && !negative_ && offset_ == 0.) return;
        scan_ = (scan_ + 1) % (positive_ + negative_ + 1);
        const auto paired = 2 * std::min(positive_, negative_);
        const auto step = scan_ <= paired ? (scan_ & 1 ? 1 : -1) * int((scan_ + 1) / 2) :
            (positive_ > negative_ ? 1 : -1) * int(scan_ - paired / 2);
        offset_ = std::clamp(step * scan_step, lower_, upper_);
        if (!state_.locks) state_.offset_hz = offset_;
        else if (!scan_) {
            // In a long quiet interval, listen mostly at the last working
            // setting. Still revisit the entire range for a changed station.
            offset_ = state_.offset_hz;
            hold_until_ = samples_ + 2ull * rate_;
        }
        ++state_.scans;
        candidate_.reset();
        dwell_ = 0;
    }
    void observe_look(std::stop_token stop) {
        ++dwell_;
        // Let the input filter settle after a scan move. This remains
        // continuously captured input on the original calendar.
        if (dwell_ == 1 && !state_.tracking) return;
        const auto z = spectral_.measure(look_, std::max(-pair_radius, -radius_ - offset_hz()),
            std::min(pair_radius, radius_ - offset_hz()), stop);
        if (z && candidate_ && std::abs(*z - *candidate_) < 5.) {
            const auto residual = .5 * (*z + *candidate_);
            const auto error = offset_hz() + residual;
            if (!state_.tracking) {
                ++state_.locks;
                if (!state_.first_lock_sample) state_.first_lock_sample = samples_;
                mean_x_ = dial_;
                mean_y_ = error;
                variance_ = covariance_ = 0;
                hold_until_ = 0;
                state_.offset_hz = offset_;
            }
            const auto dx = dial_ - mean_x_, dy = error - mean_y_;
            constexpr double weight = .125;
            mean_x_ += weight * dx;
            mean_y_ += weight * dy;
            variance_ = (1-weight) * (variance_ + weight * dx * dx);
            covariance_ = (1-weight) * (covariance_ + weight * dx * dy);
            last_pair_ = samples_;
            reference_ = dial_;
            measurement_ = error;
            state_.last_residual_hz = residual;
            state_.tracking = true;
            // Avoid repeated adjustments during an APSK record.
            if (std::abs(residual) > 12.) {
                state_.offset_hz = offset_ = std::clamp(error, lower_, upper_);
                ++state_.recenters;
                candidate_.reset();
                return;
            }
        }
        candidate_ = z;
        if (state_.tracking && samples_ - last_pair_ > 2ull * rate_) {
            state_.tracking = false;
            candidate_.reset();
            scan_ = 0;
            offset_ = 0.;
            dwell_ = 0;
        }
        if (!state_.tracking && samples_ >= hold_until_ && dwell_ >= 4 && (!z || dwell_ >= 5)) {
            if (hold_until_) {
                hold_until_ = 0;
                offset_ = 0.;
                candidate_.reset();
                dwell_ = 0;
            } else next_view();
        }
    }
public:
    static bool eligible(const Profile& p, const Search& s) {
        return s.track_helper && !p.sub9() && p.iq_rate() >= 8000 && s.carrier_radius_hz > 120.;
    }

    PilotTuner(const Profile& p, double radius_hz, bool live)
        : rate_(p.iq_rate()), radius_(std::min(radius_hz + 8., rate_ * .5)),
          lower_(live ? std::clamp(1300. - p.receive_audio_center_hz(), -radius_, 0.) : -radius_),
          upper_(live ? std::clamp(audio_rate * .5 - 1650. - p.receive_audio_center_hz(), 0., radius_) : radius_),
          positive_(steps(upper_)), negative_(steps(-lower_)), spectral_(rate_),
          look_(spectral_.look_samples()), dial_(p.rf_shift_hz) {}

    double offset_hz() const { return offset_; }
    const HelperTuningReport& report() const { return state_; }
    std::size_t remaining() const { return look_.size() - filled_; }
    std::size_t working_bytes() const {
        return sizeof(*this) + spectral_.working_bytes() + look_.capacity() * sizeof(Sample);
    }
    // A changed nominal receive dial already implies a phase reset.
    void select_dial(double dial) {
        if (dial_ == dial) return;
        dial_ = dial;
        filled_ = 0;
        candidate_.reset();
        if (!state_.tracking || !reference_) return;
        const double prior = measurement_ / reference_;
        const bool diverse = variance_ > .0001 * reference_ * reference_;
        const auto slope = diverse ? covariance_ / variance_ : prior;
        const auto predicted = measurement_ + slope * (dial - reference_);
        if (std::isfinite(predicted) && std::abs(predicted) <= radius_ + 8.) {
            state_.offset_hz = offset_ = std::clamp(predicted, lower_, upper_);
            ++state_.predictions;
        }
    }

    void observe(std::span<const Sample> iq, std::stop_token stop) {
        while (!iq.empty() && !stop.stop_requested()) {
            const auto n = std::min(remaining(), iq.size());
            std::copy_n(iq.begin(), n, look_.begin() + filled_);
            filled_ += n;
            samples_ += n;
            iq = iq.subspan(n);
            if (filled_ == look_.size()) {
                filled_ = 0;
                const auto old = offset_hz();
                observe_look(stop);
                // Do not use the remainder of an already mixed live packet
                // as evidence for a command which has yet to take effect.
                if (old != offset_hz()) {
                    samples_ += iq.size();
                    break;
                }
            }
        }
    }
};

} // namespace datapump::matrix::detail
