#include "cold_track.hpp"
#include "datapump/satellite/catalog.hpp"
#include <algorithm>
#include <cmath>

namespace datapump::gui::recovery_ui {
Acquisition::Acquisition(unsigned target,satellite::Site site,bool maintain) {
    for(bool fixed:{false,true})joint_.emplace_back(target,site,fixed,maintain);
    const auto modes=joint_.front().targets_;
    if(modes.size()<2)return;
    for(bool fixed:{false,true})joint_.emplace_back(target,site,fixed,maintain,true);
    for(const auto id:modes) {
        // The independent fits never see readings from the other mode.
        for(bool fixed:{false,true})single_[id].emplace_back(id,site,fixed,maintain);
        checks_[id]={};
    }
}
const ColdTrack& Acquisition::choose(const Group& group) {
    return *std::ranges::min_element(group,[](const auto& a,const auto& b) {
        const auto& x=a.progress();
        const auto& y=b.progress();
        if((x.training_mask==3)!=(y.training_mask==3))return x.training_mask==3;
        if(bool(x.checked)!=bool(y.checked))return x.checked>0;
        if(bool(a.best())!=bool(b.best()))return bool(a.best());
        return a.best()?x.training_rms<y.training_rms:x.passes>y.passes;
    });
}
const ColdTrack& Acquisition::preferred() const {return choose(joint_);}
const ColdTrack* Acquisition::independent(unsigned target) const {
    const auto it=single_.find(target);
    return it==single_.end()?nullptr:&choose(it->second);
}
void Acquisition::resume() {
    for(auto& fit:joint_)fit.resume();
    for(auto& [id,group]:single_)for(auto& fit:group)fit.resume();
}
std::optional<double> Acquisition::forecast(const Group& group,unsigned target,double utc) {
    const auto& chosen=choose(group);
    const auto hz=chosen.aim(target,utc);
    if(!hz||(chosen.progress().checked_mask&chosen.mask(target)))return hz;
    for(const auto& other:group) {
        if(&other==&chosen||!other.best()||other.progress().training_mask!=chosen.progress().training_mask||other.best()->rms_hz>chosen.best()->rms_hz*1.30+4.)continue;
        const auto second=other.aim(target,utc);
        if(!second||std::abs(*second-*hz)>650.)return {};
    }
    return hz;
}
const ColdTrack* Acquisition::steering(unsigned target,double utc) const {
    const auto one=single_.find(target);
    const auto& shared=preferred();
    const auto common=forecast(joint_,target,utc);
    if(one==single_.end())return common?&shared:nullptr;
    const auto separate=forecast(one->second,target,utc);
    const auto& local=choose(one->second);
    if(relation()==Relation::different)return separate?&local:nullptr;
    if(separate&&(!common||(local.progress().checked&&std::abs(*common-*separate)>650.)))return &local;
    return common?&shared:nullptr;
}
std::optional<double> Acquisition::aim(unsigned target,double utc) const {
    const auto track=steering(target,utc);
    return track?track->aim(target,utc):std::nullopt;
}

void Acquisition::observe(unsigned target,std::span<const legacy::Ft4Evidence> hits,bool forecast_dial,double forecast_utc) {
    if(hits.empty())return;
    // Only credit a second frozen model if its own pre-existing forecast
    // would have covered this same receive window. Never retune from a
    // decoded message and then count that message as verification.
    const auto one=single_.find(target);
    const double utc=forecast_utc>0?forecast_utc:hits.front().utc;
    const auto dial=forecast_dial&&one!=single_.end()?aim(target,utc):std::nullopt;
    auto feed=[&](Group& group) {
        const auto& chosen=choose(group);
        const auto hz=dial?forecast(group,target,utc):std::nullopt;
        const bool targeted=one==single_.end()?forecast_dial:
                            dial&&hz&&std::abs(*dial-*hz)<=650.;
        for(auto& track:group)track.observe(target,hits,targeted && &track==&chosen);
    };
    feed(joint_);
    if(one!=single_.end())feed(one->second);
}

// Compare *reciprocal*, out-of-sample Doppler curves. A receiver offset,
// a relay restart or a different audio pitch can translate the whole
// curve. A constant shift alone must never support distinct orbits.
void Acquisition::compare(unsigned target,const ColdTrack& owner,const Group& other) {
    auto& c=checks_.at(target);
    const auto& held=owner.held_;
    if(!owner.progress_.checked||held.size()<4||held.back().utc-held.front().utc<45.||
       held.front().utc<=c.last+1200.)return;
    const auto& remote=choose(other);
    if(!remote.best()||remote.progress_.frozen_utc>=held.front().utc)return;
    const auto b=held.front().band;
    const auto ref=owner.refs_[b];
    const auto threshold=std::max(.10,5.*owner.progress_.training_rms*299792.458/ref);
    if(threshold>.35)return;
    // A 350 Hz receive check is loose on the 10 m downlink. An orbit
    // comparison needs the owner's own velocity curve to agree too.
    double own_sum=0,own_squares=0;
    for(const auto& p:held) {
        const auto q=owner.best()->orbit.at(p.utc,owner.station_);
        if(!q)return;
        const double residual=(ref+owner.best()->bias_hz[b]-p.hz)*299792.458/ref-q->range_rate_km_s;
        own_sum+=residual;own_squares+=residual*residual;
    }
    const double mean=own_sum/held.size();
    if(own_squares/held.size()-mean*mean>threshold*threshold)return;
    bool overlap=false,all_close=true;

    for(const auto& alternative:other) {
        if(!alternative.best()||alternative.best()->rms_hz>remote.best()->rms_hz*1.30+4.)continue;
        if(alternative.progress().frozen_utc>=held.front().utc)return;
        for(const auto& fit:alternative.fits_) {
            unsigned below=0;
            double sum=0,squares=0;
            for(const auto& p:held) {
                const auto q=fit.orbit.at(p.utc,owner.station_);
                if(!q)return;
                below+=q->elevation_deg< -5.;
                const double delta=(ref+owner.best()->bias_hz[b]-p.hz)*299792.458/ref-q->range_rate_km_s;
                sum+=delta;squares+=delta*delta;
            }
            const double mean=sum/held.size();
            const double spread=std::sqrt(std::max(0.,squares/held.size()-mean*mean));
            const bool invisible=below==held.size();
            all_close&=!below&&std::abs(mean)<=threshold&&spread<=threshold;
            overlap|=!invisible&&spread<=std::max(.65,3.*threshold);
        }
    }
    c.last=held.back().utc;
    if(all_close) {++c.agree;c.disagree=0;}
    else if(!overlap) {++c.disagree;c.agree=0;}
    else c.agree=c.disagree=0;
}
Relation Acquisition::relation() const {
    if(single_.size()!=2)return Relation::uncertain;
    bool agree=true,disagree=true;
    for(const auto& [id,c]:checks_) {
        if(!independent(id)->progress().checked)return Relation::uncertain;
        agree&=c.agree>=2;disagree&=c.disagree>=2;
    }
    const auto& shared=preferred().progress();
    if(disagree&&shared.checked_mask!=3)return Relation::different;
    if(agree&&shared.checked_mask==3)return Relation::compatible;
    return Relation::uncertain;
}
void Acquisition::advance(double now,std::stop_token stop) {
    for(auto& fit:joint_)fit.advance(now,stop);
    for(auto& [id,group]:single_) {
        const auto* before=&choose(group);
        const auto prev=before->progress().verified_utc;
        const auto frozen=before->progress().frozen_utc;
        for(auto& local:group)local.advance(now,stop);
        const auto& current=choose(group);
        if(before!=&current||(frozen&&(!current.best()||(!current.progress().checked&&
           current.progress().frozen_utc!=frozen)))) {
            for(auto& [key,value]:checks_)value={};
        }
        auto& checks=checks_.at(id);
        if(!current.progress().checked||now-checks.last>28.*86400.)checks={};
        if(current.progress().verified_utc>prev) {
            for(auto& [other,alternatives]:single_)if(id!=other)compare(id,current,alternatives);
        }
    }
}
std::string Acquisition::summary(unsigned target,double now) const {
    const auto& fit=preferred();
    const auto* one=independent(target);
    const auto state=relation();
    const auto selected=steering(target,now+7.5);
    const bool independent_only=one&&(state==Relation::different||
        (!(fit.progress().training_mask&fit.mask(target))&&one->best()));
    const auto& display=selected?*selected:independent_only?*one:fit;
    auto text=display.summary(target,now);
    if(one) {
        const auto& c=checks_.at(target);
        text+="\n  A/B · ";
        text+=state==Relation::compatible?"consistent with one orbit":
              state==Relation::different?"different orbits supported · separate RX forecasts":
                                         "orbit association unresolved";
        text+=" · checks of current single-mode fit "+std::to_string(one->progress().checked)+
              "\n  Across fits · passes agreeing with other mode "+std::to_string(c.agree)+
              " · conflicting "+std::to_string(c.disagree);
    }
    if(const auto& next=display.progress().next;next&&display.aim(target,next->peak_utc)&&!aim(target,next->peak_utc))
        text+="\n  Uplink models disagree · continue sweeping";
    return text;
}
}
