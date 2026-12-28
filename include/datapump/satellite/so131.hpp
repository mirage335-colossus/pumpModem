#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace datapump::satellite {
// UNNE-1B. The existing flat 0 dBi planning reference is a hypothesis.
// No measured SO-131 EIRP, turn rate or deployed pattern is assumed known.
inline constexpr double so131_reference_watts=.25;

// SO-131-chirps.md, second Arkansas recording. The 1.30 jump slope
// measured away from the edges includes some relaxation. These are
// engineering hypotheses for the non-regenerative path, not settings
// read from a satellite. Its absolute frequency offset is independent.
inline constexpr double so131_gain=1.38;
inline constexpr double so131_tau_seconds=.51;
inline constexpr double so131_highpass_hz=1./(2.*std::numbers::pi*so131_tau_seconds);

// The relay model maps a frequency u to g*a*(u-b), where b is the
// preceding low-pass state. Invert it locally at each sample, including
// the keyed phase glides. When full inversion is impossible, advance the
// model with the *actual* bounded drive so the error does not accumulate.
// The public Matrix tone limits bound both drive and filter state.
class So131Precompensation {
    static constexpr double tau=2.*std::numbers::pi;
    const double a_, center_, low_, high_;
    double background_=0., phase_=0.;
    std::complex<float> previous_{};
public:
    So131Precompensation(double rate,double center,double low,double high)
        : a_(std::exp(-1./(rate*so131_tau_seconds))), center_(tau*center/rate),
          low_(tau*low/rate), high_(tau*high/rate) {}
    void reset() { background_=phase_=0.; previous_={}; }
    // Return the additional phase only. Apply ground radio Doppler
    // *after* this stage, since the spacecraft sees compensated RF.
    double correction(std::complex<float> sample) {
        if (sample==std::complex<float>{}) { reset(); return 0.; }
        if (previous_!=std::complex<float>{}) {
            const double x=std::arg(std::complex<double>(sample)*std::conj(std::complex<double>(previous_)))-center_;
            const double u=std::clamp(background_+x/(a_*so131_gain),low_,high_);
            background_+=(1.-a_)*(u-background_);
            phase_=std::remainder(phase_+(u-x),tau);
        }
        previous_=sample;
        return phase_;
    }
};

// AMSAT-EA overview v1.04 pp. 3–4, 11–14 and the ANS-340 report of
// roughly minute-spaced interruptions. Fit the 656-bit ephemeris to
// every third minute. Fill intervening minutes with a 49-byte POWER-sized
// burst. Stress a busy debug schedule with 448-bit time-series packets.
// Sequence, slot phase, preemption and actual packet rate are uncertain.
inline constexpr double so131_telemetry_period(bool stress) {return stress?30.:60.;}
inline double so131_slot_start(double utc,bool stress) {
    const double period=so131_telemetry_period(stress);
    constexpr double phase=15.; // Offset from the separate renewal hypothesis.
    return std::floor((utc-phase)/period)*period+phase;
}
inline double so131_telemetry_duration(double slot,bool stress) {
    const bool ephemeris=slot-std::floor(slot/180.)*180.<60.;
    return (stress?448.:ephemeris?656.:392.)/200.;
}
} // namespace datapump::satellite
