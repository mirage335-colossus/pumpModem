#pragma once

#include "datapump/satellite/orbit_error.hpp"
#include <cmath>

namespace datapump::gui::legacy_ui::detail {

// The former seven-day screen assumed 1 km + 1 km/day. Keep its displacement
// budget, even when published history supports a longer listen-only window.
inline constexpr double ft4_prediction_max_km=8.;
inline constexpr double ft4_prediction_future_tolerance_seconds=86400.;
inline constexpr double ft4_prediction_max_doppler_error_hz=250.;

inline bool ft4_prediction_age(const satellite::Orbit& orbit,double age_seconds,bool validated_fit) {
    return std::isfinite(age_seconds)&&age_seconds>=-ft4_prediction_future_tolerance_seconds&&
        (validated_fit||satellite::forecast_displacement(orbit,age_seconds).km<=ft4_prediction_max_km);
}

// The panel also verifies a scannable direct LEO preset and the entire
// interval's age. Its measured error includes any validated fit's residual.
inline bool ft4_prediction_quality(const satellite::Orbit& orbit,double element_age_seconds,
                                  bool validated_fit,double minimum_elevation_deg,
                                  double start_elevation_deg,double end_elevation_deg,
                                  double max_doppler_error_hz) {
    return ft4_prediction_age(orbit,element_age_seconds,validated_fit)&&
        std::isfinite(minimum_elevation_deg)&&
        std::isfinite(start_elevation_deg)&&start_elevation_deg>=minimum_elevation_deg&&
        std::isfinite(end_elevation_deg)&&end_elevation_deg>=minimum_elevation_deg&&
        std::isfinite(max_doppler_error_hz)&&
        max_doppler_error_hz>=0&&max_doppler_error_hz<=ft4_prediction_max_doppler_error_hz;
}
}
