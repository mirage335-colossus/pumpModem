#include "datapump/satellite/relay_tracking.hpp"
#include "datapump/satellite/downlink.hpp"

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
int bins(double limit) {return 2*static_cast<int>(std::lround(limit/3.))+1;}
int center(double limit) {return static_cast<int>(std::lround(limit/3.));}
double fit_lifetime(bool maintenance) {
    return maintenance?RelayTracking::maintenance_lifetime:RelayTracking::lifetime;
}
}

bool RelayTracking::Burst::covers(double shift) const {
    if(std::abs(shift)>phase_limit)return false;
    const auto bin=center(phase_limit)+shift/3.;
    return visible[static_cast<int>(std::floor(bin))]&&visible[static_cast<int>(std::ceil(bin))];
}
double RelayTracking::Burst::expected(double shift) const {
    const double x=center(phase_limit)+shift/3;
    const int i=std::clamp(static_cast<int>(std::round(x)),1,bins(phase_limit)-2);
    const double f=x-i;
    return predictions[i]+.5*f*((predictions[i+1]-predictions[i-1])+
        f*(predictions[i+1]+predictions[i-1]-2*predictions[i]));
}

std::optional<Adjustment> RelayTracking::correction(double utc) const {
    if(fit_&&utc>fit_->reference_utc+gap_&&utc<fit_->reference_utc+fit_lifetime(maintenance_))return fit_;
    return {};
}

void RelayTracking::maintenance(bool enabled) {
    if(maintenance_==enabled)return;
    *this=RelayTracking{};
    maintenance_=enabled;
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
    const bool enabled=maintenance_;
    *this = RelayTracking{};
    maintenance_=enabled;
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
        observe(orbit,site,mode,radius,event,0.,r.rf_hz);
    }
    advance(now);
}
void RelayTracking::observe(const Orbit& orbit,Site site,const Mode& mode,unsigned radius,
                            const Detection& d,double dial_rate,std::optional<double> rf_hz) {
    if((d.kind!=Detection::ft4&&d.kind!=Detection::ft8)||!d.track||!d.track->caller||
       !std::isfinite(d.utc)||d.utc<=0||!std::isfinite(dial_rate)||radius>5||
       orbit.norad()!=mode.norad||mode.receive_only()||!(mode.uplink_hz>0)||orbit.period_seconds()>7200||
       !(d.track->uncertainty_hz_s>0&&d.track->uncertainty_hz_s<=.20))return;
    const double measured=d.track->drift_hz_s+dial_rate;
    if(!std::isfinite(measured)||!std::isfinite(mode.downlink_hz))return;
    // A reported grid is only a plausibility check. A whole four-character
    // cell and a stale parent can straddle a predicted horizon.
    if(rf_hz&&(!std::isfinite(*rf_hz)||*rf_hz<1e6||*rf_hz>1e11||
       !blind_downlink(mode,1000).contains(*rf_hz)))return;
    if(d.qth) {
        if(!std::isfinite(d.qth->latitude_deg)||!std::isfinite(d.qth->longitude_deg)||
           std::abs(d.qth->latitude_deg)>90||std::abs(d.qth->longitude_deg)>180||
           d.qth->altitude_m!=0)return;
        const auto sender=orbit.at(d.utc,*d.qth);
        if(!sender||sender->elevation_deg< -5)return;
    }
    advance(d.utc);
    // Different FT banks can report bursts slightly out of order, but a
    // closed pass cannot be reopened by replaying a delayed decoder batch.
    // Allow a 15 s slot plus modest decoder timestamp jitter.
    if((open_.empty()&&last_>0&&d.utc<=last_+gap_)||
       d.utc+16<last_||open_.size()>=32)return;
    int repeats=0;
    for(const auto& b:open_)if(b.caller==d.track->caller) {
        if(std::abs(d.utc-b.utc)<4)return;
        ++repeats;
    }
    if(repeats>=4)return;
    if (std::abs(measured)>1000) return;
    Burst b{};
    b.utc=d.utc;b.caller=d.track->caller;b.measured=measured;
    b.phase_limit=maintenance_?120.:12.;
    b.predictions.resize(bins(b.phase_limit));
    if(rf_hz)b.downlink.resize(b.predictions.size());
    b.observation={d.utc,measured,d.track->uncertainty_hz_s,d.track->caller,d.kind,d.qth,rf_hz};
    const auto h=half_interval(d.kind);
    const auto fixed_prediction=[&](Burst& burst,Site cell) {
        burst.fixed_uplink.resize(burst.predictions.size());
        burst.fixed_slope.resize(burst.predictions.size());
        std::array<Site,5> grid{cell};
        // Four-character Maidenhead cells cover 2 degrees longitude and
        // 1 degree latitude. The center and corners sample their uncertainty.
        for(int k=1;k<5;++k) grid[k]={
            std::clamp(cell.latitude_deg+(k&1?.5:-.5),-90.,90.),
            std::remainder(cell.longitude_deg+(k&2?1.:-1.),360.),0};
        const double t=burst.utc;
        const double factor=(mode.inverting?1.:-1.)*mode.uplink_hz/c;
        for(int j=0;j<bins(burst.phase_limit);++j)for(int k=0;k<5;++k) {
            const Adjustment a{3.*(j-center(burst.phase_limit)),0,t};
            const auto m=adjusted_position(orbit,t,grid[k],a);
            const auto l=adjusted_position(orbit,t-h,grid[k],a);
            const auto r=adjusted_position(orbit,t+h,grid[k],a);
            if(!m||!l||!r)return false;
            burst.fixed_uplink[j][k]=factor*m->range_rate_km_s;
            burst.fixed_slope[j][k]=burst.predictions[j]+
                factor*(r->range_rate_km_s-l->range_rate_km_s)/(2*h);
        }
        return true;
    };
    for(int j=0;j<bins(b.phase_limit);++j) {
        const Adjustment a{3.*(j-center(b.phase_limit)),0,d.utc};
        const auto p=adjusted_position(orbit,d.utc-h,site,a);
        const auto q=adjusted_position(orbit,d.utc+h,site,a);
        if(!p||!q)return;
        b.visible[j]=std::min(p->elevation_deg,q->elevation_deg)>=5.;
        if(!maintenance_&&!b.visible[j])return;
        b.predictions[j]=-mode.downlink_hz*(q->range_rate_km_s-p->range_rate_km_s)/(2*h*c);
        if(!std::isfinite(b.predictions[j]))return;
        if(rf_hz) {
            const auto middle=adjusted_position(orbit,d.utc,site,a);
            if(!middle)return;
            b.downlink[j]=-mode.downlink_hz*middle->range_rate_km_s/c;
        }
    }
    if(std::ranges::none_of(b.visible,[](bool v){return v;}))return;
    if(rf_hz&&d.qth&&!fixed_prediction(b,*d.qth))return;
    // A flat or turning arc cannot resolve the sign of a phase error.
    // Keep a separate slope gate for RF-bearing diagnostics.
    const auto [lo,hi]=std::ranges::minmax(b.predictions);
    const int mid=center(b.phase_limit);
    b.slope_valid=!(std::abs(b.predictions[mid+1]-b.predictions[mid-1])<.12||
       !((b.predictions[mid]-b.predictions[mid-4])*(b.predictions[mid+4]-b.predictions[mid])>0)||
       measured<lo-1||measured>hi+1);
    // Keep inconsistent RF observations for diagnostics. Slope-only records
    // preserve the original screening behavior.
    if(!b.slope_valid&&!rf_hz)return;
    // Repeated CQ and directed messages need not all contain a locator.
    // Use one consistent reported cell for the entire caller/protocol group.
    // Conflicting cells make the attribution ambiguous, even if slopes fit.
    if(rf_hz) {
        const auto related=[&](const Burst& x) {
            return x.observation.rf_hz&&x.caller==b.caller&&x.observation.kind==d.kind;
        };
        if(!d.qth) {
            for(const auto& a:open_)if(related(a)&&a.observation.qth) {
                if(!fixed_prediction(b,*a.observation.qth))return;
                break;
            }
        } else for(auto& a:open_)if(related(a)&&!a.observation.qth)
            if(!fixed_prediction(a,*d.qth))return;
    }
    open_.insert(std::ranges::upper_bound(open_,b.utc,{},&Burst::utc),std::move(b));
    open_motion_=classify(open_);
    last_=std::max(last_,d.utc);
    gap_=std::max(1800.,.4*orbit.period_seconds());
}

RelayTracking::MotionSummary RelayTracking::classify(Pass& pass) const {
    MotionSummary counts;
    using Key=std::pair<std::uint32_t,Detection::Kind>;
    std::map<Key,std::vector<Burst*>> groups;
    for(auto& b:pass) {
        // Older observations retain the original slope screening and gates.
        b.eligible=b.slope_valid;
        if(b.observation.rf_hz)groups[{b.caller,b.observation.kind}].push_back(&b);
    }
    for(auto& [key,group]:groups) {
        (void)key;
        const auto& first=*group.front();
        const double phase_limit=first.phase_limit;
        std::optional<Site> cell;
        bool conflict=false;
        for(auto* b:group)if(const auto& q=b->observation.qth) {
            if(cell&&(cell->latitude_deg!=q->latitude_deg||cell->longitude_deg!=q->longitude_deg))conflict=true;
            cell=q;
        }
        if(conflict) {
            for(auto* b:group)b->eligible=false;
            ++counts.ambiguous;
            continue;
        }
        const bool have_grid=cell.has_value();
        bool down=false,fixed=false;
        // Interpolate the phase grid. A single candidate phase and grid
        // sample must explain the whole group. Caller carrier intercepts
        // cancel in differences from the first burst.
        const int maximum=static_cast<int>(phase_limit*4);
        for(int step=0;step<=2*maximum&&! (down&&fixed);++step) {
            const double shift=-phase_limit+step*.25;
            if(std::ranges::any_of(group,[&](const Burst* b){return !b->covers(shift);}))continue;
            const double x=(shift+phase_limit)/3.;
            const int lo=std::min(bins(phase_limit)-2,static_cast<int>(x));
            const double f=x-lo;
            const auto interp=[&](const auto& v) {return v[lo]+f*(v[lo+1]-v[lo]);};
            bool d_ok=true;
            for(const auto* b:group) {
                const double tol=std::max(.4,3*b->observation.uncertainty_hz_s);
                const double dt=b->utc-first.utc;
                const double measured=*b->observation.rf_hz-*first.observation.rf_hz;
                const double expected=interp(b->downlink)-interp(first.downlink);
                d_ok&=std::abs(b->measured-b->expected(shift))<=tol&&
                      std::abs(measured-expected)<=3.+.05*std::abs(dt);
            }
            down|=d_ok;
            if(!have_grid)continue;
            for(int k=0;k<5&&!fixed;++k) {
                bool f_ok=true;
                for(const auto* b:group) {
                    const double tol=std::max(.4,3*b->observation.uncertainty_hz_s);
                    const double dt=b->utc-first.utc;
                    const double measured=*b->observation.rf_hz-*first.observation.rf_hz;
                    const int index=lo;
                    const auto at=[&](const Burst& z) {
                        return interp(z.downlink)+z.fixed_uplink[index][k]+
                            f*(z.fixed_uplink[index+1][k]-z.fixed_uplink[index][k]);
                    };
                    const double slope=b->fixed_slope[index][k]+
                        f*(b->fixed_slope[index+1][k]-b->fixed_slope[index][k]);
                    f_ok&=std::abs(b->measured-slope)<=tol&&
                        std::abs(measured-(at(*b)-at(first)))<=3.+.05*std::abs(dt);
                }
                fixed|=f_ok;
            }
        }
        // A singleton remains usable under the original slope gates unless
        // the fixed-ground hypothesis also explains it. Missing grids cannot
        // discriminate uplink behavior. Both plausible cases are excluded.
        const bool usable=down&&!fixed;
        for(auto* b:group)b->eligible=usable&&b->slope_valid;
        if(down&&fixed)++counts.ambiguous;
        else if(fixed)++counts.fixed_uplink;
        else if(down&&group.size()>1&&have_grid)++counts.downlink;
        else if(down)++counts.pending;
        else ++counts.inconsistent;
    }
    return counts;
}

RelayTracking::MotionSummary RelayTracking::motion_summary() const {
    MotionSummary total=open_motion_;
    for(const auto& [utc,s]:motion_history_) {
        total.downlink+=s.downlink;total.fixed_uplink+=s.fixed_uplink;
        total.ambiguous+=s.ambiguous;total.inconsistent+=s.inconsistent;
        total.pending+=s.pending;
    }
    return total;
}

void RelayTracking::advance(double utc) {
    if(!std::isfinite(utc))return;
    if(fit_&&utc>=fit_->reference_utc+fit_lifetime(maintenance_)) {
        fit_.reset();
        result_=collecting;
    }
    if(!closed_.empty()&&utc-closed_.front().front().utc>max_history)
        std::erase_if(closed_,[&](const Pass& p){return utc-p.front().utc>max_history;});
    std::erase_if(motion_history_,[&](const auto& item){return utc-item.first>max_history;});
    if(open_.empty()||utc-last_<=gap_)return;
    std::set<std::uint32_t> callers;
    for(const auto& b:open_)if(b.eligible)callers.insert(b.caller);
    if(utc-open_.front().utc<=max_history) {
        if(motion_history_.size()==8)motion_history_.erase(motion_history_.begin());
        motion_history_.emplace_back(open_.front().utc,open_motion_);
    }
    if(callers.size()>=2&&utc-open_.front().utc<=max_history) {
        if(closed_.size()==8)closed_.erase(closed_.begin());
        closed_.push_back(std::move(open_));
        evaluate();
    }
    open_.clear();
    open_motion_={};
}

void RelayTracking::evaluate() {
    // Each caller gets one vote in each pass, irrespective of retransmissions.
    // Score whole passes once. A fit can't see the two held-out groups.
    const auto score=[](const Pass& p,double phase,double bias=0.) {
        std::map<std::uint32_t,std::vector<double>> costs;
        for(const auto& b:p)if(b.eligible)costs[b.caller].push_back(
            b.covers(phase)?std::min(1.,std::abs(b.measured-b.expected(phase)-bias)):1.);
        std::vector<double> per_caller;
        for(auto& [id,v]:costs)per_caller.push_back(median(std::move(v)));
        return per_caller.empty()?1.:median(std::move(per_caller));
    };
    // Relative RF is a consistency veto only. It never improves the slope
    // score or supplies a vote. Require the proposed phase to explain the
    // same relative trajectories used to screen each caller.
    const auto compatible=[](const Pass& p,double phase) {
        const double limit=p.front().phase_limit;
        const double x=(phase+limit)/3.;
        const int lo=std::clamp(static_cast<int>(x),0,bins(limit)-2);
        const double f=x-lo;
        using Key=std::pair<std::uint32_t,Detection::Kind>;
        std::map<Key,const Burst*> first;
        for(const auto& b:p)if(b.eligible&&!b.covers(phase))return false;
        for(const auto& b:p)if(b.eligible&&b.observation.rf_hz) {
            const auto [it,inserted]=first.emplace(Key{b.caller,b.observation.kind},&b);
            if(inserted)continue;
            const auto& a=*it->second;
            const auto frequency=[&](const Burst& z) {
                return z.downlink[lo]+f*(z.downlink[lo+1]-z.downlink[lo]);
            };
            const double difference=*b.observation.rf_hz-*a.observation.rf_hz;
            if(std::abs(difference-(frequency(b)-frequency(a)))>3.+.05*std::abs(b.utc-a.utc))
                return false;
        }
        return true;
    };
    const auto wins=[&](const Pass& p,double phase,double bias) {
        const double cost=score(p,phase);
        const double baseline=std::min(score(p,0),score(p,0,bias));
        return compatible(p,phase)&&cost<.30&&cost+.035<baseline&&cost<.75*baseline;
    };
    // In maintenance mode, each newly closed diverse pass is an independent
    // recency check. A small per-pass re-centering search also follows slow
    // orbital phase drift. It is bounded around the incumbent, and a candidate
    // must improve the current pass materially while still beating the zero
    // correction baseline. This avoids jumping to a distant same-pass fit.
    if(fit_) {
        const auto& latest=closed_.back();
        double retained_phase=fit_->shift_seconds;
        double retained_cost=score(latest,retained_phase);
        if(maintenance_) {
            const double limit=latest.front().phase_limit;
            double best_phase=retained_phase;
            double best_cost=retained_cost;
            const int center_step=static_cast<int>(std::lround(retained_phase*4));
            for(int step=center_step-12;step<=center_step+12;++step) {
                const double candidate=step*.25;
                if(std::abs(candidate)>=limit-.25)continue;
                const double cost=score(latest,candidate);
                if(cost<best_cost) {best_cost=cost;best_phase=candidate;}
            }
            if(std::abs(best_phase-retained_phase)>=.5&&
               best_cost+.035<retained_cost&&wins(latest,best_phase,0))
                retained_phase=best_phase;
        }
        if(wins(latest,retained_phase,0)) {
            if(maintenance_) {
                fit_->shift_seconds=retained_phase;
                fit_->reference_utc=last_;
            }
            result_=retained;return;
        }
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
        for(const auto& b:closed_[i])if(b.eligible) {
            training.insert(b.caller);
            (b.expected(3)>b.expected(-3)?positive:negative).insert(b.caller);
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
        for(std::size_t i=0;i<count;++i)
            sum+=phase!=0&&!compatible(closed_[i],phase)?1.:score(closed_[i],phase,drift);
        return sum/count;
    };
    const double limit=closed_.front().front().phase_limit;
    double phase=0,best=training_cost(0,0);
    const int steps=static_cast<int>(limit*4);
    for(int k=-steps;k<=steps;++k) {
        const double cost=training_cost(k*.25,0);
        if(cost<best) {best=cost;phase=k*.25;}
    }
    if(std::abs(phase)<.5||std::abs(phase)>=limit||best>=.30||
       best+.035>=std::min(training_cost(0,0),training_cost(0,bias)))return;
    bool unseen=false;
    for(std::size_t i=count;i<closed_.size();++i) {
        if(!wins(closed_[i],phase,bias))return;
        for(const auto& b:closed_[i])if(b.eligible&&!training.contains(b.caller)) {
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
