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

// 29 December compensated pass, rounded early fit. Keep the original
// constants above for replay of the archival 32-position transmitter.
// These are command limits even when the desired downlink grid is narrower.
inline constexpr double so131_low_hz=-1000., so131_high_hz=937.5;
inline constexpr double so131_max_bias_hz=62.5;
inline constexpr double so131_fitted_gain=1.25, so131_fitted_tau_seconds=.555;
inline constexpr double so131_fitted_highpass_hz=1./(2.*std::numbers::pi*so131_fitted_tau_seconds);
// Regularize the inverse's slow correction so a weaker or absent relay
// high-pass does not turn accumulated compensation into a large new chirp.
// This is a transmitter choice, distinct from the fitted spacecraft pole.
inline constexpr double so131_inverse_leak_seconds=1.11;

// The relay hypothesis maps a frequency u to g*a*(u-b), where b is the
// preceding low-pass state. The archival inverse follows that pole.
// The narrow path leaks its estimate to remain useful if relaxation
// weakens. Both follow the keyed phase glides and update from the actual
// bounded drive. Public Matrix limits bound drive and estimated state.
class So131Precompensation {
    static constexpr double tau=2.*std::numbers::pi;
    const bool narrow_;
    const double a_, center_, low_, high_, gain_, radians_, slew_, leak_;
    double background_=0., phase_=0., shift_=0., destination_=0.;
    std::complex<float> previous_{};
    bool whole_word_=false;
public:
    So131Precompensation(double rate,double center,double low,double high,bool narrow=false)
        : narrow_(narrow), a_(std::exp(-1./(rate*(narrow?so131_fitted_tau_seconds:so131_tau_seconds)))),
          center_(tau*center/rate), low_(tau*low/rate), high_(tau*high/rate),
          gain_(narrow?so131_fitted_gain:so131_gain), radians_(tau/rate),
          slew_(1.-std::exp(-1./(.008*rate))),
          leak_(narrow?std::exp(-1./(rate*so131_inverse_leak_seconds)):1.) {}
    void reset() { background_=phase_=shift_=destination_=0.; previous_={}; whole_word_=false; }
    bool narrow() const { return narrow_; }
    double background_hz() const { return background_/radians_; }
    bool whole_word() const { return whole_word_; }
    struct Forecast { double decay, frequency_gain; };
    // Exact flat-hold recurrence before limiting. The forecast is affine
    // in a common target offset and uses the same leakage as correction().
    Forecast forecast(double seconds) const {
        const double samples=seconds*tau/radians_;
        if (leak_==1.) return {1.,samples*(1.-a_)/(a_*gain_)};
        const double decay=std::pow(leak_,samples);
        return {decay,(1.-decay)*leak_*(1.-a_)/((1.-leak_)*a_*gain_)};
    }
    double command_scale() const { return 1./(a_*gain_); }
    // A keyed phase turn has a known frequency area. Its short glide
    // is approximated as an impulse only in the bounded preview.
    double phase_background_hz(double cycles) const {
        return cycles*tau/radians_*leak_*(1.-a_)/(a_*gain_);
    }
    void section_offset(double hz,bool whole=false) {
        whole_word_=whole;
        destination_=radians_*std::clamp(hz,-so131_max_bias_hz,so131_max_bias_hz);
        if (previous_==std::complex<float>{}) shift_=destination_;
    }
    // Return the additional phase only. Apply ground radio Doppler
    // *after* this stage, since the spacecraft sees compensated RF.
    double correction(std::complex<float> sample) {
        // A train starts with a zero-amplitude ramp sample after the
        // first section has already been planned.
        if (sample==std::complex<float>{}) {
            if (previous_!=std::complex<float>{}) reset();
            return 0.;
        }
        if (previous_!=std::complex<float>{}) {
            const double x=std::arg(std::complex<double>(sample)*std::conj(std::complex<double>(previous_)))-center_;
            shift_+=slew_*(destination_-shift_);
            const double u=std::clamp(background_+(x+shift_)/(a_*gain_),low_,high_);
            background_=(background_+(1.-a_)*(u-background_))*leak_;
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
