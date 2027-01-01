#pragma once

#include "datapump/types.hpp"
#include "../dsp_cancelled.hpp"
#include "scoring.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <stop_token>
#include <vector>

#if (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
#include <immintrin.h>
#define DATAPUMP_MATRIX_RESTART_AVX2 1
#endif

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

#if defined(DATAPUMP_MATRIX_RESTART_AVX2)
// In a broad search a word has contiguous power bins across carrier centers.
// Accumulate these in parallel, retaining the exact scalar tone order. Only
// centers above the current runner-up can change the two choices. Visiting
// those mask bits from low to high preserves the earlier center on ties.
__attribute__((target("avx2")))
inline void collect_centers(std::span<const float> power, std::span<const std::uint32_t> positions,
                            unsigned tones, unsigned word, int first, int last, bool reverse,
                            FragmentChoices* choices) {
    constexpr int tile = 128;
    for (int base = first; base <= last; base += tile) {
        alignas(32) double sums[tile]{};
        const int count = std::min(tile, last + 1 - base);
        for (unsigned step = 0; step < tones - 1; ++step) {
            const auto tone = reverse ? tones - 1 - step : step;
            auto& best = choices[reverse ? tone - 1 : tone];
            const auto* row = power.data() + std::size_t(tone) * projection_bins;
            const unsigned bin = unsigned(2 * first_bin + base) + 2 * positions[std::size_t(tone) * words + word];
            for (int offset = 0; offset < count; offset += 8) {
                const auto index = (bin + unsigned(offset)) & (projection_bins - 1);
                const auto* values = row + index;
                float wrapped[8];
                if (index + 8 > projection_bins) [[unlikely]] {
                    for (unsigned lane = 0; lane < 8; ++lane)
                        wrapped[lane] = row[(index + lane) & (projection_bins - 1)];
                    values = wrapped;
                }
                auto* totals = sums + offset;
                const auto low = _mm256_add_pd(_mm256_load_pd(totals), _mm256_cvtps_pd(_mm_loadu_ps(values)));
                const auto high = _mm256_add_pd(_mm256_load_pd(totals + 4), _mm256_cvtps_pd(_mm_loadu_ps(values + 4)));
                _mm256_store_pd(totals, low);
                _mm256_store_pd(totals + 4, high);
                const auto second = _mm256_set1_pd(best.power[1]);
                unsigned eligible = _mm256_movemask_pd(_mm256_cmp_pd(low, second, _CMP_GT_OQ)) |
                    (_mm256_movemask_pd(_mm256_cmp_pd(high, second, _CMP_GT_OQ)) << 4);
                while (eligible) {
                    const auto lane = std::countr_zero(eligible);
                    if (offset + lane >= count) break;
                    best.consider(totals[lane], base + offset + lane);
                    eligible &= eligible - 1;
                }
            }
        }
    }
}
#endif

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
    unsigned tile_words = word_tile;
#if defined(DATAPUMP_MATRIX_RESTART_AVX2)
    // One word's two choice rows and the center tile fit within the existing
    // word-tiled scratch allowance, including the smallest admitted split.
    if (last_shift - first_shift >= 32 && __builtin_cpu_supports("avx2")) tile_words = 1;
#endif
    std::vector<FragmentChoices> before(std::size_t(splits) * tile_words);
    std::vector<FragmentChoices> after(before.size());
    static_assert(words % word_tile == 0);
    for (unsigned first_word = 0; first_word < words; first_word += tile_words) {
        std::ranges::fill(before, FragmentChoices{});
        std::ranges::fill(after, FragmentChoices{});
#if defined(DATAPUMP_MATRIX_RESTART_AVX2)
        if (tile_words == 1) {
            if (stop.stop_requested()) throw DspCancelled("Matrix carrier restart search was cancelled.");
            collect_centers(power, positions, tones, first_word, first_shift, last_shift, false, before.data());
            collect_centers(power, positions, tones, first_word, first_shift, last_shift, true, after.data());
        } else
#endif
        for (int shift = first_shift; shift <= last_shift; ++shift) {
            if (stop.stop_requested()) throw DspCancelled("Matrix carrier restart search was cancelled.");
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
            const auto offset = std::size_t(split) * tile_words;
            for (unsigned word = 0; word < tile_words; ++word) {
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
