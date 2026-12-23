#pragma once
#include "datapump/legacy/frequencies.hpp"
#include "datapump/satellite/catalog.hpp"
#include <cmath>

namespace datapump::gui {
// The catalog records published USB dials. AO-7 A and B share a NORAD
// number, so match the unadjusted RF tone to the relay as well.
inline const legacy::Frequency* satellite_ft_preset(const satellite::Mode& m,
                                                   legacy::Mode profile=legacy::Mode::ft4) {
    if(m.fm_only||m.beacon_only||!legacy::is_ft(profile))return nullptr;
    for(const auto& e:legacy::frequencies())
        if(e.satellite_norad==m.norad&&e.profile==profile&&
           std::abs(double(e.dial_hz)+e.audio_hz-m.downlink_hz)<=m.bandwidth_hz/2)return &e;
    return nullptr;
}

// Preferred FT search placement in the nominal downlink frame. The
// RS-44 receiver reference, station calibration and Doppler belong to
// the radio plan. See docs/legacy-frequencies.md for the pass evidence.
inline double satellite_ft_offset_hz(const satellite::Mode& m) {
    switch(m.norad) {
    case 44909:return 900.;
    case 43803:return -1200.;
    default:return 0.;
    }
}
inline double satellite_ft_marker_hz(const satellite::Mode& m,const legacy::Frequency& e) {
    return double(e.dial_hz)+e.audio_hz+satellite_ft_offset_hz(m);
}
}
