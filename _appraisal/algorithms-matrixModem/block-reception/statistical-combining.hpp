#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <functional>
#include <limits>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>

namespace matrix_fsk {

// Additive across independent modeled tiles. Standardize after accumulating
// all copies for a word, using the null variance of the combined evidence.
struct CandidateEvidence {
    double excess{};
    double variance{};

    double standardized() const {
        if (!std::isfinite(excess) || !std::isfinite(variance) || variance <= 0.)
            return -std::numeric_limits<double>::infinity();
        const double score = excess / std::sqrt(variance);
        return std::isfinite(score) ? score : -std::numeric_limits<double>::infinity();
    }
};

// Nominal equal-power Gaussian direct/delayed taps. The Bartlett lag window
// bounds work while keeping the candidate covariance positive semidefinite.
class CovarianceModel {
public:
    static constexpr std::size_t maximum_supported_lag = 32;

    struct PairWeight {
        std::complex<float> covariance;
        float variance{};  // contribution of both off-diagonal entries
    };

    CovarianceModel(double tone_seconds, double bin_hz, double doppler_width_hz,
                    double delay_seconds, std::size_t positions, std::size_t maximum_lag = 8)
        : positions_(positions), maximum_lag_(maximum_lag) {
        const double cycles_per_bin = bin_hz * delay_seconds;
        if (!std::isfinite(tone_seconds) || tone_seconds <= 0. || !std::isfinite(bin_hz) || bin_hz <= 0.
            || !std::isfinite(doppler_width_hz) || doppler_width_hz < 0.
            || !std::isfinite(delay_seconds) || delay_seconds < 0. || !std::isfinite(cycles_per_bin)
            || positions == 0 || positions > std::numeric_limits<std::ptrdiff_t>::max() / 2
            || maximum_lag > maximum_supported_lag)
            throw std::invalid_argument("Invalid Matrix FSK statistical combiner geometry.");

        const auto center = static_cast<std::ptrdiff_t>(positions - 1);
        const auto row_size = 2 * positions - 1;
        if (maximum_lag && row_size > weights_.max_size() / maximum_lag)
            throw std::length_error("Matrix FSK covariance table exceeds its size bound.");
        weights_.resize(maximum_lag * row_size);
        const double phase_per_bin = -2. * std::numbers::pi * std::remainder(cycles_per_bin, 1.);
        const double scatter_phase = std::numbers::pi * (doppler_width_hz * tone_seconds);
        for (std::size_t lag = 1; lag <= maximum_lag; ++lag) {
            const double spread = scatter_phase * lag;
            const double temporal = std::exp(-.5 * spread * spread)
                * (1. - double(lag) / (maximum_lag + 1));
            auto row = std::span(weights_).subspan((lag - 1) * row_size, row_size);
            for (std::ptrdiff_t delta = -center; delta <= center; ++delta) {
                auto& pair = row[center + delta];
                pair.covariance = static_cast<std::complex<float>>(
                    .5 * temporal * (1. + std::polar(1., phase_per_bin * delta)));
                const auto norm = std::norm(std::complex<double>(pair.covariance));
                pair.variance = static_cast<float>(2. * norm);
            }
        }
    }

    std::size_t positions() const { return positions_; }
    std::size_t maximum_lag() const { return maximum_lag_; }

    // Row is indexed by (positions()-1) + current_bin - previous_bin.
    std::span<const PairWeight> lag_weights(std::size_t lag) const {
        if (lag == 0 || lag > maximum_lag_) return {};
        const auto row_size = 2 * positions_ - 1;
        return std::span(weights_).subspan((lag - 1) * row_size, row_size);
    }

    std::complex<float> operator()(std::size_t lag, std::ptrdiff_t bin_delta) const {
        const auto center = static_cast<std::ptrdiff_t>(positions_ - 1);
        if (bin_delta < -center || bin_delta > center) return {};
        if (lag == 0) return bin_delta == 0 ? 1.f : 0.f;
        const auto row = lag_weights(lag);
        return row.empty() ? std::complex<float>{} : row[center + bin_delta].covariance;
    }

private:
    std::size_t positions_;
    std::size_t maximum_lag_;
    std::vector<PairWeight> weights_;
};

// For whitened z and candidate covariance R, the low-SNR likelihood
// derivative is z^H R z - tr(R). The null variance is tr(R^2) for independent
// unit-variance proper complex Gaussian noise. Timing, keyed phase and any
// common carrier correction are applied to observations before this call.
// The diagonal score remains useful under phase or channel-model mismatch.
template<class ProjectionRows, class PositionRows>
bool accumulate_covariance(const ProjectionRows& projections, const PositionRows& positions,
                           const CovarianceModel& model, std::span<CandidateEvidence> diagonal,
                           std::span<CandidateEvidence> correlated) {
    if (projections.empty() || projections.size() != positions.size() || diagonal.empty()
        || diagonal.size() != correlated.size()) return false;
    const std::less<const CandidateEvidence*> precedes;
    if (precedes(diagonal.data(), correlated.data() + correlated.size())
        && precedes(correlated.data(), diagonal.data() + diagonal.size())) return false;
    const auto rows = projections.size();
    const auto bins = model.positions();
    for (std::size_t row = 0; row < rows; ++row) {
        if (projections[row].size() != bins || positions[row].size() != diagonal.size()) return false;
        if (std::any_of(positions[row].begin(), positions[row].end(),
                        [bins](auto bin) { return static_cast<std::size_t>(bin) >= bins; })) return false;
        if (std::any_of(projections[row].begin(), projections[row].end(), [](auto value) {
            return !std::isfinite(value.real()) || !std::isfinite(value.imag());
        })) return false;
    }

    for (std::size_t row = 0; row < rows; ++row)
        for (std::size_t word = 0; word < diagonal.size(); ++word) {
            const auto bin = positions[row][word];
            const auto value = static_cast<std::complex<double>>(projections[row][bin]);
            const double power = std::norm(value) - 1.;
            diagonal[word].excess += power;
            diagonal[word].variance += 1.;
            correlated[word].excess += power;
            correlated[word].variance += 1.;
        }

    for (std::size_t lag = 1; lag <= std::min(model.maximum_lag(), rows - 1); ++lag) {
        const auto weights = model.lag_weights(lag);
        for (std::size_t row = lag; row < rows; ++row) {
            const auto& current = projections[row];
            const auto& previous = projections[row - lag];
            const auto& current_bins = positions[row];
            const auto& previous_bins = positions[row - lag];
            for (std::size_t word = 0; word < correlated.size(); ++word) {
                const auto bin = static_cast<std::size_t>(current_bins[word]);
                const auto earlier = static_cast<std::size_t>(previous_bins[word]);
                const auto& weight = weights[(bins - 1) + bin - earlier];
                const auto product = std::conj(static_cast<std::complex<double>>(current[bin]))
                    * static_cast<std::complex<double>>(previous[earlier]);
                correlated[word].excess += 2. * (product.real() * weight.covariance.real() -
                                                product.imag() * weight.covariance.imag());
                correlated[word].variance += weight.variance;
            }
        }
    }
    return true;
}

} // namespace matrix_fsk
