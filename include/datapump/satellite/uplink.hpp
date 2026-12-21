#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/transponder.hpp"

#include <algorithm>
#include <cmath>

namespace datapump::satellite {

// Icom IC-7100 USA specifications. Other regional versions can differ.
// These are radio tuning limits, independent of local operating privileges.
inline bool ic7100_receive_hz(double hz) {
    return (hz>=30000&&hz<=199999999)||(hz>=400e6&&hz<=470e6);
}

// Widest reported extended TX tuning range. This is an explicit station
// capability choice. It says nothing about the output at a given setting.
inline bool ic7100_extended_tx_hz(double hz) {
    return hz>=100000&&ic7100_receive_hz(hz);
}

// Nominal IC-7100 full output in SSB. These are scaling references for
// the RF POWER control, never measurements of forward antenna power.
inline double ic7100_rated_watts(double hz) {
    if(hz>=430e6&&hz<=450e6)return 35;
    if(hz>=144e6&&hz<=148e6)return 50;
    if((hz>=1800000&&hz<=1999999)||(hz>=3500000&&hz<=3999999)||
       (hz>=5255000&&hz<=5405000)||(hz>=7000000&&hz<=7300000)||
       (hz>=10100000&&hz<=10150000)||(hz>=14000000&&hz<=14350000)||
       (hz>=18068000&&hz<=18168000)||(hz>=21000000&&hz<=21450000)||
       (hz>=24890000&&hz<=24990000)||(hz>=28000000&&hz<=29700000)||
       (hz>=50e6&&hz<=54e6))return 100;
    return 0;
}

inline int ic7100_power_percent(double hz,double watts) {
    const double rated=ic7100_rated_watts(hz);
    if(!(rated>0&&std::isfinite(watts)&&watts>0))return 0;
    // Compare watts at each small step directly. A divide and floor can
    // spuriously discard a step when given a previously quantized value.
    const double limit=std::min(watts,4.);
    int percent=0;
    while((percent+1)*rated/100.<=limit)++percent;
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

// A conservative open-loop illumination target, not a receiver overload
// threshold. Limit both conducted power and modeled flux at the satellite.
// An unachievable sub-percent request must never be rounded up to 1%.
inline double uplink_watts(const Mode& mode,const Position& up,double requested_watts,double gain_dbi) {
    if(mode.receive_only()||!(mode.uplink_hz>0)||
       !(std::isfinite(up.range_km)&&up.range_km>0&&std::isfinite(requested_watts)&&
         requested_watts>0&&std::isfinite(gain_dbi)))return 0;
    const bool geo=mode.norad==43700;
    const double target=target_eirp_dbw(mode,up.range_km);
    const double eirp=std::pow(10.,std::min(geo?20.:10.,target)/10.);
    const double watts=std::min({requested_watts,4.,eirp*std::pow(10.,-gain_dbi/10.)});
    const double rated=ic7100_rated_watts(mode.uplink_hz);
    if(!rated)return watts; // External microwave chain, forecast only.
    return ic7100_power_percent(mode.uplink_hz,watts)*rated/100.;
}
} // namespace datapump::satellite
