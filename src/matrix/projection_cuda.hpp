#pragma once

#include "datapump/matrix/modem.hpp"

#include <memory>
#include <span>
#include <string>

namespace datapump::matrix::detail {

enum class CudaProjectionKind { fft, matrix, bounded_matrix };

struct CudaProjectionGuard {
    unsigned first_reference_bin = 0;
    unsigned reference_bins = 0;
    unsigned exposure = 0;
};

struct CudaProjectionReceipt {
    std::size_t input_bytes = 0;
    std::size_t output_bytes = 0;
    double upload_seconds = 0;
    double command_seconds = 0;
    double readback_seconds = 0;
    std::size_t matrix_fft_fallbacks = 0;
    // True only when the whole call used bounded integer matrix contractions
    // without a cuFFT row fallback and every row stayed in its certified
    // finite/normal operating range. The radius is a uniform absolute complex
    // error bound in the input's original scale, including FloatPlan reference
    // roundoff; it is zero when the bounded path was not eligible.
    bool bounded_matrix_eligible = false;
    double bounded_matrix_error_radius = 0;
    std::string device;
};

// Receiver-owned, bounded CUDA projection workspace. Construction is cheap;
// CUDA resources are acquired lazily by the first projection call.
class CudaProjectionDevice {
public:
    CudaProjectionDevice();
    ~CudaProjectionDevice();
    CudaProjectionDevice(const CudaProjectionDevice&) = delete;
    CudaProjectionDevice& operator=(const CudaProjectionDevice&) = delete;
    CudaProjectionDevice(CudaProjectionDevice&&) noexcept;
    CudaProjectionDevice& operator=(CudaProjectionDevice&&) noexcept;

    // Each input row is 1024 complex floats; its first 512 values are raw
    // samples. FFT replaces each row with all 1024 unscaled forward bins.
    // Matrix replaces it with the selected wrapped signed-bin interval and
    // zeros every other bin. `bin_count` is ignored for FFT.
    bool project(std::span<Sample> apertures, CudaProjectionKind kind,
                 int first_bin, unsigned bin_count,
                 CudaProjectionReceipt& receipt, std::string& error,
                 CudaProjectionGuard guard = {});

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix::detail
