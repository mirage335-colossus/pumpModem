#pragma once

#include "noise-cover.hpp"
#include "radio-power.hpp"

#include <limits>

namespace matrix_detector_mockup {

inline constexpr double helper_mockup_high_pilot_hz = 2800.;

struct HelperBeacon {
    std::vector<IqSample> samples;
    double high_pilot_mw{};
    double low_pilot_mw{};
    double high_pilot_straight_mw{};
    double auxiliary_straight_mw{};
    double auxiliary_mean_mw{};
    double auxiliary_peak_mw{};
    double pilot_peak_mw{};
    bool pilot_admitted{};
};

// Render only Helper samples for a complete burst with an existing DATA and
// cover contribution. Preserve that contribution and the auxiliary cap. Use
// the strongest canonical pilot pair that fits the sampled CW power ceiling.
bool make_helper_beacon(std::span<const IqSample> base, const RadioPowerPlan& plan,
                        HelperBeacon& output, std::string* error = nullptr);

struct RadioLayout {
    RadioCoverBand cover_band{wide_radio_cover_band};
    bool helper_placement_ok{true};
    double sampled_stray_db{-std::numeric_limits<double>::infinity()};
};

// Use the widest guarded Matrix grid at the requested Helper-to-FSK ratio.
// An unresolved geometry stays visible in the linear simulation.
RadioLayout radio_layout(const RadioPowerSettings& settings);

struct HelperStrayMeasurement {
    double actual_db{-std::numeric_limits<double>::infinity()};
    double legacy_mix_db{-std::numeric_limits<double>::infinity()};
};

// Full-activity-burst FFT power in the protected DATA interval, including
// its skirts. Retain actual pilot levels for the previous −9 dB auxiliary
// ratio comparison. The counterfactual does not run pilot headroom admission.
HelperStrayMeasurement measure_helper_stray(const HelperBeacon& beacon,
                                           const RadioCoverBand& band, double fsk_reference_mw);

} // namespace matrix_detector_mockup
