#pragma once

#include <cmath>

namespace datapump::satellite {
// FUNcube-1 operators report a cold receiver passband up to 15 kHz
// higher. This is a possible displacement, never an automatic TX command.
inline constexpr double cold_uplink_shift_hz(int norad) {
    return norad==39444?15000.:0.;
}

// Local RS-44 return-frequency estimate from the Cedar Park / Highland
// observations on 22 December 2026. It includes unresolved receiver and
// translator errors, so this is an overridable tuning cue, never orbit data.
inline constexpr double rs44_reference_rx_trim_hz=-2600.;

inline bool rs44_beacon(int norad,double hz) {return norad==44909&&hz==435605000.;}
inline constexpr double rs44_earlier_rx_trim_hz=-1900.;
inline constexpr double beacon_search_radius_hz=500.;
inline constexpr double packet_phase_limit_s=180.;
inline constexpr bool sonate_packet(int norad,double hz) {
    return norad==59112&&hz==145825000.;
}
inline double beacon_search_low_hz(int norad,double hz) {
    return (rs44_beacon(norad,hz)?rs44_reference_rx_trim_hz:0.)-beacon_search_radius_hz;
}
// Raw samples survive old elements. Use the fit's wider allowance and
// the full Doppler envelope here, before any orbit-dependent tests.
inline bool plausible_beacon_sample(int norad,double reference,double received) {
    const double reach=reference*30e-6+1000.;
    const double shift=rs44_beacon(norad,reference)?rs44_reference_rx_trim_hz:0.;
    return std::isfinite(received)&&received>=reference+shift-reach&&received<=reference+reach;
}

// The field reports describe different stations and include receiver errors.
// Admit their intervening offsets for this exact beacon, retaining a separate
// nominal hypothesis. Wider recovery gates expand the lower field boundary.
inline bool beacon_bias_in_window(int norad,double frequency_hz,double bias_hz,double radius_hz) {
    if(!std::isfinite(bias_hz)||!std::isfinite(radius_hz)||radius_hz<0)return false;
    return std::abs(bias_hz)<=radius_hz ||
        (rs44_beacon(norad,frequency_hz)&&
         bias_hz>=rs44_reference_rx_trim_hz-radius_hz&&
         bias_hz<=rs44_earlier_rx_trim_hz+(radius_hz<500.?radius_hz:500.));
}
}
