#pragma once

namespace datapump::fast {
struct Profile;

// Doppler width is B = 2 sigma of diffuse fading about a separately searched
// carrier offset. A legacy law selector never grants specular-channel credit.
enum class SpreadEvolution { fixed, gaussian };

// Locally declared worst-case link conditions. No observed or realized
// channel values enter this declaration or select transmitter geometry.
struct ChannelAssumptions {
    double baseband_ppm = 0;
    double baseband_phase_rad_sqrt_s = 0;
    double shift_ppm = 0;
    double shift_phase_rad_sqrt_s = 0;
    bool shared_reference = false;
    double shift_hz = 0; // RF oscillator coordinate, never an audio carrier.
    double delay_ms = 0;
    double doppler_hz = 0;
    double selective_slow_depth = 0;
    double selective_fast_depth = 0;
    double margin = 1;
    SpreadEvolution spread_evolution = SpreadEvolution::fixed;
    // Common SSB translation to remove before the regular receiver. This
    // is an absolute captured-audio bound after RF planning margin.
    double ssb_capture_offset_hz = 0;

    bool operator==(const ChannelAssumptions&) const = default;
};

inline constexpr double ssb_capture_offset_limit_hz = 60.;

void validate(const ChannelAssumptions&);
inline bool requires_extended_training(const ChannelAssumptions& a) noexcept {
    return a.delay_ms>0.||a.doppler_hz>0.||a.selective_slow_depth>0.||a.selective_fast_depth>0.;
}
// Fixed local waveform compatibility, before source reads or DSP allocation.
// Delay is maximum differential support for an arbitrary diffuse power-delay
// profile; Doppler is its RMS-moment width, not a bounded frequency offset.
void validate_waveform_assumptions(const Profile&, const ChannelAssumptions&);
struct ChannelBounds {
    double clock_ppm;
    double frequency_hz;
    double delay_ms;
};

struct ReceiverAssumptionBounds {
    ChannelBounds requested;
    ChannelBounds admitted;
    bool sparse_search;
};

// Validates the requested limits against the selected native backend and
// returns its local search envelope, including hardware/model allowance.
ReceiverAssumptionBounds receiver_assumption_bounds(const Profile&, const ChannelAssumptions&);
void validate_receiver_assumptions(const Profile&, const ChannelAssumptions&);
}
