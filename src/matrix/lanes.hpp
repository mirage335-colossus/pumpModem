#pragma once

#include "datapump/matrix/modem.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

// Lane arithmetic for the scorers that serve adjacent carrier shifts in one
// pass. A lane is one hypothesis; lanes come in blocks of four or eight. Every
// operation is an elementwise IEEE operation in the order of the scalar
// scorers, so a lane's result does not depend on the block width or target.
// With GNU vector types the enclosing function's target selects the
// instructions. Compilers without the vector builtins use the plain loops.
namespace datapump::matrix::detail::lanes {

#if (defined(__GNUC__) || defined(__clang__)) && defined(__has_builtin)
#if __has_builtin(__builtin_shufflevector) && __has_builtin(__builtin_convertvector)
#define DATAPUMP_MATRIX_LANE_BLOCKS 1
#endif
#endif

#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
#define DATAPUMP_MATRIX_LANE_INLINE [[gnu::always_inline]] inline
typedef float Float8 __attribute__((vector_size(32), aligned(4), may_alias));
typedef float Float4 __attribute__((vector_size(16), aligned(4), may_alias));
typedef double Double4 __attribute__((vector_size(32), aligned(8), may_alias));
typedef std::int32_t Int4 __attribute__((vector_size(16), aligned(4), may_alias));
typedef std::int32_t Int8 __attribute__((vector_size(32), aligned(4), may_alias));
typedef std::int64_t Long4 __attribute__((vector_size(32), aligned(8), may_alias));

// References avoid passing wide vectors through a call boundary.
DATAPUMP_MATRIX_LANE_INLINE const Float8& block(const float* values) {
    return *reinterpret_cast<const Float8*>(values);
}
DATAPUMP_MATRIX_LANE_INLINE Float8& block(float* values) { return *reinterpret_cast<Float8*>(values); }
DATAPUMP_MATRIX_LANE_INLINE const Double4& block(const double* values) {
    return *reinterpret_cast<const Double4*>(values);
}
DATAPUMP_MATRIX_LANE_INLINE Double4& block(double* values) { return *reinterpret_cast<Double4*>(values); }

DATAPUMP_MATRIX_LANE_INLINE const Float4& block4(const float* values) {
    return *reinterpret_cast<const Float4*>(values);
}
DATAPUMP_MATRIX_LANE_INLINE Float4& block4(float* values) { return *reinterpret_cast<Float4*>(values); }

DATAPUMP_MATRIX_LANE_INLINE void add_power(double* power, const Float4& norm, double weight) {
    block(power) += __builtin_convertvector(norm, Double4) * weight;
}

// power[0..8) += double(norm) * weight for each lane.
DATAPUMP_MATRIX_LANE_INLINE void add_power(double* power, const Float8& norm, double weight) {
    const Float4 low = __builtin_shufflevector(norm, norm, 0, 1, 2, 3);
    const Float4 high = __builtin_shufflevector(norm, norm, 4, 5, 6, 7);
    block(power) += __builtin_convertvector(low, Double4) * weight;
    block(power + 4) += __builtin_convertvector(high, Double4) * weight;
}
#else
#define DATAPUMP_MATRIX_LANE_INLINE inline
#endif

// tile += source.
template <unsigned Lanes>
DATAPUMP_MATRIX_LANE_INLINE void add(float* tile, const float* source) {
#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
    for (unsigned lane = 0; lane < Lanes; lane += 8) {
        const Float8 sum = block(tile + lane) + block(source + lane);
        block(tile + lane) = sum;
    }
#else
    for (unsigned lane = 0; lane < Lanes; ++lane) tile[lane] += source[lane];
#endif
}

template <>
DATAPUMP_MATRIX_LANE_INLINE void add<4>(float* tile, const float* source) {
#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
    block4(tile) += block4(source);
#else
    for (unsigned lane = 0; lane < 4; ++lane) tile[lane] += source[lane];
#endif
}

// Word maximum, first maximal word, mean and squared deviation of each
// lane's FP32 word scores, in ascending word order. finite is nonzero for a
// lane that held a NaN or an infinity.
template <unsigned Lanes>
DATAPUMP_MATRIX_LANE_INLINE void word_moments(const float* scores, float* best, std::uint32_t* best_word,
                                              double* mean, double* squared, float* finite) {
#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
    for (unsigned lane = 0; lane < Lanes; lane += 8) {
        Float8 top = block(scores + lane), marker = top * 0.f;
        Int8 top_word = {};
        Double4 sum_low = {}, sum_high = {};
        {
            const Float4 low = __builtin_shufflevector(top, top, 0, 1, 2, 3);
            const Float4 high = __builtin_shufflevector(top, top, 4, 5, 6, 7);
            sum_low += __builtin_convertvector(low, Double4);
            sum_high += __builtin_convertvector(high, Double4);
        }
        // The scalar scorer starts from minus infinity, so a first word of
        // minus infinity or NaN is never taken; the marker reports both.
        for (std::uint32_t word = 1; word < words; ++word) {
            const Float8 score = block(scores + std::size_t(word) * Lanes + lane);
            marker += score * 0.f;
            const Float4 low = __builtin_shufflevector(score, score, 0, 1, 2, 3);
            const Float4 high = __builtin_shufflevector(score, score, 4, 5, 6, 7);
            sum_low += __builtin_convertvector(low, Double4);
            sum_high += __builtin_convertvector(high, Double4);
            const Int8 better = score > top;
            top = better ? score : top;
            top_word = better ? Int8{} + std::int32_t(word) : top_word;
        }
        const Double4 mean_low = sum_low / double(words), mean_high = sum_high / double(words);
        Double4 squared_low = {}, squared_high = {};
        for (std::uint32_t word = 0; word < words; ++word) {
            const Float8 score = block(scores + std::size_t(word) * Lanes + lane);
            const Float4 low = __builtin_shufflevector(score, score, 0, 1, 2, 3);
            const Float4 high = __builtin_shufflevector(score, score, 4, 5, 6, 7);
            const Double4 delta_low = __builtin_convertvector(low, Double4) - mean_low;
            const Double4 delta_high = __builtin_convertvector(high, Double4) - mean_high;
            squared_low += delta_low * delta_low;
            squared_high += delta_high * delta_high;
        }
        block(best + lane) = top;
        block(finite + lane) = marker;
        *reinterpret_cast<Int8*>(best_word + lane) = top_word;
        block(mean + lane) = mean_low;
        block(mean + lane + 4) = mean_high;
        block(squared + lane) = squared_low;
        block(squared + lane + 4) = squared_high;
    }
#else
    for (unsigned lane = 0; lane < Lanes; ++lane) {
        best[lane] = scores[lane];
        best_word[lane] = 0;
        finite[lane] = 0.f;
        mean[lane] = squared[lane] = 0.;
    }
    for (std::uint32_t word = 0; word < words; ++word) {
        const float* tile = scores + std::size_t(word) * Lanes;
        for (unsigned lane = 0; lane < Lanes; ++lane) {
            const float score = tile[lane];
            finite[lane] += score * 0.f;
            mean[lane] += static_cast<double>(score);
            const bool better = score > best[lane];
            best[lane] = better ? score : best[lane];
            best_word[lane] = better ? word : best_word[lane];
        }
    }
    for (unsigned lane = 0; lane < Lanes; ++lane) mean[lane] /= static_cast<double>(words);
    for (std::uint32_t word = 0; word < words; ++word) {
        const float* tile = scores + std::size_t(word) * Lanes;
        for (unsigned lane = 0; lane < Lanes; ++lane) {
            const double delta = static_cast<double>(tile[lane]) - mean[lane];
            squared[lane] += delta * delta;
        }
    }
#endif
}

#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
template <>
DATAPUMP_MATRIX_LANE_INLINE void word_moments<4>(const float* scores, float* best, std::uint32_t* best_word,
                                                double* mean, double* squared, float* finite) {
    Float4 top = block4(scores), marker = top * 0.f;
    Int4 top_word = {};
    Double4 sum = {};
    sum += __builtin_convertvector(top, Double4);
    for (std::uint32_t word = 1; word < words; ++word) {
        const Float4 score = block4(scores + std::size_t(word) * 4);
        marker += score * 0.f;
        sum += __builtin_convertvector(score, Double4);
        const Int4 better = score > top;
        top = better ? score : top;
        top_word = better ? Int4{} + std::int32_t(word) : top_word;
    }
    const Double4 average = sum / double(words);
    Double4 moment = {};
    for (std::uint32_t word = 0; word < words; ++word) {
        const Float4 score = block4(scores + std::size_t(word) * 4);
        const Double4 delta = __builtin_convertvector(score, Double4) - average;
        moment += delta * delta;
    }
    block4(best) = top;
    block4(finite) = marker;
    *reinterpret_cast<Int4*>(best_word) = top_word;
    block(mean) = average;
    block(squared) = moment;
}
#endif

// target = a * a_sign + b * b_sign by component, and its weighted power.
template <unsigned Lanes>
DATAPUMP_MATRIX_LANE_INLINE void fold_pair(const float* a_real, const float* a_imag,
                                           const float* b_real, const float* b_imag,
                                           const float* a_sign_real, const float* a_sign_imag,
                                           const float* b_sign_real, const float* b_sign_imag,
                                           float* target_real, float* target_imag, double* power) {
#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
    for (unsigned lane = 0; lane < Lanes; lane += 8) {
        const Float8 real = block(a_real + lane) * block(a_sign_real + lane) +
                            block(b_real + lane) * block(b_sign_real + lane);
        const Float8 imag = block(a_imag + lane) * block(a_sign_imag + lane) +
                            block(b_imag + lane) * block(b_sign_imag + lane);
        block(target_real + lane) = real;
        block(target_imag + lane) = imag;
        add_power(power + lane, real * real + imag * imag, .5);
    }
#else
    for (unsigned lane = 0; lane < Lanes; ++lane) {
        const float real = a_real[lane] * a_sign_real[lane] + b_real[lane] * b_sign_real[lane];
        const float imag = a_imag[lane] * a_sign_imag[lane] + b_imag[lane] * b_sign_imag[lane];
        target_real[lane] = real;
        target_imag[lane] = imag;
        power[lane] += double(real * real + imag * imag) * .5;
    }
#endif
}

#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
template <>
DATAPUMP_MATRIX_LANE_INLINE void fold_pair<4>(const float* a_real, const float* a_imag,
                                            const float* b_real, const float* b_imag,
                                            const float* a_sign_real, const float* a_sign_imag,
                                            const float* b_sign_real, const float* b_sign_imag,
                                            float* target_real, float* target_imag, double* power) {
    const Float4 real = block4(a_real) * block4(a_sign_real) + block4(b_real) * block4(b_sign_real);
    const Float4 imag = block4(a_imag) * block4(a_sign_imag) + block4(b_imag) * block4(b_sign_imag);
    block4(target_real) = real;
    block4(target_imag) = imag;
    add_power(power, real * real + imag * imag, .5);
}
#endif

// A final tone without a partner.
template <unsigned Lanes>
DATAPUMP_MATRIX_LANE_INLINE void fold_single(const float* a_real, const float* a_imag,
                                             const float* a_sign_real, const float* a_sign_imag,
                                             float* target_real, float* target_imag, double* power) {
#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
    for (unsigned lane = 0; lane < Lanes; lane += 8) {
        const Float8 real = block(a_real + lane) * block(a_sign_real + lane);
        const Float8 imag = block(a_imag + lane) * block(a_sign_imag + lane);
        block(target_real + lane) = real;
        block(target_imag + lane) = imag;
        add_power(power + lane, real * real + imag * imag, 1.);
    }
#else
    for (unsigned lane = 0; lane < Lanes; ++lane) {
        const float real = a_real[lane] * a_sign_real[lane];
        const float imag = a_imag[lane] * a_sign_imag[lane];
        target_real[lane] = real;
        target_imag[lane] = imag;
        power[lane] += double(real * real + imag * imag);
    }
#endif
}

#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
template <>
DATAPUMP_MATRIX_LANE_INLINE void fold_single<4>(const float* a_real, const float* a_imag,
                                              const float* a_sign_real, const float* a_sign_imag,
                                              float* target_real, float* target_imag, double* power) {
    const Float4 real = block4(a_real) * block4(a_sign_real);
    const Float4 imag = block4(a_imag) * block4(a_sign_imag);
    block4(target_real) = real;
    block4(target_imag) = imag;
    add_power(power, real * real + imag * imag, 1.);
}
#endif

// target = left + right, or left alone, with the group's weighted power.
// The target may be the left child: each block is read before it is written.
// extent is a multiple of the vector width.
template <unsigned Width = 8>
DATAPUMP_MATRIX_LANE_INLINE void fold_children(float* target_real, float* target_imag,
                                               const float* left_real, const float* left_imag,
                                               const float* right_real, const float* right_imag,
                                               double* power, std::size_t extent, double weight, bool paired) {
#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
    if (paired) {
        for (std::size_t index = 0; index < extent; index += 8) {
            const Float8 real = block(left_real + index) + block(right_real + index);
            const Float8 imag = block(left_imag + index) + block(right_imag + index);
            block(target_real + index) = real;
            block(target_imag + index) = imag;
            add_power(power + index, real * real + imag * imag, weight);
        }
    } else {
        for (std::size_t index = 0; index < extent; index += 8) {
            const Float8 real = block(left_real + index), imag = block(left_imag + index);
            block(target_real + index) = real;
            block(target_imag + index) = imag;
            add_power(power + index, real * real + imag * imag, weight);
        }
    }
#else
    for (std::size_t index = 0; index < extent; ++index) {
        const float real = paired ? left_real[index] + right_real[index] : left_real[index];
        const float imag = paired ? left_imag[index] + right_imag[index] : left_imag[index];
        target_real[index] = real;
        target_imag[index] = imag;
        power[index] += double(real * real + imag * imag) * weight;
    }
#endif
}

#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
template <>
DATAPUMP_MATRIX_LANE_INLINE void fold_children<4>(float* target_real, float* target_imag,
                                                 const float* left_real, const float* left_imag,
                                                 const float* right_real, const float* right_imag,
                                                 double* power, std::size_t extent, double weight, bool paired) {
    if (paired) {
        for (std::size_t index = 0; index < extent; index += 4) {
            const Float4 real = block4(left_real + index) + block4(right_real + index);
            const Float4 imag = block4(left_imag + index) + block4(right_imag + index);
            block4(target_real + index) = real;
            block4(target_imag + index) = imag;
            add_power(power + index, real * real + imag * imag, weight);
        }
    } else {
        for (std::size_t index = 0; index < extent; index += 4) {
            const Float4 real = block4(left_real + index), imag = block4(left_imag + index);
            block4(target_real + index) = real;
            block4(target_imag + index) = imag;
            add_power(power + index, real * real + imag * imag, weight);
        }
    }
}
#endif

// Word maximum, first maximal word, mean and population deviation of each
// lane's double word powers, in ascending word order.
template <unsigned Lanes>
DATAPUMP_MATRIX_LANE_INLINE void power_moments(const double* power, double* maximum, std::uint32_t* word_of,
                                               double* mean, double* deviation) {
#ifdef DATAPUMP_MATRIX_LANE_BLOCKS
    for (unsigned lane = 0; lane < Lanes; lane += 4) {
        Double4 top = block(power + lane), sum = Double4{} + top;
        Long4 top_word = {};
        for (std::uint32_t word = 1; word < words; ++word) {
            const Double4 value = block(power + std::size_t(word) * Lanes + lane);
            sum += value;
            // std::max_element keeps the first of equal maxima.
            const Long4 larger = top < value;
            top = larger ? value : top;
            top_word = larger ? Long4{} + std::int64_t(word) : top_word;
        }
        const Double4 average = sum / double(words);
        Double4 squared = {};
        for (std::uint32_t word = 0; word < words; ++word) {
            const Double4 delta = block(power + std::size_t(word) * Lanes + lane) - average;
            squared += delta * delta;
        }
        squared /= double(words);
        for (unsigned index = 0; index < 4; ++index) {
            maximum[lane + index] = top[index];
            word_of[lane + index] = std::uint32_t(top_word[index]);
            mean[lane + index] = average[index];
            deviation[lane + index] = std::sqrt(squared[index]);
        }
    }
#else
    double squared[Lanes];
    for (unsigned lane = 0; lane < Lanes; ++lane) {
        maximum[lane] = power[lane];
        word_of[lane] = 0;
        mean[lane] = squared[lane] = 0.;
    }
    for (std::uint32_t word = 0; word < words; ++word) {
        const double* values = power + std::size_t(word) * Lanes;
        for (unsigned lane = 0; lane < Lanes; ++lane) {
            const double value = values[lane];
            mean[lane] += value;
            const bool larger = maximum[lane] < value;
            maximum[lane] = larger ? value : maximum[lane];
            word_of[lane] = larger ? word : word_of[lane];
        }
    }
    for (unsigned lane = 0; lane < Lanes; ++lane) mean[lane] /= words;
    for (std::uint32_t word = 0; word < words; ++word) {
        const double* values = power + std::size_t(word) * Lanes;
        for (unsigned lane = 0; lane < Lanes; ++lane) {
            const double delta = values[lane] - mean[lane];
            squared[lane] += delta * delta;
        }
    }
    for (unsigned lane = 0; lane < Lanes; ++lane) deviation[lane] = std::sqrt(squared[lane] / words);
#endif
}

} // namespace datapump::matrix::detail::lanes
