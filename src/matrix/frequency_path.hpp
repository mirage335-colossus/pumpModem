#pragma once

#include "datapump/matrix/session.hpp"
#include <algorithm>
#include <cmath>
#include <span>
#include <stdexcept>
#include <vector>

namespace datapump::matrix::detail {

// Integrate the emitted frequency, including outside the supplied knot range.
// Phase is evaluated by emission time so a delayed ray keeps its own history.
class FrequencyPath {
    std::vector<SimulationFrequency> knots_;
    std::vector<long double> phases_;
    long double origin_ = 0;
    std::size_t segment(double t) const {
        const auto it = std::upper_bound(knots_.begin(), knots_.end(), t,
            [](double time, const auto& knot) { return time < knot.seconds; });
        return it == knots_.begin() ? 0 : std::size_t(it - knots_.begin() - 1);
    }
    long double integral(double t) const {
        const auto i = segment(t);
        const long double dt = static_cast<long double>(t) - knots_[i].seconds;
        long double slope = 0;
        if (t >= knots_.front().seconds && i + 1 < knots_.size())
            slope = (static_cast<long double>(knots_[i+1].hz) - knots_[i].hz) /
                (static_cast<long double>(knots_[i+1].seconds) - knots_[i].seconds);
        return phases_[i] + dt * (knots_[i].hz + .5L * slope * dt);
    }
public:
    explicit FrequencyPath(std::span<const SimulationFrequency> knots) {
        if (knots.size() > 1025) throw std::invalid_argument("Matrix frequency path exceeds 1025 knots");
        knots_.assign(knots.begin(),knots.end());
        phases_.reserve(knots_.size());
        for (std::size_t i = 0; i < knots_.size(); ++i) {
            const auto& k = knots_[i];
            if (!std::isfinite(k.seconds) || std::abs(k.seconds) > 1.e9 ||
                !std::isfinite(k.hz) || std::abs(k.hz) > 1.e6 ||
                (i && !(knots_[i-1].seconds < k.seconds)))
                throw std::invalid_argument("Invalid Matrix emitted frequency path");
            phases_.push_back(i ? std::remainder(phases_.back() +
                (static_cast<long double>(k.seconds) - knots_[i-1].seconds) *
                (static_cast<long double>(k.hz) + knots_[i-1].hz) * .5L, 1.L) : 0);
        }
        if (!knots_.empty()) origin_ = integral(0);
    }
    bool empty() const { return knots_.empty(); }
    double frequency(double t) const {
        if (empty()) return 0;
        const auto i = segment(t);
        if (t < knots_.front().seconds || i+1 == knots_.size()) return knots_[i].hz;
        const auto& a = knots_[i]; const auto& b = knots_[i+1];
        return std::lerp(a.hz, b.hz, (t-a.seconds)/(b.seconds-a.seconds));
    }
    double cycles(double t) const {
        return empty() ? 0 : static_cast<double>(std::remainder(integral(t)-origin_, 1.L));
    }
};
}
