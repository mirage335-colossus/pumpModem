#pragma once

#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/storage.hpp"

namespace datapump::satellite {

// Local hardware matching only. FNV-1a is neither authentication nor privacy
// protection. Do not write a serial number or OS device path into a snapshot.
inline std::uint64_t beacon_receiver_tag(std::string_view usb_serial) {
    if(usb_serial.empty())return 0;
    std::uint64_t h=14695981039346656037ULL;
    for(unsigned char ch:usb_serial)h=(h^ch)*1099511628211ULL;
    return h;
}

// Only the enclosing, checked snapshot supplies the site, radius and parent
// elements. Replay absolute, sparse, observed RF instead of trusting a saved
// offset. Never use a new receiver to validate an old receiver's local center.
inline BeaconTrack restore_beacon_track(const Orbit& orbit,Site site,const Mode& mode,
        unsigned radius,std::span<const BeaconSample> samples,std::uint64_t receiver,
        Adjustment parent,double now) {
    BeaconTrack track(mode.norad,mode.beacon_hz);
    if(!receiver||!std::isfinite(now)||radius>5||!direct_carrier(mode)||
       mode.norad!=orbit.norad()||samples.size()>96)return track;
    double last=-1;
    for(const auto& s:samples) {
        if(s.beacon_hz!=mode.beacon_hz||s.receiver_tag!=receiver||!std::isfinite(s.utc)||
           s.utc<=last||s.utc>now||now-s.utc>=86400.)continue;
        if(parent!=Adjustment{}&&(!parent.current(now)||s.utc<parent.reference_utc))continue;
        const auto p=adjusted_position(orbit,s.utc,site,parent);
        if(!p||p->elevation_deg<=0)continue;
        // Complete the previous arc before observe() evicts its samples.
        // Replaying each arc preserves independent-pass qualification.
        if(last>=0&&s.utc-last>90.)track.recheck_saved_arc();
        track.observe(s.utc,s.received_rf_hz,mode.beacon_hz*(1-p->range_rate_km_s/299792.458));
        last=s.utc;
    }
    track.recheck_saved_arc();
    return track;
}
}
