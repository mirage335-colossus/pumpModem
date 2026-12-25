#include "beacon.hpp"
#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/detector.hpp"
#include "datapump/satellite/downlink.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace datapump::gui::recovery_ui {
using namespace satellite;

Adjustment Beacon::correction(int norad,double t) const {
    const auto item=predictions_.adjustments.find(norad);
    return item!=predictions_.adjustments.end()&&item->second.current(t)?item->second:Adjustment{};
}

Beacon::Beacon(Predictions seed,double now):predictions_(std::move(seed)) {
    const auto tag=predictions_.receiver_tag;
    if(!tag||!predictions_.site||!std::isfinite(now))return;
    for(unsigned id=0;id<catalog().size();++id) {
        const auto& mode=catalog()[id];
        const auto it=predictions_.elements.find(mode.norad);
        if(!direct_carrier(mode)||it==predictions_.elements.end())continue;
        try {
            const Orbit orbit(it->second.line1,it->second.line2);
            if(orbit.norad()!=mode.norad)continue;
            auto& arc=arcs_.emplace(id,Arc{orbit,{},BeaconTrack(mode.norad,mode.beacon_hz),
                BeaconTrack(mode.norad,mode.beacon_hz),correction(mode.norad,now)}).first->second;
            const auto history=predictions_.observations.find(mode.norad);
            if(history==predictions_.observations.end())continue;
            const auto site=*predictions_.site;
            for(const auto& s:history->second) {
                if(s.beacon_hz!=mode.beacon_hz||s.utc>now||(s.receiver_tag&&s.receiver_tag!=tag))continue;
                arc.recovery.seed(orbit,site,mode.beacon_hz,s.utc,s.received_rf_hz);
                arc.end=std::max(arc.end,s.utc);
            }
            arc.track=restore_beacon_track(orbit,site,mode,predictions_.radius_miles,
                                           history->second,tag,arc.parent,now);
        } catch(const std::invalid_argument&) {
            // An unusable parent disables only this direct-carrier fit.
        }
    }
}

std::optional<double> Beacon::dial(unsigned id,double utc) const {
    const auto it=arcs_.find(id);
    if(it==arcs_.end()||!std::isfinite(utc))return {};
    const auto& m=catalog()[id];
    const auto& arc=it->second;
    const auto center=utc+7.5;
    const auto parent=correction(m.norad,center);
    const auto pos=adjusted_position(arc.orbit,center,*predictions_.site,parent);
    if(!pos||!(pos->elevation_deg>0))return {};
    const BeaconTrack cold;
    const auto bias=beacon_tuning_bias(arc.parent==parent?arc.track:cold,m.norad,m.beacon_hz,center);
    return std::round(m.beacon_hz*(1.-pos->range_rate_km_s/299792.458)+bias-1500.);
}

void Beacon::observe(unsigned id,std::span<const float> pcm,double start,double dial_hz) {
    auto it=arcs_.find(id);
    if(it==arcs_.end()||!std::isfinite(start)||start<it->second.end-.01||
       !std::isfinite(dial_hz)||dial_hz<=0||pcm.size()!=15*8000)return;
    const auto& m=catalog()[id];
    const auto hz=m.beacon_hz;
    const double reach=hz*30e-6;
    if(dial_hz+2700<hz+beacon_search_low_hz(m.norad,hz)-reach||
       dial_hz+300>hz+reach+beacon_search_radius_hz||
       std::ranges::any_of(pcm,[](float x){return !std::isfinite(x)||std::abs(x)>16;}))return;
    auto& arc=it->second;
    arc.end=start+15.;
    const auto site=*predictions_.site;
    const auto parent=correction(m.norad,start);
    if(arc.parent!=parent) {
        arc.parent=parent;arc.track.reset();arc.blind.reset();
    }
    const auto before=adjusted_position(arc.orbit,start,site,parent);
    const auto after=adjusted_position(arc.orbit,start+15.,site,parent);
    if(!before||!after)return;
    // Slope aids the spectrum peak association only. Never dechirp the
    // physical samples before screening for stationary audio and fixed RF.
    const double slope=hz*(before->range_rate_km_s-after->range_rate_km_s)/299792.458/15.;
    Detector detector;
    auto hits=detector.push(pcm,8000,start,slope,0.,0.,1500.);
    for(const auto& d:hits) {
        if(d.kind!=Detection::power||!std::isfinite(d.utc)||d.utc<start||d.utc>=arc.end||
           !(d.audio_hz>=300.&&d.audio_hz<=2700.)||!std::isfinite(d.snr_db))continue;
        const auto p=adjusted_position(arc.orbit,d.utc,site,parent);
        if(!p)continue;
        const double rf=dial_hz+d.audio_hz,q=1.-p->range_rate_km_s/299792.458;
        const bool scan=p->elevation_deg<=0||!beacon_candidate(m.norad,hz,rf,q,false);
        // Blind tiles may also contain relayed voice or other users.
        // Never count a peak in that ambiguous part of the RF envelope.
        if(!beacon_candidate(m.norad,hz,rf,q,scan)||downlink_candidate(m,rf,q,scan))continue;
        auto& track=scan?arc.blind:arc.track;
        if(track.observe(d.utc,rf,hz*q,scan,d.audio_hz,d.snr_db)!=BeaconTrack::Motion::moving||
           track.disputed(d.utc))continue;
        auto fit=submit_beacon_measurement(arc.recovery,predictions_,arc.orbit,site,m,track,
                                          d.utc,rf,predictions_.receiver_tag,scan,true);
        // The recovery session already owns a background worker. Finish
        // the bounded fit there, before publishing the next snapshot.
        if(!fit)continue;
        const auto result=fit();
        auto previous=predictions_.adjustments.find(m.norad);
        if(result&&previous!=predictions_.adjustments.end()&&*result==previous->second)continue;
        if(predictions_.finish_validation(m.norad,result)) {
            if(auto saved=predictions_.observations.find(m.norad);saved!=predictions_.observations.end())
                for(auto& sample:saved->second)sample.receiver_tag=0;
            break; // Re-evaluate this and sibling modes against the new parent.
        }
    }
}

std::string Beacon::summary(unsigned id,double utc) const {
    if(id>=catalog().size()||!direct_carrier(catalog()[id]))return "No trusted direct CW reference";
    if(!predictions_.receiver_tag||!predictions_.site)return "Waiting for station and USB receiver";
    const auto it=arcs_.find(id);
    if(it==arcs_.end())return "Missing compatible orbital elements";
    const auto& recovery=it->second.recovery;
    std::ostringstream o;
    const auto current=correction(catalog()[id].norad,utc);
    o<<"CW · "<<recovery.samples().size()<<" samples · "<<recovery.ready_passes()<<"/"
     <<Recovery::required_passes(predictions_.radius_miles)<<" usable passes";
    if(current!=Adjustment{}) {
        o<<" · validated shift "<<std::fixed<<std::setprecision(2)<<current.shift_seconds+
           current.rate*(utc-current.reference_utc)<<" s";
    } else if(recovery.ready_passes()>=Recovery::required_passes(predictions_.radius_miles))
        o<<" · no validated fit yet";
    else o<<" · collect more passes";
    return o.str();
}
}
