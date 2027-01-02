#pragma once

#include "datapump/satellite/downlink.hpp"

namespace datapump::satellite {

enum class PassiveSource { cw, telemetry, carrier, fm, ft, passband };

// One survey and storage allowlist for spacecraft RF centers. Every
// reference has its own frequency intercept and history, even when several
// share an orbit. These extra receive channels never become uplink presets.
template<class Visitor>
void visit_references(const Mode& m,Visitor visit) {
    using S=PassiveSource;
    if(m.geostationary())return;
    if(m.fm_only) {
        visit(S::fm,m.downlink_hz);
        if(const auto shift=alternate_fm_shift_hz(m))visit(S::fm,m.downlink_hz+shift);
        if(m.norad==25544) {
            // ARISS voice, VHF/UHF packet and SSTV. Listen only for
            // moving FM centers. Packet content is neither needed nor read.
            for(double hz:{145800000.,145825000.,437825000.,437550000.})visit(S::fm,hz);
        }
        return;
    }
    for(double hz:{m.beacon_hz,m.auxiliary_beacon_hz})if(hz>0) {
        if(direct_carrier(m)&&hz==m.beacon_hz)visit(S::cw,hz);
        else if(m.norad==39444||m.norad==43803)visit(S::telemetry,hz);
        else if(m.norad==44881)visit(S::carrier,hz);
    }
    // A regenerated packet carrier is a separate FM measurement. Keep
    // Follow beacon and direct CW sample storage on the primary frequency.
    if(m.norad==59112)visit(S::fm,145825000.);
}

// Physical sources remain possible even when a service is disabled or
// removed from the target catalog. Each shared channel has two known sources.
inline constexpr int competing_reference(int norad,double hz) {
    if(hz==145825000.)return norad==59112?25544:norad==25544?59112:0;
    if(hz==145840000.)return norad==59112?43803:norad==43803?59112:0;
    return 0;
}

} // namespace datapump::satellite
