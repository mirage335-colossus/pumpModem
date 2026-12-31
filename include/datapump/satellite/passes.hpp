#pragma once

#include "datapump/satellite/recovery.hpp"

#include <optional>
#include <span>
#include <vector>

namespace datapump::satellite {

inline constexpr double pass_forecast_seconds=7*86400.;

// For a common pass, elevation is the lower of the two stations' elevations.
// With a nonzero reception radius it also bounds the entire RX disk.
// Windows are clipped to the search interval when visibility continues
// beyond the available forecast. A continuously visible GEO satellite may
// have no meaningful next rise or culmination.
struct Pass {
    double start_utc, end_utc, peak_utc, peak_elevation_deg;
    bool continuous=false;
};

// Sensitivity to orbital error and station radius. Compare opposite phase
// displacements and, where available, a 3-D displacement scenario.
// Missing start/end means no reliable rising/setting crossing of the cutoff.
struct PassUncertainty {
    std::optional<double> start_seconds, rate_km_s;
    enum Source { elements, corrected, measured, mixed } source=elements;
    std::optional<double> orbit_rate_km_s, site_rate_km_s;
    bool historical=false; // archival sensitivity, not a probability
    std::optional<double> end_seconds;
};
// Normal areas use common ellipsoid height and projected velocity where
// known. Coarse FT location estimates additionally need a terrain allowance.
enum class AreaVelocity { conservative, projected_terrain };
// The downlink reference is culmination, or now for continuous visibility
// and the no-pass fallback. Multiply rate by the mode RF / c to obtain Hz.
PassUncertainty pass_uncertainty(const Orbit&,Site,double now,std::optional<Pass>,
    double minimum,unsigned radius_miles,Adjustment={},std::optional<Recovery::Spread> = {},
    AreaVelocity = AreaVelocity::conservative);

// Forecast up to seven days from from_utc. Results are sorted by start time.
// Evaluate on a coarse time grid, refine crossings and local maxima. A very
// short grazing window between grid samples can be missed.
std::vector<Pass> predict_passes(const Orbit&,Site,double from_utc,
    double horizon_seconds=pass_forecast_seconds,Adjustment={},double minimum_elevation_deg=5);
std::vector<Pass> predict_common_passes(const Orbit&,Site tx,Site rx,double from_utc,
    double horizon_seconds=pass_forecast_seconds,Adjustment={},double minimum_elevation_deg=5,
    unsigned reception_radius_miles=0);

// The next peak at or after now, or a continuously visible pass whose peak
// meets the threshold. Cache forecasts across display updates.
std::optional<Pass> next_excellent_pass(std::span<const Pass>,double now,
    double minimum_peak_deg=60);

} // namespace datapump::satellite
