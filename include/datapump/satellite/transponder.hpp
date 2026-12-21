#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/path_loss.hpp"
#include <cmath>
#include <limits>
#include <optional>

namespace datapump::satellite {

// Choose the catalog slope, or compare an idle passband noise demand
// relative to the nominal shared output. These are gain hypotheses.
enum class RelayGainBasis { profile, idle_minus20, idle_minus12, noise_limit };

// Simulation hypotheses, independent of the station's drive policy.
// Background is requested output as a fraction of design capacity. An
// unset value follows the spacecraft scenario, including scheduled load.
struct RelayModel {
    double gain_delta_db=0;
    double noise_delta_db=0;
    double output_fraction=1;
    std::optional<double> background{};
    RelayGainBasis gain_basis=RelayGainBasis::profile;
    bool operator==(const RelayModel&) const = default;
};

// From spacecraft RX terminals to TX terminals, then to beam EIRP.
// The small-signal slope and shared output limit are independent.
struct Transponder {
    double shared_watts;       // design or reported RF, 0 if unknown
    double receive_dbi;
    double conversion_gain_db;
    double transmit_dbi=0;
    double assumed_shared_eirp_watts=0; // EIRP scenario if RF is unknown
    double historical_pep_watts=0; // separate from the sustained planning reference
    double gain_db() const {return conversion_gain_db+transmit_dbi;}
    double shared_eirp_watts() const {
        return shared_watts>0?shared_watts*std::pow(10.,transmit_dbi/10.):assumed_shared_eirp_watts;
    }
};
inline Transponder transponder(const Mode& mode) {
    const Transponder unknown{0,0,std::numeric_limits<double>::quiet_NaN()};
    if(mode.receive_only()||!(mode.uplink_hz>0))return unknown;
    if(mode.norad==7530) {
        // AMSAT historical link examples at 2,000 miles with 3 dB mismatch.
        // A: -100 dBm at RX gives 1 W. B: 50 W ground EIRP gives 3 W
        // assuming a 0 dBi RX antenna. Neither point is a modern PEP rating.
        const bool a=mode.uplink_hz<200e6;
        const double at_rx=10*std::log10(a?90.:50.)+30-free_space_loss_db(mode.uplink_hz,3218.688)-3;
        // Mode A has differing published ratings. Mode B's historical
        // 1.6 W average and 8 W PEP serve different purposes (King et al.,
        // 2024, p. 11). Do not plan sustained carriers against peak power.
        if(a)return {1.3,-100.-at_rx,130.,0,0,2.};
        return {1.6,0,10*std::log10(3.)+30-at_rx,0,0,8.};
    }
    // Unmeasured LEO slopes preserve the old weak-input predictions.
    // See the relay gain study for their derivation and alternate cases.
    // Changing an output rating here cannot change small-signal gain.
    switch(mode.norad) {
    case 44909:return {5.,0,122.98970004336};  // RS-44
    case 43803:return {.5,0,115.98970004336};  // JY1SAT
    case 39444:return {.3,0,113.77121254720};  // FUNcube-1
    case 24278:return {1.,0,116.};             // Fuji-3
    case 44881:return {.1,0,109.};             // CAS-6
    // QO-100 NB. Sensors 26 (2026) 1515 Table 2 estimates the gains.
    // Retain the illustrative shared beam budget of 80 x 3.85 dBW.
    case 43700:return {0,24,120.3,37,80*std::pow(10.,3.85/10.)};
    default:return unknown;
    }
}
}
