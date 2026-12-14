#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <numeric>
#include <span>

namespace datapump::matrix::detail {

// Cap the highest eighth at the kth order statistic. For white noise
// the sum is Gamma(k), since each spacing enters with multiplicity equal
// to its exponential rate. The input span is scratch and must be nonempty.
struct CoherentRowScale {
    static constexpr double cap = 8.;
    double total;
    std::size_t k;

    explicit CoherentRowScale(std::span<double> powers) {
        k = std::max<std::size_t>(1, 7 * powers.size() / 8);
        const auto limit = powers.begin() + (k - 1);
        std::nth_element(powers.begin(), limit, powers.end());
        total = std::accumulate(powers.begin(), limit, (powers.size() - k + 1) * *limit);
    }

    double bounded_power(double power) const {
        if (power == 0.) return 0.;
        if (total == 0.) return cap;
        const auto q = k * std::log1p(power / total);
        return -std::log1p(-std::expm1(-cap) * std::expm1(-q));
    }
};

// Applied only to a shortlisted coherent opening. See the white-IQ model
// and the separate trial-count correction in docs/matrix-modem.md.
class CoherentOpeningTail {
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
            // Only the white-noise check excludes the selected position.
            const double bounded = CoherentRowScale(references).bounded_power(power);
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
            std::log(sum) + tones_ * std::log1p(-std::exp(-CoherentRowScale::cap)));
    }
};

// A strong unrelated FSK transmission can violate the white-noise model.
// Condition instead on each *entire* measured row. For a fixed direction,
// divide the exponential of the keyed projection by its mean over every
// permitted position and quarter turn. The resulting ratio has mean one
// under independent keyed placement and phase. Average directions within
// each coherent window, then multiply across disjoint windows.
class CoherentPlacement {
    using Complex = std::complex<double>;
    // The other three quadrants have the same normalizers.
    static constexpr std::size_t axes = 4;
    static const auto& directions() {
        static const auto values = [] {
            std::array<Complex, axes> result;
            for (unsigned i = 0; i < axes; ++i)
                result[i] = std::polar(1., -std::numbers::pi * i / (2 * axes));
            return result;
        }();
        return values;
    }

    struct Model {
        double log_evidence = 0.;
        Complex sum{};
        std::array<double, axes> log_normalizer{};

        void finish_window() {
            std::array<double, 4 * axes> weights;
            for (unsigned i = 0; i < axes; ++i) {
                const auto z = sum * directions()[i];
                weights[4 * i] = z.real() - log_normalizer[i];
                weights[4 * i + 1] = -z.real() - log_normalizer[i];
                weights[4 * i + 2] = z.imag() - log_normalizer[i];
                weights[4 * i + 3] = -z.imag() - log_normalizer[i];
            }
            const auto maximum = *std::ranges::max_element(weights);
            double total = 0.;
            for (double weight : weights) total += std::exp(weight - maximum);
            log_evidence += maximum + std::log(total / weights.size());
            sum = {};
            log_normalizer.fill(0.);
        }
    };

    double tilt_;
    Model bounded_, blanked_;
    unsigned strong_rows_ = 0, concentrated_rows_ = 0;

public:
    // Fix the tilt using the search geometry alone, before measuring the
    // candidate. This is the Gaussian matched tilt at the full-word cutoff.
    CoherentPlacement(double cutoff, unsigned tones) : tilt_(2 * std::sqrt(cutoff / tones)) {}

    bool add(std::span<const std::complex<float>> row, unsigned selected,
             std::complex<float> undo_phase, std::span<double> scratch, bool end_group) {
        if (selected >= row.size() || scratch.size() < row.size()) return false;
        auto powers = scratch.first(row.size());
        double total = 0.;
        for (std::size_t i = 0; i < row.size(); ++i) {
            const auto power = std::norm(Complex(row[i]));
            if (!std::isfinite(power)) return false;
            powers[i] = power;
            total += power;
        }
        const CoherentRowScale scale(powers);
        // Across an FSK transition two partial tones and their sidelobes
        // can raise the robust floor enough to hide both individual peaks.
        // The scale partition already places the strongest eighth last.
        // Compare their uncapped power to the entire row, independently
        // of the keyed choice. Smaller alphabets are not calibrated here.
        if (row.size() >= 32) {
            const auto upper = std::accumulate(powers.begin() + scale.k, powers.end(), 0.);
            concentrated_rows_ += upper > .70 * total;
        }
        bool strong_row = false;
        std::array<double, axes> bounded{}, blanked{};
        for (std::size_t p = 0; p < row.size(); ++p) {
            Complex z(row[p]);
            const double power = std::norm(z);
            const bool loud = power * scale.k > 32 * scale.total;
            strong_row |= loud;
            if (power > 0.) z *= tilt_ * std::sqrt(scale.bounded_power(power) / power);
            if (p == selected) {
                bounded_.sum += z * Complex(undo_phase);
                if (!loud) blanked_.sum += z * Complex(undo_phase);
            }
            for (unsigned i = 0; i < axes; ++i) {
                const auto rotated = z * directions()[i];
                const auto weight = std::cosh(rotated.real()) + std::cosh(rotated.imag());
                bounded[i] += weight;
                // A weak wanted word may share rows with a strong unrelated
                // carrier. Zero that phasor in both numerator and denominator.
                blanked[i] += loud ? 2. : weight;
            }
        }
        strong_rows_ += strong_row;
        for (unsigned i = 0; i < axes; ++i) {
            bounded_.log_normalizer[i] += std::log(bounded[i] / (2 * row.size()));
            blanked_.log_normalizer[i] += std::log(blanked[i] / (2 * row.size()));
        }
        if (end_group) {
            bounded_.finish_window();
            blanked_.finish_window();
        }
        return std::isfinite(bounded_.log_evidence) && std::isfinite(blanked_.log_evidence);
    }

    unsigned strong_rows() const { return strong_rows_; }
    unsigned concentrated_rows() const { return concentrated_rows_; }
    bool requires_check(unsigned tones) const {
        return 8 * strong_rows_ >= tones || 4 * concentrated_rows_ >= 3 * tones;
    }
    double log_evidence() const {
        // Mix the two whole-word alternatives with equal prior weight.
        // Taking the better result for free would double the null allowance.
        const auto [lo, hi] = std::minmax(bounded_.log_evidence, blanked_.log_evidence);
        return hi + std::log1p(std::exp(lo - hi)) - std::numbers::ln2;
    }
};

} // namespace datapump::matrix::detail
