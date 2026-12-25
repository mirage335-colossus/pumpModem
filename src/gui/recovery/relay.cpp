#include "relay.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace datapump::gui::recovery_ui {
namespace {
using namespace satellite;
constexpr unsigned rate=8000;
constexpr double half_frame=105*.048/2;
bool valid_utc(double t) {return t>0&&t<253402300800.;}
auto key(const Mode& mode) {
    return std::pair<int,std::int64_t>{mode.norad,std::llround(mode.downlink_hz)};
}

// Detector's chirp banks undo the supplied slope during decoding, then
// restore it at the actual measurement times in the data-aided fit. A bad
// parent can lose a decode but cannot supply a measurement by itself.
double slope(const Orbit& orbit,Site site,const Mode& mode,double utc,Adjustment phase) {
    const auto a=adjusted_position(orbit,utc-2.,site,phase);
    const auto b=adjusted_position(orbit,utc+2.,site,phase);
    if(!a||!b||std::max(a->elevation_deg,b->elevation_deg)<0)return 0.;
    const double d=-mode.downlink_hz*(b->range_rate_km_s-a->range_rate_km_s)/(4.*299792.458);
    return std::abs(d)<=1000.?d:0.;
}

void merge(std::vector<legacy::Ft4Evidence>& hits,const Detection& d,double rf) {
    const double drift=d.track->drift_hz_s;
    legacy::Ft4Evidence frame{d.utc-half_frame,rf-drift*half_frame,drift,87,1,d.text};
    // Compare at the measured midpoint. An earlier full decode may be
    // reporting only the center frequency, with no estimated drift.
    for(auto& h:hits) {
        if(h.message==d.text&&std::abs(h.utc-frame.utc)<.4&&
           std::abs(h.rf_hz+h.drift_hz_s*(d.utc-h.utc)-rf)<40.) {
            h=std::move(frame);
            return;
        }
    }
    if(hits.size()<64)hits.push_back(std::move(frame));
}
}

Relay::Relay(Predictions seed,double now):data_(std::move(seed)),states_(catalog().size()) {
    if(!valid_utc(now)||!data_.site)return;
    for(unsigned i=0;i<states_.size();++i) {
        const auto& mode=catalog()[i];
        const auto tle=data_.elements.find(mode.norad);
        if(mode.receive_only()||mode.geostationary()||tle==data_.elements.end())continue;
        auto& s=states_[i];
        try {s.parent.emplace(tle->second.line1,tle->second.line2);}
        catch(const std::invalid_argument&) {continue;}
        if(s.parent->norad()!=mode.norad||s.parent->period_seconds()>7200.) {
            s.parent.reset();
            continue;
        }
        const auto saved=data_.relay_observations.find(key(mode));
        if(data_.radius_miles>5||saved==data_.relay_observations.end())continue;
        s.track.seed(*s.parent,*data_.site,mode,data_.radius_miles,saved->second,now);
        store(i);
    }
}

void Relay::store(unsigned target) {
    const auto id=key(catalog()[target]);
    auto samples=states_[target].track.observations();
    if(samples.empty())data_.relay_observations.erase(id);
    else data_.relay_observations.insert_or_assign(id,std::move(samples));
}

void Relay::advance(double utc) {
    if(!valid_utc(utc))return;
    for(unsigned i=0;i<states_.size();++i) {
        auto& track=states_[i].track;
        const auto before=track.samples();
        track.advance(utc);
        if(track.samples()!=before)store(i);
    }
}

std::optional<Adjustment> Relay::correction(unsigned target,double utc) const {
    if(target>=states_.size()||!valid_utc(utc))return {};
    return states_[target].track.correction(utc);
}

std::string Relay::summary(unsigned target,double utc) const {
    if(target>=states_.size()||!states_[target].parent)return "FT phase fit needs a local LEO prediction";
    if(data_.radius_miles>5)return "FT phase fit needs a station radius of 5 mi or less";
    const auto& t=states_[target].track;
    std::ostringstream out;
    out<<"FT slopes "<<t.samples()<<" · "<<t.passes()<<" usable passes";
    if(auto fit=correction(target,utc))
        out<<" · RX phase "<<std::showpos<<std::fixed<<std::setprecision(2)<<fit->shift_seconds<<" s";
    else if(t.result()==RelayTracking::rejected)out<<" · fit rejected";
    else out<<" · need "<<RelayTracking::required_passes<<" passes and independent callers";
    return out.str();
}

void Relay::observe(unsigned target,std::span<const float> pcm,double start,double dial,
                    std::vector<legacy::Ft4Evidence>& hits,std::stop_token stop) {
    if(stop.stop_requested()||target>=states_.size()||!valid_utc(start)||
       !(dial>=1e6&&dial<=1e11)||pcm.size()<40320||pcm.size()>16*rate||
       hits.size()>64||std::ranges::any_of(pcm,[](float x){return !(std::abs(x)<=16);}))return;
    const auto& mode=catalog()[target];
    if(mode.receive_only())return;
    auto& state=states_[target];
    auto phase=correction(target,start).value_or(Adjustment{});
    if(auto fit=data_.adjustments.find(mode.norad);
       fit!=data_.adjustments.end()&&fit->second.current(start))phase=fit->second;
    Detector detector;
    detector.set_ft_intensive(true);
    std::vector<Detection> events;
    const auto end=start+double(pcm.size())/rate;
    auto collect=[&](std::vector<Detection> batch) {
        for(auto& d:batch) {
            if(d.kind!=Detection::ft4||d.text.empty()||!d.track||!d.track->caller||
               !(d.utc>=start+half_frame&&d.utc<=end-half_frame)||
               !(d.audio_hz>0&&d.audio_hz<4000.)||
               !(std::abs(d.track->drift_hz_s)<=1000.)||
               !(d.track->uncertainty_hz_s>0&&d.track->uncertainty_hz_s<=.20))continue;
            if(events.size()<64)events.push_back(std::move(d));
        }
    };
    // Start fresh on every retune. Never pad or splice across windows.
    for(std::size_t i=0;i<pcm.size()&&!stop.stop_requested();i+=rate/4) {
        const auto part=pcm.subspan(i,std::min<std::size_t>(rate/4,pcm.size()-i));
        const double t=start+double(i)/rate;
        const double drift=state.parent?slope(*state.parent,*data_.site,mode,
                                               t+.5*part.size()/rate,phase):0.;
        collect(detector.push(part,rate,t,drift));
    }
    while(!stop.stop_requested()&&detector.ft_pending())collect(detector.replay_ft());
    if(stop.stop_requested())return;

    std::ranges::sort(events,{},&Detection::utc);
    for(const auto& d:events) {
        const double rf=dial+d.audio_hz;
        merge(hits,d,rf);
        if(state.parent&&data_.radius_miles<=5)
            state.track.observe(*state.parent,*data_.site,mode,data_.radius_miles,d,0.,rf);
    }
    if(!events.empty()&&state.parent&&data_.radius_miles<=5)store(target);
    advance(end);
}
}
