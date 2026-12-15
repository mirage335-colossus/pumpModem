#include "coherent.hpp"

#include "lanes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

#if (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
#include <immintrin.h>
#define DATAPUMP_MATRIX_COHERENT_AVX2 1
#endif

namespace datapump::matrix::detail {
namespace {

constexpr unsigned maximum_tones = 2048;
constexpr unsigned minimum_word_tile = 64;
constexpr unsigned maximum_word_tile = 256;
constexpr unsigned maximum_rungs = 12;
constexpr float projection_cap = 8.f;

struct WindowScores {
    std::array<double, words> power{};
};

Sample rotate_quarter(Sample value, unsigned quarter_turns) {
    switch (quarter_turns & 3U) {
    case 0: return value;
    case 1: return {value.imag(), -value.real()};
    case 2: return {-value.real(), -value.imag()};
    default: return {-value.imag(), value.real()};
    }
}

#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
__attribute__((target("avx2")))
void precondition_row_avx2(const Sample* row, const Tone& tone, unsigned first_word,
                           int base, unsigned correction, unsigned tile_size,
                           Sample residual_phase, const Sample* arrival_phase,
                           const float* clip_gains, Sample* output) {
    const auto* components = reinterpret_cast<const float*>(row);
    const auto* gain_row = clip_gains;
    const auto offset = _mm256_set1_epi32(base);
    const auto wrap = _mm256_set1_epi32(projection_bins - 1);
    const auto two = _mm256_set1_epi32(2);
    const auto one = _mm256_set1_epi32(1);
    const auto cap = _mm256_set1_ps(projection_cap);
    const auto unit = _mm256_set1_ps(1.f);
    const auto sign = _mm256_set1_epi32(static_cast<int>(0x80000000U));
    const bool has_residual = residual_phase != Sample{1, 0};
    const bool has_arrival = arrival_phase != nullptr;
    const auto residual_real = _mm256_set1_ps(residual_phase.real());
    const auto residual_imag = _mm256_set1_ps(residual_phase.imag());
    const auto* arrival_components = reinterpret_cast<const float*>(arrival_phase);
    for (unsigned word = 0; word < tile_size; word += 8) {
        const auto positions16 = _mm_loadu_si128(
            reinterpret_cast<const __m128i*>(tone.position.data() + first_word + word));
        const auto positions = _mm256_cvtepu16_epi32(positions16);
        const auto bins = _mm256_and_si256(_mm256_add_epi32(_mm256_mullo_epi32(positions, two), offset), wrap);
        const auto real_index = _mm256_slli_epi32(bins, 1);
        const auto imag_index = _mm256_or_si256(real_index, one);
        auto real = _mm256_i32gather_ps(components, real_index, sizeof(float));
        auto imag = _mm256_i32gather_ps(components, imag_index, sizeof(float));

        if (correction & 1U) {
            const auto original_real = real;
            real = imag;
            imag = _mm256_xor_ps(original_real, _mm256_castsi256_ps(sign));
        }
        if (correction & 2U) {
            real = _mm256_xor_ps(real, _mm256_castsi256_ps(sign));
            imag = _mm256_xor_ps(imag, _mm256_castsi256_ps(sign));
        }

        if (has_residual) {
            const auto next_real = _mm256_sub_ps(_mm256_mul_ps(real, residual_real),
                                                  _mm256_mul_ps(imag, residual_imag));
            const auto next_imag = _mm256_add_ps(_mm256_mul_ps(real, residual_imag),
                                                  _mm256_mul_ps(imag, residual_real));
            real = next_real;
            imag = next_imag;
        }
        if (has_arrival) {
            const auto arrival_index = _mm256_slli_epi32(positions, 1);
            const auto arrival_real = _mm256_i32gather_ps(arrival_components, arrival_index, sizeof(float));
            const auto arrival_imag = _mm256_i32gather_ps(arrival_components,
                                                           _mm256_or_si256(arrival_index, one),
                                                           sizeof(float));
            const auto next_real = _mm256_sub_ps(_mm256_mul_ps(real, arrival_real),
                                                  _mm256_mul_ps(imag, arrival_imag));
            const auto next_imag = _mm256_add_ps(_mm256_mul_ps(real, arrival_imag),
                                                  _mm256_mul_ps(imag, arrival_real));
            real = next_real;
            imag = next_imag;
        }

        __m256 gain;
        if (gain_row) {
            gain = _mm256_i32gather_ps(gain_row, bins, sizeof(float));
        } else {
            const auto power = _mm256_add_ps(_mm256_mul_ps(real, real), _mm256_mul_ps(imag, imag));
            const auto limited = _mm256_blendv_ps(power, cap, _mm256_cmp_ps(power, cap, _CMP_LE_OQ));
            gain = _mm256_blendv_ps(_mm256_sqrt_ps(_mm256_div_ps(cap, limited)), unit,
                                    _mm256_cmp_ps(power, cap, _CMP_LE_OQ));
        }
        real = _mm256_mul_ps(real, gain);
        imag = _mm256_mul_ps(imag, gain);
        const auto low = _mm256_unpacklo_ps(real, imag);
        const auto high = _mm256_unpackhi_ps(real, imag);
        const auto first = _mm256_permute2f128_ps(low, high, 0x20);
        const auto second = _mm256_permute2f128_ps(low, high, 0x31);
        auto* destination = reinterpret_cast<float*>(output + word);
        _mm256_storeu_ps(destination, first);
        _mm256_storeu_ps(destination + 8, second);
    }
}

__attribute__((target("avx2")))
void precondition_gather_avx2(const float* source_real, const float* source_imag,
                              const float* source_gain, const Tone& tone,
                              unsigned first_word, unsigned tile_size,
                              Sample residual_phase, const Sample* arrival_phase,
                              Sample* output) {
    const auto* arrival_components = reinterpret_cast<const float*>(arrival_phase);
    const auto one = _mm256_set1_epi32(1);
    const bool has_residual = residual_phase != Sample{1, 0};
    const bool has_arrival = arrival_phase != nullptr;
    const auto residual_real = _mm256_set1_ps(residual_phase.real());
    const auto residual_imag = _mm256_set1_ps(residual_phase.imag());
    for (unsigned word = 0; word < tile_size; word += 8) {
        auto real = _mm256_loadu_ps(source_real + word);
        auto imag = _mm256_loadu_ps(source_imag + word);
        if (has_residual) {
            const auto next_real = _mm256_sub_ps(_mm256_mul_ps(real, residual_real),
                                                  _mm256_mul_ps(imag, residual_imag));
            const auto next_imag = _mm256_add_ps(_mm256_mul_ps(real, residual_imag),
                                                  _mm256_mul_ps(imag, residual_real));
            real = next_real;
            imag = next_imag;
        }
        if (has_arrival) {
            const auto positions16 = _mm_loadu_si128(
                reinterpret_cast<const __m128i*>(tone.position.data() + first_word + word));
            const auto positions = _mm256_cvtepu16_epi32(positions16);
            const auto arrival_index = _mm256_slli_epi32(positions, 1);
            const auto arrival_real = _mm256_i32gather_ps(arrival_components, arrival_index, sizeof(float));
            const auto arrival_imag = _mm256_i32gather_ps(arrival_components,
                                                           _mm256_or_si256(arrival_index, one),
                                                           sizeof(float));
            const auto next_real = _mm256_sub_ps(_mm256_mul_ps(real, arrival_real),
                                                  _mm256_mul_ps(imag, arrival_imag));
            const auto next_imag = _mm256_add_ps(_mm256_mul_ps(real, arrival_imag),
                                                  _mm256_mul_ps(imag, arrival_real));
            real = next_real;
            imag = next_imag;
        }
        const auto gain = _mm256_loadu_ps(source_gain + word);
        real = _mm256_mul_ps(real, gain);
        imag = _mm256_mul_ps(imag, gain);
        const auto low = _mm256_unpacklo_ps(real, imag);
        const auto high = _mm256_unpackhi_ps(real, imag);
        const auto first = _mm256_permute2f128_ps(low, high, 0x20);
        const auto second = _mm256_permute2f128_ps(low, high, 0x31);
        auto* destination = reinterpret_cast<float*>(output + word);
        _mm256_storeu_ps(destination, first);
        _mm256_storeu_ps(destination + 8, second);
    }
}

bool cpu_has_avx2() {
    static const bool supported = [] {
        __builtin_cpu_init();
        return __builtin_cpu_supports("avx2");
    }();
    return supported;
}

__attribute__((target("avx2"), always_inline))
inline __m256 clip_coherent_components(__m256 values) {
    const auto cap = _mm256_set1_ps(projection_cap);
    const auto unit = _mm256_set1_ps(1.f);
    const auto square = _mm256_mul_ps(values, values);
    const auto power = _mm256_add_ps(square, _mm256_permute_ps(square, 0xb1));
    const auto exceeds = _mm256_cmp_ps(power, cap, _CMP_GT_OQ);
    if (!_mm256_movemask_ps(exceeds)) return _mm256_mul_ps(values, unit);
    const auto limited = _mm256_blendv_ps(cap, power, exceeds);
    return _mm256_mul_ps(values, _mm256_sqrt_ps(_mm256_div_ps(cap, limited)));
}

__attribute__((target("avx2")))
void clip_coherent_row_avx2(std::span<const Sample> spectrum, float* real, float* imag) {
    const auto deinterleave = _mm256_setr_epi32(0, 2, 4, 6, 1, 3, 5, 7);
    const auto* input = reinterpret_cast<const float*>(spectrum.data());
    for (unsigned bin = 0; bin < projection_bins; bin += 8) {
        const auto lo = _mm256_permutevar8x32_ps(clip_coherent_components(_mm256_loadu_ps(input + 2 * bin)),
                                                deinterleave);
        const auto hi = _mm256_permutevar8x32_ps(clip_coherent_components(_mm256_loadu_ps(input + 2 * bin + 8)),
                                                deinterleave);
        const auto index = (bin + projection_bins / 2) & (projection_bins - 1);
        _mm256_storeu_ps(real + index, _mm256_permute2f128_ps(lo, hi, 0x20));
        _mm256_storeu_ps(imag + index, _mm256_permute2f128_ps(lo, hi, 0x31));
    }
}

__attribute__((target("avx2")))
inline void add_group_power_avx2(__m256 sum, __m256d weights, double* power) {
    const auto real = _mm256_permutevar8x32_ps(sum, _mm256_setr_epi32(0, 2, 4, 6, 0, 2, 4, 6));
    const auto imag = _mm256_permutevar8x32_ps(sum, _mm256_setr_epi32(1, 3, 5, 7, 1, 3, 5, 7));
    const auto norm = _mm256_add_ps(_mm256_mul_ps(real, real), _mm256_mul_ps(imag, imag));
    const auto increment = _mm256_mul_pd(_mm256_cvtps_pd(_mm256_castps256_ps128(norm)), weights);
    _mm256_storeu_pd(power, _mm256_add_pd(_mm256_loadu_pd(power), increment));
}

// Reduce four independent complex-word lanes at once. The dyadic tree still
// visits groups and rungs in the caller's original order; only the word axis
// is vectorized. Each word receives the same ordered double accumulation of
// exposure-weighted powers as the scalar fallback.
__attribute__((target("avx2")))
void reduce_dyadic_group_avx2(const Sample* left, const Sample* right, Sample* output,
                              double* power, unsigned word_tile, bool paired, double weight) {
    const auto weights = _mm256_set1_pd(weight);
    for (unsigned word = 0; word < word_tile; word += 4) {
        const auto* left_components = reinterpret_cast<const float*>(left + word);
        auto sum = _mm256_loadu_ps(left_components);
        if (paired) {
            const auto* right_components = reinterpret_cast<const float*>(right + word);
            sum = _mm256_add_ps(sum, _mm256_loadu_ps(right_components));
        }
        if (output) _mm256_storeu_ps(reinterpret_cast<float*>(output + word), sum);
        add_group_power_avx2(sum, weights, power + word);
    }
}

// Sum one hopped RF run for four words at once. Preserve the scalar path's
// slot order, including its initial addition to zero, then accumulate each
// exposure's weighted power in the existing double slot.
__attribute__((target("avx2")))
void reduce_hopped_exposure_avx2(const Sample* first, unsigned word_tile, unsigned exposure,
                                 double* power, double weight) {
    const auto zero = _mm256_setzero_ps();
    const auto weights = _mm256_set1_pd(weight);
    for (unsigned word = 0; word < word_tile; word += 4) {
        auto sum = zero;
        for (unsigned slot = 0; slot < exposure; ++slot) {
            const auto* components = reinterpret_cast<const float*>(first +
                std::size_t(slot) * word_tile + word);
            sum = _mm256_add_ps(sum, _mm256_loadu_ps(components));
        }
        add_group_power_avx2(sum, weights, power + word);
    }
}
#endif

// Selects the reported rung from each rung's word-power statistics. Both the
// per-hypothesis and the shift-batched scorer supply the same statistics.
struct RungSelection {
    RungSelection() = default;
    explicit RungSelection(float error_norm) : matrix_error_norm(error_norm) {}

    void consider(double raw_maximum, unsigned word, double mean, double deviation,
                  unsigned groups, unsigned reported_window) {
        if (matrix_error_norm > 0 && groups != 0) {
            // Keep this metadata independent of the score winner: a zero-
            // variance rung still contributes a valid upper support bound.
            const double raw_max = std::max(0.0, raw_maximum);
            const double rho = matrix_error_norm;
            const double root = std::nextafter(std::sqrt(std::nextafter(raw_max,
                std::numeric_limits<double>::infinity())), std::numeric_limits<double>::infinity());
            const double amplitude_ceiling = std::nextafter(root + rho,
                std::numeric_limits<double>::infinity());
            const double power_ceiling = std::nextafter(amplitude_ceiling * amplitude_ceiling,
                std::numeric_limits<double>::infinity());
            const double normalized_support = std::nextafter(
                (power_ceiling - double(groups)) / std::sqrt(double(groups)),
                std::numeric_limits<double>::infinity());
            const double rung_support = std::nextafter(2.25 * normalized_support,
                std::numeric_limits<double>::infinity());
            support_upper = std::max(support_upper, rung_support);

            const double perturbation = std::nextafter(
                2.0 * rho * root + rho * rho,
                std::numeric_limits<double>::infinity());
            const double scale = std::max({1.0, raw_max, perturbation, deviation});
            const double arithmetic_slack = std::nextafter(
                64.0 * std::numeric_limits<float>::epsilon() * scale,
                std::numeric_limits<double>::infinity());
            // A separated maximum and mean also prove nonconstant exact
            // word power, including when the standard deviation is small.
            if (deviation > std::nextafter(perturbation + arithmetic_slack,
                    std::numeric_limits<double>::infinity()) ||
                raw_max - mean > std::nextafter(2.0 * perturbation + arithmetic_slack,
                    std::numeric_limits<double>::infinity()))
                matrix_scored = true;
        }
        if (!(deviation > 0)) return;
        const auto standardized = (raw_maximum - mean) / deviation;
        // For Gaussian noise the exposure-normalized expectation is one per
        // window. Guard against a large z score drawn from nearly zero or
        // sparse contaminated evidence. This guard needs full-search calibration.
        const auto support = (raw_maximum - groups) / std::sqrt(double(groups));
        const auto score = std::min(standardized, 2.25 * support);
        if (score > best_standardized) {
            best_standardized = score;
            best = {float(score), word, reported_window};
        }
    }

    CoherentMaximum finish() {
        if (matrix_error_norm > 0) {
            const auto upper = static_cast<float>(support_upper);
            best.matrix_support_upper = std::isfinite(upper) && double(upper) < support_upper
                ? std::nextafter(upper, std::numeric_limits<float>::infinity()) : upper;
            best.matrix_scored = matrix_scored;
        }
        return best;
    }

    float matrix_error_norm = 0;
    CoherentMaximum best;
    bool matrix_scored = false;
    double support_upper = -std::numeric_limits<double>::infinity();
    double best_standardized = -std::numeric_limits<double>::infinity();
};

// Adjacent carrier shifts of one start and address read neighbouring bins of
// the same rows, so one pass over the keyed positions fills a lane per shift
// with no gather. Each lane repeats score_coherent's operations in its order:
// the clipped projection, the quarter-turn correction, the dyadic sums and
// the exposure-weighted double accumulation.
struct ShiftPass {
    const float* row_real;
    const float* row_imag;
    std::size_t row_step;
    std::span<const Tone> tones;
    unsigned cells;
    int first_shift;
    unsigned rung_count;
    unsigned tile;
    float* sums_real;
    float* sums_imag;
    double* power;
};

template <unsigned Lanes>
DATAPUMP_MATRIX_LANE_INLINE void score_coherent_shifts_body(const ShiftPass& pass) {
    const auto count = unsigned(pass.tones.size());
    // Sign of each lane for the four quarter turns; odd slots of an odd
    // cell count add a half turn on odd carrier shifts.
    float sign_real[8][Lanes], sign_imag[8][Lanes];
    for (unsigned quarter = 0; quarter < 4; ++quarter)
        for (unsigned flip = 0; flip < 2; ++flip)
            for (unsigned lane = 0; lane < Lanes; ++lane) {
                const bool half_turn = flip && (pass.cells & unsigned(pass.first_shift + int(lane)) & 1u);
                const float turn = half_turn ? -1.f : 1.f;
                sign_real[quarter + 4 * flip][lane] = (quarter == 2 || quarter == 3 ? -1.f : 1.f) * turn;
                sign_imag[quarter + 4 * flip][lane] = (quarter == 1 || quarter == 2 ? -1.f : 1.f) * turn;
            }
    const int base = 2 * first_bin + pass.first_shift + int(projection_bins / 2);
    const std::size_t rung_extent = std::size_t(words) * Lanes;
    const std::size_t extent = std::size_t(pass.tile) * Lanes;
    const unsigned pairs = (count + 1) / 2;
    for (unsigned first_word = 0; first_word < words; first_word += pass.tile) {
        auto* first_power = pass.power + std::size_t(first_word) * Lanes;
        // Keep one unfinished group per rung. A pair that completes several
        // rungs starts in the highest one and consumes the lower left children.
        // Each rung still adds its window powers in ascending tone order.
        for (unsigned group = 0; group < pairs; ++group) {
            const unsigned slot = 2 * group;
            const bool paired = slot + 1 < count;
            const auto right_slot = paired ? slot + 1 : slot;
            const auto& left = pass.tones[slot];
            const auto& right = pass.tones[right_slot];
            // A quarter turn exchanges the components; its signs follow.
            const unsigned left_turn = left.phase_quarters & 3u;
            const unsigned right_turn = (right.phase_quarters & 3u) + 4u;
            const bool left_swap = left_turn & 1u, right_swap = right_turn & 1u;
            const auto* left_rows_real = (left_swap ? pass.row_imag : pass.row_real) + slot * pass.row_step;
            const auto* left_rows_imag = (left_swap ? pass.row_real : pass.row_imag) + slot * pass.row_step;
            const auto* right_rows_real = (right_swap ? pass.row_imag : pass.row_real) + right_slot * pass.row_step;
            const auto* right_rows_imag = (right_swap ? pass.row_real : pass.row_imag) + right_slot * pass.row_step;
            const auto* left_positions = left.position.data() + first_word;
            const auto* right_positions = right.position.data() + first_word;
            const auto carry = pass.rung_count == 1 ? 0u : unsigned(std::countr_zero(group + 1));
            auto* out_real = pass.sums_real + carry * extent;
            auto* out_imag = pass.sums_imag + carry * extent;
            for (unsigned word = 0; word < pass.tile; ++word) {
                float wrapped[4][Lanes];
                const auto locate = [&](unsigned position, const float* real_rows, const float* imag_rows,
                                        float* spare_real, float* spare_imag,
                                        const float*& real, const float*& imag) {
                    const auto bin = unsigned(base + 2 * int(position)) & (projection_bins - 1);
                    if (bin + Lanes <= projection_bins) {
                        real = real_rows + bin;
                        imag = imag_rows + bin;
                        return;
                    }
                    for (unsigned lane = 0; lane < Lanes; ++lane) {
                        spare_real[lane] = real_rows[(bin + lane) & (projection_bins - 1)];
                        spare_imag[lane] = imag_rows[(bin + lane) & (projection_bins - 1)];
                    }
                    real = spare_real;
                    imag = spare_imag;
                };
                const float *a_real, *a_imag;
                locate(left_positions[word], left_rows_real, left_rows_imag, wrapped[0], wrapped[1], a_real, a_imag);
                auto* target_real = out_real + std::size_t(word) * Lanes;
                auto* target_imag = out_imag + std::size_t(word) * Lanes;
                auto* target_power = first_power + std::size_t(word) * Lanes;
                if (paired) {
                    const float *b_real, *b_imag;
                    locate(right_positions[word], right_rows_real, right_rows_imag, wrapped[2], wrapped[3],
                           b_real, b_imag);
                    lanes::fold_pair<Lanes>(a_real, a_imag, b_real, b_imag, sign_real[left_turn],
                        sign_imag[left_turn], sign_real[right_turn], sign_imag[right_turn],
                        target_real, target_imag, target_power);
                } else {
                    lanes::fold_single<Lanes>(a_real, a_imag, sign_real[left_turn], sign_imag[left_turn],
                                              target_real, target_imag, target_power);
                }
            }
            for (unsigned rung = 1; rung <= carry; ++rung) {
                const auto left_offset = (rung - 1) * extent;
                const auto exposure = (2u << rung) - unsigned(!paired);
                lanes::fold_children<Lanes == 4 ? 4 : 8>(out_real, out_imag,
                    pass.sums_real + left_offset, pass.sums_imag + left_offset,
                    out_real, out_imag, first_power + rung * rung_extent, extent, 1. / exposure, true);
            }
        }
        // For a short final window, the pending group at each larger rung is
        // its left child. Fold in that order to preserve the tree's rounding.
        const auto tail_rung = unsigned(std::countr_zero(pairs));
        for (unsigned rung = tail_rung + 1; rung < pass.rung_count; ++rung) {
            const auto window = 2u << rung;
            const auto exposure = count % window;
            const bool has_left = exposure > window / 2;
            const auto left_offset = (has_left ? rung - 1 : tail_rung) * extent;
            auto* tail_real = pass.sums_real + tail_rung * extent;
            auto* tail_imag = pass.sums_imag + tail_rung * extent;
            lanes::fold_children<Lanes == 4 ? 4 : 8>(tail_real, tail_imag,
                pass.sums_real + left_offset, pass.sums_imag + left_offset,
                tail_real, tail_imag, first_power + rung * rung_extent, extent, 1. / exposure, has_left);
        }
    }
}

template <bool>
DATAPUMP_MATRIX_LANE_INLINE void score_coherent_shifts_lanes(const ShiftPass& pass, unsigned lanes) {
    switch (lanes) {
    case 4: score_coherent_shifts_body<4>(pass); break;
    case 8: score_coherent_shifts_body<8>(pass); break;
    case 16: score_coherent_shifts_body<16>(pass); break;
    case 24: score_coherent_shifts_body<24>(pass); break;
    default: score_coherent_shifts_body<32>(pass); break;
    }
}

template <bool>
DATAPUMP_MATRIX_LANE_INLINE void rung_statistics_lanes(const double* power, unsigned lanes, double* maximum,
        std::uint32_t* word_of, double* mean, double* deviation) {
    switch (lanes) {
    case 4: lanes::power_moments<4>(power, maximum, word_of, mean, deviation); break;
    case 8: lanes::power_moments<8>(power, maximum, word_of, mean, deviation); break;
    case 16: lanes::power_moments<16>(power, maximum, word_of, mean, deviation); break;
    case 24: lanes::power_moments<24>(power, maximum, word_of, mean, deviation); break;
    default: lanes::power_moments<32>(power, maximum, word_of, mean, deviation); break;
    }
}

#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
__attribute__((target("avx2")))
void score_coherent_shifts_avx2(const ShiftPass& pass, unsigned lanes) {
    score_coherent_shifts_lanes<true>(pass, lanes);
}
__attribute__((target("avx2")))
void rung_statistics_avx2(const double* power, unsigned lanes, double* maximum,
                          std::uint32_t* word_of, double* mean, double* deviation) {
    rung_statistics_lanes<true>(power, lanes, maximum, word_of, mean, deviation);
}
#endif

void score_coherent_shifts_portable(const ShiftPass& pass, unsigned lanes) {
    score_coherent_shifts_lanes<false>(pass, lanes);
}
void rung_statistics_portable(const double* power, unsigned lanes, double* maximum,
                              std::uint32_t* word_of, double* mean, double* deviation) {
    rung_statistics_lanes<false>(power, lanes, maximum, word_of, mean, deviation);
}

} // namespace

bool shared_rf_groups(std::span<const Tone> tones, unsigned tones_per_hop) {
    if (!tones_per_hop) return false;
    for (std::size_t i = tones_per_hop; i < tones.size(); i += tones_per_hop)
        if (tones[i].phase_group_offset) return true;
    return false;
}

Sample phase_rotation(const Tone& tone, unsigned local_slot, std::size_t tone_samples,
                      int shift, double residual_hz) {
    // Each coarse shift is one cycle per 1024 IQ samples. Reduce it
    // exactly before adding the residual on the receiver's 3.2 kHz grid.
    const auto coarse = (unsigned(shift) * tone.phase_group_offset) % projection_bins;
    const double elapsed = (tone.phase_group_offset + double(local_slot) * tone_samples) / sample_rate;
    const double cycles = double(coarse) / projection_bins + residual_hz * elapsed;
    return static_cast<Sample>(std::polar(1., -2 * std::numbers::pi * cycles));
}

CoherentGather gather_coherent(std::span<const Sample> spectra, const Hypothesis& hypothesis,
                               std::span<const Tone> tones, std::size_t tone_samples,
                               unsigned tones_per_hop, std::span<const float> clip_gains) {
    const auto count = unsigned(tones.size());
    const auto available_rows = spectra.size() / projection_bins;
    if (tones.size() < 2 || tones.size() > coherent_gather_tone_limit || !hypothesis.row_stride ||
        tone_samples % cell_samples || hypothesis.first_row >= available_rows ||
        count - 1 > (available_rows - 1 - hypothesis.first_row) / hypothesis.row_stride ||
        tones_per_hop > count || clip_gains.size() != spectra.size())
        throw std::invalid_argument("Matrix coherent gather exceeds its bounded geometry.");

    CoherentGather gathered;
    const auto extent = std::size_t(count) * words;
    gathered.real.resize(extent);
    gathered.imag.resize(extent);
    gathered.gains.resize(extent);
    const unsigned cells = unsigned(tone_samples / cell_samples);
    const unsigned carrier_flip = cells & unsigned(hypothesis.shift) & 1;
    const int base = 2 * first_bin + hypothesis.shift;
    for (unsigned slot = 0; slot < count; ++slot) {
        const auto& tone = tones[slot];
        const auto row_index = hypothesis.first_row + std::size_t(slot) * hypothesis.row_stride;
        const auto* row = spectra.data() + row_index * projection_bins;
        const unsigned local_slot = tones_per_hop ? slot % tones_per_hop : slot;
        const auto correction = (tone.phase_quarters + ((local_slot & carrier_flip) << 1)) & 3;
        for (unsigned word = 0; word < words; ++word) {
            const auto bin = unsigned(base + 2 * tone.position[word]) & (projection_bins - 1);
            const auto projection = row[bin];
            const auto corrected = rotate_quarter(projection, correction);
            const auto index = std::size_t(slot) * words + word;
            gathered.real[index] = corrected.real();
            gathered.imag[index] = corrected.imag();
            gathered.gains[index] = clip_gains[row_index * projection_bins + bin];
        }
    }
    return gathered;
}

CoherentMaximum score_coherent(std::span<const Sample> spectra, const Hypothesis& hypothesis,
                               std::span<const Tone> tones, std::size_t tone_samples,
                               PhaseTrial phase_trial, std::span<const float> clip_gains,
                               std::span<const Sample> shared_arrival_phases,
                               const CoherentGather* gathered,
                               float matrix_error_norm) {
    const auto count = unsigned(tones.size());
    const auto available_rows = spectra.size() / projection_bins;
    if (tones.size() < 2 || tones.size() > maximum_tones || !hypothesis.row_stride ||
        tone_samples % cell_samples || hypothesis.first_row >= available_rows ||
        count - 1 > (available_rows - 1 - hypothesis.first_row) / hypothesis.row_stride)
        throw std::invalid_argument("Matrix coherent scoring exceeds its bounded geometry.");
    if (!std::isfinite(phase_trial.residual_hz) ||
        !std::isfinite(phase_trial.arrival_samples) ||
        phase_trial.tones_per_hop > count ||
        (!clip_gains.empty() && clip_gains.size() != spectra.size()) ||
        (!shared_arrival_phases.empty() && shared_arrival_phases.size() != grid_positions) ||
        !std::isfinite(matrix_error_norm) || matrix_error_norm < 0 ||
        (gathered && (gathered->real.size() != std::size_t(count) * words ||
                      gathered->imag.size() != std::size_t(count) * words ||
                      gathered->gains.size() != std::size_t(count) * words)))
        throw std::invalid_argument("Matrix coherent phase trial exceeds its configured bounds.");

    const bool hopping = phase_trial.tones_per_hop != 0;
    const unsigned hop_tones = hopping ? phase_trial.tones_per_hop : count;
    const bool shared_groups = shared_rf_groups(tones, phase_trial.tones_per_hop);
    // A single tone per physical RF dwell has no coherent pair. A synthetic
    // one-tone group may still share its RF setting with adjacent groups.
    if (hop_tones == 1 && !shared_groups) return {};
    // Preserve all short, group-local windows for fading and phase
    // disturbances. Only longer windows bridge the intervening silence,
    // and they stop at the first actual change of RF setting. This keeps
    // a single partition per rung and at most the full-word bank.
    const auto interval_end = [&](unsigned begin, unsigned window) {
        auto end = begin + hop_tones;
        if (window > hop_tones)
            while (end < count && tones[end].phase_group_offset) end += hop_tones;
        return std::min(end, count);
    };
    unsigned longest = hop_tones;
    if (shared_groups) {
        for (unsigned begin = 0; begin < count;) {
            const auto end = interval_end(begin, count);
            longest = std::max(longest, end - begin);
            begin = end;
        }
    }
    const unsigned rung_count = hopping && !shared_groups
        ? std::bit_width(hop_tones) - 1 : std::bit_width(longest - 1);
    std::vector<WindowScores> scores(rung_count);
    const unsigned word_tile = count <= 128 ? minimum_word_tile : maximum_word_tile;
    std::vector<Sample> sums(count * word_tile);
    const bool has_residual = phase_trial.residual_hz != 0 || (shared_groups && hypothesis.shift);
    const bool has_arrival = phase_trial.arrival_samples != 0;
#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
    const bool use_avx2 = cpu_has_avx2();
#endif
    // A half-FFT-bin trial advances the aperture phase by exactly π per
    // base cell. All native FSK positions add integer complete cycles.
    const unsigned cells = unsigned(tone_samples / cell_samples);
    const unsigned carrier_flip = cells & unsigned(hypothesis.shift) & 1;
    const int base = 2 * first_bin + hypothesis.shift;
    std::vector<Sample> residual_phase(count, Sample{1, 0});
    if (has_residual) {
        for (unsigned slot = 0; slot < count; ++slot) {
            const unsigned local_slot = hopping ? slot % hop_tones : slot;
            residual_phase[slot] = phase_rotation(tones[slot], local_slot, tone_samples,
                                                  hypothesis.shift, phase_trial.residual_hz);
        }
    }
    std::array<Sample, grid_positions> local_arrival_phase{};
    if (has_arrival && shared_arrival_phases.empty()) {
        for (unsigned position = 0; position < grid_positions; ++position) {
            const double signed_frequency = (first_bin + int(position)) * spacing_hz;
            local_arrival_phase[position] = static_cast<Sample>(std::polar(
                1., 2 * std::numbers::pi * signed_frequency * phase_trial.arrival_samples /
                        sample_rate));
        }
    }
    const auto arrival_phase = !shared_arrival_phases.empty()
        ? shared_arrival_phases : std::span<const Sample>(local_arrival_phase);
    std::array<unsigned, maximum_rungs> window_sizes{};
    std::array<unsigned, maximum_rungs> group_counts{};
    for (unsigned rung = 0, window = 2; rung < rung_count; ++rung, window *= 2) {
        window_sizes[rung] = window;
        if (hopping) {
            for (unsigned hop = 0; hop < count;) {
                const auto end = interval_end(hop, window);
                group_counts[rung] += (end - hop + window - 1) / window;
                hop = end;
            }
        } else {
            group_counts[rung] = (count + window - 1) / window;
        }
    }

    for (unsigned first_word = 0; first_word < words; first_word += word_tile) {
        for (unsigned slot = 0; slot < count; ++slot) {
            const auto& tone = tones[slot];
            const auto* row = spectra.data() + (hypothesis.first_row + std::size_t(slot) *
                                                hypothesis.row_stride) * projection_bins;
            const unsigned local_slot = hopping ? slot % hop_tones : slot;
            const auto correction =
                (tone.phase_quarters + ((local_slot & carrier_flip) << 1)) & 3;
#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
            if (use_avx2) {
                const auto residual = has_residual ? residual_phase[slot] : Sample{1, 0};
                if (gathered) {
                    const auto offset = std::size_t(slot) * words + first_word;
                    precondition_gather_avx2(gathered->real.data() + offset,
                        gathered->imag.data() + offset, gathered->gains.data() + offset,
                        tone, first_word, word_tile, residual,
                        has_arrival ? arrival_phase.data() : nullptr,
                        sums.data() + slot * word_tile);
                    continue;
                }
                const auto* gains = clip_gains.empty()
                    ? nullptr : clip_gains.data() + (hypothesis.first_row + std::size_t(slot) *
                                                     hypothesis.row_stride) * projection_bins;
                precondition_row_avx2(row, tone, first_word, base, correction,
                                      word_tile, residual,
                                      has_arrival ? arrival_phase.data() : nullptr,
                                      gains,
                                      sums.data() + slot * word_tile);
                continue;
            }
#endif
            for (unsigned word = 0; word < word_tile; ++word) {
                if (gathered) {
                    const auto index = std::size_t(slot) * words + first_word + word;
                    Sample corrected{gathered->real[index], gathered->imag[index]};
                    if (has_residual) corrected *= residual_phase[slot];
                    if (has_arrival)
                        corrected *= arrival_phase[tone.position[first_word + word]];
                    sums[slot * word_tile + word] = corrected * gathered->gains[index];
                    continue;
                }
                const auto bin = unsigned(base + 2 * tone.position[first_word + word]) & (projection_bins - 1);
                const auto projection = row[bin];
                float gain;
                if (!clip_gains.empty()) {
                    const auto row_index = hypothesis.first_row + std::size_t(slot) * hypothesis.row_stride;
                    gain = clip_gains[row_index * projection_bins + bin];
                } else {
                    const auto power = std::norm(projection);
                    // A single extreme bin cannot supply unbounded evidence
                    // for a multi-tone codeword. Keep phase and bound leverage.
                    gain = power > projection_cap ? std::sqrt(projection_cap / power) : 1.f;
                }
                auto corrected = rotate_quarter(projection, correction);
                if (has_residual) corrected *= residual_phase[slot];
                if (has_arrival)
                    corrected *= arrival_phase[tone.position[first_word + word]];
                sums[slot * word_tile + word] = corrected * gain;
            }
        }

        if (hopping) {
            for (unsigned rung = 0, window = 2; rung < rung_count; ++rung, window *= 2) {
                for (unsigned hop = 0; hop < count;) {
                    const auto hop_end = interval_end(hop, window);
                    for (unsigned begin = hop; begin < hop_end; begin += window) {
                        const auto exposure = std::min(window, hop_end - begin);
                        const auto weight = 1. / exposure;
#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
                        if (use_avx2 && window == 2) {
                            const auto* pair = sums.data() + begin * word_tile;
                            reduce_dyadic_group_avx2(pair, pair + word_tile, nullptr,
                                scores[rung].power.data() + first_word,
                                word_tile, exposure == 2, weight);
                            continue;
                        }
                        if (use_avx2) {
                            const auto* first = sums.data() + begin * word_tile;
                            reduce_hopped_exposure_avx2(first, word_tile, exposure,
                                scores[rung].power.data() + first_word, weight);
                            continue;
                        }
#endif
                        for (unsigned word = 0; word < word_tile; ++word) {
                            std::complex<float> sum{};
                            for (unsigned slot = begin; slot < begin + exposure; ++slot)
                                sum += sums[slot * word_tile + word];
                            scores[rung].power[first_word + word] +=
                                double(std::norm(sum)) * weight;
                        }
                    }
                    hop = hop_end;
                }
            }
            continue;
        }

        // Reuse each child sum once, with a scratch tile bounded by tone
        // count × 64 words. A short final window has its actual exposure.
        for (unsigned rung = 0, window = 2; rung < rung_count; ++rung, window *= 2) {
            const auto groups = (count + window - 1) / window;
            for (unsigned group = 0; group < groups; ++group) {
                const auto exposure = std::min(window, count - group * window);
                const auto weight = 1. / exposure;
                const auto* left = sums.data() + 2 * group * word_tile;
                const auto* right = left + word_tile;
                auto* output = sums.data() + group * word_tile;
                const bool paired = exposure > window / 2;
#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
                if (use_avx2) {
                    reduce_dyadic_group_avx2(left, right, output,
                        scores[rung].power.data() + first_word, word_tile, paired, weight);
                    continue;
                }
#endif
                for (unsigned word = 0; word < word_tile; ++word) {
                    const auto sum = paired ? left[word] + right[word] : left[word];
                    output[word] = sum;
                    scores[rung].power[first_word + word] +=
                        double(std::norm(sum)) * weight;
                }
            }
        }
    }

    RungSelection selection{matrix_error_norm};
    for (unsigned rung = 0; rung < rung_count; ++rung) {
        const auto& values = scores[rung].power;
        const auto maximum = std::max_element(values.begin(), values.end());
        double mean = 0;
        for (const auto score : values) mean += score;
        mean /= words;
        double squared_deviation = 0;
        for (const auto score : values) squared_deviation += (score - mean) * (score - mean);
        const auto deviation = std::sqrt(squared_deviation / words);
        const auto reported_window = std::min(window_sizes[rung], longest);
        selection.consider(*maximum, unsigned(maximum - values.begin()), mean, deviation,
                           group_counts[rung], reported_window);
    }
    return selection.finish();
}

void clip_coherent_row(std::span<const Sample> spectrum, float* real, float* imag) {
#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
    if (cpu_has_avx2()) {
        clip_coherent_row_avx2(spectrum, real, imag);
        return;
    }
#endif
    for (unsigned bin = 0; bin < projection_bins; ++bin) {
        const auto value = spectrum[bin];
        const auto power = std::norm(value);
        const float gain = power > projection_cap ? std::sqrt(projection_cap / power) : 1.f;
        const auto index = (bin + projection_bins / 2) & (projection_bins - 1);
        real[index] = value.real() * gain;
        imag[index] = value.imag() * gain;
    }
}

bool score_coherent_shifts(const ClippedRows& rows, const Hypothesis& first, std::span<const Tone> tones,
                           std::size_t tone_samples, unsigned tones_per_hop, float matrix_error_norm,
                           std::span<CoherentMaximum> output) {
    const auto count = unsigned(tones.size());
    const auto available_rows = rows.real.size() / projection_bins;
    if (output.size() < coherent_shift_minimum || output.size() > coherent_shift_limit ||
        (tones_per_hop != 0 && tones_per_hop != 2) || rows.real.size() != rows.imag.size() ||
        rows.real.size() % projection_bins || shared_rf_groups(tones, tones_per_hop))
        return false;
    if (tones.size() < 2 || tones.size() > maximum_tones || !first.row_stride ||
        tone_samples % cell_samples || first.first_row >= available_rows ||
        count - 1 > (available_rows - 1 - first.first_row) / first.row_stride ||
        !std::isfinite(matrix_error_norm) || matrix_error_norm < 0)
        throw std::invalid_argument("Matrix coherent scoring exceeds its bounded geometry.");

    const bool hopping = tones_per_hop != 0;
    const unsigned rung_count = hopping ? 1u : unsigned(std::bit_width(count - 1));
    const unsigned pairs = (count + 1) / 2;
    // Every word keeps one double per rung and lane until its statistics
    // are final. The streaming complex sums need only one tile per rung.
    // Target cache-sized passes and word tiles.
    constexpr std::size_t power_budget = 448u * 1024u, sum_budget = 160u * 1024u;
    const auto lane_capacity = power_budget / (std::size_t(rung_count) * words * sizeof(double));
    const auto pass_lanes = unsigned(std::clamp<std::size_t>(lane_capacity & ~std::size_t(7), 8, coherent_shift_limit));
    thread_local std::vector<float> sums;
    thread_local std::vector<double> power;
    const auto row_offset = std::size_t(first.first_row) * projection_bins;
#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
    const bool use_avx2 = cpu_has_avx2();
#endif
    for (std::size_t done = 0; done < output.size(); done += pass_lanes) {
        const auto active = std::min<std::size_t>(pass_lanes, output.size() - done);
        const auto lanes = active <= 4 ? 4u : unsigned((active + 7u) & ~std::size_t(7));
        unsigned tile = 64;
        while (tile > 1 && std::size_t(rung_count) * tile * lanes * 2 * sizeof(float) > sum_budget) tile /= 2;
        const auto sum_extent = std::size_t(rung_count) * tile * lanes;
        if (sums.size() < 2 * sum_extent) sums.resize(2 * sum_extent);
        const auto power_extent = std::size_t(rung_count) * words * lanes;
        if (power.size() < power_extent) power.resize(power_extent);
        std::fill(power.begin(), power.begin() + power_extent, 0.);
        const ShiftPass pass{rows.real.data() + row_offset, rows.imag.data() + row_offset,
            std::size_t(first.row_stride) * projection_bins, tones, unsigned(tone_samples / cell_samples),
            first.shift + int(done), rung_count, tile, sums.data(), sums.data() + sum_extent, power.data()};
#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
        if (use_avx2) score_coherent_shifts_avx2(pass, lanes);
        else
#endif
            score_coherent_shifts_portable(pass, lanes);

        std::array<RungSelection, coherent_shift_limit> selections;
        for (auto& selection : selections) selection.matrix_error_norm = matrix_error_norm;
        double maximum[coherent_shift_limit], mean[coherent_shift_limit], deviation[coherent_shift_limit];
        std::uint32_t word_of[coherent_shift_limit];
        for (unsigned rung = 0, window = 2; rung < rung_count; ++rung, window *= 2) {
            const auto* values = power.data() + std::size_t(rung) * words * lanes;
#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
            if (use_avx2) rung_statistics_avx2(values, lanes, maximum, word_of, mean, deviation);
            else
#endif
                rung_statistics_portable(values, lanes, maximum, word_of, mean, deviation);
            const unsigned groups = hopping ? pairs : (count + window - 1) / window;
            const unsigned reported_window = hopping ? window : std::min(window, count);
            for (std::size_t lane = 0; lane < active; ++lane)
                selections[lane].consider(maximum[lane], word_of[lane], mean[lane], deviation[lane],
                                          groups, reported_window);
        }
        for (std::size_t lane = 0; lane < active; ++lane) output[done + lane] = selections[lane].finish();
    }
    return true;
}

} // namespace datapump::matrix::detail
