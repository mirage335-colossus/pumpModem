#pragma once

#include "datapump/matrix/session.hpp"
#include <algorithm>
#include <cmath>

namespace datapump::matrix::detail {

inline constexpr double power_transition_seconds = .05;
inline double smooth_power_mix(double from, double to, double x) {
    return std::lerp(from, to, x*x*(3.-2.*x));
}

// Reverse the variation across each DATA word with the scheduled phase.
// No additional keystream draw, payload-dependent choice or RX state.
class PowerEnvelope {
    double fraction_, direction_;
public:
    PowerEnvelope(AveragePower power, std::uint8_t phase_quarters)
        : fraction_(average_fraction(power)), direction_(phase_quarters & 1 ? -1. : 1.) {}

    double gain(double offset, double word_samples) const {
        if (fraction_ == 1.) return 1.;
        // The odd perturbation cancels in the discrete word mean. Value
        // and slope vanish at both boundaries, even on a reversal.
        // v²(2u-1) reaches ±1/(25√5) at 2u-1 = ±1/√5.
        const double u = std::clamp(offset / word_samples, 0., 1.);
        const double v = u * (1. - u);
        const double scale = courtesy_ripple * 25. * std::sqrt(5.);
        return std::sqrt(fraction_ * (1. + direction_ * scale * v * v * (2. * u - 1.)));
    }
};

// Crossfade only on a real Auto transition. Use the number of consumed
// samples, including when a resampler accepts only part of its input.
class PlaybackPower {
    TransmitPower setting_;
    double samples_, position_, target_;
    double position(std::size_t n) const {
        return position_ < target_ ? std::min(target_, position_ + n)
                                   : std::max(target_, position_ - n);
    }
public:
    PlaybackPower(const TransmitPower& setting, double rate)
        : setting_(setting), samples_(std::max(1.,std::round(rate * power_transition_seconds))),
          position_(setting.current() == AveragePower::full ? 0. : samples_), target_(position_) {}
    void refresh() {
        if (setting_.automatic) target_ = setting_.current() == AveragePower::full ? 0. : samples_;
    }
    bool active() const { return position_ != 0. || target_ != 0.; }
    double mix(double reduced, std::size_t offset) const {
        if (position_ == target_) return target_ ? reduced : 1.;
        const double x = position(offset) / samples_;
        return smooth_power_mix(1., reduced, x);
    }
    void advance(std::size_t samples) { position_ = position(samples); }
};
} // namespace datapump::matrix::detail
