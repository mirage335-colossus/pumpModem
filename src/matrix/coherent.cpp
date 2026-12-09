#include "coherent.hpp"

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

// Reduce four independent complex-word lanes at once. The dyadic tree still
// visits groups and rungs in the caller's original order; only the word axis
// is vectorized. Keep the final double accumulation scalar and ordered so
// each word receives exactly the same exposure sequence as the fallback.
__attribute__((target("avx2")))
void reduce_dyadic_group_avx2(const Sample* left, const Sample* right, Sample* output,
                              double* power, unsigned word_tile, bool paired, double weight) {
    const auto even = _mm256_setr_epi32(0, 2, 4, 6, 0, 2, 4, 6);
    const auto odd = _mm256_setr_epi32(1, 3, 5, 7, 1, 3, 5, 7);
    alignas(32) float norms[8];
    for (unsigned word = 0; word < word_tile; word += 4) {
        const auto* left_components = reinterpret_cast<const float*>(left + word);
        auto sum = _mm256_loadu_ps(left_components);
        if (paired) {
            const auto* right_components = reinterpret_cast<const float*>(right + word);
            sum = _mm256_add_ps(sum, _mm256_loadu_ps(right_components));
        }
        _mm256_storeu_ps(reinterpret_cast<float*>(output + word), sum);
        const auto real = _mm256_permutevar8x32_ps(sum, even);
        const auto imag = _mm256_permutevar8x32_ps(sum, odd);
        const auto norm = _mm256_add_ps(_mm256_mul_ps(real, real), _mm256_mul_ps(imag, imag));
        _mm256_store_ps(norms, norm);
        for (unsigned lane = 0; lane < 4; ++lane)
            power[word + lane] += double(norms[lane]) * weight;
    }
}
#endif

} // namespace

CoherentGather gather_coherent(std::span<const Sample> spectra, const Hypothesis& hypothesis,
                               std::span<const Tone> tones, std::size_t tone_samples,
                               unsigned tones_per_hop, std::span<const float> clip_gains) {
    const auto count = unsigned(tones.size());
    const auto available_rows = spectra.size() / projection_bins;
    if (tones.size() < 2 || tones.size() > coherent_gather_tone_limit || !hypothesis.row_stride ||
        tone_samples % cell_samples || hypothesis.first_row >= available_rows ||
        count - 1 > (available_rows - 1 - hypothesis.first_row) / hypothesis.row_stride ||
        tones_per_hop == 1 || tones_per_hop > count || clip_gains.size() != spectra.size())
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
        (phase_trial.tones_per_hop == 1) ||
        (!clip_gains.empty() && clip_gains.size() != spectra.size()) ||
        (!shared_arrival_phases.empty() && shared_arrival_phases.size() != grid_positions) ||
        !std::isfinite(matrix_error_norm) || matrix_error_norm < 0 ||
        (gathered && (gathered->real.size() != std::size_t(count) * words ||
                      gathered->imag.size() != std::size_t(count) * words ||
                      gathered->gains.size() != std::size_t(count) * words)))
        throw std::invalid_argument("Matrix coherent phase trial exceeds its configured bounds.");

    const bool hopping = phase_trial.tones_per_hop != 0;
    const unsigned hop_tones = hopping ? phase_trial.tones_per_hop : count;
    const unsigned rung_count = hopping
        ? std::bit_width(hop_tones) - 1
        : std::bit_width(count - 1);
    std::vector<WindowScores> scores(rung_count);
    const unsigned word_tile = count <= 128 ? minimum_word_tile : maximum_word_tile;
    std::vector<Sample> sums(count * word_tile);
    const bool has_residual = phase_trial.residual_hz != 0;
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
            const double elapsed = double(local_slot) * tone_samples / sample_rate;
            residual_phase[slot] = static_cast<Sample>(std::polar(
                1., -2 * std::numbers::pi * phase_trial.residual_hz * elapsed));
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
            for (unsigned hop = 0; hop < count; hop += hop_tones)
                group_counts[rung] += (std::min(count, hop + hop_tones) - hop + window - 1) / window;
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
                for (unsigned hop = 0; hop < count; hop += hop_tones) {
                    const auto hop_end = std::min(count, hop + hop_tones);
                    for (unsigned begin = hop; begin < hop_end; begin += window) {
                        const auto exposure = std::min(window, hop_end - begin);
                        const auto weight = 1. / exposure;
#if defined(DATAPUMP_MATRIX_COHERENT_AVX2)
                        if (use_avx2 && hop_tones == 2) {
                            auto* pair = sums.data() + begin * word_tile;
                            // A one/two-tone hopping window is the common
                            // case. Reuse the word-lane AVX2 reduction used
                            // by the nonhopping tree while retaining this
                            // hop's independent power accumulation.
                            reduce_dyadic_group_avx2(pair, pair + word_tile, pair,
                                scores[rung].power.data() + first_word,
                                word_tile, exposure == 2, weight);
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

    CoherentMaximum best;
    const bool certify_matrix = matrix_error_norm > 0;
    bool matrix_scored = false;
    double support_upper = -std::numeric_limits<double>::infinity();
    double best_standardized = -std::numeric_limits<double>::infinity();
    for (unsigned rung = 0, window = 2; rung < rung_count; ++rung, window *= 2) {
        const auto& values = scores[rung].power;
        const auto maximum = std::max_element(values.begin(), values.end());
        double mean = 0;
        for (const auto score : values) mean += score;
        mean /= words;
        double squared_deviation = 0;
        for (const auto score : values) squared_deviation += (score - mean) * (score - mean);
        const auto deviation = std::sqrt(squared_deviation / words);
        const auto groups = group_counts[rung];
        if (certify_matrix && groups != 0) {
            // Keep this metadata independent of the score winner: a zero-
            // variance rung still contributes a valid upper support bound.
            const double raw_max = std::max(0.0, *maximum);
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
        if (!(deviation > 0)) continue;
        const auto standardized = (*maximum - mean) / deviation;
        // For Gaussian noise the exposure-normalized expectation is one per
        // window. Guard against a large z score drawn from nearly zero or
        // sparse contaminated evidence. This guard needs full-search calibration.
        const auto support = (*maximum - groups) / std::sqrt(double(groups));
        const auto score = std::min(standardized, 2.25 * support);
        if (score > best_standardized) {
            best_standardized = score;
            const auto reported_window = hopping
                ? window_sizes[rung] : std::min(window_sizes[rung], count);
            best = {float(score), unsigned(maximum - values.begin()), reported_window};
        }
    }
    if (certify_matrix) {
        const auto upper = static_cast<float>(support_upper);
        best.matrix_support_upper = std::isfinite(upper) && double(upper) < support_upper
            ? std::nextafter(upper, std::numeric_limits<float>::infinity()) : upper;
        best.matrix_scored = matrix_scored ? 1u : 0u;
    }
    return best;
}

} // namespace datapump::matrix::detail
