#include "datapump/satellite/relay_tracking.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace datapump::satellite {
namespace {
constexpr double c=299792.458;
constexpr double max_history=7*86400.;
double median(std::vector<double> v) {
    std::ranges::sort(v);
    return (v[(v.size()-1)/2]+v[v.size()/2])*.5;
}
}

double RelayTracking::Burst::expected(double shift) const {
    const double x=4+shift/3;
    const int i=std::clamp(static_cast<int>(std::round(x)),1,7);
    const double f=x-i;
    return predictions[i]+.5*f*((predictions[i+1]-predictions[i-1])+
        f*(predictions[i+1]+predictions[i-1]-2*predictions[i]));
}

std::optional<Adjustment> RelayTracking::correction(double utc) const {
    if(fit_&&utc>fit_->reference_utc+gap_&&utc<fit_->reference_utc+lifetime)return fit_;
    return {};
}
std::size_t RelayTracking::samples() const {
    auto n=open_.size();
    for(const auto& pass:closed_)n+=pass.size();
    return n;
}
std::vector<RelayObservation> RelayTracking::observations() const {
    std::vector<RelayObservation> result;
    result.reserve(samples());
    for (const auto& pass : closed_)
        for (const auto& burst : pass) result.push_back(burst.observation);
    for (const auto& burst : open_) result.push_back(burst.observation);
    std::ranges::stable_sort(result, {}, &RelayObservation::utc);
    return result;
}

void RelayTracking::seed(const Orbit& orbit, Site site, const Mode& mode,
                         unsigned radius, std::span<const RelayObservation> records, double now) {
    *this = RelayTracking{};
    if (!std::isfinite(now) || now <= 0 || now >= 253402300800. ||
        records.size() > 9 * 32 || radius > 5 || orbit.norad() != mode.norad ||
        mode.receive_only() || !std::isfinite(mode.downlink_hz) || mode.downlink_hz <= 0)
        return;
    // Replay in time order, including the same pass boundaries and held-out
    // evaluation as live operation. A stale or future burst cannot establish
    // a current correction.
    double previous = 0;
    for (const auto& r : records) {
        if (!std::isfinite(r.utc) || r.utc <= 0 || r.utc > now || now-r.utc > max_history ||
            r.utc < previous || !std::isfinite(r.rf_drift_hz_s) ||
            std::abs(r.rf_drift_hz_s) > 1000 || !std::isfinite(r.uncertainty_hz_s) ||
            r.uncertainty_hz_s <= 0 || r.uncertainty_hz_s > .20 || !r.caller ||
            (r.kind != Detection::ft4 && r.kind != Detection::ft8)) continue;
        previous = r.utc;
        if (r.qth && (!std::isfinite(r.qth->latitude_deg) || !std::isfinite(r.qth->longitude_deg) ||
                      std::abs(r.qth->latitude_deg) > 90 || std::abs(r.qth->longitude_deg) > 180 ||
                      r.qth->altitude_m != 0)) continue;
        Detection event{r.kind, r.utc, 0, 0, r.qth,
                        FrequencyTrack{r.rf_drift_hz_s,r.uncertainty_hz_s,0,0,r.caller}};
        observe(orbit,site,mode,radius,event,0.);
    }
    advance(now);
}
void RelayTracking::observe(const Orbit& orbit,Site site,const Mode& mode,unsigned radius,
                            const Detection& d,double dial_rate) {
    if((d.kind!=Detection::ft4&&d.kind!=Detection::ft8)||!d.track||!d.track->caller||
       !std::isfinite(d.utc)||d.utc<=0||!std::isfinite(dial_rate)||radius>5||
       orbit.norad()!=mode.norad||orbit.period_seconds()>7200||
       !(d.track->uncertainty_hz_s>0&&d.track->uncertainty_hz_s<=.20))return;
    const double measured=d.track->drift_hz_s+dial_rate;
    if(!std::isfinite(measured)||!std::isfinite(mode.downlink_hz))return;
    // A reported grid is only a plausibility check. A whole four-character
    // cell and a stale parent can straddle a predicted horizon.
    if(d.qth) {
        const auto sender=orbit.at(d.utc,*d.qth);
        if(!sender||sender->elevation_deg< -5)return;
    }
    advance(d.utc);
    // Different FT banks can report bursts slightly out of order, but a
    // closed pass cannot be reopened by replaying a delayed decoder batch.
    if((open_.empty()&&last_>0&&d.utc<=last_+gap_)||
       d.utc+15<last_||open_.size()>=32)return;
    int repeats=0;
    for(const auto& b:open_)if(b.caller==d.track->caller) {
        if(std::abs(d.utc-b.utc)<4)return;
        ++repeats;
    }
    if(repeats>=4)return;
    if (std::abs(measured)>1000) return;
    Burst b{d.utc,d.track->caller,measured,{},
            {d.utc,measured,d.track->uncertainty_hz_s,d.track->caller,d.kind,d.qth}};
    const auto h=half_interval(d.kind);
    for(int j=0;j<9;++j) {
        const Adjustment a{3.*(j-4),0,d.utc};
        const auto p=adjusted_position(orbit,d.utc-h,site,a);
        const auto q=adjusted_position(orbit,d.utc+h,site,a);
        if(!p||!q||std::min(p->elevation_deg,q->elevation_deg)<5)return;
        b.predictions[j]=-mode.downlink_hz*(q->range_rate_km_s-p->range_rate_km_s)/(2*h*c);
        if(!std::isfinite(b.predictions[j]))return;
    }
    // A flat or turning arc cannot resolve the sign of a phase error.
    // Discard grossly inconsistent tracks before they can consume the cap.
    const auto [lo,hi]=std::ranges::minmax(b.predictions);
    if(std::abs(b.predictions[5]-b.predictions[3])<.12||
       !((b.predictions[4]-b.predictions[0])*(b.predictions[8]-b.predictions[4])>0)||
       measured<lo-1||measured>hi+1)return;
    open_.push_back(b);
    last_=std::max(last_,d.utc);
    gap_=std::max(1800.,.4*orbit.period_seconds());
}

void RelayTracking::advance(double utc) {
    if(!std::isfinite(utc))return;
    if(fit_&&utc>=fit_->reference_utc+lifetime) {
        fit_.reset();
        result_=collecting;
    }
    if(!closed_.empty()&&utc-closed_.front().front().utc>max_history)
        std::erase_if(closed_,[&](const Pass& p){return utc-p.front().utc>max_history;});
    if(open_.empty()||utc-last_<=gap_)return;
    std::set<std::uint32_t> callers;
    for(const auto& b:open_)callers.insert(b.caller);
    if(callers.size()>=2&&utc-open_.front().utc<=max_history) {
        if(closed_.size()==8)closed_.erase(closed_.begin());
        closed_.push_back(std::move(open_));
        evaluate();
    }
    open_.clear();
}

void RelayTracking::evaluate() {
    // Each caller gets one vote in each pass, irrespective of retransmissions.
    // Score whole passes once. A fit can't see the two held-out groups.
    const auto score=[](const Pass& p,double phase,double bias=0.) {
        std::map<std::uint32_t,std::vector<double>> costs;
        for(const auto& b:p)costs[b.caller].push_back(
            std::min(1.,std::abs(b.measured-b.expected(phase)-bias)));
        std::vector<double> per_caller;
        for(auto& [id,v]:costs)per_caller.push_back(median(std::move(v)));
        return median(std::move(per_caller));
    };
    const auto wins=[&](const Pass& p,double phase,double bias) {
        const double cost=score(p,phase);
        const double baseline=std::min(score(p,0),score(p,0,bias));
        return cost<.30&&cost+.035<baseline&&cost<.75*baseline;
    };
    // A later adverse group retires a previously helpful dial. Merely
    // confirming it never extends its lifetime.
    if(fit_) {
        if(wins(closed_.back(),fit_->shift_seconds,0)) {result_=retained;return;}
        fit_.reset();
        result_=rejected;
        return;
    }
    if(closed_.size()<required_passes) {result_=collecting;return;}
    result_=rejected;
    const auto count=closed_.size()-2;
    std::set<std::uint32_t> training,positive,negative;
    std::vector<double> null_bias;
    for(std::size_t i=0;i<count;++i) {
        std::map<std::uint32_t,std::vector<double>> residuals;
        for(const auto& b:closed_[i]) {
            training.insert(b.caller);
            (b.predictions[5]>b.predictions[3]?positive:negative).insert(b.caller);
            residuals[b.caller].push_back(b.measured-b.expected(0));
        }
        std::vector<double> by_caller;
        for(auto& [id,v]:residuals)by_caller.push_back(median(std::move(v)));
        null_bias.push_back(median(std::move(by_caller)));
    }
    // A constant oscillator drift or systematic sender slope can mimic
    // timing error on just one side of closest approach.
    if(training.size()<3||positive.size()<2||negative.size()<2)return;
    const auto bias=median(std::move(null_bias));
    auto training_cost=[&](double phase,double drift) {
        double sum=0;
        for(std::size_t i=0;i<count;++i)sum+=score(closed_[i],phase,drift);
        return sum/count;
    };
    double phase=0,best=training_cost(0,0);
    for(int k=-48;k<=48;++k) {
        const double cost=training_cost(k*.25,0);
        if(cost<best) {best=cost;phase=k*.25;}
    }
    if(std::abs(phase)<.5||std::abs(phase)>=12||best>=.30||
       best+.035>=std::min(training_cost(0,0),training_cost(0,bias)))return;
    bool unseen=false;
    for(std::size_t i=count;i<closed_.size();++i) {
        if(!wins(closed_[i],phase,bias))return;
        for(const auto& b:closed_[i])if(!training.contains(b.caller)) {
            // An unseen *outlier* is no independent confirmation.
            const double cost=std::abs(b.measured-b.expected(phase));
            unseen|=cost<.30&&cost+.035<std::abs(b.measured-b.expected(0));
        }
    }
    if(!unseen)return;
    // Date by the last observation, even on a delayed restart.
    fit_=Adjustment{phase,0,last_};
    result_=accepted;
}
}
