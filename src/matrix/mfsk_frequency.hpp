#pragma once

#include "datapump/matrix/receiver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace datapump::matrix::detail {

// Learn an effective offset from already admitted DATA. No phase is shared
// between looks. The fit uses *differences* of dial frequencies, allowing an
// independent common offset from the IF, tuning and propagation.
class MfskFrequency {
    static constexpr int radius = Profile::mfsk_max_side_bins;
    struct Spectrum {
        std::array<double, 2 * radius + 1> power{};
        double count = 0., x = 0.;
    };
    struct Point {
        double x = 0., hz = 0., weight = 0.;
    };
    std::array<Spectrum, 2 * radius> spectra_{};
    std::array<Point, 2 * radius> previous_{};
    unsigned groups_;
    double low_, span_, radius_hz_, slew_, width_hz_, duration_, bin_;
    int side_;
    bool fixed_;
    double intercept_{}, slope_{};
    int forecast_side_ = 0;

    double coordinate(double dial) const { return fixed_ ? .5 : (dial - low_) / span_; }

    Point measure(const Spectrum& row) const {
        if (!row.count) return {};
        const auto& p = row.power;
        const auto center = p.begin() + radius;
        const int i = int(std::max_element(center - side_, center + side_ + 1) - p.begin());
        // Each noise-only bin has unit mean after total-power normalization.
        // Reject weak peaks and cap the leverage of very bright settings.
        // This is a quality gate for prediction, never an admission rule.
        const auto strength = (p[i] - row.count) / std::sqrt(row.count);
        if (strength < 5.) return {};
        double index = i - radius;
        if (std::abs(i - radius) < side_) {
            const auto curve = 2 * p[i] - p[i-1] - p[i+1];
            if (curve > 0.) index += .5 * (p[i+1] - p[i-1]) / curve;
        }
        return {row.x / row.count, std::clamp(index * bin_, -radius_hz_, radius_hz_), std::min(20., strength)};
    }

public:
    static bool eligible(const Profile& p, const Search& s) {
        const bool fixed = !p.fhss.enabled() && s.satellite_carrier_tracking;
        if (!s.carrier_slew_hz_per_second || !s.spread || s.spread_bins <= 1 || s.wide_offset_guard_hz <= 0)
            return false;
        if (!fixed && (p.mfsk_base_look_samples() != Profile::mfsk_look_samples ||
                       !p.fhss.enabled() || !s.mfsk_fhss_doppler_hz)) return false;
        // Allocate the optional retry if even the shortest legal layout
        // can benefit. A long blind-search horizon must not suppress
        // tracking across a short group. The actual width is charged in
        // finish(), and a change of width invalidates the forecast.
        const double seconds = p.max_word_samples() * std::max(1u, p.mfsk_message_words) / p.iq_rate_hz();
        const double bin = p.mfsk_frequency_bin_hz();
        return (fixed ? bin : *s.mfsk_fhss_doppler_hz) + 2. * seconds * *s.carrier_slew_hz_per_second <
            (s.spread_bins - 1) * bin;
    }

    MfskFrequency(const Profile& profile, const Search& search)
        : radius_hz_(search.carrier_radius_hz), slew_(*search.carrier_slew_hz_per_second),
          width_hz_(profile.fhss.enabled() ? *search.mfsk_fhss_doppler_hz : profile.mfsk_frequency_bin_hz()),
          duration_(profile.mfsk_history_span() / profile.iq_rate_hz()), bin_(profile.mfsk_frequency_bin_hz()),
          side_(int(search.spread_bins)),
          fixed_(!profile.fhss.enabled()) {
        if (fixed_) {
            low_ = 0.;
            span_ = 1.;
            groups_ = 1;
            return;
        }
        const auto [lo, hi] = std::ranges::minmax(profile.fhss.shifts_hz);
        low_ = lo;
        span_ = hi - lo;
        // Pool nearby dials when the expected change is below a half-bin.
        // A narrow set can identify a local offset but not its ppm slope.
        groups_ = std::clamp(unsigned(std::ceil(2 * (span_ / hi) * radius_hz_ / bin_)), 1u, 2u * radius);
    }

    void reset() {
        spectra_ = {};
        previous_ = {};
        forecast_side_ = 0;
    }

    void set_span(double seconds) {
        if (!fixed_ || seconds == duration_) return;
        reset();
        duration_ = seconds;
    }

    void observe(double dial, std::span<const Sample> fft, unsigned center) {
        double total = 0.;
        for (auto z : fft) total += std::norm(z);
        if (!(total > 0.) || !std::isfinite(total)) return;
        const double x = coordinate(dial);
        auto& row = spectra_[std::min(unsigned(x * groups_), groups_ - 1)];
        // Bound each look independently of fading, input gain or a +90 dB
        // obstruction. No decoded phase, noise setting or outage label enters.
        const auto scale = fft.size() / total;
        for (int d = -side_; d <= side_; ++d)
            row.power[radius + d] += scale * std::norm(fft[(center + d) & (fft.size() - 1)]);
        ++row.count;
        row.x += x;
    }

    void finish() {
        // Retain at most one earlier admitted word to span long dwells.
        // An inconsistent observation discards the older support.
        forecast_side_ = 0;
        std::array<Point, 2 * radius> fresh{};
        bool changed = false, seen = false;
        for (unsigned i = 0; i < groups_; ++i) {
            const auto& p = fresh[i] = measure(spectra_[i]);
            if (!p.weight) continue;
            seen = true;
            if (previous_[i].weight && std::abs(previous_[i].hz - p.hz) > bin_ + 2 * slew_ * duration_)
                changed = true;
        }
        if (!seen) return reset();
        spectra_ = {};
        auto support = std::exchange(previous_, fresh);
        if (fixed_) {
            // Require agreement between two consecutive admitted words before
            // using a narrow retry. A disagreement starts a fresh estimate.
            if (!support[0].weight ||
                std::abs(support[0].hz - fresh[0].hz) > bin_ + 2. * slew_ * duration_) return;
            intercept_ = (support[0].hz * support[0].weight + fresh[0].hz * fresh[0].weight) /
                         (support[0].weight + fresh[0].weight);
            slope_ = 0.;
            const auto scatter = std::abs(support[0].hz - fresh[0].hz);
            const auto guard = width_hz_ + scatter + 2. * duration_ * slew_;
            if (std::abs(intercept_) <= radius_hz_ && guard < (side_ - 1) * bin_)
                forecast_side_ = std::max(1, int(std::ceil(guard / bin_)));
            return;
        }
        bool older = false;
        double w = 0., x = 0., y = 0.;
        for (unsigned i = 0; i < groups_; ++i) {
            if (fresh[i].weight || changed) support[i] = fresh[i];
            else if (support[i].weight) older = true;
            const auto& p = support[i];
            w += p.weight;
            x += p.weight * p.x;
            y += p.weight * p.hz;
        }
        x /= w;
        y /= w;
        double xx = 0., xy = 0.;
        for (const auto& p : support) {
            xx += p.weight * (p.x - x) * (p.x - x);
            xy += p.weight * (p.x - x) * (p.hz - y);
        }
        // Require frequency diversity for a slope. Do not extrapolate
        // from two almost coincident settings over a broad band.
        if (groups_ > 1 && xx < .025 * w) return;
        slope_ = groups_ > 1 ? xy / xx : 0.;
        intercept_ = y - slope_ * x;
        double residual = 0.;
        for (const auto& p : support)
            if (p.weight) residual = std::max(residual, std::abs(p.hz - intercept_ - slope_ * p.x));
        if (std::max(std::abs(intercept_), std::abs(intercept_ + slope_)) > radius_hz_ + bin_) return;
        // Widen through the end of the next word. If motion, scatter or
        // Doppler consumes the aperture saving, keep the full search alone.
        const double guard = width_hz_ + residual + (older ? 3. : 2.) * duration_ * slew_;
        if (guard < (side_ - 1) * bin_)
            forecast_side_ = std::max(1, int(std::ceil(guard / bin_)));
    }

    int side() const { return forecast_side_; }
    int center(double dial) const {
        const int limit = side_ - forecast_side_;
        return std::clamp(int(std::round((intercept_ + slope_ * coordinate(dial)) / bin_)), -limit, limit);
    }
};

} // namespace datapump::matrix::detail

