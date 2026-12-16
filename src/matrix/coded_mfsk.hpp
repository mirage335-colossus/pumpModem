#pragma once

#include "datapump/matrix/receiver.hpp"
#include "mfsk_frequency.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::matrix::detail {

// Each independent placement gets one or more 16 ms coherent looks.
// Retain the sliding spectral evidence once, irrespective of how many
// arrivals, RF calendars, clock slopes or payloads will use the samples.
class MfskBank {
    static constexpr unsigned look = Profile::mfsk_look_samples, bins = 2 * look;
    using Spectrum = std::array<float, 32>;
    struct Row {
        Spectrum power{};
        float mean{}, variance{};
    };
    const unsigned positions_, step_, side_bins_, looks_, hop_, phases_;
    const bool coherent_, fhss_;
    const std::size_t level_period_;
    // Lowest sustained level in this interval and the preceding one.
    // Four disjoint looks keep a short fade from setting the reference.
    struct Level {
        static constexpr double unset = std::numeric_limits<double>::infinity();
        double previous = unset, current = unset, peak = 0.;
        unsigned count = 0;
        void observe(double power, bool rollover) {
            if (rollover) {
                previous = current;
                current = unset;
            }
            peak = std::max(peak, power);
            if (++count == 4) {
                if (peak > 0.) current = std::min(current, peak);
                peak = 0.;
                count = 0;
            }
        }
    } level_;
    modem::detail::search_fft::FloatPlan fft_{bins};
    std::vector<Row> history_;
    std::vector<std::uint8_t> erased_;
    std::unique_ptr<MfskFrequency> frequency_;
    std::vector<Row> predicted_;
    using Coefficients = std::array<Sample, 32>;
    std::vector<Spectrum> previous_;
    std::vector<Coefficients> complex_history_;
    std::array<std::array<double, 32>, 4> sums_{};
    std::array<std::array<std::complex<double>, 32>, 4> phasors_{};
    std::uint64_t origin_{}, next_{};

    std::array<Sample, bins> transform(std::span<const Sample> input, std::stop_token stop,
                                         std::optional<std::uint64_t> replay = {}) {
        std::array<Sample, bins> coefficients{};
        const auto samples = input.first<look>();
        bool elevated = false;
        double energy = 0.;
        for (const auto z : samples) energy += std::norm(z);
        if (!std::isfinite(energy)) throw Error("Nonfinite Matrix MFSK look energy.");
        float gain = 1;
        if (fhss_) {
            if (replay) {
                // Reprojection must not advance the live reference. Use
                // the mask of the latest look starting at or before it.
                const auto index = (*replay - origin_) / hop_;
                if (index >= next_ || next_ - index > erased_.size())
                    throw Error("Matrix MFSK replay outside the projected input history.");
                if (erased_[index % erased_.size()]) return coefficients;
            }
            // Normalize each look before it enters either sliding sum.
            // A noise burst can otherwise outweigh an entire clean word.
            // The common real gain preserves phase and is independent of
            // the keyed positions, timing hypothesis and decoded payload.
            if (!replay) {
                if (next_ % phases_ == 0) level_.observe(energy, next_ % level_period_ == 0);
                elevated = energy > 1.e4 * std::min(level_.previous, level_.current);
                if (!erased_.empty()) erased_[next_ % erased_.size()] = false;
            }
            if (energy == 0.) return coefficients;
            gain = float(std::sqrt(look / energy));
            for (unsigned i = 0; i < look; ++i) coefficients[i] = samples[i] * gain;
        } else {
            std::copy(samples.begin(), samples.end(), coefficients.begin());
        }
        modem::detail::search_fft::fft(coefficients, false, fft_, stop);
        // A strong off-grid line just outside the DATA band can leak into
        // every rectangular projection. Use the received guard spectrum,
        // never the transmitter settings or a decoded beacon, to select a
        // low-sidelobe window for that look only.
        // At 31.25 Hz/bin, bins 40..48 cover the 1250 Hz pilots and
        // 1500 Hz auxiliary. Require a full eighth of the look in one bin,
        // outside every DATA aperture, as in the burst test below.
        const unsigned edge = positions_ / 2 * step_ + side_bins_;
        if (energy > 0 && edge + 3 <= 40) {
            const auto threshold = (fhss_ ? look : energy) * look / 8;
            for (unsigned k = 40; k <= 48; k += 2) {
                if (std::max(std::norm(coefficients[k]), std::norm(coefficients[bins-k])) < threshold)
                    continue;
                static const auto window = [] {
                    std::array<float, look> w{};
                    for (unsigned i = 0; i < look; ++i) {
                        const auto phase = 2 * std::numbers::pi * (i + .5) / look;
                        w[i] = float((.42 - .5 * std::cos(phase) + .08 * std::cos(2 * phase)) / .42);
                    }
                    return w;
                }();
                coefficients = {};
                for (unsigned i = 0; i < look; ++i) coefficients[i] = samples[i] * gain * window[i];
                modem::detail::search_fft::fft(coefficients, false, fft_, stop);
                return coefficients;
            }
        }
        if (elevated) {
            // A 40 dB jump by itself could be strong DATA. Protect a tone
            // carrying at least an eighth of the energy anywhere in the
            // full passband, independent of its nominal keyed position.
            for (unsigned k = 0; k < bins; k += 2)
                if (std::norm(coefficients[k]) >= float(look * look) / 8) return coefficients;
            if (!erased_.empty()) erased_[next_ % erased_.size()] = true;
            coefficients = {};
        }
        return coefficients;
    }

    void project(std::span<const Sample> samples, std::stop_token stop) {
        const auto coefficients = transform(samples, stop);
        // Sub-look onset phases overlap in time. Each running sum uses
        // disjoint looks of one phase, never the intervening projections.
        const auto slot = next_ % previous_.size();
        auto& old = previous_[slot];
        auto& sums = sums_[next_ % phases_];
        auto& phasors = phasors_[next_ % phases_];
        auto& row = history_[next_ % history_.size()];
        double total = 0., squares = 0.;
        for (unsigned i = 0; i < positions_; ++i) {
            // In each 16 ms look, half-grid side projections protect
            // against the entire moving carrier envelope, even on RF return.
            const auto k = ((i - positions_ / 2) * step_) & (bins - 1);
            auto value = std::norm(coefficients[k]);
            for (unsigned d = 1; d <= side_bins_; ++d)
                value += std::norm(coefficients[(k + d) & (bins - 1)]) +
                         std::norm(coefficients[(k - d) & (bins - 1)]);
            if (!std::isfinite(value)) throw Error("Nonfinite Matrix MFSK projection.");
            sums[i] += double(value) - old[i];
            old[i] = value;
            double power = std::max(0., sums[i]);
            if (coherent_) {
                // Each supported frequency completes an integer number of
                // cycles in 128 samples. Add complex amplitudes in that
                // common reference, including the selected tone's phase.
                auto& previous = complex_history_[slot][i];
                phasors[i] += std::complex<double>(coefficients[k]) - std::complex<double>(previous);
                previous = coefficients[k];
                power = std::norm(phasors[i]);
            }
            row.power[i] = static_cast<float>(power);
            total += power;
            squares += power * power;
        }
        // Conditional on the measured row, a wrong keyed placement is
        // uniform over its physical positions. Estimate its exact first
        // two moments, including correlation between overlapping FFT bins.
        const auto mean = total / positions_;
        row.mean = float(mean);
        row.variance = float(std::max(0., squares / positions_ - mean * mean));
        ++next_;
    }

    const Row& evidence(std::uint64_t start, double scale, std::uint32_t offset) const {
        const auto t = start - origin_ + scale * offset;
        // A one-second RF dwell spans 62.5 looks. Resolve exact half-look
        // ties to the earlier window so the last symbol can be scored as
        // soon as its word ends, independent of the next push's size.
        const auto end = std::uint64_t(std::ceil((t - hop_ / 2) / hop_)) + (looks_ - 1) * phases_;
        if (end >= next_ || next_ - end > history_.size())
            throw Error("Matrix MFSK score outside the projected input history.");
        return history_[end % history_.size()];
    }

public:
    struct Result { unsigned word; float score; };

    // Four seconds of trim slack, plus ingest, timing, tracking and clock
    // support. Reserve once so growth cannot duplicate a full IQ word.
    static std::size_t history_samples(const Profile& p) {
        return p.max_word_samples() + 1024 * look + 4 * p.tone_samples() + p.max_word_samples() / 2500;
    }

    static bool retain_iq(const Search& s) { return s.keep_detector || s.wide_offset_guard_hz > 0; }
    static bool retain_erasures(const Profile& p, const Search& s) {
        return p.fhss.enabled() && s.wide_offset_guard_hz > 0;
    }
    static std::size_t input_capacity(const Profile& p, const Search& s) {
        // Without scope or a carrier diagnostic only the overlap for
        // the next FFT and one maximum ingest chunk need raw samples.
        return retain_iq(s) ? history_samples(p) : 131072 + look;
    }

    static std::uint64_t workspace(const Profile& p, const Search& s) {
        return sizeof(MfskBank) + (history_samples(p) / p.mfsk_projection_step() + 1) *
            (sizeof(Row) + (retain_erasures(p, s) ? sizeof(std::uint8_t) : 0)) +
            (MfskFrequency::eligible(p, s) ? sizeof(MfskFrequency) + p.tone_count() * sizeof(Row) : 0) +
            p.tone_samples() / p.mfsk_projection_step() * (sizeof(Spectrum) + sizeof(Coefficients));
    }

    MfskBank(const Profile& p, const Search& search)
        : positions_(unsigned(p.position_count())), step_(unsigned(p.position_stride() / 2)),
          side_bins_(search.spread ? search.spread_bins : 0), looks_(p.mfsk_looks),
          hop_(p.mfsk_projection_step()), phases_(look / hop_), coherent_(search.mfsk_coherent_symbol),
          fhss_(p.fhss.enabled()),
          level_period_(fhss_ ? phases_ * (std::min(p.dwell_samples(), p.max_word_samples()) / look) : 0),
          history_(history_samples(p) / hop_ + 1), erased_(retain_erasures(p, search) ? history_.size() : 0),
          frequency_(MfskFrequency::eligible(p, search) ? std::make_unique<MfskFrequency>(p, search) : nullptr),
          predicted_(frequency_ ? p.tone_count() : 0), previous_(looks_ * phases_),
          complex_history_(coherent_ ? previous_.size() : 0) {}

    void forget_frequency() {
        if (frequency_) frequency_->reset();
    }

    unsigned tracking_bins() const {
        return frequency_ && frequency_->side() ? 2 * frequency_->side() + 1 : 0;
    }

    void reset(std::uint64_t first) {
        forget_frequency();
        level_ = {};
        origin_ = first;
        next_ = 0;
        std::ranges::fill(previous_, Spectrum{});
        sums_ = {};
        std::ranges::fill(complex_history_, Coefficients{});
        phasors_ = {};
    }

    std::size_t update(std::uint64_t first, std::span<const Sample> input, std::stop_token stop) {
        auto cursor = origin_ + next_ * hop_;
        if (cursor < first) {
            // A UTC interval without any admissible start can pass without
            // invoking the scorer. Resume projections at the retained IQ.
            reset(first);
            cursor = first;
        }
        const auto old = next_;
        for (; cursor + look <= first + input.size(); cursor += hop_) {
            if (stop.stop_requested()) throw Error("Matrix MFSK projection interrupted.");
            project(input.subspan(cursor - first, look), stop);
        }
        return next_ - old;
    }

    Result score(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        const auto scale = 1. / (1. + ppm * 1.e-6);
        return score_rows(code, cutoff, [&](const auto& tone) -> const Row& {
            return evidence(start, scale, tone.offset);
        });
    }

private:
    Result score_rows(const MfskCode& code, float cutoff, const auto& get) const {
        std::array<Spectrum, symbols> sums{};
        double variance = 0.;
        // Undo each fresh permutation. The label equations are shared
        // across copies, so only 32 small vectors enter the word search.
        for (const auto& tone : code.tones) {
            const auto& row = get(tone);
            auto& s = sums[tone.symbol];
            for (unsigned i = 0; i < positions_; ++i)
                s[i] += row.power[tone.position[i]] - row.mean;
            variance += row.variance;
        }
        if (!(variance > 0.)) return {0, 0.f};
        std::array<float, words> scores{};
        for (int group = 0; group < symbols; ++group)
            for (int word = 0; word < words; ++word)
                scores[word] += sums[group][code.labels[group][word]];
        const auto best = std::max_element(scores.begin(), scores.end());
        const auto sigma = std::sqrt(variance);
        auto score = *best / sigma;
        if (score > cutoff) {
            // A few very bright rows can pass a Gaussian cutoff at a
            // wrong key or partial onset. For a fixed word, the null
            // position in each fresh permutation is uniform. Compare its
            // actual log moment generating function with the Gaussian
            // one at the cutoff. Only rescan a crossing, and never boost it.
            const double tilt = cutoff / sigma;
            double log_mgf = 0.;
            for (const auto& tone : code.tones) {
                const auto& row = get(tone);
                const auto peak = *std::max_element(row.power.begin(), row.power.begin() + positions_);
                double sum = 0.;
                for (unsigned i = 0; i < positions_; ++i)
                    sum += std::exp(tilt * (double(row.power[i]) - peak));
                log_mgf += tilt * (double(peak) - row.mean) + std::log(sum / positions_);
            }
            const auto exponent = tilt * *best - log_mgf;
            score = std::min(score, std::sqrt(2. * std::max(0., exponent)));
        }
        return {unsigned(best - scores.begin()), float(score)};
    }

public:
    // On a continuation miss, project every possible physical position
    // around the forecast for its dial. No current payload enters the fit.
    bool project_prediction(const Profile& profile, const MfskCode& code, std::span<const Sample> input,
                            std::uint64_t start, float ppm, std::stop_token stop) {
        const auto scale = 1. / (1. + ppm * 1.e-6);
        const int side = frequency_->side();
        for (std::size_t slot = 0; slot < code.tones.size(); ++slot) {
            const auto& tone = code.tones[slot];
            const int center = frequency_->center(profile.fhss.shifts_hz[tone.fhss_channel]);
            std::array<double, 32> power{};
            for (unsigned j = 0; j < looks_; ++j) {
                const auto offset = std::size_t(std::llround(scale * (tone.offset + j * look)));
                if (offset + look > input.size()) return false;
                const auto fft = transform(input.subspan(offset), stop, start + offset);
                for (unsigned i = 0; i < positions_; ++i) {
                    const auto k = (i - positions_ / 2) * step_ + center;
                    for (int d = -side; d <= side; ++d)
                        power[i] += std::norm(fft[(k + d) & (bins - 1)]);
                }
            }
            // Give each permutation comparable weight even if one dwell
            // has a radically different noise floor. Keep its exact moments.
            auto& row = predicted_[slot];
            row = {};
            double total = 0.;
            for (unsigned i = 0; i < positions_; ++i) total += power[i];
            if (!(total > 0.) || !std::isfinite(total)) continue;
            row.mean = 1.f;
            for (unsigned i = 0; i < positions_; ++i) {
                row.power[i] = float(power[i] * positions_ / total);
                const auto delta = row.power[i] - row.mean;
                row.variance += delta * delta / positions_;
            }
        }
        return true;
    }

    Result score_prediction(const MfskCode& code, float cutoff) const {
        return score_rows(code, cutoff, [&](const auto& tone) -> const Row& {
            return predicted_[&tone - code.tones.data()];
        });
    }

    // A wide energy window does not identify a carrier trial. For the
    // receipt, align spectra on the decoded sequence and report its peak.
    // This post-decode estimate never narrows the acquisition window.
    double carrier(const Profile& profile, const MfskCode& code, unsigned word, std::span<const Sample> input,
                   std::uint64_t start, float ppm, std::stop_token stop) {
        constexpr int radius = Profile::mfsk_max_side_bins;
        std::array<double, 2 * radius + 1> power{};
        const auto scale = 1. / (1. + ppm * 1.e-6);
        for (const auto& tone : code.tones) {
            const auto i = tone.position[code.labels[tone.symbol][word]];
            const auto k = ((i - positions_ / 2) * step_) & (bins - 1);
            // Exclude both symbol edges when interior looks are available.
            const unsigned edge = looks_ > 2 ? 1 : 0;
            for (unsigned j = edge; j + edge < looks_; ++j) {
                const auto offset = std::size_t(std::llround(scale * (tone.offset + j * look)));
                if (offset + look > input.size()) break;
                const auto coefficients = transform(input.subspan(offset), stop, start + offset);
                if (frequency_) frequency_->observe(profile.fhss.shifts_hz[tone.fhss_channel], coefficients, k);
                for (int d = -int(side_bins_); d <= int(side_bins_); ++d)
                    power[d + radius] += std::norm(coefficients[(k + d) & (bins - 1)]);
            }
        }
        if (frequency_) frequency_->finish();
        const int peak = std::max_element(power.begin(), power.end()) - power.begin();
        return (peak - radius) * Profile::mfsk_bin_hz;
    }

    std::vector<DetectorRow> detector(const Profile& p, const MfskCode& code, unsigned word,
                                      std::uint64_t start, float ppm, bool predicted) const {
        std::vector<DetectorRow> result(code.tones.size());
        for (std::size_t slot = 0; slot < result.size(); ++slot) {
            const auto& tone = code.tones[slot];
            auto& output = result[slot];
            const auto& row = predicted ? predicted_[slot] : evidence(start, 1. / (1. + ppm * 1.e-6), tone.offset);
            output.power_db.fill(-120.f);
            const auto pos = [&](unsigned k) { return p.position_begin() + p.position_stride() * k; };
            output.position = int(pos(tone.position[code.labels[tone.symbol][word]]));
            for (unsigned i = 0; i < positions_; ++i) {
                output.power_db[pos(i)] = 10.f * std::log10(std::max(1.e-12f, row.power[i] /
                    std::max(1.e-30f, row.mean)));
                if (row.variance > 0.)
                    output.evidence[pos(i)] = (row.power[i] - row.mean) / std::sqrt(row.variance);
            }
        }
        return result;
    }
};

} // namespace datapump::matrix::detail
