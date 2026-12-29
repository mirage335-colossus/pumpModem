#pragma once

#include "datapump/receive_tuning.hpp"
#include "datapump/satellite/catalog.hpp"

#include <algorithm>

namespace datapump::satellite {

// Shared IC-7100 48 ksample/s USB IF capture window. The displacement and
// prior are in the tracked receive-frequency frame. Modems choose their
// own channel and decoder; they use this same per-satellite uncertainty.
struct IfAcquisition {
    double shift_hz=0;
    audio::IfBand band;

    // Cedar Park's FM FIL1 sweep reached about -3 dB at +6.8 kHz.
    // Raising the physical dial lowers the desired signal within the
    // 12 kHz IF. Retain 500 Hz of room above the occupied data grid.
    double dial_bias_hz() const {
        constexpr double tracking_guard=500., upper_shoulder=6800.;
        return std::max(0.,band.high+band.half_span+tracking_guard-upper_shoulder);
    }
};

inline IfAcquisition if_acquisition(const Mode& m,double thermal_hz,
                                    double prediction_hz,bool centered,
                                    bool beacon=false) {
    double shift=0, radius=3000, prior=0, limit=6000;
    switch(m.norad) {
    case 44909: break; // RS-44 has a separate measured RX correction.
    case 43803: radius=3500;prior=-1700;break;
    case 39444: shift=5300;radius=5800;prior=thermal_hz;break;
    case 7530: radius=m.inverting?3600:2500;break;
    case 44881: radius=2500;break; // No confirmed TO-108 carrier offset.
    case 43700: radius=1500;break; // Local converter error remains possible.
    case 24278: shift=2000;radius=4000;break;
    case 101101: radius=3000;prior=-500;break;
    case 25544: radius=2500;break;
    case 27607:
        // Center the compact upper sideband window between the reported
        // -7 and +5 kHz returns. Keep the initial estimate at nominal.
        if(!beacon&&m.matrix_fm_audio()) {shift=-1000;limit=6500;}
        radius=limit;
        break;
    }
    if(centered||beacon) {shift=0;prior=0;}
    radius=std::min(limit,radius+std::max(0.,prediction_hz));
    return {shift,{-radius,radius,prior-shift,
                   !beacon&&m.matrix_fm_audio()?500.:1000.,
                   !beacon&&m.norad==44881}};
}

} // namespace datapump::satellite
