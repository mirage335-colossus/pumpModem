#pragma once

#include "fsk_compatibility.hpp"
#include "search_fft.hpp"
#include <complex>
#include <cstddef>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::fast::detail {

class FskSpectrumPlan;

// One scratch owner per concurrent window. This stores no acquisition state.
class FskSpectrumScratch {
public:
    std::size_t workspace_bytes() const noexcept;
private:
    friend class FskSpectrumPlan;
    std::vector<std::complex<double>> transform_;
    std::vector<double> powers_;
};

// Immutable FFT proposal geometry. The actual detector and its compatibility
// certificate use finite real-sample projections, not these interpolated bins.
class FskSpectrumPlan {
public:
    FskSpectrumPlan(const Profile&,const FskCompatibility&,std::stop_token={});
    // Allocate once before receiving windows. A prepared scratch may be reused
    // by plans with the same transform size; analyze() itself never allocates.
    void prepare(FskSpectrumScratch&,std::stop_token={}) const;
    // Exactly full_count samples are observed; only the certificate's core is
    // transformed. No additional taper, resampling or missing-input padding.
    // The returned nonnegative-frequency powers include DC and Nyquist and are
    // |FFT|^2/core_count^2, without doubling interior bins. The span remains
    // valid until scratch is reused/destroyed. Cancellation returns no span;
    // invalid geometry or nonfinite input/output throws, including guard input.
    std::optional<std::span<const double>> analyze(std::span<const float> full_window,
        FskSpectrumScratch&,std::stop_token={}) const;
    std::size_t full_count() const noexcept {return full_count_;}
    std::size_t transform_size() const noexcept {return transform_size_;}
    std::size_t positive_bin_count() const noexcept {return transform_size_/2+1;}
    double df() const noexcept {return bin_hz_;}
    double bin_hz() const noexcept {return bin_hz_;}
    // Scratch requirement and immutable plan allocation are separate charges.
    std::size_t workspace_bound() const noexcept;
    std::size_t workspace_bytes() const noexcept;
private:
    const std::size_t full_count_,core_first_,core_count_,transform_size_;
    const double bin_hz_,power_scale_;
    const modem::detail::search_fft::DoublePlan fft_;
};

} // namespace datapump::fast::detail
