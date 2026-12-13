#pragma once

#include "datapump/types.hpp"
#include "scoring.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::matrix::detail {

struct CarrierRestartCandidate {
    unsigned split, word;
    int before_shift, after_shift;
    float power;
};

namespace carrier_restart_detail {

constexpr unsigned word_tile = 32;
constexpr auto no_power = -std::numeric_limits<double>::infinity();

struct FragmentChoices {
    std::array<double, 2> power{no_power, no_power};
    std::array<int, 2> shift{};

    void consider(double sum, int center) {
        // Centers arrive in increasing order. Keep the earlier one on a tie.
        if (sum > power[0]) {
            power = {sum, power[0]};
            shift = {center, shift[0]};
        } else if (sum > power[1]) {
            power[1] = sum;
            shift[1] = center;
        }
    }
};

} // namespace carrier_restart_detail

// Per search call, excluding the borrowed power and map rows. The work and
// scratch grow linearly with the number of tones, not quadratically with the
// number of centers.
constexpr std::size_t carrier_restart_scratch_bytes(unsigned tones) {
    using namespace carrier_restart_detail;
    if (tones < 2) return 0;
    return std::size_t(tones - 1) * (2 * word_tile * sizeof(FragmentChoices) +
        sizeof(double) + sizeof(CarrierRestartCandidate)) + 2 * word_tile * sizeof(double);
}

// The rows and keyed tone positions have the same layouts as ScoreBatch for
// one aperture and address. For each word and split, summing the independent
// best prefix and suffix is exact for raw power; the next-best center on each
// side handles the case where both maxima choose the same center. Nominate one
// distinct-center pair per split. The caller checks its fixed-pair contrast.
inline std::vector<CarrierRestartCandidate> nominate_carrier_restarts(
        std::span<const float> power, std::span<const std::uint32_t> positions,
        unsigned tones, int first_shift, int last_shift, float minimum_sum, std::stop_token stop) {
    using namespace carrier_restart_detail;
    if (tones < 2 || first_shift >= last_shift) return {};
    if (first_shift < -int(projection_bins / 2) || last_shift > int(projection_bins / 2) ||
        last_shift - first_shift >= int(projection_bins) ||
        power.size() % projection_bins || power.size() / projection_bins != tones ||
        positions.size() % words || positions.size() / words != tones || std::isnan(minimum_sum))
        throw Error("Matrix carrier restart search exceeds its admitted batch.");
    if (minimum_sum == std::numeric_limits<float>::infinity()) return {};

    const auto splits = tones - 1;
    std::vector<CarrierRestartCandidate> result(splits);
    std::vector<double> best(splits, no_power);
    std::vector<FragmentChoices> before(std::size_t(splits) * word_tile);
    std::vector<FragmentChoices> after(before.size());
    static_assert(words % word_tile == 0);
    for (unsigned first_word = 0; first_word < words; first_word += word_tile) {
        std::ranges::fill(before, FragmentChoices{});
        std::ranges::fill(after, FragmentChoices{});
        for (int shift = first_shift; shift <= last_shift; ++shift) {
            if (stop.stop_requested()) throw Error("Matrix carrier restart search was cancelled.");
            std::array<double, word_tile> prefix{}, suffix{};
            const auto accumulate = [&](unsigned tone, unsigned split, auto& sums, auto& choices) {
                const auto row = power.subspan(std::size_t(tone) * projection_bins);
                const auto map = positions.subspan(std::size_t(tone) * words + first_word);
                const auto base = unsigned(2 * first_bin + shift);
                auto* output = choices.data() + std::size_t(split) * word_tile;
                for (unsigned word = 0; word < word_tile; ++word) {
                    sums[word] += row[(base + 2 * map[word]) & (projection_bins - 1)];
                    output[word].consider(sums[word], shift);
                }
            };
            for (unsigned index = 0; index < splits; ++index) {
                accumulate(index, index, prefix, before);
                accumulate(tones - 1 - index, splits - 1 - index, suffix, after);
            }
        }

        for (unsigned split = 0; split < splits; ++split) {
            const auto offset = std::size_t(split) * word_tile;
            for (unsigned word = 0; word < word_tile; ++word) {
                const auto& left = before[offset + word];
                const auto& right = after[offset + word];
                unsigned l = 0, r = 0;
                if (left.shift[0] == right.shift[0]) {
                    const auto move_left = left.power[1] + right.power[0];
                    const auto move_right = left.power[0] + right.power[1];
                    l = move_left > move_right || (move_left == move_right && left.shift[1] < left.shift[0]);
                    r = 1 - l;
                }
                const auto sum = left.power[l] + right.power[r];
                // Tiles and words are ascending, so a tie keeps the lower word.
                if (sum > best[split]) {
                    best[split] = sum;
                    result[split] = {split + 1, first_word + word, left.shift[l], right.shift[r], float(sum)};
                }
            }
        }
    }

    // Leave room for upward rounding in the final ascending FP32 sum of
    // nonnegative powers. Final admission uses that scorer, not this gate.
    if (std::ranges::any_of(best, [](double sum) { return !std::isfinite(sum); }))
        throw Error("Matrix carrier restart power is not finite.");
    const auto guard = double(tones) * std::numeric_limits<float>::epsilon() * std::abs(double(minimum_sum));
    std::erase_if(result, [&](const auto& candidate) {
        return best[candidate.split - 1] < double(minimum_sum) - guard;
    });
    return result;
}

} // namespace datapump::matrix::detail
