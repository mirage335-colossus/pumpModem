#pragma once
#include "datapump/modem.hpp"
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace datapump::tuning {
inline constexpr double minimum_bandwidth_hz = modem::minimum_bandwidth_hz;
inline constexpr double maximum_bandwidth_hz = modem::maximum_bandwidth_hz;
// Static radial Doppler calculator. Positive velocity means receding and
// lowers the physical carrier. This is not transmit precompensation or drift
// tracking; a reflected path's effective radial velocity is supplied by the
// caller, without an automatic round-trip multiplier.
struct Doppler {
    double velocity_c = 0;
    double frequency_ratio = 1;
    double frequency_shift_percent = 0;
    std::string canonical = "0.000000c";
};
// Accept c, knots, mph, kph or a signed frequency shift in percent (%).
// Velocity must be strictly below light speed; the shifted carrier must remain
// positive. Canonical text uses c and preserves the parsed double precision.
Doppler parse_doppler(std::string_view text);
double doppler_carrier_hz(double configured_physical_carrier_hz, const Doppler& doppler);
// Illustrative residual clock error and Wiener phase diffusion for simulation,
// not measured device specifications. GPS discipline alone does not establish
// short-term phase stability; the underlying oscillator and loop also matter.
struct OscillatorPreset {
    std::string_view id;
    std::string_view name;
    double clock_error_ppm = 100;
    double phase_noise_degrees_per_sqrt_second = .5;
    // RF-only radio references cannot describe the independent audio clock.
    bool baseband_supported = true;
};
std::span<const OscillatorPreset> oscillator_presets();
OscillatorPreset parse_oscillator_preset(std::string_view name);
// Delay and Doppler spread are channel dispersion, separate from radial motion.
struct SpreadPreset {
    std::string_view id, name;
    double delay_ms, doppler_hz;
    bool default_perturbation;
    // Bounded selections interpret doppler_hz as their deterministic limit;
    // Gaussian rays interpret it as the full 2-sigma spectral width.
    enum class DopplerLaw { bounded, gaussian_rays } doppler_law = DopplerLaw::bounded;
};
std::span<const SpreadPreset> spread_presets();
SpreadPreset parse_spread_preset(std::string_view name);
inline constexpr SpreadPreset fast_hf_common_spread{"ft8-disturbed","HF common 1Hz 2ms",2.,1.,false,
    SpreadPreset::DopplerLaw::gaussian_rays};
inline constexpr SpreadPreset fast_acoustic_worst_spread{"acoustic-worst","Acoustic worst 0.5Hz 35ms",35.,.5,false,
    SpreadPreset::DopplerLaw::gaussian_rays};
inline SpreadPreset parse_fast_spread_preset(std::string_view id) {
    if(id==fast_acoustic_worst_spread.id||id==fast_acoustic_worst_spread.name)return fast_acoustic_worst_spread;
    return id==fast_hf_common_spread.id?fast_hf_common_spread:parse_spread_preset(id);
}
}
