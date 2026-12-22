#pragma once

#include <cmath>

namespace datapump::satellite {
// Local RS-44 return-frequency estimate from the Cedar Park / Highland
// observations on 22 December 2026. It includes unresolved receiver and
// translator errors, so this is an overridable tuning cue, never orbit data.
inline constexpr double rs44_reference_rx_trim_hz=-2600.;

// Keep nominal and field-observed CW centers as separate hypotheses. This
// qualifies only the identified beacon plan, leaving the gap between the
// windows and every other spacecraft/frequency subject to the original gate.
inline bool beacon_bias_in_window(int norad,double frequency_hz,double bias_hz,double radius_hz) {
    if(!std::isfinite(bias_hz)||!std::isfinite(radius_hz)||radius_hz<0)return false;
    return std::abs(bias_hz)<=radius_hz ||
        (norad==44909&&frequency_hz==435605000.&&
         std::abs(bias_hz-rs44_reference_rx_trim_hz)<=radius_hz);
}
}
