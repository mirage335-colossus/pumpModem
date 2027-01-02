#pragma once

#include "datapump/matrix/receiver.hpp"
#include "../dsp_cancelled.hpp"
#include "guard_projection.hpp"
#include "interference.hpp"
#include "mfsk_frequency.hpp"
#include "mfsk_sections.hpp"
#include "mfsk_phase.hpp"
#include "so131_tracks.hpp"
#include "scoring.hpp"
#include "search_fft.hpp"
#include "../fsk_history.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <numbers>
#include <span>
#include <stop_token>
#include <type_traits>
#include <vector>
#include <variant>

#if (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
#include <immintrin.h>
#define DATAPUMP_MATRIX_WINDOW_AVX2 1
#endif

namespace datapump::matrix::detail {

// Each projection hop is a power of two. Keep the whole-row start out
// of the floating-point calculation: a days-long absolute sample index
// must not change a near-tie when the same trial is reused at a later hop.
// Resolve an exact half-look tie to the earlier row, including RF dwells
// spanning 62.5 looks. Clock trial folding must use the same boundary.
inline std::uint64_t mfsk_row_index(std::uint64_t sample, double scale,
                                    std::size_t offset, unsigned hop) {
    const auto first = sample >> std::countr_zero(hop);
    const auto t = double(sample & (hop - 1)) / hop + (scale / hop) * offset;
    const auto whole = std::uint64_t(t);
    return first + whole + (t > double(whole) + .5);
}

// A UTC onset before capture is dated at the nominal sample rate. Apply
// the trial clock to that missing interval too. A 100 ppm error over a
// day is already 8.64 s, outside the ordinary six-second UTC guard.
// Move whole history rows so trials at successive starts still share
// GPU index tables. The physical ring never precedes its virtual origin.
inline std::uint64_t mfsk_prefix_start(std::uint64_t start, std::uint64_t first,
                                       std::uint64_t origin, double ppm, unsigned step) {
    if (start < origin) return origin;
    if (start >= first || !ppm) return start;
    const auto shift = std::llround((first - start) * ppm / ((1.e6 + ppm) * step));
    if (shift < 0) return start - std::min<std::uint64_t>(-shift, (start - origin) / step) * step;
    return start + std::min<std::uint64_t>(shift, (first - start) / step) * step;
}

// Each placement gets one or more 16 ms or 32 ms coherent looks.
// Retain the sliding spectral evidence once, irrespective of how many
// arrivals, RF calendars, clock slopes or payloads will use the samples.
struct MfskResult { unsigned word; float score; unsigned window = 0; };
// Diagnostic selector outside the six ordinary frequency windows.
inline constexpr unsigned mfsk_center_hold = 6;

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
    const unsigned positions_, step_, side_bins_, looks_, hop_, phases_, stride_;
    const unsigned low_bins_, local_bins_, edge_bins_, background_bins_;
    const bool coherent_, fhss_, weight_interference_, center_hold_, monitor_passband_;
    MfskPassband passband_;
    std::array<std::uint64_t, mfsk_center_hold + 1> missing_{};
    std::array<MfskPassband::Edge, mfsk_center_hold> partial_{};
    SpectralGuard guard_;
    std::unique_ptr<LongToneGuard> long_guard_;
    std::unique_ptr<MfskSections> sections_;
    std::unique_ptr<So131Jumps> jumps_;
    std::unique_ptr<So131Tracks> tracks_;
    const double variance_limit_;
    const unsigned windows_;
    const std::size_t rows_;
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
    // Keep the guarded apertures together by position. Every trial reads
    // the same permutations and labels in all six windows. Transpose once
    // on projection instead of gathering from six separate ring buffers.
    static constexpr unsigned window_count = 6;
    using Lane = std::array<float, window_count>;
    struct MultiRow {
        std::array<Lane, capacity> power{};
        Lane mean{}, variance{};
    };
    static_assert(sizeof(MultiRow) == window_count * sizeof(Row));
    std::vector<MultiRow> multi_;
    std::vector<std::uint8_t> erased_;
    std::unique_ptr<MfskFrequency> frequency_;
    std::vector<Row> predicted_;
    using Coefficients = std::array<Sample, capacity>;
    std::vector<Coefficients> phase_history_;
    std::vector<Spectrum> previous_;
    std::vector<Coefficients> complex_history_;
    std::vector<std::array<double, capacity>> sums_;
    std::array<std::array<std::complex<double>, capacity>, 4> phasors_{};
    // Estimate stationary interference in physical frequency order. Only
    // disjoint symbol apertures update the estimate. Keep one aperture
    // pending so a look never supplies its own background, even for the
    // offset start phases between updates.
    // The time constant is twelve symbols after a running-mean start.
    // Require three preceding observations. Coherent short symbols
    // use a 6 dB trigger. Long energy sums can resolve much smaller
    // stationary differences. Leave an essentially empty floor
    // (e.g. a clean isolated tone with only round-off elsewhere) alone.
    struct Background {
        Spectrum mean{}, pending{}, weight{};
        unsigned count = 0;
        float ceiling = 0;

        void observe(const Spectrum& raw, unsigned long_looks, unsigned independent_bins,
                     std::uint64_t missing) {
            if (count) {
                const float rate = 1.f / count;
                for (unsigned i = 0; i < capacity; ++i)
                    mean[i] += (pending[i] - mean[i]) * rate;
            }
            count = std::min(12u, count + 1);
            pending = raw;
            if (count < 4) return;
            // A missing band cannot define the clipping level for the
            // surviving tones, even when half the grid is unavailable.
            auto ordered = mean;
            auto end = ordered.end();
            if (missing) {
                end = ordered.begin();
                for (unsigned i = 0; i < capacity; ++i)
                    if (!((missing >> i) & 1)) *end++ = mean[i];
            }
            const auto mid = ordered.begin() + (end - ordered.begin()) / 2;
            std::nth_element(ordered.begin(), mid, end);
            const auto floor = *mid;
            const auto peak = *std::max_element(mid, end);
            if (long_looks) {
                // Relative noise scatter falls with integration. Correct
                // sustained spectral colour before computing row moments.
                // Keep the gain bounded even at deep filter notches.
                const auto low = independent_bins>1 ? *std::min_element(ordered.begin(),mid+1) : floor;
                ceiling = mfsk_colored_background(low,floor,peak,long_looks,independent_bins) ? 8 * floor : 0;
                if (ceiling)
                    for (unsigned i = 0; i < capacity; ++i)
                        weight[i] = std::clamp(floor / std::max(mean[i], .5f * floor), .01f, 2.f);
                return;
            }
            ceiling = floor > 0 && peak > 4 * floor && peak < 1.e5f * floor ? 16 * floor : 0;
            // Reduce persistent outliers without boosting a spectral null.
            // Bound a new interferer's first few rows while the mean adapts.
            if (ceiling)
                for (unsigned i = 0; i < capacity; ++i)
                    weight[i] = mean[i] > 2 * floor ? std::max(.01f, 2 * floor / mean[i]) : 1.f;
        }
    } background_;

    // Guarded, long, non-hopping symbols can encounter persistent lines or
    // a steep filter skirt. Detect that condition in physical frequency
    // order, independently of the keyed placements. Leave ordinary noise
    // and the full-width moving-carrier trial alone.
    struct SatelliteFloor {
        const unsigned width, looks;
        std::vector<float> previous;
        std::array<double, bins> sums{};
        std::array<float, bins> mean{}, square{}, evidence{};
        unsigned count = 0, refill = 0;
        bool colored = false;

        SatelliteFloor(unsigned edge, unsigned n) : width(2 * edge + 1), looks(n), previous(width * n) {}
        void reset() {
            std::ranges::fill(previous, 0.f);
            sums = {};
            mean = square = evidence = {};
            count = refill = 0;
            colored = false;
        }

        void observe(const Transform& fft, std::size_t next) {
            const auto edge = width / 2;
            std::array<float, bins> power;
            float total = 0.f;
            for (unsigned i = 0; i < width; ++i) {
                power[i] = std::norm(fft[(i - edge) & (bins - 1)]);
                total += power[i];
            }
            if (total > 0.f) {
                const float norm = width / total;
                count = std::min(count + 1, 2 * looks);
                const float rate = 1.f / count;
                for (unsigned i = 0; i < width; ++i) {
                    const float v = std::min(7.f, power[i] * norm);
                    mean[i] += rate * (v - mean[i]);
                    square[i] += rate * (v * v - square[i]);
                    power[i] = v;
                }
            }
            if (next % looks == looks - 1 && count >= looks) {
                const auto end = mean.begin() + width;
                colored = *std::max_element(mean.begin(), end) > 4.f ||
                          std::count_if(mean.begin(), end, [](float v) { return v < .2f; }) > width / 8;
            }
            // In clean audio use the ordinary projections unmodified. After
            // interference subsides, refill all ordinary sliding windows
            // before selecting them again. No stale samples cross the switch.
            if (colored) refill = looks;
            else if (!refill) return;
            else if (!--refill) {
                std::ranges::fill(previous, 0.f);
                sums = {};
                return;
            }

            auto* old = previous.data() + next % looks * width;
            for (unsigned i = 0; i < width; ++i) {
                const float variance = std::max(.04f, square[i] - mean[i] * mean[i]);
                const float z = total > 0.f ? std::clamp((power[i] - mean[i]) / std::sqrt(variance), -3.f, 3.f) : 0.f;
                sums[i] += double(z) - old[i];
                old[i] = z;
                power[i] = float(sums[i]);
            }
            // Pick a contiguous three-bin lobe *after* integrating an
            // entire symbol. Share every lobe across overlapping windows.
            for (unsigned i = 1; i + 1 < width; ++i)
                evidence[(i - edge) & (bins - 1)] = power[i - 1] + power[i] + power[i + 1];
        }

        float peak(unsigned center, unsigned side) const {
            float best = -std::numeric_limits<float>::infinity();
            for (unsigned i = center - side + 1; i != center + side; ++i)
                best = std::max(best, evidence[i & (bins - 1)]);
            // Nonnegative units for the scope. The scorer subtracts the
            // exact measured row mean and uses the corresponding variance.
            return (best + 9.f * looks) * look;
        }
    };
    std::unique_ptr<SatelliteFloor> satellite_floor_;
    std::uint64_t origin_{}, next_{}, first_complete_{};
    std::shared_ptr<const MfskHistoryStamp> generation_ = std::make_shared<MfskHistoryStamp>();
    std::vector<Sample> device_apertures_;

    // On the 8 kHz MFSK grid the two pilots and Auxiliary sit at
    // -1250, +1250 and +1500 Hz. Fit a cubic complex envelope to each
    // over one base look. Orthogonalize once in double precision, then
    // use FP32 for the projections on each observed look.
    using GuardBasis = std::array<std::array<Sample, look>, 12>;
    static GuardBasis make_guard_basis() {
        return make_carrier_guard_basis<look>({-1250. / 8000., 1250. / 8000., 1500. / 8000.});
    }

    struct LookEnergy { float full{}, centered{}; };
    Transform transform(std::span<const Sample> input, std::stop_token stop,
                        std::optional<std::uint64_t> replay = {},
                        std::span<const Sample> raw = {},
                        std::optional<Transform>* centered = nullptr, LookEnergy* look_energy = nullptr) {
        Transform coefficients{};
        const auto samples = input.first<look>();
        bool elevated = false;
        double energy = 0.;
        for (const auto z : samples) energy += std::norm(z);
        if (!std::isfinite(energy)) throw Error("Nonfinite Matrix MFSK look energy.");
        if (look_energy) look_energy->full = float(energy);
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
        const unsigned edge = edge_bins_;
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
                if (look_energy) {
                    const auto residual_energy = float(remaining * energy / look);
                    if (centered) look_energy->centered = residual_energy;
                    else look_energy->full = residual_energy;
                }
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

    void update_passband(const Transform& coefficients) {
        constexpr unsigned reference_bins = bins / 8;
        const auto update = passband_.observe(coefficients, std::max(edge_bins_, reference_bins));
        if (update == MfskPassband::Update::pending) return;
        if (update == MfskPassband::Update::reset) {
            guard_.set_missing(0);
            missing_ = {};
            partial_ = {};
            return;
        }
        if (weight_interference_)
            guard_.set_missing(passband_.missing(reference_bins, 2, -int(reference_bins), 0));
        const auto first = -int(low_bins_);
        for (unsigned w = 0; w < windows_; ++w) {
            const auto side = w ? local_bins_ : side_bins_;
            missing_[w] = passband_.missing(positions_, step_, first + Search::mfsk_center(side_bins_,w),
                                            side, side && !coherent_ ? &partial_[w] : nullptr);
        }
        if (center_hold_)
            missing_[mfsk_center_hold] = passband_.missing(positions_,step_,first,0);
    }

    void project(std::span<const Sample> samples, std::stop_token stop, std::span<const Sample> raw = {}) {
        std::optional<Transform> centered;
        LookEnergy energy;
        auto coefficients = transform(samples, stop, {}, raw, windows_ > 1 ? &centered : nullptr, &energy);
        if (monitor_passband_ && next_ % phases_ == 0) update_passband(coefficients);
        if (jumps_) jumps_->observe(next_,coefficients);
        if (tracks_) tracks_->observe(next_,first_complete_,coefficients);
        if (long_guard_) long_guard_->observe(coefficients, low_bins_, step_, next_, first_complete_);
        if (weight_interference_) {
            // CPU and accelerator projections meet here. Only the full
            // view updates the reference, after the optional pilot fit.
            if (centered) guard_.weight(*centered, edge_bins_, looks_, energy.centered, false);
            guard_.weight(coefficients, edge_bins_, looks_, energy.full, next_ % phases_ == 0);
        }
        if (sections_) sections_->observe(coefficients, low_bins_, step_, next_);
        // next_ counts FFT looks. Publish a row at each *end* of a
        // stride so row zero is the sum ending at look stride_ - 1.
        // Never touch the oldest retained row before its replacement.
        const bool publish = (next_ + 1) % stride_ == 0;
        const auto slot = (next_ / stride_) % rows_;
        if (windows_ == 1) {
            Row scratch;
            const bool corrected = accumulate(0, coefficients, publish ? history_[slot] : scratch);
            if (publish && !phase_history_.empty()) {
                // Zero is neutral for the four equiprobable phases.
                // Retain all positions in the conditional phase bound.
                for (unsigned i=0; i<positions_; ++i)
                    phase_history_[slot][i] = corrected && ((missing_[0] >> i) & 1) ?
                        Sample{} : Sample(phasors_[next_ % phases_][i]);
            }
        } else {
            auto& out = multi_[slot];
            Row row;
            if (satellite_floor_)
                satellite_floor_->observe(coefficients, next_);
            for (unsigned w = 0; w < window_count; ++w) {
                accumulate(w, w == 1 && centered ? *centered : coefficients, row);
                if (!publish) continue;
                for (unsigned i = 0; i < positions_; ++i) out.power[i][w] = row.power[i];
                out.mean[w] = row.mean;
                out.variance[w] = row.variance;
            }
        }
        // A partial opening can warm the rolling sums but cannot supply
        // even one score until the entire tone aperture is observed.
        if (publish && next_ < first_complete_) {
            if (windows_ == 1) history_[slot] = {};
            else multi_[slot] = {};
            if (!phase_history_.empty()) phase_history_[slot] = {};
        }
        ++next_;
    }

    bool accumulate(unsigned window, const Transform& coefficients, Row& row) {
        // Sub-look onset phases overlap in time. Each running sum uses
        // disjoint looks of one phase, never the intervening projections.
        const auto depth = looks_ * phases_;
        const auto slot = next_ % depth;
        auto& old = previous_[window * depth + slot];
        auto& sums = sums_[window * phases_ + next_ % phases_];
        auto& phasors = phasors_[next_ % phases_];
        const auto side = window ? local_bins_ : side_bins_;
        const auto shift = Search::mfsk_center(side_bins_,window);
        // Disjoint full-width holds on one fixed dial only. A different
        // dwell, RF return or offset window need not share this background.
        const bool slow = weight_interference_ && windows_ == 1 && looks_ >= 32;
        const bool learn = ((coherent_ && !fhss_ && looks_ <= 10) || slow) &&
                           positions_ == capacity && slot + 1 == depth && next_ >= first_complete_;
        Spectrum observed{};
        const bool normalized = background_.ceiling != 0;
        const auto* floor = window && satellite_floor_ && satellite_floor_->refill ? satellite_floor_.get() : nullptr;
        double total = 0., squares = 0.;
        for (unsigned i = 0; i < positions_; ++i) {
            // In each base look, half-grid side projections protect
            // against the entire moving carrier envelope, even on RF return.
            const auto k = (i * step_ - low_bins_ + shift) & (bins - 1);
            if (floor && floor->colored) {
                const float value = floor->peak(k, side);
                row.power[i] = value;
                total += value;
                squares += double(value) * value;
                continue;
            }
            auto value = std::norm(coefficients[k]);
            for (unsigned d = 1; d <= side; ++d)
                value += std::norm(coefficients[(k + d) & (bins - 1)]) +
                         std::norm(coefficients[(k - d) & (bins - 1)]);
            if (!std::isfinite(value)) throw Error("Nonfinite Matrix MFSK projection.");
            // The physical bins complete whole cycles in a Matrix look,
            // so successive complex coefficients already share a phase origin.
            const modem::detail::FskLookSum history{sums[i], phasors[i]};
            const bool phasor = coherent_ || center_hold_;
            history.accumulate(value, coefficients[k], phasor, old[i],
                               phasor ? complex_history_[slot][i] : Sample{});
            old[i] = value;
            if (phasor) complex_history_[slot][i] = coefficients[k];
            // Compact alphabets leave enough unused physical positions
            // in the existing ring for one coherent sum per position.
            // Never include them in the ordinary spread score or moments.
            if (center_hold_) row.power[positions_ + i] = float(history.power(true));
            double power = history.power(coherent_);
            if (floor) power = floor->peak(k, side);
            if (learn) observed[i] = static_cast<float>(power);
            if (background_.ceiling)
                power = std::min(power * background_.weight[i], double(background_.ceiling));
            row.power[i] = static_cast<float>(power);
            total += power;
            squares += power * power;
        }
        if (learn) background_.observe(observed, slow ? looks_ : 0, background_bins_, missing_[window]);
        // A clean on-grid hold, or a boundary cutting two such holds,
        // can have very high variance. Keep exact centre-bin sums in
        // both cases so partial overlap cannot displace the true onset.
        // Squared concentration is 1 for one tone and >= 1/2 for two.
        const bool clean_grid = long_guard_ && !side_bins_ &&
            (squares >= .99 * total * total ||
             (total >= .95 * look * look * looks_ && squares >= .45 * total * total));
        const bool refined = long_guard_ && !clean_grid && (next_ + 1) % stride_ == 0 &&
            long_guard_->refine(row.power, side_bins_ != 0);
        // The same exact-grid exception applies to section normalization.
        // Leave calibrated clean-bin sums on their original power scale.
        const bool sectioned = sections_ && !clean_grid && !refined && (next_ + 1) % stride_ == 0;
        if (sectioned) sections_->combine(row.power, next_);
        // A zero in a removed band would count *against* the correct
        // word after centering. Give unavailable positions the surviving
        // mean, then compute the exact moments over the original alphabet.
        if (center_hold_ && missing_[mfsk_center_hold])
            MfskPassband::neutralize(std::span(row.power).subspan(positions_,positions_),
                                     missing_[mfsk_center_hold]);
        // Peak scores include a fixed positive offset even during refill.
        // They already use their own per-bin noise normalization. Refined
        // and sectioned statistics cannot be scaled by a bin count either.
        const auto* edge = partial_[window].partial && !refined && !sectioned &&
            !normalized ? &partial_[window] : nullptr;
        const bool corrected = !floor && !clean_grid && (missing_[window] || edge) &&
            MfskPassband::neutralize(std::span(row.power).first(positions_),missing_[window],edge);
        if (refined || sectioned || corrected) {
            total = squares = 0.;
            for (unsigned i = 0; i < positions_; ++i) {
                total += row.power[i];
                squares += double(row.power[i]) * row.power[i];
            }
        }
        // Conditional on the measured row, a wrong keyed placement is
        // uniform over its physical positions. Estimate its exact first
        // two moments, including correlation between overlapping FFT bins.
        const auto mean = total / positions_;
        row.mean = float(mean);
        row.variance = float(std::max(0., squares / positions_ - mean * mean));
        // A narrow carrier can dominate the first few rows before there
        // is enough history to distinguish it from a held DATA tone.
        // Bound the *whole row's* leverage, preserving every ordering
        // and the exact conditional moments used by CPU and device.
        // Until there is an independent long-hold background, use
        // the refined row's three single-bin noise RMS as the ceiling.
        // An obstructed opening can otherwise dominate a later page.
        const auto limit = long_guard_ && long_guard_->warming() ?
            9. * look * look * looks_ : variance_limit_;
        if (!clean_grid && row.variance > limit) {
            const auto scale = float(std::sqrt(limit / row.variance));
            for (unsigned i = 0; i < positions_; ++i) row.power[i] *= scale;
            row.mean *= scale;
            row.variance *= scale * scale;
        }
        return corrected;
    }

    // With a missing opening, the first complete row sits one tone
    // after the first physical look. Later complete words remain usable.
    std::uint64_t first_observed() const {
        const auto delay = (looks_ - 1) * phases_;
        return origin_ + (first_complete_ > delay ? (first_complete_ - delay) * hop_ : 0);
    }

    auto evidence_index(std::uint64_t start, double scale) const {
        // Only the current and preceding turns of the ring are retained.
        // Reduce the write cursor once instead of dividing per placement.
        const auto written = next_ / stride_;
        const auto cycle = written - written % rows_;
        const auto last = ((looks_ - 1) * phases_) / stride_;
        return [=, this](const auto& tone) {
            const auto end = mfsk_row_index(start - origin_, scale, tone.offset, hop_ * stride_) + last;
            if (end >= written || written - end > rows_)
                throw Error("Matrix MFSK score outside the projected input history.");
            return end < cycle ? rows_ - (cycle - end) : end - cycle;
        };
    }

    // Recover the moments of a secondary view only when needed.
    Row window_row(std::size_t index, unsigned w) const {
        if (w == mfsk_center_hold) {
            if (!center_hold_) throw Error("Unavailable MFSK center hold.");
            const auto& stored = history_[index].power;
            Row row;
            double sum = 0., squares = 0.;
            for (unsigned i = 0; i < positions_; ++i) {
                const double v = row.power[i] = stored[positions_ + i];
                sum += v;
                squares += v * v;
            }
            const double mean = sum / positions_;
            row.mean = float(mean);
            row.variance = float(std::max(0., squares / positions_ - mean * mean));
            return row;
        }
        if (windows_ == 1) return history_[index];
        const auto& m = multi_[index];
        Row row;
        for (unsigned i = 0; i < positions_; ++i) row.power[i] = m.power[i][w];
        row.mean = m.mean[w];
        row.variance = m.variance[w];
        return row;
    }

public:
    using Result = MfskResult;
    static constexpr std::size_t maximum_device_looks = 1024;
    using BatchProjector = std::function<bool(std::span<Sample>)>;


    // Four seconds of trim slack, plus ingest, timing, tracking and clock
    // support. Reserve once so growth cannot duplicate a full IQ word.
    static std::size_t history_samples(const Profile& p) {
        const auto span = p.mfsk_history_span();
        return span + 1024 * look + 4 * p.tone_samples() + span / 2500;
    }

    static bool retain_iq(const Profile& p, const Search& s) {
        // The long HF detector uses the same spectral evidence as the
        // scorer. Raw IQ is only needed for phase scopes or carrier fits.
        if (p.mfsk_spectral_history() && !s.keep_tone_scope && !s.satellite_carrier_tracking)
            return false;
        return s.keep_detector || s.wide_offset_guard_hz > 0;
    }
    static bool retain_erasures(const Profile& p, const Search& s) {
        return p.fhss.enabled() && s.wide_offset_guard_hz > 0;
    }
    static std::size_t input_capacity(const Profile& p, const Search& s) {
        // Without scope or a carrier diagnostic only the overlap for
        // the next FFT and one maximum ingest chunk need raw samples.
        return retain_iq(p, s) ? history_samples(p) : 131072 + look;
    }

    static std::uint64_t workspace(const Profile& p, const Search& s) {
        // The spectral ring can exceed 4 GiB on a wide, hours-long
        // aperture. Quote in 64 bits even when size_t is 32 bits.
        const std::uint64_t rows = history_samples(p) / p.mfsk_history_step() + 1;
        return sizeof(MfskBankData) + LongToneGuard::workspace(p, s) + MfskSections::workspace(p, s) +
            So131Jumps::workspace(p,s,rows) + So131Tracks::workspace(p,s,rows) +
            (uses_satellite_floor(p, s) ? sizeof(SatelliteFloor) + p.mfsk_looks * bins * sizeof(float) : 0) +
            (s.compute != Compute::cpu && s.projection_compute != StageCompute::cpu ?
                maximum_device_looks * bins * sizeof(Sample) : 0) + rows *
            (s.mfsk_windows() * sizeof(Row) + (retain_erasures(p, s) ? sizeof(std::uint8_t) : 0)) +
            s.mfsk_windows() * (look / p.mfsk_projection_step()) * sizeof(std::array<double, capacity>) +
            (MfskFrequency::eligible(p, s) ? sizeof(MfskFrequency) + p.tone_count() * sizeof(Row) : 0) +
            (MfskPhase::eligible(p, s) ? rows * sizeof(Coefficients) : 0) +
            // One complex look per phase and history slot covers either
            // coherent mode, including a center check of a spread search.
            p.tone_samples() / p.mfsk_projection_step() * (s.mfsk_windows() * sizeof(Spectrum) + sizeof(Coefficients));
    }

    MfskBankData(const Profile& p, const Search& search)
        : positions_(unsigned(p.position_count())), step_(unsigned(p.tone_spacing_hz() / frequency_bin)),
          side_bins_(search.spread ? search.spread_bins : 0), looks_(p.mfsk_looks),
          hop_(p.mfsk_projection_step()), phases_(look / hop_), stride_(p.mfsk_history_step() / hop_),
          low_bins_(unsigned(-p.position_hz(p.position_begin()) / frequency_bin)),
          local_bins_(Search::mfsk_local_bins(p)),
          edge_bins_(low_bins_ + search.mfsk_edge_bins(p)),
          background_bins_(p.satellite_channel && search.satellite_carrier_tracking &&
                           !p.fm_compact && !p.so131_narrow ? std::max(1u,side_bins_) : 1u),
          coherent_(search.mfsk_coherent_symbol),
          fhss_(p.fhss.enabled()),
          weight_interference_(!coherent_ && side_bins_ && LineGuard::eligible(p, search)),
          center_hold_(!coherent_ && !fhss_ && !search.configured_start && search.mfsk_windows() == 1 && side_bins_ == 1 &&
                       2 * positions_ <= capacity && looks_ >= 2 && looks_ <= 10),
          monitor_passband_(search.suppress_interference),
          long_guard_(LongToneGuard::eligible(p, search) ? std::make_unique<LongToneGuard>(p) : nullptr),
          sections_(search.mfsk_section_looks(p) ? std::make_unique<MfskSections>(p, search) : nullptr),
          jumps_(So131Jumps::eligible(p,search) ?
              std::make_unique<So131Jumps>(p,history_samples(p)/p.mfsk_history_step()+1) : nullptr),
          tracks_(So131Tracks::eligible(p,search) ?
              std::make_unique<So131Tracks>(p,history_samples(p)/p.mfsk_history_step()+1) : nullptr),
          // The long guard can also encounter strong lines before its
          // delayed background is ready, even with a single centre bin.
          // Keep coherent and wide-aperture estimators on their own scales.
          // A noise-only look has mean power 'look' per FFT bin after
          // input normalization. Allow twice the independent-bin variance
          // for the half-bin overlap and three times that noise RMS.
          variance_limit_(search.suppress_interference && !fhss_ && !coherent_ &&
                          !search.helper_assistance && positions_ >= 16 &&
                          search.mfsk_windows() == 1 && (side_bins_ > 0 || long_guard_) && side_bins_ <= 2 ?
                          18. * look * look * looks_ * (2 * side_bins_ + 1) :
                          std::numeric_limits<double>::infinity()),
          windows_(search.mfsk_windows()),
          rows_(history_samples(p) / p.mfsk_history_step() + 1),
          level_period_(fhss_ ? phases_ * (std::min(p.dwell_samples(), p.max_word_samples()) / look) : 0),
          history_(windows_ == 1 ? rows_ : 0), multi_(windows_ == 1 ? 0 : rows_),
          erased_(retain_erasures(p, search) ? rows_ : 0),
          frequency_(MfskFrequency::eligible(p, search) ? std::make_unique<MfskFrequency>(p, search) : nullptr),
          predicted_(frequency_ ? p.tone_count() : 0),
          phase_history_(MfskPhase::eligible(p,search) ? rows_ : 0),
          previous_(windows_ * looks_ * phases_),
          complex_history_(coherent_ || center_hold_ ? previous_.size() : 0), sums_(windows_ * phases_),
          satellite_floor_(uses_satellite_floor(p, search) ? std::make_unique<SatelliteFloor>(edge_bins_, looks_) : nullptr) {}

    void tracking_span(double seconds) {
        if (frequency_) frequency_->set_span(seconds);
    }

    void forget_frequency() {
        if (frequency_) frequency_->reset();
    }

    std::uint64_t origin() const { return origin_; }

    unsigned tracking_bins() const {
        return frequency_ && frequency_->side() ? 2 * frequency_->side() + 1 : 0;
    }

    bool center_hold() const { return center_hold_; }
    bool phase_combining() const { return !phase_history_.empty(); }
    MfskPhase::Result score_phase(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        if (phase_history_.empty() || ppm || start < first_observed()) return {};
        const auto index = evidence_index(start, 1.);
        return MfskPhase::score(code, positions_, cutoff,
            [&](const auto& tone) -> const Coefficients& { return phase_history_[index(tone)]; });
    }
    So131Jumps::Result score_tracks(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        if (!tracks_ || start < origin_) return {};
        return tracks_->score(code,evidence_index(start,1./(1.+ppm*1.e-6)),cutoff);
    }

    So131Jumps::Result score_jumps(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        if (!jumps_ || start < origin_) return {};
        const auto index = [&](std::size_t offset) {
            return mfsk_row_index(start-origin_,1./(1.+ppm*1.e-6),offset,hop_);
        };
        return jumps_->score(code,index,next_,cutoff);
    }

    // Verify only a word already proposed by the broad search, at the
    // same address, clock and onset. Every placement contributes its
    // entire conditional null distribution to the bright-row test.
    Result verify_center(const MfskCode& code, std::uint64_t start, float ppm, unsigned word, float cutoff) const {
        const auto index = evidence_index(start, 1. / (1. + ppm * 1.e-6));
        const auto get = [&](const auto& tone) { return window_row(index(tone), mfsk_center_hold); };
        double score = 0., variance = 0.;
        for (const auto& tone : code.tones) {
            const auto row = get(tone);
            score += row.power[tone.position[code.labels[tone.symbol][word]]] - row.mean;
            variance += row.variance;
        }
        return finish(code, cutoff, word, float(score), variance, get);
    }

    void reset(std::uint64_t first) {
        generation_ = std::make_shared<MfskHistoryStamp>();
        forget_frequency();
        level_ = {};
        background_ = {};
        passband_ = {};
        missing_ = {};
        partial_ = {};
        guard_ = {};
        if (long_guard_) long_guard_->reset();
        if (sections_) sections_->reset();
        if (jumps_) jumps_->reset();
        if (tracks_) tracks_->reset();
        if (satellite_floor_) satellite_floor_->reset();
        // Leave the ring neutral for a possible partial opening. Only
        // real projections can dirty rows. Charging the whole (possibly
        // hours-long) missing history on every gap makes dropouts costly.
        const auto clear_written = [&](auto& ring) {
            const auto count_rows = next_ / stride_;
            const auto written = std::min<std::uint64_t>(rows_,
                count_rows - std::min(next_, first_complete_) / stride_);
            const auto at = (count_rows - written) % rows_;
            const auto count = std::min<std::uint64_t>(written, rows_ - at);
            using Value = typename std::remove_reference_t<decltype(ring)>::value_type;
            std::fill_n(ring.begin() + at, count, Value{});
            std::fill_n(ring.begin(), written - count, Value{});
        };
        if (windows_ == 1) clear_written(history_);
        else clear_written(multi_);
        if (!phase_history_.empty()) clear_written(phase_history_);
        origin_ = first;
        next_ = first_complete_ = 0;
        std::ranges::fill(previous_, Spectrum{});
        std::ranges::fill(sums_, std::array<double, capacity>{});
        std::ranges::fill(complex_history_, Coefficients{});
        phasors_ = {};
    }

    // Immediately after construction or reset. Zero rows are neutral elements
    // for score, variance and log MGF, including on the device. Never
    // process a synthetic IQ sample or count a missing row as quiet.
    void omit_prefix(std::uint64_t samples, std::uint64_t first) {
        origin_ = first;
        next_ = (samples + hop_ - 1) / hop_;
        first_complete_ = next_ + (looks_ - 1) * phases_;
        if (first_complete_ / stride_ >= rows_) throw Error("Missing prefix exceeds the MFSK history.");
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
            if (stop.stop_requested()) throw DspCancelled("Matrix MFSK projection interrupted.");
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

    MfskBatch batch() const {
        static_assert(sizeof(Row) == (capacity + 2) * sizeof(float));
        return {windows_ == 1 ? std::as_bytes(std::span(history_)) : std::as_bytes(std::span(multi_)),
                generation_, next_ / stride_, capacity, positions_, windows_, {}, {}, {}, {}};
    }
    void indices(const MfskCode& code, std::uint64_t start, float ppm, std::span<std::uint32_t> out) const {
        if (out.size() != code.tones.size()) throw Error("Invalid MFSK device index count.");
        const auto index = evidence_index(start, 1. / (1. + ppm * 1.e-6));
        std::ranges::transform(code.tones, out.begin(), index);
    }
    // The device returns the peak for each frequency window. Keep the
    // original double variance, bright-row test and final cutoff here.
    Result device_result(const MfskCode& code, std::uint64_t start, float ppm, float cutoff,
                         std::span<const MfskPeak> peaks) const {
        const auto index = evidence_index(start, 1. / (1. + ppm * 1.e-6));
        std::array<double, window_count> variance{};
        for (const auto& tone : code.tones) {
            const auto i = index(tone);
            if (windows_ == 1) variance[0] += history_[i].variance;
            else for (unsigned w = 0; w < windows_; ++w) variance[w] += multi_[i].variance[w];
        }
        Result best{};
        for (unsigned w = 0; w < windows_; ++w) {
            if (peaks[w].word >= words || !std::isfinite(peaks[w].score))
                throw Error("Invalid MFSK device peak.");
            const auto result = finish(code, cutoff, peaks[w].word, peaks[w].score, variance[w],
                [&](const auto& tone) { return window_row(index(tone), w); });
            if (!w || result.score > best.score) best = {result.word, result.score, w};
        }
        return best;
    }
    Result score(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        const auto scale = 1. / (1. + ppm * 1.e-6);
        const auto index = evidence_index(start, scale);
        // Copies occupy consecutive physical rounds, even when all
        // visits inside each round are permuted. Entire missing rounds
        // add exactly zero. Leave a full hop for projection rounding.
        std::size_t skip = 0;
        const auto first = first_observed();
        if (!fhss_ && start < first && first - start > hop_ * stride_) {
            const auto round = double(code.layout_width) * symbols * looks_ * look * scale;
            skip = std::min(code.tones.size(), std::size_t((first - start - hop_ * stride_) / round) * symbols);
        }
        if (windows_ == 1)
            return score_rows(code, cutoff, [&](const auto& tone) -> const Row& { return history_[index(tone)]; }, skip);
        return score_windows(code, cutoff, index, skip);
    }

    // A physically terminated capture can retain almost a whole repeated
    // word. Reuse only fully observed tone rows. A missing row has zero
    // score, variance and conditional log MGF, as in omit_prefix(). The
    // projected history and its sample cursor remain unchanged.
    Result score_interrupted(const MfskCode& code, std::uint64_t start, float ppm,
                             float cutoff, std::uint64_t observed_end, bool edge_fade) const {
        if (start < origin_) return {};
        const auto scale = 1. / (1. + ppm * 1.e-6);
        const auto written = next_ / stride_;
        const auto last = ((looks_ - 1) * phases_) / stride_;
        const auto index = [&](const auto& tone) -> std::optional<std::size_t> {
            const auto tone_end = start + std::uint64_t(std::llround(
                scale * (tone.offset + std::size_t(looks_) * look)));
            if (tone_end > observed_end) return {};
            const auto end = mfsk_row_index(start - origin_, scale, tone.offset, hop_ * stride_) + last;
            if (end >= written || written - end > rows_ ||
                (end + 1) * stride_ - 1 < first_complete_) return {};
            return std::size_t(end % rows_);
        };
        Result best{};
        for (unsigned w = 0; w < windows_; ++w) {
            const auto get = [&](const auto& tone) {
                const auto i = index(tone);
                return i ? window_row(*i, w) : Row{};
            };
            const auto result = score_rows(code, cutoff, get);
            if (!w || result.score > best.score) best = {result.word, result.score, w};
            if (edge_fade) {
                // A weak pass edge can occupy many tones. Use a fixed
                // parabolic taper in physical word time, independent of
                // which word, position, start or aperture scored best.
                // Scale the entire row, including the conditional null
                // distribution used by finish(). Missing rows stay zero.
                const float duration = float(code.tones.size() * looks_ * look);
                const auto tapered = [&](const auto& tone) {
                    auto row = get(tone);
                    const float t = (tone.offset + .5f * looks_ * look) / duration;
                    const float weight = 4.f * t * (1.f - t);
                    for (unsigned i = 0; i < positions_; ++i) row.power[i] *= weight;
                    row.mean *= weight;
                    row.variance *= weight * weight;
                    return row;
                };
                const auto faded = score_rows(code, cutoff, tapered);
                if (faded.score > best.score) best = {faded.word, faded.score, w};
            }
        }
        return best;
    }

private:
    struct WindowTrial {
        std::array<double, window_count> variance{};
        Lane best{};
        std::array<unsigned, window_count> winner{};

        void observe(int word, const float* scores) {
            for (unsigned w = 0; w < window_count; ++w)
                if (word == 0 || scores[w] > best[w]) {
                    winner[w] = word;
                    best[w] = scores[w];
                }
        }
    };

    static constexpr int word_block = 4;
    static_assert(words % word_block == 0);
    WindowTrial window_trial(const MfskCode& code, const auto& index, std::size_t skip) const {
        std::array<std::array<Lane, capacity>, symbols> sums{};
        WindowTrial trial{};
        for (const auto& tone : std::span(code.tones).subspan(skip)) {
            const auto& row = multi_[index(tone)];
            auto& sum = sums[tone.symbol];
            for (unsigned i = 0; i < positions_; ++i) {
                const auto& power = row.power[tone.position[i]];
                for (unsigned w = 0; w < window_count; ++w)
                    sum[i][w] += power[w] - row.mean[w];
            }
            for (unsigned w = 0; w < window_count; ++w) trial.variance[w] += row.variance[w];
        }

        // Evaluate independent words in parallel while preserving the
        // single-window addition order and earliest winner in every tie.
        for (int word = 0; word < words; word += word_block) {
            std::array<Lane, word_block> scores{};
            for (int group = 0; group < symbols; ++group)
                for (int j = 0; j < word_block; ++j) {
                    const auto& s = sums[group][code.labels[group][word + j]];
                    for (unsigned w = 0; w < window_count; ++w) scores[j][w] += s[w];
                }
            for (int j = 0; j < word_block; ++j) trial.observe(word + j, scores[j].data());
        }
        return trial;
    }

#if defined(DATAPUMP_MATRIX_WINDOW_AVX2)
    __attribute__((target("avx2")))
    WindowTrial window_trial_avx2(const MfskCode& code, const auto& index, std::size_t skip) const {
        // Keep the shared spectral ring packed at six floats per position.
        // Only the score scratch on this worker uses eight-wide vectors.
        static_assert(window_count == 6);
        __m256 sums[symbols][capacity]{};
        WindowTrial trial{};
        for (const auto& tone : std::span(code.tones).subspan(skip)) {
            const auto& row = multi_[index(tone)];
            // Each interleaved placement may jump several pages in the ring.
            const auto future = std::size_t(&tone - code.tones.data()) + 4;
            if (future < code.tones.size()) {
                const auto& next = multi_[index(code.tones[future])];
                const auto bytes = std::as_bytes(std::span(&next, 1));
                for (unsigned i = 0; i < sizeof(MultiRow); i += 64)
                    __builtin_prefetch(bytes.data() + i, 0, 3);
            }
            // MultiRow stores each six-float lane directly beside the next
            // lane (the final power lane is followed by mean, then variance).
            // Read an eight-float span and use only its first six lanes. The
            // two spare vector lanes never participate in winner selection.
            // This replaces a masked load for every mean and tone position.
            static_assert(sizeof(MultiRow) == (capacity + 2) * sizeof(Lane));
            const auto load = [&](unsigned position, __m256& result) {
                // Address the complete row representation. The copy never
                // reads outside it, including at the final mean position.
                const auto* bytes = reinterpret_cast<const std::byte*>(&row);
                std::memcpy(&result, bytes + position * sizeof(Lane), sizeof(result));
            };
            __m256 mean;
            load(capacity, mean);
            auto& sum = sums[tone.symbol];
            for (unsigned i = 0; i < positions_; ++i) {
                __m256 power;
                load(tone.position[i], power);
                sum[i] = _mm256_add_ps(sum[i], _mm256_sub_ps(power, mean));
            }
            for (unsigned w = 0; w < window_count; ++w) trial.variance[w] += row.variance[w];
        }
        for (int word = 0; word < words; word += word_block) {
            __m256 scores[word_block]{};
            for (int group = 0; group < symbols; ++group)
                for (int j = 0; j < word_block; ++j)
                    scores[j] = _mm256_add_ps(scores[j], sums[group][code.labels[group][word + j]]);
            for (int j = 0; j < word_block; ++j) {
                alignas(32) float values[8];
                _mm256_store_ps(values, scores[j]);
                trial.observe(word + j, values);
            }
        }
        return trial;
    }
#endif

    Result score_windows(const MfskCode& code, float cutoff, const auto& index, std::size_t skip) const {
#if defined(DATAPUMP_MATRIX_WINDOW_AVX2)
        static const bool avx2 = [] {
            __builtin_cpu_init();
            return __builtin_cpu_supports("avx2") != 0;
        }();
        const auto scores = avx2 ? window_trial_avx2(code, index, skip) : window_trial(code, index, skip);
#else
        const auto scores = window_trial(code, index, skip);
#endif
        Result result{};
        for (unsigned w = 0; w < window_count; ++w) {
            const auto trial = finish(code, cutoff, scores.winner[w], scores.best[w], scores.variance[w],
                [&](const auto& tone) { return window_row(index(tone), w); });
            if (!w || trial.score > result.score) result = {trial.word, trial.score, w};
        }
        return result;
    }

    Result score_rows(const MfskCode& code, float cutoff, const auto& get, std::size_t skip = 0) const {
        std::array<Spectrum, symbols> sums{};
        double variance = 0.;
        // Undo each fresh permutation. The label equations are shared
        // across copies, so only 32 small symbol vectors enter the word search.
        for (const auto& tone : std::span(code.tones).subspan(skip)) {
            const auto& row = get(tone);
            auto& s = sums[tone.symbol];
            for (unsigned i = 0; i < positions_; ++i)
                s[i] += row.power[tone.position[i]] - row.mean;
            variance += row.variance;
        }
        if (!(variance > 0.)) return {0, 0.f};
        std::array<float, words> scores{};
        // Keep a score in a register across several label lookups, in
        // the original summation order, including exact ties at cutoff.
        constexpr int block = 4;
        static_assert(symbols % block == 0);
        for (int group = 0; group < symbols; group += block)
            for (int word = 0; word < words; ++word) {
                auto total = scores[word];
                for (int i = group; i < group + block; ++i)
                    total += sums[i][code.labels[i][word]];
                scores[word] = total;
            }
        const auto best = std::max_element(scores.begin(), scores.end());
        return finish(code, cutoff, unsigned(best - scores.begin()), *best, variance, get);
    }

    Result finish(const MfskCode& code, float cutoff, unsigned word, float peak_score,
                  double variance, const auto& get) const {
        if (!(variance > 0.)) return {0, 0.f};
        const auto sigma = std::sqrt(variance);
        auto score = peak_score / sigma;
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
            const auto exponent = tilt * peak_score - log_mgf;
            score = std::min(score, std::sqrt(2. * std::max(0., exponent)));
        }
        return {word, float(score)};
    }

public:
    // On a continuation miss, project every possible physical position
    // around the forecast for its dial. No current payload enters the fit.
    bool project_prediction(const Profile& profile, const MfskCode& code, std::span<const Sample> input,
                            std::uint64_t start, float ppm, std::stop_token stop, std::size_t omitted = 0) {
        const auto scale = 1. / (1. + ppm * 1.e-6);
        const int side = frequency_->side();
        for (std::size_t slot = 0; slot < code.tones.size(); ++slot) {
            const auto& tone = code.tones[slot];
            // As in the main scorer, a partially captured tone is absent.
            if (omitted && std::size_t(std::llround(scale * tone.offset)) < omitted) {
                predicted_[slot] = {};
                continue;
            }
            const int center = frequency_->center(fhss_ ? profile.fhss.shifts_hz[tone.fhss_channel] : 0.);
            std::array<double, capacity> power{};
            for (unsigned j = 0; j < looks_; ++j) {
                const auto offset = std::size_t(std::llround(scale * (tone.offset + j * look)));
                if (offset - omitted + look > input.size()) return false;
                const auto fft = transform(input.subspan(offset - omitted), stop, start + offset);
                for (unsigned i = 0; i < positions_; ++i) {
                    const auto k = i * step_ - low_bins_ + center;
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
                   std::uint64_t start, float ppm, std::stop_token stop, unsigned window = 0, std::size_t omitted = 0) {
        constexpr int radius = Profile::mfsk_max_side_bins;
        std::array<double, 2 * radius + 1> power{};
        const auto scale = 1. / (1. + ppm * 1.e-6);
        for (const auto& tone : code.tones) {
            const auto i = tone.position[code.labels[tone.symbol][word]];
            const auto k = (i * step_ - low_bins_) & (bins - 1);
            // Exclude both symbol edges when interior looks are available.
            const unsigned edge = looks_ > 2 ? 1 : 0;
            for (unsigned j = edge; j + edge < looks_; ++j) {
                const auto offset = std::size_t(std::llround(scale * (tone.offset + j * look)));
                if (offset < omitted) continue;
                if (offset - omitted + look > input.size()) break;
                std::optional<Transform> centered;
                const auto raw = transform(input.subspan(offset - omitted), stop, start + offset, {},
                                           window == 1 ? &centered : nullptr);
                const auto& coefficients = centered ? *centered : raw;
                if (frequency_)
                    frequency_->observe(fhss_ ? profile.fhss.shifts_hz[tone.fhss_channel] : 0., coefficients, k);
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
        const auto get = evidence_index(start, 1. / (1. + ppm * 1.e-6));
        for (std::size_t slot = 0; slot < result.size(); ++slot) {
            const auto& tone = code.tones[slot];
            auto& output = result[slot];
            const auto& row = predicted ? predicted_[slot] : window_row(get(tone), window);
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
    // The detector shows the extrema of the entire aperture. Scanning
    // hours of raw IQ four times per second can dominate blind scoring.
    // Summarize complete tiles once. Bin edges still use the exact IQ.
    using Bin = Receipt::ScopeBin;
    static constexpr std::size_t tile = 256;
    std::vector<Bin> scope_;
    std::uint64_t scope_end_ = 0;
    static std::size_t scope_tiles(const Profile& p, const Search& s) {
        return s.keep_detector && retain_iq(p, s) && p.mfsk_history_span() >= 512 * tile ?
            input_capacity(p, s) / tile + 2 : 0;
    }
    static void extend(Bin& b, std::span<const Sample> iq) {
        for (const auto z : iq) {
            b.i_min = std::min(b.i_min, z.real());
            b.i_max = std::max(b.i_max, z.real());
            b.q_min = std::min(b.q_min, z.imag());
            b.q_max = std::max(b.q_max, z.imag());
        }
    }
    // Both FM-D calendars have 16 positions. Only the 500 Hz grid
    // needs the 256-sample look, so select by FFT length.
    static bool uses_large_bank(const Profile& p) {
        return p.mfsk_base_look_samples() > Profile::mfsk_look_samples;
    }
    static auto make(const Profile& p, const Search& s) {
        if (uses_large_bank(p))
            return std::variant<Small, Large>(std::in_place_type<Large>, p, s);
        return std::variant<Small, Large>(std::in_place_type<Small>, p, s);
    }
public:
    using Result = MfskResult;
    using BatchProjector = Small::BatchProjector;
    static constexpr auto maximum_device_looks = Small::maximum_device_looks;
    static auto history_samples(const Profile& p) { return uses_large_bank(p) ? Large::history_samples(p) : Small::history_samples(p); }
    static bool retain_iq(const Profile& p, const Search& s) { return Small::retain_iq(p, s); }
    static std::size_t input_capacity(const Profile& p, const Search& s) { return uses_large_bank(p) ? Large::input_capacity(p, s) : Small::input_capacity(p, s); }
    static std::uint64_t workspace(const Profile& p, const Search& s) {
        return sizeof(MfskBank) + scope_tiles(p, s) * sizeof(Bin) + (uses_large_bank(p) ?
            Large::workspace(p, s) - sizeof(Large) : Small::workspace(p, s) - sizeof(Small));
    }
    MfskBank(const Profile& p, const Search& s) : data_(make(p, s)), scope_(scope_tiles(p, s)) {}
    // Only validated, contiguous physical samples enter the ring. Across
    // a gap, no query can contain the incomplete tile spanning the gap.
    void observe_scope(std::uint64_t first, std::span<const Sample> iq) {
        if (scope_.empty()) return;
        while (!iq.empty()) {
            auto& b = scope_[(first / tile) % scope_.size()];
            if (first % tile == 0 || scope_end_ != first) b = {};
            const auto count = std::min<std::size_t>(tile - first % tile, iq.size());
            extend(b, iq.first(count));
            iq = iq.subspan(count);
            first += count;
            scope_end_ = first;
        }
    }
    Bin scope_bin(std::uint64_t first, std::span<const Sample> iq) const {
        Bin b;
        if (!scope_.empty() && first <= scope_end_ && scope_end_ - first <= (scope_.size() - 1) * tile) {
            const auto lead = std::min<std::size_t>((tile - first % tile) % tile, iq.size());
            extend(b, iq.first(lead));
            iq = iq.subspan(lead);
            auto pos = ((first + lead) / tile) % scope_.size();
            while (iq.size() >= tile) {
                const auto& entry = scope_[pos];
                b.i_min = std::min(b.i_min, entry.i_min);
                b.i_max = std::max(b.i_max, entry.i_max);
                b.q_min = std::min(b.q_min, entry.q_min);
                b.q_max = std::max(b.q_max, entry.q_max);
                if (++pos == scope_.size()) pos = 0;
                iq = iq.subspan(tile);
            }
        }
        extend(b, iq);
        return b;
    }
    MfskBatch batch() const {
        return std::visit([](const auto& d) { return d.batch(); }, data_);
    }
    void indices(const MfskCode& code, std::uint64_t start, float ppm, std::span<std::uint32_t> out) const {
        std::visit([&](const auto& d) { d.indices(code, start, ppm, out); }, data_);
    }
    Result device_result(const MfskCode& code, std::uint64_t start, float ppm, float cutoff,
                         std::span<const MfskPeak> peaks) const {
        return std::visit([&](const auto& d) { return d.device_result(code, start, ppm, cutoff, peaks); }, data_);
    }
    void tracking_span(double seconds) { std::visit([&](auto& d) { d.tracking_span(seconds); }, data_); }
    void forget_frequency() { std::visit([](auto& d) { d.forget_frequency(); }, data_); }
    std::uint64_t origin() const { return std::visit([](const auto& d) { return d.origin(); }, data_); }
    unsigned tracking_bins() const { return std::visit([](const auto& d) { return d.tracking_bins(); }, data_); }
    So131Jumps::Result score_tracks(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        return std::visit([&](const auto& d) { return d.score_tracks(code,start,ppm,cutoff); },data_);
    }

    So131Jumps::Result score_jumps(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        return std::visit([&](const auto& d) { return d.score_jumps(code,start,ppm,cutoff); },data_);
    }
    bool center_hold() const { return std::visit([](const auto& d) { return d.center_hold(); }, data_); }
    bool phase_combining() const { return std::visit([](const auto& d) { return d.phase_combining(); }, data_); }
    MfskPhase::Result score_phase(const MfskCode& code, std::uint64_t start, float ppm, float cutoff) const {
        return std::visit([&](const auto& d) { return d.score_phase(code,start,ppm,cutoff); },data_);
    }
    Result verify_center(const MfskCode& code, std::uint64_t start, float ppm, unsigned word, float cutoff) const {
        return std::visit([&](const auto& d) { return d.verify_center(code, start, ppm, word, cutoff); }, data_);
    }
    void omit_prefix(std::uint64_t samples, std::uint64_t first = 0) {
        std::visit([&](auto& d) { d.omit_prefix(samples, first); }, data_);
    }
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
    Result score_interrupted(const MfskCode& code, std::uint64_t start, float ppm,
                             float cutoff, std::uint64_t observed_end, bool edge_fade) const {
        return std::visit([&](const auto& d) {
            return d.score_interrupted(code, start, ppm, cutoff, observed_end, edge_fade);
        }, data_);
    }
    bool project_prediction(const Profile& p, const MfskCode& code, std::span<const Sample> input,
                            std::uint64_t start, float ppm, std::stop_token stop, std::size_t omitted = 0) {
        return std::visit([&](auto& d) { return d.project_prediction(p, code, input, start, ppm, stop, omitted); }, data_);
    }
    Result score_prediction(const MfskCode& code, float cutoff) const {
        return std::visit([&](const auto& d) { return d.score_prediction(code, cutoff); }, data_);
    }
    double carrier(const Profile& p, const MfskCode& code, unsigned word, std::span<const Sample> input,
                   std::uint64_t start, float ppm, std::stop_token stop, unsigned window = 0, std::size_t omitted = 0) {
        return std::visit([&](auto& d) { return d.carrier(p, code, word, input, start, ppm, stop, window, omitted); }, data_);
    }
    std::vector<DetectorRow> detector(const Profile& p, const MfskCode& code, unsigned word,
                                     std::uint64_t start, float ppm, bool predicted, unsigned window = 0) const {
        return std::visit([&](const auto& d) { return d.detector(p, code, word, start, ppm, predicted, window); }, data_);
    }
};

} // namespace datapump::matrix::detail

#undef DATAPUMP_MATRIX_WINDOW_AVX2
