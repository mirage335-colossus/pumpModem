#pragma once

#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/storage.hpp"
#include <algorithm>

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

// Submit a screened moving primary carrier. The caller owns the motion
// screening and supplies the same orbit, site and receiver context as the
// snapshot. A returned job owns its inputs and can run away from the UI.
inline Recovery::Fit submit_beacon_measurement(Recovery& recovery,Predictions& predictions,
        const Orbit& orbit,Site site,const Mode& mode,const BeaconTrack& track,
        double utc,double rf,std::uint64_t receiver,bool scan,bool allow_fit) {
    const auto start=track.onset();
    if(start)recovery.seed(orbit,site,mode.beacon_hz,start->first,start->second);
    Recovery::Fit fit;
    if(allow_fit) {
        const auto old=predictions.adjustments.find(mode.norad);
        const std::optional<Adjustment> prior=old==predictions.adjustments.end()?std::nullopt:
            std::optional{old->second};
        fit=recovery.prepare(orbit,site,mode.beacon_hz,utc,rf,prior,predictions.radius_miles);
    } else recovery.seed(orbit,site,mode.beacon_hz,utc,rf);
    auto& records=predictions.observations[mode.norad];
    const bool disputed=track.disputed(utc);
    const auto tag=!scan&&!disputed&&predictions.radius_miles<=5?receiver:0;
    // Decimation may replace older samples. Search hits never acquire a
    // receiver tag later, even when retained in the same arc.
    std::map<double,std::uint64_t> tags;
    if(!disputed)for(const auto& sample:records)
        if(sample.beacon_hz==mode.beacon_hz)tags.emplace(sample.utc,sample.receiver_tag);
    std::erase_if(records,[&](const auto& sample){return sample.beacon_hz==mode.beacon_hz;});
    for(const auto& [t,f]:recovery.samples())
        records.push_back({mode.beacon_hz,t,f,(t==utc||(start&&t==start->first))?tag:tags[t]});
    std::ranges::sort(records,{},&BeaconSample::utc);
    const auto duplicates=std::ranges::unique(records,{},&BeaconSample::utc);
    records.erase(duplicates.begin(),duplicates.end());
    if(records.size()>96)records.erase(records.begin(),records.end()-96);
    if(records.empty())predictions.observations.erase(mode.norad);
    return fit;
}
}
