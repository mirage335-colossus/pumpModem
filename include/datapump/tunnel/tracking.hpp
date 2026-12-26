#pragma once

#include <array>
#include <span>

namespace datapump::tunnel {

// Removes a bounded residual carrier error from real USB-D audio. The signal
// is converted to its analytic form with a short, fixed Hilbert FIR before
// the time-varying phase rotation. No samples are retained beyond the FIR.
class SidebandTracker {
public:
    void reset() noexcept;
    // start_hz and end_hz are residual carrier errors at the beginning and
    // end of this block. They must be finite and within +/-500 Hz.
    void correct(std::span<float> pcm,double start_hz,double end_hz);

private:
    static constexpr unsigned taps=255;
    std::array<float,taps> delay_{};
    std::array<double,taps> phase_delay_{};
    unsigned write_=0;
    double phase_=0;
};

// Tune an SSB-D dial to keep a downconverted FM carrier about 550 Hz above
// the dial. Small Doppler changes leave the dial fixed through a slow stripe.
double sideband_dial(double now_hz,double ahead_hz,double held_hz);

} // namespace datapump::tunnel
