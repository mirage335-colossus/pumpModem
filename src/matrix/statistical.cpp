#include "statistical.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace datapump::matrix::detail {
namespace {

constexpr unsigned maximum_tones = 2048;
constexpr unsigned word_tile = 64;
constexpr unsigned maximum_lag = 8;
constexpr unsigned history_rows = maximum_lag + 1;
constexpr int difference_center = grid_positions - 1;
constexpr double mark_power_cap = 8.;
const double capped_noise_mean = 1. - std::exp(-mark_power_cap);
constexpr double contrast_scale = 10. / 6.7; // Provisional full-search contrast cutoff.
constexpr std::array<Sample, 4> undo_phase{{{1,0}, {0,-1}, {-1,0}, {0,1}}};

struct WordEvidence {
    double excess{};
    double variance{};
};

} // namespace

StatisticalModel::StatisticalModel(double tone_seconds, double delay_seconds,
                                   double doppler_width_hz) {
    if (!std::isfinite(tone_seconds) || tone_seconds <= 0. ||
        !std::isfinite(delay_seconds) || delay_seconds < 0. ||
        !std::isfinite(doppler_width_hz) || doppler_width_hz < 0.)
        throw std::invalid_argument("Invalid Matrix statistical covariance geometry.");

    // First-order likelihood derivative for two independent equal-power rays.
    // Gaussian Doppler decorrelation is tapered by an eight-lag Bartlett window;
    // this is a bounded nominal model, not a guarantee for every HF channel.
    const double cycles_per_bin = double(spacing_hz) * delay_seconds;
    const double phase_per_bin = -2. * std::numbers::pi * std::remainder(cycles_per_bin, 1.);
    scatter_phase_per_tone_ = std::numbers::pi * doppler_width_hz * tone_seconds;
    for (unsigned lag = 1; lag <= lag_count; ++lag) {
        const double spread = scatter_phase_per_tone_ * lag;
        const double temporal = std::exp(-.5 * spread * spread) *
                                (1. - double(lag) / (lag_count + 1));
        for (int delta = -difference_center; delta <= difference_center; ++delta) {
            const auto covariance = .5 * temporal *
                (1. + std::polar(1., phase_per_bin * delta));
            weights_[lag - 1][difference_center + delta] =
                static_cast<Sample>(covariance);
        }
    }
}

Maximum StatisticalModel::score(std::span<const Sample> spectra, const Hypothesis& hypothesis,
                                std::span<const Tone> tones, std::size_t tone_samples,
                                PhaseTrial phase_trial) const {
    const auto count = unsigned(tones.size());
    const auto available_rows = spectra.size() / projection_bins;
    if (tones.size() < 2 || tones.size() > maximum_tones || !hypothesis.row_stride ||
        !tone_samples || tone_samples % cell_samples || hypothesis.first_row >= available_rows ||
        count - 1 > (available_rows - 1 - hypothesis.first_row) / hypothesis.row_stride)
        throw std::invalid_argument("Matrix statistical scoring exceeds its bounded geometry.");
    // make_schedule() supplies immutable, admitted position maps. Their
    // complete extent is reused across carrier and timing hypotheses.
    if (!std::isfinite(phase_trial.residual_hz) ||
        !std::isfinite(phase_trial.arrival_samples) ||
        phase_trial.tones_per_hop > count)
        throw std::invalid_argument("Matrix statistical phase trial exceeds its configured bounds.");

    // One tone per dwell leaves just the diagonal power terms.
    const bool hopping = phase_trial.tones_per_hop != 0;
    const unsigned hop_tones = hopping ? phase_trial.tones_per_hop : count;
    const unsigned cells = unsigned(tone_samples / cell_samples);
    const unsigned carrier_flip = cells & unsigned(hypothesis.shift) & 1;
    const int base = 2 * first_bin + hypothesis.shift;
    const bool shared_groups = shared_rf_groups(tones, phase_trial.tones_per_hop);
    const bool has_residual = phase_trial.residual_hz != 0. || (shared_groups && hypothesis.shift);
    const bool has_arrival = phase_trial.arrival_samples != 0.;
    std::array<Sample, maximum_tones> residual_phase{};
    if (has_residual) {
        for (unsigned slot = 0; slot < count; ++slot) {
            const unsigned local_slot = hopping ? slot % hop_tones : slot;
            residual_phase[slot] = phase_rotation(tones[slot], local_slot, tone_samples,
                                                  hypothesis.shift, phase_trial.residual_hz);
        }
    }
    std::array<Sample, grid_positions> arrival_phase{};
    if (has_arrival) {
        for (unsigned position = 0; position < grid_positions; ++position) {
            const double signed_frequency = (first_bin + int(position)) * spacing_hz;
            arrival_phase[position] = static_cast<Sample>(std::polar(
                1., 2. * std::numbers::pi * signed_frequency * phase_trial.arrival_samples /
                        sample_rate));
        }
    }

    std::array<WordEvidence, words> evidence{};
    // A 9-row history ring and 64-word tile bound scratch independently of
    // codeword count. Cap each mark's leverage while preserving its phase; the
    // cap only approximates the Gaussian derivative, so full-search calibration
    // remains required. Center its diagonal at the exact unit-exponential
    // clipped mean to retain a zero baseline for near-Gaussian noise.
    for (unsigned first_word = 0; first_word < words; first_word += word_tile) {
        unsigned run_start = 0;
        std::array<std::array<Sample, word_tile>, history_rows> history{};
        std::array<std::array<std::uint16_t, word_tile>, history_rows> positions{};
        for (unsigned slot = 0; slot < count; ++slot) {
            const unsigned local_slot = hopping ? slot % hop_tones : slot;
            const auto& tone = tones[slot];
            const auto* row = spectra.data() + (hypothesis.first_row +
                std::size_t(slot) * hypothesis.row_stride) * projection_bins;
            const auto correction = undo_phase[
                (tone.phase_quarters + ((local_slot & carrier_flip) << 1)) & 3];
            const unsigned ring = slot % history_rows;
            if (!local_slot && !tone.phase_group_offset) run_start = slot;
            const unsigned available_lags = std::min(maximum_lag, slot - run_start);
            // Within each group the stored Gaussian weights are exact.
            // For a pair spanning silence, retain its Bartlett lag and
            // apply only the extra Doppler decorrelation from the gap.
            std::array<double, maximum_lag> gap_scale;
            for (unsigned lag = local_slot + 1; lag <= available_lags; ++lag) {
                const auto previous = slot - lag;
                const auto elapsed = tone.phase_group_offset + local_slot * tone_samples -
                    (tones[previous].phase_group_offset + previous % hop_tones * tone_samples);
                const double actual_lag = double(elapsed) / tone_samples;
                const double extra = (actual_lag - lag) * (actual_lag + lag);
                gap_scale[lag - 1] = std::exp(-.5 * scatter_phase_per_tone_ * scatter_phase_per_tone_ * extra);
            }
            for (unsigned lane = 0; lane < word_tile; ++lane) {
                const unsigned word = first_word + lane;
                const auto position = tone.position[word];
                const auto bin = unsigned(base + 2 * position) & (projection_bins - 1);
                Sample value = row[bin] * correction;
                if (has_residual) value *= residual_phase[slot];
                if (has_arrival) value *= arrival_phase[position];
                double power = std::norm(std::complex<double>(value));
                if (!std::isfinite(power)) {
                    value = {};
                    power = 0.;
                } else if (power > mark_power_cap) {
                    value *= static_cast<float>(std::sqrt(mark_power_cap / power));
                    power = mark_power_cap;
                }
                history[ring][lane] = value;
                positions[ring][lane] = position;
                auto& item = evidence[word];
                item.excess += power - capped_noise_mean;
                item.variance += 1.;

                for (unsigned lag = 1; lag <= available_lags; ++lag) {
                    const unsigned previous_ring = (slot - lag) % history_rows;
                    const int delta = int(position) - int(positions[previous_ring][lane]);
                    auto covariance = std::complex<double>(weights_[lag - 1][difference_center + delta]);
                    if (lag > local_slot) covariance *= gap_scale[lag - 1];
                    const auto product = std::conj(std::complex<double>(value)) *
                                         std::complex<double>(history[previous_ring][lane]) *
                                         covariance;
                    item.excess += 2. * product.real();
                    item.variance += 2. * std::norm(covariance);
                }
            }
        }
    }

    Maximum best{};
    std::array<double, words> word_scores{};
    double best_score = -std::numeric_limits<double>::infinity();
    for (unsigned word = 0; word < words; ++word) {
        const auto& item = evidence[word];
        if (!(item.variance > 0.) || !std::isfinite(item.excess) || !std::isfinite(item.variance))
            continue;
        const double score = item.excess / std::sqrt(item.variance);
        word_scores[word] = score;
        if (score > best_score) {
            best_score = score;
            best = {static_cast<float>(score), word};
        }
    }
    double mean = 0.;
    for (const double score : word_scores) mean += score;
    mean /= words;
    double squared_deviation = 0.;
    for (const double score : word_scores) squared_deviation += (score - mean) * (score - mean);
    const double population_sd = std::sqrt(squared_deviation / words);
    const double contrast = population_sd > 0. && std::isfinite(population_sd)
        ? std::max(0., best_score - mean) / population_sd : 0.;
    const double guarded = std::min(best_score, contrast_scale * contrast);
    best.score = std::isfinite(guarded) ? static_cast<float>(guarded) : 0.f;
    return best;
}

} // namespace datapump::matrix::detail
