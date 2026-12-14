#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>
#include <span>

namespace datapump::matrix::detail {

// Applied only to a shortlisted coherent opening. See the white-IQ model
// and the separate trial-count correction in docs/matrix-modem.md.
class CoherentOpeningTail {
    static constexpr double cap = 8.;
    std::complex<double> sum_{};
    double power_ = 0.;
    unsigned in_group_ = 0, groups_ = 0, tones_ = 0;

public:
    // References are the *other* orthogonal bin powers in this tone.
    // A common FFT normalization cancels. The keyed phase is already undone.
    bool add(std::complex<double> keyed, std::span<double> references, bool end_group) {
        const auto power = std::norm(keyed);
        if (!std::isfinite(power) || references.empty() ||
            !std::ranges::all_of(references, [](double p) { return p >= 0 && std::isfinite(p); }))
            return false;
        if (power > 0.) {
            const auto m = references.size();
            const auto k = std::max<std::size_t>(1, 7 * m / 8);
            const auto limit = references.begin() + (k - 1);
            std::nth_element(references.begin(), limit, references.end());
            // Limit the highest eighth to the kth order statistic. Under
            // white noise the sum is Gamma(k), since each spacing enters
            // with multiplicity equal to its exponential rate.
            const double total = std::accumulate(references.begin(), limit, (m - k + 1) * *limit);
            double bounded = cap;
            if (total > 0.) {
                // Map the power ratio to a unit exponential conditioned
                // below cap. A single loud bin cannot dominate the word.
                const auto q = k * std::log1p(power / total);
                bounded = -std::log1p(-std::expm1(-cap) * std::expm1(-q));
            }
            sum_ += keyed * std::sqrt(bounded / power);
        }
        ++tones_;
        ++in_group_;
        if (end_group) {
            power_ += std::norm(sum_) / in_group_;
            sum_ = {};
            in_group_ = 0;
            ++groups_;
        }
        return true;
    }

    double negative_log_bound() const {
        if (in_group_ || !groups_ || !(power_ > groups_)) return 0.;
        // Integer gamma survival, summing backwards relative to its largest
        // term. Divide the null tail by P(all original powers below cap).
        const auto last = groups_ - 1;
        double sum = 1., term = 1.;
        for (auto j = last; j; --j) {
            term *= j / power_;
            sum += term;
        }
        return std::max(0., power_ - last * std::log(power_) + std::lgamma(double(groups_)) -
            std::log(sum) + tones_ * std::log1p(-std::exp(-cap)));
    }
};

} // namespace datapump::matrix::detail
