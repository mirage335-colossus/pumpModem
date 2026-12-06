#pragma once

#include "fsk_active_stream.hpp"

namespace datapump::fast::fsk::active {

inline constexpr long double startup_calibration_fraction=.5L;

enum class TerminalEnvelope { affine, quadratic, quartic, diffuse };

struct StartupToneLimits {
    unsigned maximum_path_ticks;
    long double common_phase_rad_sqrt_s;
    long double sample_resolution;
    long double converter_half_support_seconds;
    bool moving_path{};
    TerminalEnvelope terminal_envelope=TerminalEnvelope::affine;
    double diffuse_width_hz{};
};

// Return the independently calibrated noise amplitude after a separate
// addressed synchronization word verifies the opening proposal.
std::optional<long double> confirm_startup_tones(const StreamStartup&,const AcquisitionConfig&,
    StartupToneLimits,std::stop_token={},const SymbolObserver& preamble_observer={});

class ConstellationTerminal {
public:
    ConstellationTerminal(AcquisitionConfig,StartupToneLimits,long double noise_sigma,
                          detail::WaveformContext,double startup_carrier_hz);
    ~ConstellationTerminal();
    TerminalObservation observe(const StreamTerminal&,std::stop_token={});
    detail::CompletionWatch::Lock observe_activity(NativeSupport);
    void interrupt() noexcept;
    std::size_t workspace_bytes() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

std::size_t startup_tone_workspace_bound(const AcquisitionConfig&) noexcept;

} // namespace datapump::fast::fsk::active
