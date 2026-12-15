#pragma once

#include "matrix/coherent.hpp"

namespace datapump::matrix::detail {

// First-order low-SNR likelihood under two equal-power diffuse rays.
// Preserve the independent energy and coherent decisions when the assumed
// covariance does not match the propagation.
class StatisticalModel {
public:
    StatisticalModel(double tone_seconds, double delay_seconds, double doppler_width_hz);
    Maximum score(std::span<const Sample> spectra, const Hypothesis&, std::span<const Tone>,
                  std::size_t tone_samples, PhaseTrial = {}) const;

private:
    static constexpr unsigned lag_count = 8;
    static constexpr unsigned differences = 2 * grid_positions - 1;
    std::array<std::array<Sample, differences>, lag_count> weights_{};
    double scatter_phase_per_tone_{};
};

} // namespace datapump::matrix::detail
