#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/path_loss.hpp"
#include <cmath>
#include <limits>

namespace datapump::satellite {

// Reference planes are spacecraft RX terminals and wanted carrier EIRP.
// A published total is never assigned to one carrier. For provenance and
// unmeasured gain/share assumptions see the transponder budget study.
struct Transponder {
    double shared_watts;       // design or reported total, 0 if unknown
    double receive_dbi;
    double input_dbm;          // input at the modeled operating point
    double carrier_eirp_dbw;   // share at that point, including TX antenna
    double gain_db() const {return carrier_eirp_dbw+30-input_dbm;}
    double target_eirp_dbw(const Mode& mode,double range_km) const {
        if(mode.receive_only()||!(mode.uplink_hz>0))return std::numeric_limits<double>::quiet_NaN();
        // No power boost to chase fades, low-elevation clutter or weather.
        return input_dbm-30-receive_dbi+free_space_loss_db(mode.uplink_hz,range_km)+3.;
    }
};
inline Transponder transponder(const Mode& mode) {
    if(mode.receive_only()||!(mode.uplink_hz>0)) {
        const double unavailable=std::numeric_limits<double>::quiet_NaN();
        return {0,0,unavailable,unavailable};
    }
    if(mode.norad==7530) {
        // Historical AMSAT ground checks at 2000 miles, 3 dB polarization
        // mismatch, with 1 W (A) or 3 W (B) output. Aim at the original
        // 200 mW beacon comparison level, never the shared PEP rating.
        const bool a=mode.uplink_hz<200e6;
        const double at_rx=10*std::log10(a?90.:50.)+30-free_space_loss_db(mode.uplink_hz,3218.688)-3;
        const double receive=a?-100.-at_rx:0.;
        return {a?1.3:8.,receive,at_rx+receive+10*std::log10(.2/(a?1.:3.)),10*std::log10(.2)};
    }
    if(mode.norad==43700) {
        // Scenario from Sensors 26 (2026) 1515 Table 2. Inferred payload
        // gains. -123.45 dBm + 120.3 dB conversion + 37 dBi TX antenna.
        return {0,24,-123.45,3.85};
    }
    double total=0.;
    switch(mode.norad) {
    case 44909:total=5.;break;   // RS-44
    case 43803:total=.5;break;   // JY1SAT coordination ceiling
    case 39444:total=.3;break;   // FUNcube-1 transponder PEP
    case 24278:total=1.;break;   // Fuji-3 analog relay
    case 44881:total=.1;break;   // CAS-6 linear downlink
    }
    // No calibrated gain curve. Assume a 1% carrier share at strong drive
    // (~60 dB-Hz or more at the modeled spacecraft receiver), 0 dBi antennas.
    // Keep this fixed as noise changes. It is not the compression threshold.
    return {total,0,mode.uplink_hz<200e6?-106.:-109.,
            10*std::log10(total>0?.01*total:.001)};
}
}
