#pragma once

#include "fsk_active_stream.hpp"

namespace datapump::fast::fsk::active {

struct StartupToneLimits {
    unsigned maximum_path_ticks;
    long double common_phase_rad_sqrt_s;
    long double sample_resolution;
    long double converter_half_support_seconds;
};

// Return the independently calibrated white-noise amplitude only after the
// received startup tones exclude every possible ordinary group phase.
std::optional<long double> confirm_startup_tones(const StreamStartup&,const AcquisitionConfig&,
    StartupToneLimits,std::stop_token={});

class ConstellationTerminal {
public:
    ConstellationTerminal(AcquisitionConfig,StartupToneLimits,long double noise_sigma);
    ~ConstellationTerminal();
    TerminalObservation observe(const StreamTerminal&,std::stop_token={});
    void interrupt() noexcept;
    std::size_t workspace_bytes() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

std::size_t startup_tone_workspace_bound(const AcquisitionConfig&) noexcept;

} // namespace datapump::fast::fsk::active
