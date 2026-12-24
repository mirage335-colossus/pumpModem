#pragma once

#include <cmath>

namespace datapump::gui::legacy_ui::detail {

// Empirical admission limits for a live satellite FT4 frequency-scale
// sample. The surrounding panel separately verifies that a direct LEO
// preset is actually scannable and that both frame endpoints are visible.
inline constexpr double ft4_prediction_max_age_seconds=7*86400.;
inline constexpr double ft4_prediction_future_tolerance_seconds=86400.;
inline constexpr double ft4_prediction_max_doppler_error_hz=250.;

inline bool ft4_prediction_quality(double element_age_seconds,bool validated_fit,
                                  double minimum_elevation_deg,
                                  double start_elevation_deg,double end_elevation_deg,
                                  double max_doppler_error_hz) noexcept {
    return std::isfinite(element_age_seconds)&&
        element_age_seconds>=-ft4_prediction_future_tolerance_seconds&&
        (validated_fit||element_age_seconds<=ft4_prediction_max_age_seconds)&&
        std::isfinite(minimum_elevation_deg)&&
        std::isfinite(start_elevation_deg)&&start_elevation_deg>=minimum_elevation_deg&&
        std::isfinite(end_elevation_deg)&&end_elevation_deg>=minimum_elevation_deg&&
        std::isfinite(max_doppler_error_hz)&&
        max_doppler_error_hz>=0&&max_doppler_error_hz<=ft4_prediction_max_doppler_error_hz;
}
}
