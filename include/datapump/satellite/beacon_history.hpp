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
    track.finish_restore();
    return track;
}

inline bool beacon_history_matches(const Predictions& data,const Orbit& orbit,
        Site site,const Mode& mode,std::uint64_t receiver) {
    if(!direct_carrier(mode)||mode.norad!=orbit.norad()||
       (data.receiver_tag&&data.receiver_tag!=receiver)||(data.site&&*data.site!=site))return false;
    const auto parent=data.elements.find(mode.norad);
    if(parent==data.elements.end())return false;
    const auto& el=parent->second;
    return el.precise?orbit.gp()==*el.precise:
           orbit.published()&&orbit.tle(mode.norad)==el;
}

// Manual Beacon and the inter-pass survey have separate motion detectors.
// The checked snapshot is the one authoritative set of decimated samples.
// Replay only when it changed elsewhere. In particular, do not reintroduce
// samples removed by decimation, a receiver change or a new publication.
inline bool synchronize_beacon_history(Recovery& recovery,const Predictions& data,
        const Orbit& orbit,Site site,const Mode& mode,double utc,std::uint64_t receiver) {
    if(!std::isfinite(utc))return false;
    const auto current=recovery.samples();
    std::vector<std::pair<double,double>> expected;
    const auto records=data.observations.find(mode.norad);
    if(records!=data.observations.end()&&records->second.size()<=96&&
       beacon_history_matches(data,orbit,site,mode,receiver)) {
        for(const auto& s:records->second) {
            if(s.beacon_hz!=mode.beacon_hz||(s.receiver_tag&&s.receiver_tag!=receiver))continue;
            if(s.utc>utc)return false; // Delayed callback, not a clock reset.
            expected.emplace_back(s.utc,s.received_rf_hz);
        }
    }
    if(expected==current)return false;
    recovery.reset();
    for(const auto& [t,rf]:expected)recovery.seed(orbit,site,mode.beacon_hz,t,rf);
    return true;
}

// Submit a screened moving primary carrier. The caller owns the motion
// screening and supplies the same orbit, site and receiver context as the
// snapshot. A returned job owns its inputs and can run away from the UI.
inline Recovery::Fit submit_beacon_measurement(Recovery& recovery,Predictions& predictions,
        const Orbit& orbit,Site site,const Mode& mode,const BeaconTrack& track,
        double utc,double rf,std::uint64_t receiver,bool scan,bool allow_fit) {
    if(!beacon_history_matches(predictions,orbit,site,mode,receiver)||!std::isfinite(utc)||
       !plausible_beacon_sample(mode.norad,mode.beacon_hz,rf))return {};
    if(const auto it=predictions.observations.find(mode.norad);it!=predictions.observations.end()) {
        // Late worker callbacks must not overwrite a more recent arc.
        if(it->second.size()>96||std::ranges::any_of(it->second,[&](const BeaconSample& s) {
            return s.beacon_hz==mode.beacon_hz&&s.utc>=utc;
        }))return {};
    }
    synchronize_beacon_history(recovery,predictions,orbit,site,mode,utc,receiver);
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
    for(const auto& [t,f]:recovery.samples()) {
        const auto prior=tags.find(t);
        const auto origin=prior!=tags.end()?prior->second:
            (t==utc||(start&&t==start->first))?tag:0;
        records.push_back({mode.beacon_hz,t,f,origin});
    }
    std::ranges::sort(records,{},&BeaconSample::utc);
    const auto duplicates=std::ranges::unique(records,{},&BeaconSample::utc);
    records.erase(duplicates.begin(),duplicates.end());
    if(records.size()>96)records.erase(records.begin(),records.end()-96);
    if(records.empty())predictions.observations.erase(mode.norad);
    return fit;
}
}
