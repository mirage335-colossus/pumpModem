#include "coherent_cuda_epilogue.hpp"

#include <math_constants.h>

#include <cmath>
#include <cstdint>
#include <limits>

namespace datapump::matrix::detail {
namespace {

constexpr unsigned reduction_lanes = 128;
constexpr unsigned component_stride = 1024;

__global__ void pack_a_kernel(const float* real, const float* imag, const float* gains,
                              const std::uint16_t* positions, const float* phases,
                              unsigned tone_count, __half* output) {
    const unsigned item = blockIdx.x * blockDim.x + threadIdx.x;
    const unsigned total = tone_count * component_stride;
    if (item >= total) return;
    const unsigned tone = item / component_stride;
    const unsigned word = item - tone * component_stride;
    const auto position = positions[item];
    const float phase_real = phases[2 * position];
    const float phase_imag = phases[2 * position + 1];
    const float gain = gains[item];
    const float product_rr = real[item] * phase_real;
    const float product_ii = imag[item] * phase_imag;
    const float product_ri = real[item] * phase_imag;
    const float product_ir = imag[item] * phase_real;
    const float rotated_real = (product_rr - product_ii) * gain;
    const float rotated_imag = (product_ri + product_ir) * gain;
    constexpr unsigned rows = 2 * component_stride;
    output[word + rows * tone] = __float2half_rn(rotated_real);
    output[component_stride + word + rows * tone] = __float2half_rn(rotated_imag);
    output[word + rows * (tone_count + tone)] = __float2half_rn(-rotated_imag);
    output[component_stride + word + rows * (tone_count + tone)] = __float2half_rn(rotated_real);
}

__global__ void pack_b_kernel(const float* phases, const TensorWindow* windows,
                              unsigned window_count, unsigned batch,
                              unsigned tone_count, __half* output) {
    const unsigned index = blockIdx.x * blockDim.x + threadIdx.x;
    const unsigned entries = 2 * tone_count * window_count * batch;
    if (index >= entries) return;
    const unsigned column = index / (2 * tone_count);
    const unsigned local = index - column * (2 * tone_count);
    const unsigned component = local / tone_count;
    const unsigned tone = local - component * tone_count;
    const auto& window = windows[column % window_count];
    float value = 0.0f;
    if (tone >= window.begin && tone - window.begin < window.exposure) {
        const unsigned trial = column / window_count;
        const unsigned phase_index = 2 * (trial * tone_count + tone) + component;
        value = phases[phase_index];
    }
    output[index] = __float2half_rn(value);
}

__global__ void score_windows_kernel(const float* sums, const TensorWindow* windows,
                                     unsigned window_count, unsigned trial_count,
                                     unsigned tone_count, CoherentMaximum* output) {
    const unsigned trial = blockIdx.x;
    const unsigned lane = threadIdx.x;
    if (trial >= trial_count || lane >= reduction_lanes) return;

    __shared__ double aggregate[reduction_lanes];
    __shared__ double variance[reduction_lanes];
    __shared__ double maxima[reduction_lanes];
    __shared__ unsigned maximum_words[reduction_lanes];

    double best_score = -CUDART_INF;
    unsigned best_word = 0;
    unsigned best_window = 0;
    bool have_best = false;
    unsigned rung_count = 0;
    for (unsigned remaining = tone_count - 1; remaining != 0; remaining >>= 1)
        ++rung_count;

    unsigned group_start = 0;
    for (unsigned rung = 0, width = 2; rung < rung_count; ++rung, width <<= 1) {
        constexpr unsigned words_per_lane = component_stride / reduction_lanes;
        float energies[words_per_lane]{};
        const unsigned groups = (tone_count + width - 1) / width;
        for (unsigned group = group_start; group < group_start + groups; ++group) {
            const auto& window = windows[group];
            const auto offset = (std::size_t(trial) * window_count + group) *
                                (2 * component_stride);
            const float weight = window.inverse_exposure;
            for (unsigned item = 0; item < words_per_lane; ++item) {
                const unsigned word = lane + item * reduction_lanes;
                const float real = sums[offset + word];
                const float imag = sums[offset + component_stride + word];
                energies[item] += (real * real + imag * imag) * weight;
            }
        }
        double local_sum = 0.0;
        double local_maximum = -CUDART_INF;
        unsigned local_maximum_word = 0;
        for (unsigned item = 0; item < words_per_lane; ++item) {
            const unsigned word = lane + item * reduction_lanes;
            const double value = double(energies[item]);
            local_sum += value;
            if (value > local_maximum ||
                (value == local_maximum && word < local_maximum_word)) {
                local_maximum = value;
                local_maximum_word = word;
            }
        }
        aggregate[lane] = local_sum;
        maxima[lane] = local_maximum;
        maximum_words[lane] = local_maximum_word;
        __syncthreads();

        for (unsigned stride = reduction_lanes / 2; stride != 0; stride >>= 1) {
            if (lane < stride) {
                aggregate[lane] += aggregate[lane + stride];
                const auto other = lane + stride;
                if (maxima[other] > maxima[lane] ||
                    (maxima[other] == maxima[lane] && maximum_words[other] < maximum_words[lane])) {
                    maxima[lane] = maxima[other];
                    maximum_words[lane] = maximum_words[other];
                }
            }
            __syncthreads();
        }
        const double mean = aggregate[0] / double(component_stride);
        const double maximum = maxima[0];
        const unsigned winning_word = maximum_words[0];
        double local_variance = 0.0;
        for (unsigned item = 0; item < words_per_lane; ++item) {
            const double difference = double(energies[item]) - mean;
            local_variance += difference * difference;
        }
        variance[lane] = local_variance;
        __syncthreads();
        for (unsigned stride = reduction_lanes / 2; stride != 0; stride >>= 1) {
            if (lane < stride) variance[lane] += variance[lane + stride];
            __syncthreads();
        }

        if (lane == 0) {
            const double deviation = sqrt(variance[0] / double(component_stride));
            if (deviation > 0.0 && groups != 0) {
                const double standardized = (maximum - mean) / deviation;
                const double support = (maximum - double(groups)) / sqrt(double(groups));
                const double score = fmin(standardized, 2.25 * support);
                if (!have_best || score > best_score) {
                    best_score = score;
                    best_word = winning_word;
                    best_window = width < tone_count ? width : tone_count;
                    have_best = true;
                }
            }
        }
        __syncthreads();
        group_start += groups;
    }

    if (lane == 0) {
        output[trial] = have_best
            ? CoherentMaximum{float(best_score), best_word, best_window}
            : CoherentMaximum{};
    }
}

} // namespace

cudaError_t pack_tensor_a(const float* device_real, const float* device_imag,
                          const float* device_gains, const std::uint16_t* device_positions,
                          const float* device_arrival_phase_interleaved,
                          unsigned tone_count, __half* device_a) {
    if (device_real == nullptr || device_imag == nullptr || device_gains == nullptr ||
        device_positions == nullptr || device_arrival_phase_interleaved == nullptr ||
        device_a == nullptr || tone_count < 2 || tone_count > 128)
        return cudaErrorInvalidValue;
    constexpr unsigned threads = 256;
    const unsigned items = tone_count * component_stride;
    pack_a_kernel<<<(items + threads - 1) / threads, threads>>>(
        device_real, device_imag, device_gains, device_positions,
        device_arrival_phase_interleaved, tone_count, device_a);
    return cudaPeekAtLastError();
}

cudaError_t pack_tensor_b(const float* device_residual_phase_interleaved,
                          const TensorWindow* device_windows, unsigned window_count,
                          unsigned batch, unsigned tone_count, __half* device_b) {
    if (device_residual_phase_interleaved == nullptr || device_windows == nullptr ||
        device_b == nullptr || window_count == 0 || batch == 0 ||
        window_count > 256 || tone_count < 2 || tone_count > 128)
        return cudaErrorInvalidValue;
    constexpr unsigned threads = 256;
    const unsigned entries = 2 * tone_count * window_count * batch;
    pack_b_kernel<<<(entries + threads - 1) / threads, threads>>>(
        device_residual_phase_interleaved, device_windows, window_count, batch,
        tone_count, device_b);
    return cudaPeekAtLastError();
}

cudaError_t score_tensor_windows(const float* device_stacked_sums,
                                 const TensorWindow* device_windows,
                                 std::size_t window_count,
                                 unsigned trial_count,
                                 unsigned tone_count,
                                 CoherentMaximum* device_output) {
    if (device_stacked_sums == nullptr || device_windows == nullptr || device_output == nullptr ||
        window_count == 0 || window_count > 256 || trial_count == 0 ||
        tone_count < 2 || tone_count > 128)
        return cudaErrorInvalidValue;

    score_windows_kernel<<<trial_count, reduction_lanes>>>(
        device_stacked_sums, device_windows, unsigned(window_count), trial_count, tone_count, device_output);
    return cudaPeekAtLastError();
}

} // namespace datapump::matrix::detail
