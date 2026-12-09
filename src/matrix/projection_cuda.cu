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
constexpr float correction_scale = 2048.f;
constexpr float correction_inverse = 1.f / correction_scale;
using Clock = std::chrono::steady_clock;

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
    int* d_exponents = nullptr;
    float* d_error_bound = nullptr;
    unsigned* d_fallback_rows = nullptr;
    unsigned* d_fallback_count = nullptr;
    float* d_product = nullptr;
    float* d_correction = nullptr;
    void* d_fft_work = nullptr;
    cudaStream_t stream = nullptr;
    cufftHandle plan = 0;
    cublasHandle_t blas = nullptr;
    std::size_t fft_work_bytes = 0;
    int device_id = -1;
    bool initialization_started = false;
    bool initialized = false;
    bool matrix_initialization_started = false;
    bool matrix_initialized = false;
    bool supports_tensor = false;
    std::string device_name;

    ~Impl() {
        if (blas) (void)cublasDestroy(blas);
        if (plan) (void)cufftDestroy(plan);
        if (stream) (void)cudaStreamDestroy(stream);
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

        check_fft(cufftCreate(&plan), "cufftCreate");
        check_fft(cufftSetAutoAllocation(plan, 0), "cufftSetAutoAllocation");
        int length = row_bins;
        check_fft(cufftMakePlanMany(plan, 1, &length, nullptr, 1, row_bins,
                                    nullptr, 1, row_bins, CUFFT_C2C, chunk_rows,
                                    &fft_work_bytes), "cufftMakePlanMany");
        check_cuda(cudaStreamCreateWithFlags(&stream, cudaStreamNonBlocking), "create projection stream");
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

        allocate(d_output, chunk_rows * row_bins, "allocate matrix projection output");
        allocate(d_roots, raw_samples, "allocate FFT prefix roots");
        allocate(d_input_high, input_size, "allocate matrix input");
        allocate(d_input_residual, input_size, "allocate matrix input residual");
        allocate(d_coeff_high, coefficient_size, "allocate DFT coefficients");
        allocate(d_coeff_residual, coefficient_size, "allocate DFT coefficient residual");
        allocate(d_exponents, chunk_rows, "allocate projection exponents");
        allocate(d_error_bound, chunk_rows, "allocate projection conditioning bounds");
        allocate(d_fallback_rows, chunk_rows, "allocate fallback rows");
        allocate(d_fallback_count, 1, "allocate fallback counter");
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
    if (kind == CudaProjectionKind::matrix && (bin_count == 0 || bin_count > row_bins)) {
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
        const bool matrix = kind == CudaProjectionKind::matrix;
        const unsigned first = static_cast<unsigned>((first_bin % int(row_bins) + int(row_bins)) % int(row_bins));
        if (matrix) {
            if (!guard.reference_bins || guard.reference_bins > row_bins / 2 ||
                guard.first_reference_bin >= row_bins || !guard.exposure)
                throw std::runtime_error("CUDA matrix projection requires a valid conditioning reference");
            for (unsigned i = 0; i < guard.reference_bins; ++i)
                if ((guard.first_reference_bin + 2 * i + row_bins - first) % row_bins >= bin_count)
                    throw std::runtime_error("CUDA matrix projection omitted a noise reference bin");
            const auto upload_start = Clock::now();
            receipt.input_bytes += impl_->initialize_matrix();
            receipt.upload_seconds += seconds(upload_start);
        }
        // A longer coherent window can accumulate more correlated projection
        // error. Require a correspondingly clearer median reference before
        // rounding can influence a receiver score. The full FFT handles rows
        // outside this envelope, before score thresholds can hide the loss.
        const float inverse_relative_budget = matrix ? 64.f * std::sqrt(float(guard.exposure)) : 0.f;
        for (std::size_t offset = 0; offset < rows; offset += chunk_rows) {
            const unsigned active = static_cast<unsigned>(std::min<std::size_t>(chunk_rows, rows - offset));
            const auto upload_start = Clock::now();
            check_cuda(cudaMemcpy2DAsync(impl_->d_raw, raw_samples * sizeof(cufftComplex),
                                        apertures.data() + offset * row_bins, row_bins * sizeof(Sample),
                                        raw_samples * sizeof(Sample), active, cudaMemcpyHostToDevice, stream),
                       "upload projection input");
            check_cuda(cudaStreamSynchronize(stream), "synchronize projection upload");
            receipt.upload_seconds += seconds(upload_start);
            receipt.input_bytes += std::size_t(active) * raw_samples * sizeof(Sample);

            const auto command_start = Clock::now();
            unsigned fallbacks = 0;
            if (!matrix) {
                impl_->fft(active);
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
            check_cuda(cudaStreamSynchronize(stream), "synchronize projection command");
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
