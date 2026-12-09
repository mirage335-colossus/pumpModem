#include "projection_cuda.hpp"

#include <cuda_fp16.h>
#include <cuda_runtime_api.h>
#include <cublas_v2.h>
#include <cufft.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

namespace datapump::matrix::detail {
namespace {

constexpr unsigned row_bins = 1024;
constexpr unsigned raw_samples = 512;
constexpr unsigned chunk_rows = 256;
constexpr std::size_t workspace_limit = 24u * 1024u * 1024u;
constexpr unsigned leaf_bins = 16;
constexpr unsigned families = row_bins / leaf_bins;
constexpr unsigned leaf_components = 2 * leaf_bins;
constexpr unsigned aperture_components = families * leaf_components;
// The exact integer path uses three base-128 limbs per operand. Prefer 128
// apertures, but retain the previous 64-row shape if cuFFT's actual work area
// leaves insufficient room under the per-receiver workspace limit.
constexpr unsigned bounded_chunk_rows = 128;
constexpr unsigned bounded_legacy_chunk_rows = 64;
constexpr unsigned bounded_limb_count = 3;
constexpr unsigned bounded_gemm_rows = leaf_components * bounded_limb_count;
constexpr int bounded_q_bits = 20;
constexpr int bounded_q = 1 << bounded_q_bits;
constexpr float correction_scale = 2048.f;
constexpr float correction_inverse = 1.f / correction_scale;
using Clock = std::chrono::steady_clock;

constexpr std::size_t bounded_workspace_bytes(unsigned rows) {
    const std::size_t columns = std::size_t(rows) * families * bounded_limb_count;
    return chunk_rows * (raw_samples + row_bins) * sizeof(cufftComplex) +
        chunk_rows * row_bins * sizeof(cufftComplex) +
        raw_samples * (sizeof(cufftComplex) + sizeof(cuDoubleComplex)) +
        2 * chunk_rows * aperture_components * (sizeof(__half) + sizeof(float)) +
        bounded_gemm_rows * leaf_components * sizeof(signed char) +
        leaf_components * columns * sizeof(signed char) +
        bounded_gemm_rows * columns * sizeof(int) + rows * sizeof(int) +
        2 * (leaf_components * leaf_components * sizeof(__half)) +
        chunk_rows * (2 * sizeof(int) + 2 * sizeof(float) + 2 * sizeof(unsigned)) + sizeof(unsigned);
}
static_assert(bounded_workspace_bytes(bounded_chunk_rows) < workspace_limit);

void check_cuda(cudaError_t status, const char* operation) {
    if (status != cudaSuccess)
        throw std::runtime_error(std::string(operation) + ": " + cudaGetErrorString(status));
}
void check_blas(cublasStatus_t status, const char* operation) {
    if (status != CUBLAS_STATUS_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed (cuBLAS status " +
                                 std::to_string(static_cast<int>(status)) + ")");
}
void check_fft(cufftResult status, const char* operation) {
    if (status != CUFFT_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed (cuFFT status " +
                                 std::to_string(static_cast<int>(status)) + ")");
}
double seconds(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}
double gamma_bound(unsigned operations, double unit_roundoff) {
    const double product = operations * unit_roundoff;
    return product / (1.0 - product);
}

struct BoundedError {
    int exponent = 0;
    double radius = 0;
    bool eligible = false;
};

BoundedError bounded_error_for_row(const Sample* samples) {
    double l1 = 0.0;
    for (unsigned i = 0; i < raw_samples; ++i)
        l1 += std::abs(static_cast<double>(samples[i].real())) +
              std::abs(static_cast<double>(samples[i].imag()));
    if (!std::isfinite(l1) || l1 < static_cast<double>(std::numeric_limits<float>::min()))
        return {};
    constexpr double u64 = std::numeric_limits<double>::epsilon() / 2.0;
    l1 = std::nextafter(l1 / (1.0 - gamma_bound(2 * raw_samples, u64)),
                        std::numeric_limits<double>::infinity());
    const double prefix_relative = gamma_bound(128, u64) + 256.0 * u64;

    int exponent = 0;
    // Bound the prefix before choosing the binary scale. Each real component
    // is bounded by the original component L1 plus the FP64 prefix error.
    // This needs no extra power of two except near an exponent boundary.
    (void)std::frexp(std::nextafter(l1 * (1.0 + prefix_relative),
                                   std::numeric_limits<double>::infinity()), &exponent);
    if (exponent < -100 || exponent > 100) return {};
    const double normalized_l1 = std::scalbn(l1, -exponent);
    constexpr double u32 = std::numeric_limits<float>::epsilon() / 2.0;
    constexpr double q = 0x1p-20;
    constexpr double half_q = q / 2.0;

    // Componentwise forward-error envelope. 128 rounded operations cover the
    // six FP64 DIF stages plus rounded FP64 roots; 128 operations plus a
    // separate root-table allowance cover the ten-stage native FloatPlan
    // reference FFT. Within one DIF family, raw coordinates contributing to
    // distinct leaf entries are disjoint. Rotation can increase component L1
    // by sqrt(2), while |A_k|<=1. Both operands round by at most half a Q20 step.
    const double prefix = prefix_relative * normalized_l1;
    const double quantized = half_q * (std::sqrt(2.0) * normalized_l1 + prefix) + 32.0 * half_q +
                             32.0 * half_q * half_q;
    const double result = u32 * (normalized_l1 + prefix + quantized) +
                          std::numeric_limits<float>::denorm_min();
    const double float_reference = (gamma_bound(128, u32) + 256.0 * u32) * normalized_l1;
    const double component_radius = prefix + quantized + result + float_reference;
    const double radius = std::sqrt(2.0) * std::scalbn(component_radius, exponent) +
                          std::sqrt(2.0) * std::numeric_limits<float>::denorm_min();
    if (!std::isfinite(radius) || radius <= 0.0 ||
        radius > static_cast<double>(std::numeric_limits<float>::max()))
        return {};
    return {exponent, radius, true};
}

__global__ void pack_fft_rows(const cufftComplex* raw, unsigned active,
                              cufftComplex* fft_data) {
    const unsigned row = blockIdx.y;
    const unsigned sample = blockIdx.x * blockDim.x + threadIdx.x;
    if (row >= chunk_rows) return;
    if (sample < row_bins)
        fft_data[row * row_bins + sample] = row < active && sample < raw_samples
            ? raw[row * raw_samples + sample] : make_cuFloatComplex(0, 0);
}

// Decimation in frequency first separates the bins into short transforms.
// This limits Tensor accumulation length and processes a narrowband blocker
// at FP32 through the six stages in which it can affect other bin families.
__global__ void pack_matrix_rows(const cufftComplex* raw, const cufftComplex* roots,
                                 __half* high, __half* residual, int* exponents,
                                 float* error_bound) {
    const unsigned row = blockIdx.x;
    const unsigned lane = threadIdx.x;
    __shared__ cufftComplex values[row_bins];
    __shared__ float reduction[256];
    __shared__ int exponent;
    float maximum = 0.f;
    for (unsigned i = lane; i < raw_samples; i += blockDim.x) {
        const auto x = raw[row * raw_samples + i];
        values[i] = x;
        maximum = fmaxf(maximum, fmaxf(fabsf(x.x), fabsf(x.y)));
    }
    reduction[lane] = maximum;
    __syncthreads();
    for (unsigned step = blockDim.x / 2; step; step >>= 1) {
        if (lane < step) reduction[lane] = fmaxf(reduction[lane], reduction[lane + step]);
        __syncthreads();
    }
    if (lane == 0) {
        int e = 0;
        if (reduction[0] > 0.f) (void)frexpf(reduction[0], &e);
        exponent = e;
        exponents[row] = e;
    }
    __syncthreads();

    float input_norm = 0.f;
    for (unsigned i = lane; i < raw_samples; i += blockDim.x) {
        auto x = values[i];
        x.x = scalbnf(x.x, -exponent);
        x.y = scalbnf(x.y, -exponent);
        values[i] = x;
        values[i + raw_samples] = make_cuFloatComplex(0, 0);
        input_norm += fabsf(x.x) + fabsf(x.y);
    }
    reduction[lane] = input_norm;
    __syncthreads();
    for (unsigned step = blockDim.x / 2; step; step >>= 1) {
        if (lane < step) reduction[lane] += reduction[lane + step];
        __syncthreads();
    }
    // Budget rounding in the prefix, short products and split reconstruction
    // in proportion to the input L1 norm. This conditioning check does not
    // certify the receiver's standardized detection statistics.
    if (lane == 0) error_bound[row] = (reduction[0] + 1.f) * 0x1p-16f;

    for (unsigned length = row_bins; length > leaf_bins; length >>= 1) {
        const auto half_length = length / 2;
        for (unsigned i = lane; i < raw_samples; i += blockDim.x) {
            const auto step = i & (half_length - 1);
            const auto first = 2 * i - step;
            const auto second = first + half_length;
            const auto a = values[first];
            const auto b = values[second];
            const auto w = roots[step * (row_bins / length)];
            const float dr = a.x - b.x;
            const float di = a.y - b.y;
            values[first] = make_cuFloatComplex(a.x + b.x, a.y + b.y);
            values[second] = make_cuFloatComplex(dr * w.x - di * w.y, dr * w.y + di * w.x);
        }
        __syncthreads();
    }

    for (unsigned i = lane; i < row_bins; i += blockDim.x) {
        const auto index = row * aperture_components + (i / leaf_bins) * leaf_components + i % leaf_bins;
        const auto x = values[i];
        const auto real = __float2half_rn(x.x);
        const auto imag = __float2half_rn(x.y);
        high[index] = real;
        high[index + leaf_bins] = imag;
        residual[index] = __float2half_rn((x.x - __half2float(real)) * correction_scale);
        residual[index + leaf_bins] = __float2half_rn((x.y - __half2float(imag)) * correction_scale);
    }
}

__global__ void finish_matrix_rows(const float* main, const float* correction,
                                   const int* exponents, const float* error_bound,
                                   cufftComplex* output, unsigned count, unsigned first,
                                   unsigned reference_first, unsigned reference_count,
                                   float inverse_relative_budget, unsigned* fallback_rows,
                                   unsigned* fallback_count) {
    const unsigned row = blockIdx.x;
    const unsigned lane = threadIdx.x;
    const float required_amplitude = error_bound[row] * inverse_relative_budget;
    const float required_power = required_amplitude * required_amplitude;
    unsigned below = 0;
    for (unsigned bin = lane; bin < row_bins; bin += blockDim.x) {
        cufftComplex value = make_cuFloatComplex(0, 0);
        if ((bin + row_bins - first) % row_bins < count) {
            const auto family = __brev(bin % families) >> 26;
            const auto at = row * aperture_components + family * leaf_components + bin / families;
            const float real = fmaf(correction[at], correction_inverse, main[at]);
            const float imag = fmaf(correction[at + leaf_bins], correction_inverse, main[at + leaf_bins]);
            const auto reference_delta = (bin + row_bins - reference_first) % row_bins;
            if ((reference_delta & 1u) == 0 && reference_delta / 2 < reference_count)
                below += !(real * real + imag * imag > required_power);
            value = make_cuFloatComplex(scalbnf(real, exponents[row]), scalbnf(imag, exponents[row]));
        }
        output[row * row_bins + bin] = value;
    }
    __shared__ unsigned counts[256];
    counts[lane] = below;
    __syncthreads();
    for (unsigned step = blockDim.x / 2; step; step >>= 1) {
        if (lane < step) counts[lane] += counts[lane + step];
        __syncthreads();
    }
    if (lane == 0) {
        const bool fallback = counts[0] > reference_count / 2;
        fallback_rows[row] = fallback;
        if (fallback) atomicAdd(fallback_count, 1u);
    }
}

__global__ void replace_fallback_rows(cufftComplex* output, const cufftComplex* fft,
                                      const unsigned* fallback_rows) {
    const unsigned row = blockIdx.x;
    if (!fallback_rows[row]) return;
    for (unsigned bin = threadIdx.x; bin < row_bins; bin += blockDim.x)
        output[row * row_bins + bin] = fft[row * row_bins + bin];
}

// Balanced signed radix-128 digits keep each low limb in [-64, 63]. The top
// Q20 coefficient limb may be +64 (the exact representation of +2^20); all
// values remain in INT8 range. C++ signed remainder/division is defined toward
// zero, so no signed right shift is needed.
__host__ __device__ inline void split_q20(int value, signed char digits[3]) {
    int remaining = value;
    for (int i = 0; i < 3; ++i) {
        int digit = remaining % 128;
        remaining /= 128;
        if (digit > 63 && i < 2) { digit -= 128; ++remaining; }
        if (digit < -64) { digit += 128; --remaining; }
        digits[i] = static_cast<signed char>(digit);
    }
}

__global__ void pack_bounded_matrix_rows(const cufftComplex* raw, const cuDoubleComplex* roots,
                                         const int* exponents, signed char* input,
                                         unsigned active) {
    const unsigned row = blockIdx.x;
    const unsigned lane = threadIdx.x;
    if (row >= active) return;
    __shared__ cuDoubleComplex values[row_bins];
    for (unsigned i = lane; i < raw_samples; i += blockDim.x) {
        const auto x = raw[row * raw_samples + i];
        values[i] = make_cuDoubleComplex(static_cast<double>(x.x), static_cast<double>(x.y));
        values[i + raw_samples] = make_cuDoubleComplex(0.0, 0.0);
    }
    __syncthreads();

    // Match the existing radix-2 DIF prefix geometry, but keep the entire
    // certified prefix and its roots in FP64 before integer conversion.
    for (unsigned length = row_bins; length > leaf_bins; length >>= 1) {
        const auto half_length = length / 2;
        for (unsigned i = lane; i < raw_samples; i += blockDim.x) {
            const auto step = i & (half_length - 1);
            const auto first = 2 * i - step;
            const auto second = first + half_length;
            const auto a = values[first];
            const auto b = values[second];
            const auto w = roots[step * (row_bins / length)];
            const double dr = a.x - b.x;
            const double di = a.y - b.y;
            values[first] = make_cuDoubleComplex(a.x + b.x, a.y + b.y);
            values[second] = make_cuDoubleComplex(dr * w.x - di * w.y,
                                                  dr * w.y + di * w.x);
        }
        __syncthreads();
    }

    const int exponent = exponents[row];
    for (unsigned i = lane; i < row_bins; i += blockDim.x) {
        const auto x = values[i];
        // The host chooses the exponent from the input L1 norm, so every
        // normalized prefix component is strictly less than one in magnitude.
        const double real = scalbn(x.x, -exponent);
        const double imag = scalbn(x.y, -exponent);
        const int qreal = __double2int_rn(real * bounded_q);
        const int qimag = __double2int_rn(imag * bounded_q);
        signed char real_digits[3], imag_digits[3];
        split_q20(qreal, real_digits);
        split_q20(qimag, imag_digits);
        const unsigned family = i / leaf_bins;
        const unsigned leaf = i % leaf_bins;
        const unsigned input_column = row * families + family;
        const unsigned real_k = leaf;
        const unsigned imag_k = leaf_bins + leaf;
        for (unsigned limb = 0; limb < bounded_limb_count; ++limb) {
            const unsigned real_column = (input_column * bounded_limb_count + limb) * leaf_components;
            input[real_k + real_column] = real_digits[limb];
            input[imag_k + real_column] = imag_digits[limb];
        }
    }
}

__global__ void finish_bounded_matrix_rows(const int* products, const int* exponents,
                                           const float* error_bound, cufftComplex* output,
                                           unsigned count, unsigned first,
                                           unsigned reference_first, unsigned reference_count,
                                           float inverse_relative_budget,
                                           unsigned* fallback_rows, unsigned* fallback_count) {
    const unsigned row = blockIdx.x;
    const unsigned lane = threadIdx.x;
    const int exponent = exponents[row];
    const double radius = error_bound[row];
    // Both noise estimates must stay above the receiver's special
    // normalization branch (1/sqrt(median_power / ln(2)) > 1e9).
    constexpr double near_empty_reference = 8.326e-10;
    const double required_amplitude = fmax(radius * inverse_relative_budget,
                                           near_empty_reference + radius);
    const double required_power = required_amplitude * required_amplitude;
    unsigned below = 0;
    for (unsigned bin = lane; bin < row_bins; bin += blockDim.x) {
        cufftComplex value = make_cuFloatComplex(0.f, 0.f);
        if ((bin + row_bins - first) % row_bins < count) {
            // 1024 -> 64 x 16 DIF output families are bit reversed. Each
            // short real matrix result is reconstructed from nine exact
            // INT32 contractions. Its magnitude is at most
            // 32*2^20*2^19 < 2^45, so the signed weighted integer sum is
            // exactly representable in FP64 before the final FP32 rounding.
            const unsigned family = __brev(bin % families) >> 26;
            const unsigned short_bin = bin / families;
            const unsigned col_base = (row * families + family) * bounded_limb_count;
            const unsigned real_output = short_bin;
            const unsigned imag_output = leaf_bins + short_bin;
            double real = 0.0;
            double imag = 0.0;
            for (unsigned output_limb = 0; output_limb < bounded_limb_count; ++output_limb) {
                const unsigned real_row = output_limb * leaf_components + real_output;
                const unsigned imag_row = output_limb * leaf_components + imag_output;
                for (unsigned input_limb = 0; input_limb < bounded_limb_count; ++input_limb) {
                    const unsigned real_column = col_base + input_limb;
                    // C is column major: row + column * (3*32).
                    const auto real_term = static_cast<std::int64_t>(
                        products[real_row + real_column * bounded_gemm_rows]);
                    const auto imag_term = static_cast<std::int64_t>(
                        products[imag_row + real_column * bounded_gemm_rows]);
                    const int power = 7 * static_cast<int>(output_limb + input_limb);
                    const std::int64_t weight = static_cast<std::int64_t>(1) << power;
                    real += static_cast<double>(real_term * weight);
                    imag += static_cast<double>(imag_term * weight);
                }
            }
            real = scalbn(real, -2 * bounded_q_bits);
            imag = scalbn(imag, -2 * bounded_q_bits);
            value = make_cuFloatComplex(scalbnf(static_cast<float>(real), exponent),
                                        scalbnf(static_cast<float>(imag), exponent));
            const unsigned reference_delta = (bin + row_bins - reference_first) % row_bins;
            if ((reference_delta & 1u) == 0 && reference_delta / 2 < reference_count)
                below += !(static_cast<double>(value.x) * value.x +
                           static_cast<double>(value.y) * value.y > required_power);
        }
        output[row * row_bins + bin] = value;
    }
    __shared__ unsigned counts[256];
    counts[lane] = below;
    __syncthreads();
    for (unsigned step = blockDim.x / 2; step; step >>= 1) {
        if (lane < step) counts[lane] += counts[lane + step];
        __syncthreads();
    }
    if (lane == 0) {
        const bool fallback = counts[0] > reference_count / 2;
        fallback_rows[row] = fallback;
        if (fallback) atomicAdd(fallback_count, 1u);
    }
}

} // namespace

struct CudaProjectionDevice::Impl {
    cufftComplex* d_raw = nullptr;
    cufftComplex* d_fft = nullptr;
    cufftComplex* d_output = nullptr;
    cufftComplex* d_roots = nullptr;
    __half* d_input_high = nullptr;
    __half* d_input_residual = nullptr;
    __half* d_coeff_high = nullptr;
    __half* d_coeff_residual = nullptr;
    cuDoubleComplex* d_bounded_roots = nullptr;
    signed char* d_bounded_coeff = nullptr;
    signed char* d_bounded_input = nullptr;
    int* d_bounded_product = nullptr;
    int* d_bounded_exponents = nullptr;
    int* d_exponents = nullptr;
    float* d_error_bound = nullptr;
    unsigned* d_fallback_rows = nullptr;
    unsigned* d_fallback_count = nullptr;
    float* d_product = nullptr;
    float* d_correction = nullptr;
    void* d_fft_work = nullptr;
    cudaStream_t stream = nullptr;
    cudaEvent_t upload_start_event = nullptr;
    cudaEvent_t upload_end_event = nullptr;
    cufftHandle plan = 0;
    cublasHandle_t blas = nullptr;
    std::size_t fft_work_bytes = 0;
    unsigned bounded_processing_rows = bounded_legacy_chunk_rows;
    int device_id = -1;
    bool initialization_started = false;
    bool initialized = false;
    bool matrix_initialization_started = false;
    bool matrix_initialized = false;
    bool bounded_initialization_started = false;
    bool bounded_initialized = false;
    bool supports_tensor = false;
    bool supports_int8_tensor = false;
    std::string device_name;

    ~Impl() {
        if (blas) (void)cublasDestroy(blas);
        if (plan) (void)cufftDestroy(plan);
        if (stream) (void)cudaStreamDestroy(stream);
        if (upload_end_event) (void)cudaEventDestroy(upload_end_event);
        if (upload_start_event) (void)cudaEventDestroy(upload_start_event);
        if (d_fft_work) (void)cudaFree(d_fft_work);
        if (d_correction) (void)cudaFree(d_correction);
        if (d_product) (void)cudaFree(d_product);
        if (d_fallback_count) (void)cudaFree(d_fallback_count);
        if (d_fallback_rows) (void)cudaFree(d_fallback_rows);
        if (d_error_bound) (void)cudaFree(d_error_bound);
        if (d_exponents) (void)cudaFree(d_exponents);
        if (d_coeff_residual) (void)cudaFree(d_coeff_residual);
        if (d_coeff_high) (void)cudaFree(d_coeff_high);
        if (d_input_residual) (void)cudaFree(d_input_residual);
        if (d_input_high) (void)cudaFree(d_input_high);
        if (d_roots) (void)cudaFree(d_roots);
        if (d_output) (void)cudaFree(d_output);
        if (d_fft) (void)cudaFree(d_fft);
        if (d_raw) (void)cudaFree(d_raw);
        if (d_bounded_exponents) (void)cudaFree(d_bounded_exponents);
        if (d_bounded_product) (void)cudaFree(d_bounded_product);
        if (d_bounded_input) (void)cudaFree(d_bounded_input);
        if (d_bounded_coeff) (void)cudaFree(d_bounded_coeff);
        if (d_bounded_roots) (void)cudaFree(d_bounded_roots);
    }

    template <typename T> void allocate(T*& buffer, std::size_t count, const char* operation) {
        check_cuda(cudaMalloc(reinterpret_cast<void**>(&buffer), count * sizeof(T)), operation);
    }

    void initialize() {
        if (initialized) {
            int current = -1;
            check_cuda(cudaGetDevice(&current), "cudaGetDevice");
            if (current != device_id)
                throw std::runtime_error("CUDA projection workspace was reused on a different device");
            return;
        }
        if (initialization_started)
            throw std::runtime_error("CUDA projection workspace initialization previously failed");
        initialization_started = true;
        int selected_device = -1;
        check_cuda(cudaGetDevice(&selected_device), "cudaGetDevice");
        cudaDeviceProp prop{};
        check_cuda(cudaGetDeviceProperties(&prop, selected_device), "cudaGetDeviceProperties");
        device_name = prop.name;
        supports_tensor = prop.major >= 7;
        supports_int8_tensor = prop.major > 7 || (prop.major == 7 && prop.minor >= 5);

        check_fft(cufftCreate(&plan), "cufftCreate");
        check_fft(cufftSetAutoAllocation(plan, 0), "cufftSetAutoAllocation");
        int length = row_bins;
        check_fft(cufftMakePlanMany(plan, 1, &length, nullptr, 1, row_bins,
                                    nullptr, 1, row_bins, CUFFT_C2C, chunk_rows,
                                    &fft_work_bytes), "cufftMakePlanMany");
        check_cuda(cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking), "create projection stream");
        check_cuda(cudaEventCreate(&upload_start_event), "create projection upload start event");
        check_cuda(cudaEventCreate(&upload_end_event), "create projection upload end event");
        check_fft(cufftSetStream(plan, stream), "cufftSetStream");
        constexpr std::size_t fft_bytes = chunk_rows * (raw_samples + row_bins) * sizeof(cufftComplex);
        if (fft_work_bytes > workspace_limit - fft_bytes)
            throw std::runtime_error("CUDA FFT projection exceeds the 24 MiB per-receiver limit");
        allocate(d_raw, chunk_rows * raw_samples, "allocate projection input");
        allocate(d_fft, chunk_rows * row_bins, "allocate FFT workspace");

        if (fft_work_bytes) {
            check_cuda(cudaMalloc(&d_fft_work, fft_work_bytes), "allocate cuFFT work area");
            check_fft(cufftSetWorkArea(plan, d_fft_work), "cufftSetWorkArea");
        }
        device_id = selected_device;
        initialized = true;
    }

    std::size_t initialize_matrix() {
        if (matrix_initialized) return 0;
        if (!supports_tensor)
            throw std::runtime_error("Matrix DFT requires FP16 Tensor Core hardware");
        if (matrix_initialization_started)
            throw std::runtime_error("CUDA matrix projection workspace initialization previously failed");
        matrix_initialization_started = true;
        constexpr std::size_t input_size = chunk_rows * aperture_components;
        constexpr std::size_t coefficient_size = leaf_components * leaf_components;
        constexpr std::size_t coefficient_upload = raw_samples * sizeof(cufftComplex) +
            2 * coefficient_size * sizeof(__half);
        constexpr std::size_t fixed_bytes = chunk_rows * (raw_samples + 2 * row_bins) * sizeof(cufftComplex) +
            coefficient_upload + 2 * input_size * (sizeof(__half) + sizeof(float)) +
            chunk_rows * (sizeof(int) + sizeof(float) + sizeof(unsigned)) + sizeof(unsigned);
        static_assert(fixed_bytes < workspace_limit);
        if (fft_work_bytes > workspace_limit - fixed_bytes)
            throw std::runtime_error("CUDA matrix projection exceeds the 24 MiB per-receiver limit");

        if (!d_output) allocate(d_output, chunk_rows * row_bins, "allocate matrix projection output");
        allocate(d_roots, raw_samples, "allocate FFT prefix roots");
        allocate(d_input_high, input_size, "allocate matrix input");
        allocate(d_input_residual, input_size, "allocate matrix input residual");
        allocate(d_coeff_high, coefficient_size, "allocate DFT coefficients");
        allocate(d_coeff_residual, coefficient_size, "allocate DFT coefficient residual");
        allocate(d_exponents, chunk_rows, "allocate projection exponents");
        if (!d_error_bound) allocate(d_error_bound, chunk_rows, "allocate projection conditioning bounds");
        if (!d_fallback_rows) allocate(d_fallback_rows, chunk_rows, "allocate fallback rows");
        if (!d_fallback_count) allocate(d_fallback_count, 1, "allocate fallback counter");
        allocate(d_product, input_size, "allocate matrix result");
        allocate(d_correction, input_size, "allocate matrix correction");
        check_blas(cublasCreate(&blas), "cublasCreate");
        check_blas(cublasSetStream(blas, stream), "cublasSetStream");
        check_blas(cublasSetMathMode(blas, CUBLAS_TENSOR_OP_MATH), "cublasSetMathMode");

        std::array<cufftComplex, raw_samples> roots{};
        for (unsigned i = 0; i < roots.size(); ++i) {
            const double angle = -2. * std::numbers::pi * i / row_bins;
            roots[i] = make_cuFloatComplex(float(std::cos(angle)), float(std::sin(angle)));
        }
        std::array<__half, coefficient_size> high{}, residual{};
        const auto store_coefficient = [&](unsigned row, unsigned column, float value) {
            const auto i = column * leaf_components + row;
            high[i] = __float2half_rn(value);
            residual[i] = __float2half_rn((value - __half2float(high[i])) * correction_scale);
        };
        for (unsigned n = 0; n < leaf_bins; ++n)
            for (unsigned j = 0; j < leaf_bins; ++j) {
                const double angle = -2. * std::numbers::pi * ((j * n) % leaf_bins) / leaf_bins;
                const float c = float(std::cos(angle));
                const float s = float(std::sin(angle));
                store_coefficient(j, n, c);
                store_coefficient(j, leaf_bins + n, -s);
                store_coefficient(leaf_bins + j, n, s);
                store_coefficient(leaf_bins + j, leaf_bins + n, c);
            }
        check_cuda(cudaMemcpyAsync(d_roots, roots.data(), sizeof(roots), cudaMemcpyHostToDevice, stream),
                   "upload FFT prefix roots");
        check_cuda(cudaMemcpyAsync(d_coeff_high, high.data(), sizeof(high), cudaMemcpyHostToDevice, stream),
                   "upload DFT coefficients");
        check_cuda(cudaMemcpyAsync(d_coeff_residual, residual.data(), sizeof(residual), cudaMemcpyHostToDevice, stream),
                   "upload DFT coefficient residual");
        check_cuda(cudaStreamSynchronize(stream), "synchronize DFT coefficients");
        matrix_initialized = true;
        return coefficient_upload;
    }

    std::size_t initialize_bounded_matrix() {
        if (bounded_initialized) return 0;
        if (!supports_int8_tensor)
            throw std::runtime_error("Bounded matrix DFT requires INT8 Tensor Core hardware (SM 7.5 or newer)");
        if (bounded_initialization_started)
            throw std::runtime_error("CUDA bounded matrix workspace initialization previously failed");
        bounded_initialization_started = true;
        bounded_processing_rows = fft_work_bytes <= workspace_limit - bounded_workspace_bytes(bounded_chunk_rows)
            ? bounded_chunk_rows : bounded_legacy_chunk_rows;
        if (fft_work_bytes > workspace_limit - bounded_workspace_bytes(bounded_processing_rows))
            throw std::runtime_error("CUDA bounded matrix projection exceeds the 24 MiB per-receiver limit");

        if (!d_output) allocate(d_output, chunk_rows * row_bins, "allocate bounded matrix output");
        if (!d_error_bound) allocate(d_error_bound, chunk_rows, "allocate bounded matrix error bounds");
        if (!d_fallback_rows) allocate(d_fallback_rows, chunk_rows, "allocate bounded matrix fallback rows");
        if (!d_fallback_count) allocate(d_fallback_count, 1, "allocate bounded matrix fallback count");
        allocate(d_bounded_roots, raw_samples, "allocate FP64 bounded DFT roots");
        allocate(d_bounded_coeff, bounded_gemm_rows * leaf_components, "allocate bounded INT8 coefficients");
        const auto admitted_columns = std::size_t(bounded_processing_rows) * families * bounded_limb_count;
        allocate(d_bounded_input, leaf_components * admitted_columns, "allocate bounded INT8 inputs");
        allocate(d_bounded_product, bounded_gemm_rows * admitted_columns, "allocate bounded INT32 products");
        allocate(d_bounded_exponents, bounded_processing_rows, "allocate bounded DFT exponents");
        if (!blas) {
            check_blas(cublasCreate(&blas), "cublasCreate bounded matrix");
            check_blas(cublasSetStream(blas, stream), "cublasSetStream bounded matrix");
            check_blas(cublasSetMathMode(blas, CUBLAS_TENSOR_OP_MATH), "cublasSetMathMode bounded matrix");
        }

        std::array<cuDoubleComplex, raw_samples> roots{};
        for (unsigned i = 0; i < roots.size(); ++i) {
            const double angle = -2. * std::numbers::pi * i / row_bins;
            roots[i] = make_cuDoubleComplex(std::cos(angle), std::sin(angle));
        }
        std::array<signed char, bounded_gemm_rows * leaf_components> coefficients{};
        for (unsigned output = 0; output < leaf_components; ++output) {
            for (unsigned input = 0; input < leaf_components; ++input) {
                const unsigned j = output % leaf_bins;
                const unsigned n = input % leaf_bins;
                const bool output_imag = output >= leaf_bins;
                const bool input_imag = input >= leaf_bins;
                const double angle = -2. * std::numbers::pi * ((j * n) % leaf_bins) / leaf_bins;
                const double c = std::cos(angle);
                const double s = std::sin(angle);
                const double value = !output_imag && !input_imag ? c :
                    !output_imag && input_imag ? -s :
                    output_imag && !input_imag ? s : c;
                const int qvalue = static_cast<int>(std::llround(value * bounded_q));
                signed char digits[3]{};
                split_q20(qvalue, digits);
                for (unsigned limb = 0; limb < bounded_limb_count; ++limb) {
                    const unsigned row = limb * leaf_components + output;
                    coefficients[row + input * bounded_gemm_rows] = digits[limb];
                }
            }
        }
        check_cuda(cudaMemcpyAsync(d_bounded_roots, roots.data(), sizeof(roots), cudaMemcpyHostToDevice, stream),
                   "upload FP64 bounded DFT roots");
        check_cuda(cudaMemcpyAsync(d_bounded_coeff, coefficients.data(), sizeof(coefficients),
                                   cudaMemcpyHostToDevice, stream), "upload bounded INT8 coefficients");
        check_cuda(cudaStreamSynchronize(stream), "synchronize bounded DFT coefficients");
        bounded_initialized = true;
        return sizeof(roots) + sizeof(coefficients);
    }

    void fft(unsigned active) {
        pack_fft_rows<<<dim3((row_bins + 255) / 256, chunk_rows), 256, 0, stream>>>(d_raw, active, d_fft);
        check_cuda(cudaGetLastError(), "launch FFT input pack");
        check_fft(cufftExecC2C(plan, d_fft, d_fft, CUFFT_FORWARD), "cufftExecC2C");
    }

    void multiply(const __half* coefficients, const __half* input,
                  float* output, unsigned columns, float beta) {
        constexpr int m = leaf_components;
        const float alpha = 1.f;
        check_blas(cublasGemmEx(blas, CUBLAS_OP_N, CUBLAS_OP_N, m, int(columns), m,
            &alpha, coefficients, CUDA_R_16F, m, input, CUDA_R_16F, m,
            &beta, output, CUDA_R_32F, m, CUBLAS_COMPUTE_32F,
            CUBLAS_GEMM_DEFAULT_TENSOR_OP), "cublasGemmEx factored DFT");
    }

    void multiply_bounded(const signed char* coefficients, const signed char* input,
                          int* output, unsigned columns) {
        const int m = static_cast<int>(bounded_gemm_rows);
        const int k = static_cast<int>(leaf_components);
        const int n = static_cast<int>(columns * bounded_limb_count);
        const int alpha = 1;
        const int beta = 0;
        // Balanced base-128 digits bound every signed contraction by
        // 32*127^2, far below INT32_MAX; CUBLAS_COMPUTE_32I therefore retains
        // the complete short dot product exactly.
        check_blas(cublasGemmEx(blas, CUBLAS_OP_N, CUBLAS_OP_N, m, n, k,
            &alpha, coefficients, CUDA_R_8I, m, input, CUDA_R_8I, k,
            &beta, output, CUDA_R_32I, m, CUBLAS_COMPUTE_32I,
            CUBLAS_GEMM_DEFAULT_TENSOR_OP), "cublasGemmEx bounded INT8 DFT");
    }

};

CudaProjectionDevice::CudaProjectionDevice() : impl_(std::make_unique<Impl>()) {}
CudaProjectionDevice::~CudaProjectionDevice() = default;
CudaProjectionDevice::CudaProjectionDevice(CudaProjectionDevice&&) noexcept = default;
CudaProjectionDevice& CudaProjectionDevice::operator=(CudaProjectionDevice&&) noexcept = default;

bool CudaProjectionDevice::project(std::span<Sample> apertures, CudaProjectionKind kind,
                                   int first_bin, unsigned bin_count,
                                   CudaProjectionReceipt& receipt, std::string& error,
                                   CudaProjectionGuard guard) {
    receipt = {};
    error.clear();
    if (apertures.empty()) return true;
    static_assert(sizeof(Sample) == sizeof(cufftComplex));
    if (apertures.size() % row_bins != 0) {
        error = "CUDA projection expects complete 1024-bin aperture rows";
        return false;
    }
    const bool bounded = kind == CudaProjectionKind::bounded_matrix;
    const bool matrix = kind != CudaProjectionKind::fft;
    if (matrix && (bin_count == 0 || bin_count > row_bins)) {
        error = "CUDA matrix projection bin count must be in [1, 1024]";
        return false;
    }
    const std::size_t rows = apertures.size() / row_bins;
    for (std::size_t row = 0; row < rows; ++row) {
        const auto* p = apertures.data() + row * row_bins;
        for (unsigned i = 0; i < raw_samples; ++i) {
            if (!std::isfinite(p[i].real()) || !std::isfinite(p[i].imag()) ||
                std::abs(p[i].real()) > 1.0e12f || std::abs(p[i].imag()) > 1.0e12f) {
                error = "CUDA projection rejected non-finite or out-of-bound input samples";
                return false;
            }
        }
    }

    try {
        impl_->initialize();
        receipt.device = impl_->device_name;
        const auto stream = impl_->stream;
        const unsigned first = static_cast<unsigned>((first_bin % int(row_bins) + int(row_bins)) % int(row_bins));
        if (matrix) {
            if (!guard.reference_bins || guard.reference_bins > row_bins / 2 ||
                guard.first_reference_bin >= row_bins || !guard.exposure)
                throw std::runtime_error("CUDA matrix projection requires a valid conditioning reference");
            for (unsigned i = 0; i < guard.reference_bins; ++i)
                if ((guard.first_reference_bin + 2 * i + row_bins - first) % row_bins >= bin_count)
                    throw std::runtime_error("CUDA matrix projection omitted a noise reference bin");
            const auto upload_start = Clock::now();
            receipt.input_bytes += bounded ? impl_->initialize_bounded_matrix()
                                           : impl_->initialize_matrix();
            receipt.upload_seconds += seconds(upload_start);
        }
        // A longer coherent window can accumulate more correlated projection
        // error. Require a correspondingly clearer median reference before
        // rounding can influence a receiver score. The full FFT handles rows
        // outside this envelope, before score thresholds can hide the loss.
        // The bounded route also certifies downstream scores and can use
        // their explicit L2 allowance. The compensated route still uses the
        // tighter legacy projection-only criterion.
        const float inverse_relative_budget = matrix ? (bounded ? 16.f : 64.f) *
            std::sqrt(float(guard.exposure)) : 0.f;
        const unsigned processing_chunk = bounded ? impl_->bounded_processing_rows : chunk_rows;
        receipt.bounded_matrix_eligible = bounded;
        for (std::size_t offset = 0; offset < rows; offset += processing_chunk) {
            const unsigned active = static_cast<unsigned>(std::min<std::size_t>(processing_chunk, rows - offset));
            check_cuda(cudaEventRecord(impl_->upload_start_event, stream), "record projection upload start");
            check_cuda(cudaMemcpy2DAsync(impl_->d_raw, raw_samples * sizeof(cufftComplex),
                                        apertures.data() + offset * row_bins, row_bins * sizeof(Sample),
                                        raw_samples * sizeof(Sample), active, cudaMemcpyHostToDevice, stream),
                       "upload projection input");
            check_cuda(cudaEventRecord(impl_->upload_end_event, stream), "record projection upload end");
            receipt.input_bytes += std::size_t(active) * raw_samples * sizeof(Sample);

            const auto command_start = Clock::now();
            unsigned fallbacks = 0;
            if (!matrix) {
                impl_->fft(active);
            } else if (bounded) {
                std::array<int, bounded_chunk_rows> exponents{};
                std::array<float, bounded_chunk_rows> error_bounds{};
                bool chunk_eligible = true;
                double chunk_radius = 0.0;
                for (unsigned row = 0; row < active; ++row) {
                    const auto bound = bounded_error_for_row(apertures.data() + (offset + row) * row_bins);
                    exponents[row] = bound.exponent;
                    if (!bound.eligible) {
                        chunk_eligible = false;
                        // Force the established median-conditioning path to
                        // replace an unbounded row with the exact cuFFT result.
                        error_bounds[row] = std::numeric_limits<float>::max();
                        continue;
                    }
                    chunk_radius = std::max(chunk_radius, bound.radius);
                    const float rounded_up = static_cast<float>(bound.radius);
                    error_bounds[row] = static_cast<double>(rounded_up) < bound.radius
                        ? std::nextafter(rounded_up, std::numeric_limits<float>::infinity()) : rounded_up;
                }
                receipt.bounded_matrix_eligible = receipt.bounded_matrix_eligible && chunk_eligible;
                receipt.bounded_matrix_error_radius = std::max(receipt.bounded_matrix_error_radius,
                                                                chunk_radius);
                check_cuda(cudaMemcpyAsync(impl_->d_bounded_exponents, exponents.data(),
                    active * sizeof(int), cudaMemcpyHostToDevice, stream), "upload bounded DFT exponents");
                check_cuda(cudaMemcpyAsync(impl_->d_error_bound, error_bounds.data(),
                    active * sizeof(float), cudaMemcpyHostToDevice, stream), "upload bounded DFT error bounds");
                check_cuda(cudaMemsetAsync(impl_->d_fallback_count, 0, sizeof(unsigned), stream),
                           "reset bounded DFT fallback count");
                pack_bounded_matrix_rows<<<active, 256, 0, stream>>>(impl_->d_raw, impl_->d_bounded_roots,
                    impl_->d_bounded_exponents, impl_->d_bounded_input, active);
                check_cuda(cudaGetLastError(), "launch FP64 bounded DFT prefix");
                impl_->multiply_bounded(impl_->d_bounded_coeff, impl_->d_bounded_input,
                    impl_->d_bounded_product, active * families);
                finish_bounded_matrix_rows<<<active, 256, 0, stream>>>(impl_->d_bounded_product,
                    impl_->d_bounded_exponents, impl_->d_error_bound, impl_->d_output,
                    bin_count, first, guard.first_reference_bin, guard.reference_bins,
                    inverse_relative_budget, impl_->d_fallback_rows, impl_->d_fallback_count);
                check_cuda(cudaGetLastError(), "launch bounded DFT reconstruction and conditioning");
                check_cuda(cudaMemcpyAsync(&fallbacks, impl_->d_fallback_count, sizeof(fallbacks),
                                          cudaMemcpyDeviceToHost, stream), "read bounded DFT fallback count");
                check_cuda(cudaStreamSynchronize(stream), "synchronize bounded DFT conditioning");
                receipt.output_bytes += sizeof(fallbacks);
                receipt.matrix_fft_fallbacks += fallbacks;
                if (fallbacks) {
                    receipt.bounded_matrix_eligible = false;
                    impl_->fft(active);
                    replace_fallback_rows<<<active, 256, 0, stream>>>(impl_->d_output, impl_->d_fft,
                                                                       impl_->d_fallback_rows);
                    check_cuda(cudaGetLastError(), "launch bounded DFT exact FFT fallback");
                }
            } else {
                check_cuda(cudaMemsetAsync(impl_->d_fallback_count, 0, sizeof(unsigned), stream),
                           "reset DFT fallback count");
                pack_matrix_rows<<<active, 256, 0, stream>>>(impl_->d_raw, impl_->d_roots,
                    impl_->d_input_high, impl_->d_input_residual, impl_->d_exponents, impl_->d_error_bound);
                check_cuda(cudaGetLastError(), "launch factored DFT input pack");
                const unsigned columns = active * families;
                impl_->multiply(impl_->d_coeff_high, impl_->d_input_high, impl_->d_product, columns, 0.f);
                impl_->multiply(impl_->d_coeff_high, impl_->d_input_residual, impl_->d_correction, columns, 0.f);
                impl_->multiply(impl_->d_coeff_residual, impl_->d_input_high, impl_->d_correction, columns, 1.f);
                finish_matrix_rows<<<active, 256, 0, stream>>>(impl_->d_product, impl_->d_correction,
                    impl_->d_exponents, impl_->d_error_bound, impl_->d_output, bin_count, first,
                    guard.first_reference_bin, guard.reference_bins, inverse_relative_budget,
                    impl_->d_fallback_rows, impl_->d_fallback_count);
                check_cuda(cudaGetLastError(), "launch DFT conditioning check");
                check_cuda(cudaMemcpyAsync(&fallbacks, impl_->d_fallback_count, sizeof(fallbacks),
                                          cudaMemcpyDeviceToHost, stream), "read DFT fallback count");
                check_cuda(cudaStreamSynchronize(stream), "synchronize DFT conditioning check");
                receipt.output_bytes += sizeof(fallbacks);
                receipt.matrix_fft_fallbacks += fallbacks;
                if (fallbacks) {
                    impl_->fft(active);
                    replace_fallback_rows<<<active, 256, 0, stream>>>(impl_->d_output, impl_->d_fft,
                                                                       impl_->d_fallback_rows);
                    check_cuda(cudaGetLastError(), "launch DFT FFT fallback");
                }
            }
            // The conditioning readback above already waits for the command
            // when matrix projection has no replacement work. Only FFT paths
            // and chunks that launched replacement kernels need this wait.
            if (!matrix || fallbacks)
                check_cuda(cudaStreamSynchronize(stream), "synchronize projection command");
            float upload_milliseconds = 0.f;
            check_cuda(cudaEventElapsedTime(&upload_milliseconds, impl_->upload_start_event,
                                            impl_->upload_end_event), "measure projection upload");
            // Upload is the CUDA-event copy duration; command_seconds remains
            // host elapsed time and can overlap this asynchronous transfer.
            receipt.upload_seconds += upload_milliseconds * 1.0e-3;
            receipt.command_seconds += seconds(command_start);

            const auto read_start = Clock::now();
            const auto* output = matrix ? impl_->d_output : impl_->d_fft;
            auto* host_rows = apertures.data() + offset * row_bins;
            const auto read_band = [&](unsigned begin, unsigned bins) {
                if (!bins) return;
                check_cuda(cudaMemcpy2DAsync(host_rows + begin, row_bins * sizeof(Sample),
                                            output + begin, row_bins * sizeof(cufftComplex),
                                            bins * sizeof(Sample), active, cudaMemcpyDeviceToHost, stream),
                           "download projection output");
                receipt.output_bytes += std::size_t(active) * bins * sizeof(Sample);
            };
            if (matrix && !fallbacks && bin_count < row_bins) {
                const auto first_count = std::min(bin_count, row_bins - first);
                const auto wrapped_count = bin_count - first_count;
                for (unsigned row = 0; row < active; ++row) {
                    auto* begin = host_rows + row * row_bins;
                    std::fill(begin + wrapped_count, begin + first, Sample{});
                    std::fill(begin + first + first_count, begin + row_bins, Sample{});
                }
                read_band(first, first_count);
                read_band(0, wrapped_count);
            } else {
                read_band(0, row_bins);
            }
            check_cuda(cudaStreamSynchronize(stream), "synchronize projection readback");
            receipt.readback_seconds += seconds(read_start);
        }
        return true;
    } catch (const std::exception& e) {
        if (impl_->stream) (void)cudaStreamSynchronize(impl_->stream);
        error = e.what();
        return false;
    }
}

} // namespace datapump::matrix::detail
