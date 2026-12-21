#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/transponder.hpp"

#include <algorithm>
#include <cmath>

namespace datapump::satellite {

// CI-V command 25 encodes a rounded, positive dial in five packed BCD
// bytes. Actual coverage is determined by the radio's reply and readback.
inline bool civ_dial_hz(double hz) {
    return std::isfinite(hz)&&hz>=.5&&hz<9999999999.5;
}

// The default scheduling filter concerns the nominal spacecraft RF pair.
// It is never a tuning limit on a Doppler-corrected or converted dial.
inline bool amateur_rf_hz(double hz) {
    return (hz>=430e6&&hz<=450e6)||(hz>=144e6&&hz<=148e6)||
           (hz>=1800000&&hz<=1999999)||(hz>=3500000&&hz<=3999999)||
           (hz>=5255000&&hz<=5405000)||(hz>=7000000&&hz<=7300000)||
           (hz>=10100000&&hz<=10150000)||(hz>=14000000&&hz<=14350000)||
           (hz>=18068000&&hz<=18168000)||(hz>=21000000&&hz<=21450000)||
           (hz>=24890000&&hz<=24990000)||(hz>=28000000&&hz<=29700000)||
           (hz>=50e6&&hz<=54e6);
}

// Relative VFO and calibration ownership groups for the IC-7100. The
// controller must restore a borrowed setting before changing groups.
inline int ic7100_power_group(double hz) {
    const auto f=std::round(hz);
    return f<30e6?0:f<60e6?1:f<100e6?2:f<200e6?3:4;
}

// Nominal SSB full-scale references, extrapolated within the same RF
// control groups as the rig. Crossing an amateur band edge must not
// change the power step. No assertion of actual output on extended dials.
inline double ic7100_power_scale_watts(double hz) {
    if(!civ_dial_hz(hz))return 0;
    const int group=ic7100_power_group(hz);
    return group<3?100.:group==3?50.:35.;
}

// Convert an already planned drive, never the menu selection. In
// particular a calculated 5 W still means 5 W on the exciter.
inline int ic7100_power_percent(double hz,double watts) {
    const double rated=ic7100_power_scale_watts(hz);
    if(!(rated>0&&std::isfinite(watts)&&watts>0))return 0;
    // Compare watts at each small step directly. A divide and floor can
    // spuriously discard a step when given a previously quantized value.
    // A smaller positive value can describe station output at 1%.
    if(watts>=rated)return 100;
    int percent=std::max(1,static_cast<int>(100.*watts/rated));
    if(percent>1&&percent*rated/100.>watts)--percent;
    if(percent<100&&(percent+1)*rated/100.<=watts)++percent;
    return percent;
}

// Fixed operating policy. A more favorable gain hypothesis, different
// traffic or a revised shared RF rating must never increase this request.
inline double target_input_dbm(const Mode& mode) {
    if(mode.receive_only()||!(mode.uplink_hz>0))return std::numeric_limits<double>::quiet_NaN();
    if(mode.norad==7530) {
        // Retain the 200 mW historical beacon comparison as a drive target.
        if(mode.uplink_hz<200e6)return -100.+10*std::log10(.2);
        return 10*std::log10(50.)+30-free_space_loss_db(mode.uplink_hz,3218.688)-3+
               10*std::log10(.2/3.);
    }
    if(mode.norad==43700)return -123.45;
    return mode.uplink_hz<200e6?-106.:-109.;
}
inline double target_eirp_dbw(const Mode& mode,double range_km) {
    // No boost to chase fades, low-elevation clutter or weather.
    return target_input_dbm(mode)-30-transponder(mode).receive_dbi+
           free_space_loss_db(mode.uplink_hz,range_km)+3.;
}

// Open-loop illumination target at the exciter, including the station
// gain and the LEO/GEO EIRP ceilings. This is not an overload threshold.
inline double target_drive_watts(const Mode& mode,double range_km,double gain_dbi) {
    const double target=target_eirp_dbw(mode,range_km);
    const double eirp=std::pow(10.,std::min(mode.norad==43700?20.:10.,target)/10.);
    return eirp*std::pow(10.,-gain_dbi/10.);
}
// Only the operator's automatic satellite selection has this meaning.
inline constexpr double satellite_power_limit_threshold_watts=4.;
inline double uplink_watts(const Mode& mode,const Position& up,double requested_watts,
                           double gain_dbi,double tx_dial_hz) {
    if(mode.receive_only()||!(mode.uplink_hz>0)||
       !(std::isfinite(up.range_km)&&up.range_km>0&&std::isfinite(requested_watts)&&
         requested_watts>0&&std::isfinite(gain_dbi)))return 0;
    const double scale=ic7100_power_scale_watts(tx_dial_hz);
    // An explicit sub-minimum TX selection declares station output at 1%.
    // No lower control exists. Keep the declared watts even when the
    // recommended drive is smaller, and show that difference to the user.
    if(requested_watts<scale/100.)return requested_watts;
    const double ceiling=requested_watts>satellite_power_limit_threshold_watts?scale:requested_watts;
    const double watts=std::min(ceiling,target_drive_watts(mode,up.range_km,gain_dbi));
    // A larger selection supplies no evidence of external attenuation.
    if(watts<scale/100.)return 0;
    return ic7100_power_percent(tx_dial_hz,watts)*scale/100.;
}
inline double uplink_watts(const Mode& mode,const Position& up,double requested_watts,double gain_dbi) {
    return uplink_watts(mode,up,requested_watts,gain_dbi,mode.uplink_hz);
}
} // namespace datapump::satellite
