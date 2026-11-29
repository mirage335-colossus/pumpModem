#pragma once

#include "datapump/helper_carrier.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <optional>
#include <span>
#include <string>

namespace matrix_detector_mockup {

enum class CoverPowerMode { Off, Absolute, RelativeToFsk, ObserverGoal };
enum class BeaconMode { Off, BeaconOnly, WithFsk, WithIdleFsk };

constexpr bool radio_sends_data(BeaconMode mode) {
    return mode == BeaconMode::Off || mode == BeaconMode::WithFsk;
}

constexpr bool radio_sends_fsk(BeaconMode mode) {
    return radio_sends_data(mode) || mode == BeaconMode::WithIdleFsk;
}

struct RadioCoverBand {
    double flat_lower_hz;
    double flat_upper_hz;
    double transition_hz; // Width of each raised-cosine voltage transition.

    constexpr double observer_bins() const {
        // The mean squared transition voltage is 3/8 of flat-band power.
        // A 160 ms rectangular matched bin has a noise bandwidth of 6.25 Hz.
        const double equivalent_hz = flat_upper_hz - flat_lower_hz + 2. * transition_hz * (3. / 8.);
        return equivalent_hz * .160;
    }
};

inline constexpr RadioCoverBand wide_radio_cover_band{450., 2650., 200.};
inline constexpr RadioCoverBand shared_radio_cover_band{1475., 2275., 50.};
inline constexpr double nominal_observer_bins = wide_radio_cover_band.observer_bins();

constexpr RadioCoverBand radio_cover_band(BeaconMode mode) {
    return mode == BeaconMode::Off ? wide_radio_cover_band : shared_radio_cover_band;
}

struct RadioPowerSettings {
    double full_output_mw{100000.}; // Full radio output calibrated with a steady tone.
    double fsk_mw{1.};              // Mean emitted power of one active FSK tone.
    BeaconMode beacon{BeaconMode::Off};
    CoverPowerMode cover_mode{CoverPowerMode::Off};
    double cover_value{};          // Integrated mW, ratio to FSK, or cover minus tone in dB.
    double auxiliary_cap_db{6.};   // Straight-carrier power relative to the FSK reference.
    double fsk_stray_limit_db{-30.}; // Integrated Helper stray power in the protected DATA band.
};

struct RadioPowerPlan {
    double fsk_mw{};
    double cover_mw{};
    double pilot_reference_mw{};   // Peak reference for the pair before allocating headroom.
    double auxiliary_straight_mw{}; // Independent auxiliary allocation before native modulation and gates.
    double nominal_total_mw{};      // FSK and cover means plus auxiliary straight power, before pilots.
    double full_output_mw{};
    double fsk_reference_mw{}; // Reference for cover sizing, including BeaconOnly.

    bool average_over_reference() const {
        const double remaining_mw = full_output_mw - auxiliary_straight_mw;
        return fsk_mw > remaining_mw || cover_mw > remaining_mw - fsk_mw;
    }
};

struct RadioDrivePlan {
    RadioPowerPlan power;
    double mean_mw{};
    double sampled_peak_mw{};
    double required_pep_mw{};
    unsigned peak_oversampling{1};

    // Multiply the calibrated sqrt(mW) samples by this gain for unit peak
    // drive when unit amplitude represents the recommended radio PEP.
    double unit_peak_gain() const { return 1. / std::sqrt(required_pep_mw); }

    // The peak drive needed if the radio keeps its existing calibration.
    // A value above one means that reference cannot supply both powers.
    double reference_peak_amplitude() const {
        return std::sqrt(required_pep_mw) / std::sqrt(power.full_output_mw);
    }
};

enum class RadioPeakModel { Sampled, ShapedBurst };

// The active Helper-off composite is already in sqrt(mW). A shaped burst
// uses a denser periodic digital reconstruction grid.
std::optional<RadioDrivePlan> estimate_radio_drive(std::span<const std::complex<float>> emitted,
                                                  const RadioPowerPlan& power, RadioPeakModel model);

// A zero observer_bins selects the nominal value for the current beacon mode.
inline bool resolve_radio_power(const RadioPowerSettings& settings, RadioPowerPlan& plan,
                                std::string* error = nullptr, double observer_bins = 0.) {
    const auto reject = [error](const char* message) {
        if (error) *error = message;
        return false;
    };
    if (!std::isfinite(settings.full_output_mw) || settings.full_output_mw <= 0. ||
        !std::isfinite(settings.fsk_mw) || settings.fsk_mw <= 0.) {
        return reject("Full output and FSK reference power must be finite and positive.");
    }

    RadioPowerPlan resolved;
    resolved.full_output_mw = settings.full_output_mw;
    resolved.fsk_reference_mw = settings.fsk_mw;
    resolved.fsk_mw = radio_sends_fsk(settings.beacon) ? settings.fsk_mw : 0.;
    switch (settings.beacon) {
    case BeaconMode::Off:
        break;
    case BeaconMode::BeaconOnly:
    case BeaconMode::WithFsk:
    case BeaconMode::WithIdleFsk: {
        if (!std::isfinite(settings.auxiliary_cap_db) || settings.auxiliary_cap_db > 6.) {
            return reject("The auxiliary ceiling must be finite and at most +6 dB relative to FSK.");
        }
        if (!std::isfinite(settings.fsk_stray_limit_db)) {
            return reject("The FSK-band Helper stray limit must be finite.");
        }
        resolved.pilot_reference_mw = settings.full_output_mw;
        const long double auxiliary_ceiling = static_cast<long double>(settings.fsk_mw) *
            std::pow(10.L, settings.auxiliary_cap_db / 10.L);
        const double reference_allocation = settings.full_output_mw * datapump::helper::auxiliary_power_fraction;
        resolved.auxiliary_straight_mw = static_cast<double>(std::min(auxiliary_ceiling,
            static_cast<long double>(reference_allocation)));
        break;
    }
    default:
        return reject("Unknown beacon mode.");
    }

    long double cover_mw = 0.;
    switch (settings.cover_mode) {
    case CoverPowerMode::Off:
        break;
    case CoverPowerMode::Absolute:
    case CoverPowerMode::RelativeToFsk:
        if (!std::isfinite(settings.cover_value) || settings.cover_value < 0.) {
            return reject("Cover power must be finite and nonnegative.");
        }
        cover_mw = settings.cover_value;
        if (settings.cover_mode == CoverPowerMode::RelativeToFsk) {
            cover_mw *= settings.fsk_mw;
            if (settings.cover_value > 0. && cover_mw == 0.) {
                return reject("The requested cover power is below the simulator's numeric range.");
            }
        }
        break;
    case CoverPowerMode::ObserverGoal:
        if (observer_bins == 0.) observer_bins = radio_cover_band(settings.beacon).observer_bins();
        if (!std::isfinite(settings.cover_value) || !std::isfinite(observer_bins) || observer_bins <= 0.) {
            return reject("The cover goal must be finite and the observer bandwidth must be positive.");
        }
        cover_mw = static_cast<long double>(settings.fsk_mw) * observer_bins *
            std::pow(10.L, static_cast<long double>(settings.cover_value) / 10.L);
        if (cover_mw < std::numeric_limits<double>::min()) {
            return reject("The cover goal calls for power below the simulator's numeric range.");
        }
        break;
    default:
        return reject("Unknown cover power mode.");
    }

    const long double total_mw = cover_mw + resolved.fsk_mw + resolved.auxiliary_straight_mw;
    if (!std::isfinite(total_mw) || total_mw > std::numeric_limits<double>::max()) {
        return reject("The requested transmit power exceeds the simulator's numeric range.");
    }
    resolved.cover_mw = static_cast<double>(cover_mw);
    if (cover_mw > 0. && resolved.cover_mw == 0.) {
        return reject("The requested cover power is below the simulator's numeric range.");
    }
    resolved.nominal_total_mw = static_cast<double>(total_mw);
    plan = resolved;
    if (error) error->clear();
    return true;
}

} // namespace matrix_detector_mockup
