#pragma once

#include "datapump/matrix/receiver.hpp"
#include "guard_projection.hpp"
#include "mfsk_frequency.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <numbers>
#include <span>
#include <stop_token>
#include <vector>
#include <variant>

namespace datapump::matrix::detail {

// Each placement gets one or more 16 ms or 32 ms coherent looks.
// Retain the sliding spectral evidence once, irrespective of how many
// arrivals, RF calendars, clock slopes or payloads will use the samples.
struct MfskResult { unsigned word; float score; unsigned window = 0; };

template<unsigned capacity, unsigned look>
class MfskBankData {
    static constexpr unsigned bins = 2 * look;
    static constexpr double frequency_bin = 8000. / bins;
    using Spectrum = std::array<float, capacity>;
    using Transform = std::array<Sample, bins>;
    struct Row {
        Spectrum power{};
        float mean{}, variance{};
    };
    const unsigned positions_, step_, side_bins_, looks_, hop_, phases_;
    const bool coherent_, fhss_;
    const unsigned windows_;
    const std::size_t rows_;
    // Window zero covers every declared offset in every look, including
    // abrupt changes. The others keep energy from distant positions out
    // of the score when the carrier stays in one part of that range.
    int center(unsigned window) const {
        if (window < 2) return 0;
        const int outer = int(side_bins_) - 4;
        const int shift = window < 4 ? (outer + 1) / 2 : outer;
        return window & 1 ? shift : -shift;
    }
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
    using Coefficients = std::array<Sample, capacity>;
    std::vector<Spectrum> previous_;
    std::vector<Coefficients> complex_history_;
    std::vector<std::array<double, capacity>> sums_;
    std::array<std::array<std::complex<double>, capacity>, 4> phasors_{};
    // Estimate stationary interference in physical frequency order. Only
    // disjoint symbol apertures update the estimate. Keep one aperture
    // pending so a look never supplies its own background, even for the
    // offset start phases between updates.
    // The time constant is twelve symbols after a running-mean start.
    // Require three preceding observations. A peak over 6 dB above the
    // median switches on the weighting. Leave an essentially empty floor
    // (e.g. a clean isolated tone with only round-off elsewhere) alone.
    struct Background {
        Spectrum mean{}, pending{}, weight{};
        unsigned count = 0;
        float ceiling = 0;

        void observe(const Spectrum& raw) {
            if (count) {
                const float rate = 1.f / count;
                for (unsigned i = 0; i < capacity; ++i)
                    mean[i] += (pending[i] - mean[i]) * rate;
            }
            count = std::min(12u, count + 1);
            pending = raw;
            if (count < 4) return;
            auto ordered = mean;
            std::nth_element(ordered.begin(), ordered.begin() + capacity / 2, ordered.end());
            const auto floor = ordered[capacity / 2];
            const auto peak = *std::max_element(ordered.begin() + capacity / 2, ordered.end());
            ceiling = floor > 0 && peak > 4 * floor && peak < 1.e5f * floor ? 16 * floor : 0;
            // Reduce persistent outliers without boosting a spectral null.
            // Bound a new interferer's first few rows while the mean adapts.
            if (ceiling)
                for (unsigned i = 0; i < capacity; ++i)
                    weight[i] = mean[i] > 2 * floor ? std::max(.01f, 2 * floor / mean[i]) : 1.f;
        }
    } background_;
    std::uint64_t origin_{}, next_{};
    std::vector<Sample> device_apertures_;

    // On the 8 kHz MFSK grid the two pilots and Auxiliary sit at
    // -1250, +1250 and +1500 Hz. Fit a cubic complex envelope to each
    // over one base look. Orthogonalize once in double precision, then
    // use FP32 for the projections on each observed look.
    using GuardBasis = std::array<std::array<Sample, look>, 12>;
    static GuardBasis make_guard_basis() {
        return make_carrier_guard_basis<look>({-1250. / 8000., 1250. / 8000., 1500. / 8000.});
    }

    Transform transform(std::span<const Sample> input, std::stop_token stop,
                        std::optional<std::uint64_t> replay = {},
                        std::span<const Sample> raw = {},
                        std::optional<Transform>* centered = nullptr) {
        Transform coefficients{};
        const auto samples = input.first<look>();
        bool elevated = false;
        double energy = 0.;
        for (const auto z : samples) energy += std::norm(z);
        if (!std::isfinite(energy)) throw Error("Nonfinite Matrix MFSK look energy.");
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
        }
        // Use one reference on both sides of a fading guard carrier's
        // conditioning threshold, including on non-hopping captures.
        if (energy == 0.) return coefficients;
        const float gain = float(std::sqrt(look / energy));
        if (raw.size() == bins) {
            for (unsigned i = 0; i < bins; ++i) coefficients[i] = raw[i] * gain;
        } else {
            for (unsigned i = 0; i < look; ++i) coefficients[i] = samples[i] * gain;
            modem::detail::search_fft::fft(coefficients, false, fft_, stop);
        }
        // Keep the fit outside the full DATA aperture, including the
        // configured carrier search. Only received power selects the blend.
        constexpr unsigned pilot_bin = bins * 1250 / 8000, auxiliary_bin = bins * 1500 / 8000;
        static_assert(pilot_bin * frequency_bin == 1250. && auxiliary_bin * frequency_bin == 1500.);
        const unsigned edge = positions_ / 2 * step_ + side_bins_;
        // The extra center trial ends at bin 36 or closer. Only that
        // trial can use the fit when the full search overlaps a pilot.
        if (edge + 3 <= pilot_bin || centered) {
            double peak = 0.;
            for (unsigned k = pilot_bin; k <= auxiliary_bin; k += 2)
                peak = std::max({peak, double(std::norm(coefficients[k])), double(std::norm(coefficients[bins-k]))});
            // Fade the fit in between 1/16 and 1/8 of the look power.
            const auto fraction = std::clamp(16. * peak / (look * look) - 1., 0., 1.);
            if (fraction > 0) {
                const auto blend = float(fraction * fraction * (3. - 2. * fraction));
                static const auto basis = make_guard_basis();
                std::array<Sample, look> residual;
                for (unsigned i = 0; i < look; ++i) residual[i] = samples[i] * gain;
                for (const auto& b : basis) {
                    Sample projection{};
                    for (unsigned i = 0; i < look; ++i) projection += residual[i] * std::conj(b[i]);
                    for (unsigned i = 0; i < look; ++i) residual[i] -= blend * projection * b[i];
                }
                // Weight by what remains after the fit. Otherwise pilot
                // fading changes the relative weight of equal DATA looks.
                double remaining = 0.;
                for (auto z : residual) remaining += std::norm(z);
                const auto scale = remaining > 0 ? float(std::sqrt(look / remaining)) : 0.f;
                auto& filtered = centered ? centered->emplace() : coefficients;
                filtered = {};
                for (unsigned i = 0; i < look; ++i) filtered[i] = residual[i] * scale;
                modem::detail::search_fft::fft(filtered, false, fft_, stop);
                if (!centered) return coefficients;
            }
        }
        if (elevated) {
            // A 40 dB jump by itself could be strong DATA. Protect a tone
            // carrying at least an eighth of the energy anywhere in the
            // full passband, independent of its nominal keyed position.
            for (unsigned k = 0; k < bins; k += 2)
                if (std::norm(coefficients[k]) >= float(look * look) / 8) return coefficients;
            if (!erased_.empty()) erased_[next_ % erased_.size()] = true;
            if (centered) centered->reset();
            coefficients = {};
        }
        return coefficients;
    }

    void project(std::span<const Sample> samples, std::stop_token stop, std::span<const Sample> raw = {}) {
        std::optional<Transform> centered;
        const auto coefficients = transform(samples, stop, {}, raw, windows_ > 1 ? &centered : nullptr);
        for (unsigned window = 0; window < windows_; ++window)
            accumulate(window, window == 1 && centered ? *centered : coefficients);
        ++next_;
    }

    void accumulate(unsigned window, const Transform& coefficients) {
        // Sub-look onset phases overlap in time. Each running sum uses
        // disjoint looks of one phase, never the intervening projections.
        const auto depth = looks_ * phases_;
        const auto slot = next_ % depth;
        auto& old = previous_[window * depth + slot];
        auto& sums = sums_[window * phases_ + next_ % phases_];
        auto& phasors = phasors_[next_ % phases_];
        auto& row = history_[window * rows_ + next_ % rows_];
        const auto side = window ? 4u : side_bins_;
        const auto shift = center(window);
        // Short 32/64-position coherent symbols on a fixed dial only.
        // A different dwell or RF return need not share this background.
        const bool learn = coherent_ && !fhss_ && positions_ == capacity && looks_ <= 10 && slot + 1 == depth;
        Spectrum observed{};
        double total = 0., squares = 0.;
        for (unsigned i = 0; i < positions_; ++i) {
            // In each base look, half-grid side projections protect
            // against the entire moving carrier envelope, even on RF return.
            const auto k = ((i - positions_ / 2) * step_ + shift) & (bins - 1);
            auto value = std::norm(coefficients[k]);
            for (unsigned d = 1; d <= side; ++d)
                value += std::norm(coefficients[(k + d) & (bins - 1)]) +
                         std::norm(coefficients[(k - d) & (bins - 1)]);
            if (!std::isfinite(value)) throw Error("Nonfinite Matrix MFSK projection.");
            sums[i] += double(value) - old[i];
            old[i] = value;
            double power = std::max(0., sums[i]);
            if (coherent_) {
                // Each supported frequency completes an integer number of
                // cycles in a base look. Add complex amplitudes in that
                // common reference, including the selected tone's phase.
                auto& previous = complex_history_[slot][i];
                phasors[i] += std::complex<double>(coefficients[k]) - std::complex<double>(previous);
                previous = coefficients[k];
                power = std::norm(phasors[i]);
            }
            if (learn) observed[i] = static_cast<float>(power);
            if (background_.ceiling)
                power = std::min(power * background_.weight[i], double(background_.ceiling));
            row.power[i] = static_cast<float>(power);
            total += power;
            squares += power * power;
        }
        if (learn) background_.observe(observed);
        // Conditional on the measured row, a wrong keyed placement is
        // uniform over its physical positions. Estimate its exact first
        // two moments, including correlation between overlapping FFT bins.
        const auto mean = total / positions_;
        row.mean = float(mean);
        row.variance = float(std::max(0., squares / positions_ - mean * mean));
    }

    const Row& evidence(std::uint64_t start, double scale, std::uint32_t offset, unsigned window) const {
        const auto t = start - origin_ + scale * offset;
        // A one-second RF dwell spans 62.5 looks. Resolve exact half-look
        // ties to the earlier window so the last symbol can be scored as
        // soon as its word ends, independent of the next push's size.
        const auto end = std::uint64_t(std::ceil((t - hop_ / 2) / hop_)) + (looks_ - 1) * phases_;
        if (end >= next_ || next_ - end > rows_)
            throw Error("Matrix MFSK score outside the projected input history.");
        return history_[window * rows_ + end % rows_];
    }

public:
    using Result = MfskResult;
    static constexpr std::size_t maximum_device_looks = 1024;
    using BatchProjector = std::function<bool(std::span<Sample>)>;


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
        return sizeof(MfskBankData) +
            (s.compute != Compute::cpu && s.projection_compute != StageCompute::cpu ?
                maximum_device_looks * bins * sizeof(Sample) : 0) + (history_samples(p) / p.mfsk_projection_step() + 1) *
            (s.mfsk_windows() * sizeof(Row) + (retain_erasures(p, s) ? sizeof(std::uint8_t) : 0)) +
            s.mfsk_windows() * (look / p.mfsk_projection_step()) * sizeof(std::array<double, capacity>) +
            (MfskFrequency::eligible(p, s) ? sizeof(MfskFrequency) + p.tone_count() * sizeof(Row) : 0) +
            p.tone_samples() / p.mfsk_projection_step() * (s.mfsk_windows() * sizeof(Spectrum) + sizeof(Coefficients));
    }

    MfskBankData(const Profile& p, const Search& search)
        : positions_(unsigned(p.position_count())), step_(unsigned(p.tone_spacing_hz() / frequency_bin)),
          side_bins_(search.spread ? search.spread_bins : 0), looks_(p.mfsk_looks),
          hop_(p.mfsk_projection_step()), phases_(look / hop_), coherent_(search.mfsk_coherent_symbol),
          fhss_(p.fhss.enabled()), windows_(search.mfsk_windows()),
          rows_(history_samples(p) / hop_ + 1),
          level_period_(fhss_ ? phases_ * (std::min(p.dwell_samples(), p.max_word_samples()) / look) : 0),
          history_(windows_ * rows_), erased_(retain_erasures(p, search) ? rows_ : 0),
          frequency_(MfskFrequency::eligible(p, search) ? std::make_unique<MfskFrequency>(p, search) : nullptr),
          predicted_(frequency_ ? p.tone_count() : 0), previous_(windows_ * looks_ * phases_),
          complex_history_(coherent_ ? previous_.size() : 0), sums_(windows_ * phases_) {}

    void forget_frequency() {
        if (frequency_) frequency_->reset();
    }

    unsigned tracking_bins() const {
        return frequency_ && frequency_->side() ? 2 * frequency_->side() + 1 : 0;
    }

    void reset(std::uint64_t first) {
        forget_frequency();
        level_ = {};
        background_ = {};
        origin_ = first;
        next_ = 0;
        std::ranges::fill(previous_, Spectrum{});
        std::ranges::fill(sums_, std::array<double, capacity>{});
        std::ranges::fill(complex_history_, Coefficients{});
        phasors_ = {};
    }

    std::size_t pending_looks(std::uint64_t first, std::size_t samples) const {
        const auto cursor = std::max(origin_ + next_ * hop_, first);
        const auto offset = cursor - first;
        if (offset >= samples || samples - offset < look) return 0;
        return 1 + (samples - static_cast<std::size_t>(offset) - look) / hop_;
    }

    std::size_t update(std::uint64_t first, std::span<const Sample> input, std::stop_token stop,
                       const BatchProjector& projector = {}) {
        auto cursor = origin_ + next_ * hop_;
        if (cursor < first) {
            // A UTC interval without any admissible start can pass without
            // invoking the scorer. Resume projections at the retained IQ.
            reset(first);
            cursor = first;
        }
        const auto old = next_;
        auto pending = pending_looks(first, input.size());
        while (pending) {
            if (stop.stop_requested()) throw Error("Matrix MFSK projection interrupted.");
            const auto count = projector ? std::min(maximum_device_looks, pending) : std::size_t{1};
            pending -= count;
            bool projected = false;
            if (projector) {
                device_apertures_.assign(count * bins, Sample{});
                for (std::size_t i=0; i<count; ++i)
                    std::copy_n(input.data() + (cursor - first + i * hop_), look,
                                device_apertures_.data() + i * bins);
                // A failed device may have changed part of this scratch.
                // Preserve the original IQ for the entire CPU fallback.
                projected = projector(device_apertures_);
            }
            for (std::size_t i=0; i<count; ++i, cursor+=hop_)
                project(input.subspan(cursor - first, look), stop,
                    projected ? std::span<const Sample>(device_apertures_).subspan(i*bins,bins) : std::span<const Sample>{});
        }
        return next_ - old;
    }

    Result score(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        const auto scale = 1. / (1. + ppm * 1.e-6);
        Result best{};
        for (unsigned w = 0; w < windows_; ++w) {
            const auto trial = score_rows(code, cutoff, [&](const auto& tone) -> const Row& {
                return evidence(start, scale, tone.offset, w);
            });
            if (!w || trial.score > best.score) best = {trial.word, trial.score, w};
        }
        return best;
    }

private:
    Result score_rows(const MfskCode& code, float cutoff, const auto& get) const {
        std::array<Spectrum, symbols> sums{};
        double variance = 0.;
        // Undo each fresh permutation. The label equations are shared
        // across copies, so only 32 small symbol vectors enter the word search.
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
            std::array<double, capacity> power{};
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
                   std::uint64_t start, float ppm, std::stop_token stop, unsigned window = 0) {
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
                std::optional<Transform> centered;
                const auto raw = transform(input.subspan(offset), stop, start + offset, {},
                                           window == 1 ? &centered : nullptr);
                const auto& coefficients = centered ? *centered : raw;
                if (frequency_) frequency_->observe(profile.fhss.shifts_hz[tone.fhss_channel], coefficients, k);
                for (int d = -int(side_bins_); d <= int(side_bins_); ++d)
                    power[d + radius] += std::norm(coefficients[(k + d) & (bins - 1)]);
            }
        }
        if (frequency_) frequency_->finish();
        const int peak = std::max_element(power.begin(), power.end()) - power.begin();
        return (peak - radius) * frequency_bin;
    }

    std::vector<DetectorRow> detector(const Profile& p, const MfskCode& code, unsigned word,
                                      std::uint64_t start, float ppm, bool predicted, unsigned window = 0) const {
        std::vector<DetectorRow> result(code.tones.size());
        for (std::size_t slot = 0; slot < result.size(); ++slot) {
            const auto& tone = code.tones[slot];
            auto& output = result[slot];
            const auto& row = predicted ? predicted_[slot] : evidence(start, 1. / (1. + ppm * 1.e-6), tone.offset, window);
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

// Keep the established 32-position histories at their original size. The
// denser alphabet reserves its own larger rows only when actually selected.
class MfskBank {
    using Small = MfskBankData<32, 128>;
    using Large = MfskBankData<64, 256>;
    std::variant<Small, Large> data_;
    static auto make(const Profile& p, const Search& s) {
        if (p.position_count() > 32)
            return std::variant<Small, Large>(std::in_place_type<Large>, p, s);
        return std::variant<Small, Large>(std::in_place_type<Small>, p, s);
    }
public:
    using Result = MfskResult;
    using BatchProjector = Small::BatchProjector;
    static constexpr auto maximum_device_looks = Small::maximum_device_looks;
    static auto history_samples(const Profile& p) { return p.position_count() > 32 ? Large::history_samples(p) : Small::history_samples(p); }
    static auto retain_iq(const Search& s) { return Small::retain_iq(s); }
    static auto input_capacity(const Profile& p, const Search& s) { return p.position_count() > 32 ? Large::input_capacity(p, s) : Small::input_capacity(p, s); }
    static std::uint64_t workspace(const Profile& p, const Search& s) {
        return sizeof(MfskBank) + (p.position_count() > 32 ?
            Large::workspace(p, s) - sizeof(Large) : Small::workspace(p, s) - sizeof(Small));
    }
    MfskBank(const Profile& p, const Search& s) : data_(make(p, s)) {}
    void forget_frequency() { std::visit([](auto& d) { d.forget_frequency(); }, data_); }
    unsigned tracking_bins() const { return std::visit([](const auto& d) { return d.tracking_bins(); }, data_); }
    void reset(std::uint64_t first) { std::visit([&](auto& d) { d.reset(first); }, data_); }
    std::size_t pending_looks(std::uint64_t first, std::size_t samples) const {
        return std::visit([&](const auto& d) { return d.pending_looks(first, samples); }, data_);
    }
    std::size_t update(std::uint64_t first, std::span<const Sample> input, std::stop_token stop,
                       const BatchProjector& projector = {}) {
        return std::visit([&](auto& d) { return d.update(first, input, stop, projector); }, data_);
    }
    Result score(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        return std::visit([&](const auto& d) { return d.score(code, start, ppm, cutoff); }, data_);
    }
    bool project_prediction(const Profile& p, const MfskCode& code, std::span<const Sample> input,
                            std::uint64_t start, float ppm, std::stop_token stop) {
        return std::visit([&](auto& d) { return d.project_prediction(p, code, input, start, ppm, stop); }, data_);
    }
    Result score_prediction(const MfskCode& code, float cutoff) const {
        return std::visit([&](const auto& d) { return d.score_prediction(code, cutoff); }, data_);
    }
    double carrier(const Profile& p, const MfskCode& code, unsigned word, std::span<const Sample> input,
                   std::uint64_t start, float ppm, std::stop_token stop, unsigned window = 0) {
        return std::visit([&](auto& d) { return d.carrier(p, code, word, input, start, ppm, stop, window); }, data_);
    }
    std::vector<DetectorRow> detector(const Profile& p, const MfskCode& code, unsigned word,
                                     std::uint64_t start, float ppm, bool predicted, unsigned window = 0) const {
        return std::visit([&](const auto& d) { return d.detector(p, code, word, start, ppm, predicted, window); }, data_);
    }
};

} // namespace datapump::matrix::detail
