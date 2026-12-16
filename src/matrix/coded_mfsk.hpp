#pragma once

#include "datapump/matrix/receiver.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::matrix::detail {

// Each independent 160 ms placement gets ten 16 ms coherent looks.
// Retain the sliding spectral evidence once, irrespective of how many
// arrivals, RF calendars, clock slopes or payloads will use the samples.
class MfskBank {
    static constexpr unsigned look = Profile::mfsk_look_samples, looks = Profile::mfsk_looks, bins = 2 * look;
    using Spectrum = std::array<float, 32>;
    struct Row {
        Spectrum power{};
        float mean{}, variance{};
    };
    const unsigned positions_, step_;
    const bool broad_, coherent_;
    modem::detail::search_fft::FloatPlan fft_{bins};
    std::vector<Row> history_;
    std::array<Spectrum, looks> previous_{};
    std::array<double, 32> sums_{};
    std::array<std::array<Sample, 32>, looks> complex_history_{};
    std::array<std::complex<double>, 32> phasors_{};
    std::uint64_t origin_{}, next_{};

    void project(std::span<const Sample> samples, std::stop_token stop) {
        std::array<Sample, bins> coefficients{};
        std::copy_n(samples.begin(), look, coefficients.begin());
        modem::detail::search_fft::fft(coefficients, false, fft_, stop);
        auto& old = previous_[next_ % looks];
        auto& row = history_[next_ % history_.size()];
        double total = 0., squares = 0.;
        for (unsigned i = 0; i < positions_; ++i) {
            // In each 16 ms look, half-grid side projections protect
            // against the entire moving carrier envelope, even on RF return.
            const auto k = ((i - positions_ / 2) * step_) & (bins - 1);
            auto value = std::norm(coefficients[k]);
            if (broad_) value += std::norm(coefficients[(k + 1) & (bins - 1)]) +
                                 std::norm(coefficients[(k - 1) & (bins - 1)]);
            if (!std::isfinite(value)) throw Error("Nonfinite Matrix MFSK projection.");
            sums_[i] += double(value) - old[i];
            old[i] = value;
            double power = std::max(0., sums_[i]);
            if (coherent_) {
                // Each supported frequency completes an integer number of
                // cycles in 128 samples. Add complex amplitudes in that
                // common reference, including the selected tone's phase.
                auto& previous = complex_history_[next_ % looks][i];
                phasors_[i] += std::complex<double>(coefficients[k]) - std::complex<double>(previous);
                previous = coefficients[k];
                power = std::norm(phasors_[i]);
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
        const auto end = std::uint64_t(std::ceil((t - look / 2) / look)) + looks - 1;
        if (end >= next_ || next_ - end > history_.size())
            throw Error("Matrix MFSK score outside the projected input history.");
        return history_[end % history_.size()];
    }

public:
    struct Result { unsigned word; float score; };

    // Four seconds of trim slack, plus ingest, timing, tracking and clock
    // support. Reserve once so growth cannot duplicate a full IQ word.
    static std::size_t input_capacity(const Profile& p) {
        return p.max_word_samples() + 1024 * look;
    }

    static std::uint64_t workspace(const Profile& p) {
        return (p.max_word_samples() / look + 1024) * sizeof(Row);
    }

    MfskBank(const Profile& p, const Search& search)
        : positions_(unsigned(p.position_count())), step_(unsigned(p.position_stride() / 2)),
          broad_(search.spread), coherent_(search.mfsk_coherent_symbol), history_(p.max_word_samples() / look + 1024) {}

    void reset(std::uint64_t first) {
        origin_ = first;
        next_ = 0;
        previous_ = {};
        sums_ = {};
        complex_history_ = {};
        phasors_ = {};
    }

    std::size_t update(std::uint64_t first, std::span<const Sample> input, std::stop_token stop) {
        auto cursor = origin_ + next_ * look;
        if (cursor < first) {
            // A UTC interval without any admissible start can pass without
            // invoking the scorer. Resume projections at the retained IQ.
            reset(first);
            cursor = first;
        }
        const auto old = next_;
        for (; cursor + look <= first + input.size(); cursor += look) {
            if (stop.stop_requested()) throw Error("Matrix MFSK projection interrupted.");
            project(input.subspan(cursor - first, look), stop);
        }
        return next_ - old;
    }

    Result score(const MfskCode& code, std::uint64_t start, float ppm) const {
        const auto scale = 1. / (1. + ppm * 1.e-6);
        std::array<Spectrum, symbols> sums{};
        double variance = 0.;
        // Undo each fresh permutation. The label equations are shared
        // across copies, so only 32 small vectors enter the word search.
        for (const auto& tone : code.tones) {
            const auto& row = evidence(start, scale, tone.offset);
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
        return {unsigned(best - scores.begin()), float(*best / std::sqrt(variance))};
    }

    std::vector<DetectorRow> detector(const Profile& p, const MfskCode& code, unsigned word,
                                      std::uint64_t start, float ppm) const {
        std::vector<DetectorRow> result(code.tones.size());
        for (std::size_t slot = 0; slot < result.size(); ++slot) {
            const auto& tone = code.tones[slot];
            auto& output = result[slot];
            const auto& row = evidence(start, 1. / (1. + ppm * 1.e-6), tone.offset);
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
