#pragma once

#include "coherent.hpp"

#include <cuda_fp16.h>
#include <cuda_runtime_api.h>

#include <cstddef>
#include <cstdint>

namespace datapump::matrix::detail {

// One coherent interval represented by the Tensor Core output matrix.
struct TensorWindow {
    unsigned rung;
    unsigned begin;
    unsigned exposure;
    unsigned width;
    float inverse_exposure;
};

// Prepare cuBLAS A in column-major [2048, 2*tone_count] form. Inputs are
// tone-major [tone_count, 1024]; arrival phases are interleaved [position, re/im].
cudaError_t pack_tensor_a(const float* device_real, const float* device_imag,
                          const float* device_gains, const std::uint16_t* device_positions,
                          const float* device_arrival_phase_interleaved,
                          unsigned tone_count, __half* device_a);

// Prepare cuBLAS B in column-major [2*tone_count, batch*window_count] form.
// Residual phases are compact interleaved [batch, tone_count, re/im].
cudaError_t pack_tensor_b(const float* device_residual_phase_interleaved,
                          const TensorWindow* device_windows, unsigned window_count,
                          unsigned batch, unsigned tone_count, __half* device_b);

// Reduce group-major complex GEMM sums on the device. All pointers refer to
// device memory; work is submitted to the default stream and is asynchronous.
// The output contains one winner for each trial.
cudaError_t score_tensor_windows(const float* device_stacked_sums,
                                 const TensorWindow* device_windows,
                                 std::size_t window_count,
                                 unsigned trial_count,
                                 unsigned tone_count,
                                 CoherentMaximum* device_output);

} // namespace datapump::matrix::detail
