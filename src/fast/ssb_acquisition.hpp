#pragma once

#include <complex>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace datapump::fast::detail {

inline constexpr double ssb_maximum_tracking_clock_ratio = .001;
inline constexpr std::size_t ssb_maximum_path_atoms = 18;
inline constexpr double ssb_research_doppler_bound_hz = 280.;

struct SsbAcquisitionView {
    std::uint64_t first_center_input_tick;
    std::size_t stride;
    std::span<const std::complex<double>> samples;
};

struct SsbCenterRange {
    std::uint64_t first;
    std::uint64_t past_last;
};

struct SsbAcquisitionAtom {
    // Delay in nominal input ticks relative to the resolved waveform epoch.
    double delay_ticks;
    double frequency_hz;
    std::complex<double> gain;
};

struct SsbAcquisitionDiagnostics {
    double public_holdout_nmse = 0.;
};

struct SsbAcquisitionLock {
    // The source origin is represented on the nominal time scale relative to
    // this reference. At t input ticks relative to the reference, a source
    // symbol k for atom a is centered at (epoch + delay + (k+R)*Fs/baud)
    // / (1 + clock_ratio_error). Gains and carrier phase are at t = 0.
    std::uint64_t reference_input_tick;
    double epoch_from_reference_ticks;
    double clock_ratio_error;
    std::vector<SsbAcquisitionAtom> atoms;
    SsbAcquisitionDiagnostics diagnostics;
};

} // namespace datapump::fast::detail
