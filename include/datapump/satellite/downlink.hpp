#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/frequency_reference.hpp"

#include <cmath>
#include <optional>

namespace datapump::satellite {

// Receiver hypotheses only. In particular, the occasional step reported by
// SO-50 operators is neither a change of uplink nor a second orbital beacon.
inline double alternate_fm_shift_hz(const Mode& m) {
    return m.fm_only&&m.norad==27607&&m.downlink_hz==436795000.?5000.:0.;
}
inline double lower_relay_shift_hz(const Mode& m) {
    return m.norad==44909&&m.downlink_hz==435640000.?rs44_reference_rx_trim_hz:0.;
}

struct DownlinkRange {
    double low,high;
    bool contains(double hz) const {return std::isfinite(hz)&&hz>=low&&hz<=high;}
};

// Absolute RF swept without a reliable pass prediction. Include the
// displaced channel at its own Doppler extrema. Do not extend a learned or
// manually entered station trim to the orbit file or to other receivers.
inline DownlinkRange blind_downlink(const Mode& m,double guard=0.) {
    const double half=m.bandwidth_hz*.5;
    const double top=m.downlink_hz+half+alternate_fm_shift_hz(m);
    const double margin=top*30e-6+guard;
    return {m.downlink_hz-half+lower_relay_shift_hz(m)-margin,top+margin};
}

// A detection can be in a physical receive window without identifying
// its source. Keep separate shifted and nominal windows, never accepting
// the gap between them. Direct CW references have their own stricter gate.
inline bool downlink_candidate(const Mode& m,double rf,double q,bool scan,
                               std::optional<double> rx_trim={}) {
    if(m.beacon_only||!std::isfinite(rf)||!(m.downlink_hz>0)||
       !(q>0&&std::isfinite(q))||(rx_trim&&!std::isfinite(*rx_trim)))return false;
    const double guard=m.fm_only?1500.:500.;
    if(scan)return blind_downlink(m,guard).contains(rf);
    const auto matches=[&](double shift) {
        return std::abs(rf-(m.downlink_hz+shift)*q)<=m.bandwidth_hz*.5*q+guard;
    };
    if(matches(0.))return true;
    if(rx_trim&&matches(*rx_trim))return true;
    if(m.fm_only)return alternate_fm_shift_hz(m)!=0&&matches(alternate_fm_shift_hz(m));
    // Include the observed lower edge plus its acquisition allowance,
    // even while cold or before the next independent pass validates it.
    const double shift=lower_relay_shift_hz(m);
    return shift!=0&&matches(shift);
}
}
