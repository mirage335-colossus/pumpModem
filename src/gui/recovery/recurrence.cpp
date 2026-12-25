#include "recurrence.hpp"
#include "datapump/satellite/catalog.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>

namespace datapump::gui::recovery_ui {
namespace {
// Engineering bounds on a local observing schedule, not constraints on a
// spacecraft's orbit. A repeat may span many revolutions.
constexpr double separation=20*60.,minimum=80*60.,maximum=36*3600.,gate=6*60.;
constexpr double rf_gate=800.; // Half a blind-search tile.
struct Point {double t,hz,half_span;};
struct Fit {double base=0,period=0,hz=0,width=0;unsigned votes=0;};

double median(std::span<const double> x) {
    std::array<double,16> sorted{};
    std::copy(x.begin(),x.end(),sorted.begin());
    std::sort(sorted.begin(),sorted.begin()+x.size());
    return (sorted[x.size()/2]+sorted[(x.size()-1)/2])*.5;
}

// A candidate interval must actually occur between two observed openings.
// Dividing the intervals by arbitrary integers manufactures short aliases
// for which no reception has ever been observed. Other gaps may be multiples.
Fit fit(std::span<const Point> train,const Point& anchor,double interval) {
    std::array<double,12> times{},cycles{},frequencies{};
    unsigned n=0;
    double width=0,sx=0,sy=0,sxx=0,sxy=0;
    bool adjacent=false;
    for(const auto& p:train) {
        const double dt=p.t-anchor.t,k=std::round(dt/interval);
        if(std::abs(dt-k*interval)>gate||std::abs(p.hz-anchor.hz)>rf_gate)continue;
        if(n&&k==cycles[n-1])return {};
        if(n&&k==cycles[n-1]+1)adjacent=true;
        times[n]=dt;cycles[n]=k;frequencies[n]=p.hz;++n;
        sx+=k;sy+=dt;sxx+=k*k;sxy+=k*dt;
        width=std::max(width,p.half_span);
    }
    if(!adjacent||n<3||4*n<3*train.size())return {};
    const double period=(n*sxy-sx*sy)/(n*sxx-sx*sx);
    if(period<minimum||period>maximum)return {};
    const double phase=(sy-period*sx)/n;
    const double center=median(std::span(frequencies).first(n));
    for(unsigned i=0;i<n;++i) {
        const double error=std::abs(times[i]-phase-period*cycles[i]);
        if(error>gate||std::abs(frequencies[i]-center)>rf_gate)return {};
        width=std::max(width,error);
    }
    return {anchor.t+phase+cycles[n-1]*period,period,center,width,n};
}
}

Recurrence::Recurrence():history_(satellite::catalog().size()) {}
void Recurrence::clear() {std::fill(history_.begin(),history_.end(),std::array<std::array<History,paths>,2>{});}

void Recurrence::observe(unsigned target,std::span<const legacy::Ft4Evidence> hits) {
    if(target>=history_.size()||satellite::catalog()[target].receive_only())return;
    auto& bank=history_[target];
    const auto& mode=satellite::catalog()[target];
    // A checked join may establish *one* arc during periodic outages.
    // Count its actual endpoint slots, never a synthetic extra decode.
    // The complete support lies within one arc. Its newest slot cannot
    // reappear in a later validation arc, even after another combination.
    static_assert(legacy::Ft4Evidence::maximum_span<separation);
    struct Slot {double utc,rf_hz,drift;bool ft8;};
    std::array<Slot,128> batch{};
    unsigned count=0;
    for(const auto& e:hits.first(std::min(hits.size(),batch.size()/2))) {
        if(e.message.empty()||!e.observations||e.observations>12||
           e.symbols<e.checked_symbols()||e.symbols>e.data_symbols()||!e.path_consistent||
           !std::isfinite(e.utc)||e.utc<0||e.utc>1.e11||
           !std::isfinite(e.rf_hz)||!std::isfinite(e.drift_hz_s)||std::abs(e.drift_hz_s)>300||
           !std::isfinite(e.first_drift_hz_s)||
           (e.observations>1&&(!std::isfinite(e.first_utc)||e.first_utc<=0||!std::isfinite(e.first_rf_hz))))continue;
        const double radius=mode.bandwidth_hz/2+(mode.uplink_hz+mode.downlink_hz)*100./299792.458+20000.;
        if(std::abs(e.rf_hz-mode.downlink_hz)>radius)continue;
        if(e.observations>1) {
            const double span=e.utc-e.first_utc;
            if(!std::isfinite(e.first_utc)||e.first_utc<=0||!std::isfinite(e.first_rf_hz)||
               span<(e.slot_seconds()-.3)*(e.observations-1)||span>legacy::Ft4Evidence::maximum_span||
               std::abs(e.first_rf_hz-mode.downlink_hz)>radius)continue;
            batch[count++]={e.first_utc,e.first_rf_hz,e.first_drift_hz_s,e.ft8};
        }
        batch[count++]={e.utc,e.rf_hz,e.drift_hz_s,e.ft8};
    }
    std::sort(batch.begin(),batch.begin()+count,[](auto a,auto b){return a.utc<b.utc;});
    for(unsigned i=0;i<count;++i) {
        const auto& e=batch[i];
        auto& paths=bank[e.ft8?1:0];
        History* selected=nullptr;
        double best=std::numeric_limits<double>::infinity(),second=best;
        double best_hz=0,second_hz=0;
        bool duplicate=false;
        for(auto& h:paths) {
            const auto& a=h.current;
            double cost=std::numeric_limits<double>::infinity();
            double reference_hz=0;
            if(a.count) {
                const double dt=e.utc-a.last;
                if(dt< -1.)continue;
                if(std::abs(dt)<(e.ft8?7.5:3.75)) {
                    if(std::abs(e.rf_hz-h.last_hz)<24.)duplicate=true;
                    continue; // Another physical frequency in this same slot needs its own lane.
                }
                if(dt>=separation) {
                    std::array<double,16> tones{};
                    unsigned n=0;
                    for(unsigned j=0;j<h.size;++j)
                        for(unsigned k=0;k<h.closed[j].count&&n<tones.size();++k)tones[n++]=h.closed[j].tones[k];
                    for(unsigned k=0;k<a.count&&n<tones.size();++k)tones[n++]=a.tones[k];
                    if(n) {
                        reference_hz=median(std::span(tones).first(n));
                        if(std::abs(e.rf_hz-reference_hz)<=rf_gate)
                            cost=std::abs(e.rf_hz-reference_hz)/rf_gate;
                    }
                } else {
                    const double predicted=h.last_hz+h.last_drift*dt;
                    reference_hz=predicted;
                    const double tolerance=std::max(35.,std::min(240.,15.+4.*dt));
                    const double error=std::abs(e.rf_hz-predicted);
                    if(error<=tolerance)cost=error/tolerance;
                }
            } else if(h.size) {
                std::array<double,16> tones{};
                unsigned n=0;
                for(unsigned j=0;j<h.size;++j)
                    for(unsigned k=0;k<h.closed[j].count&&n<tones.size();++k)tones[n++]=h.closed[j].tones[k];
                if(n) {
                    reference_hz=median(std::span(tones).first(n));
                    if(std::abs(e.rf_hz-reference_hz)<=rf_gate)
                        cost=std::abs(e.rf_hz-reference_hz)/rf_gate;
                }
            }
            if(cost<best) {
                second=best;second_hz=best_hz;
                best=cost;best_hz=reference_hz;selected=&h;
            } else if(cost<second) {second=cost;second_hz=reference_hz;}
        }
        if(duplicate)continue;
        // A close numerical tie between distinct predicted RF paths is an
        // unresolved observation; don't fuse it. If both lanes predict the
        // same RF within measurement resolution, assigning the event to the
        // better lane cannot create an averaged path and avoids splitting one
        // source across lanes on overlapping decoder windows.
        if(selected&&second<best+.08&&std::abs(best_hz-second_hz)>24.)continue;
        if(!selected) {
            auto free=std::ranges::find_if(paths,[](const History& h){return !h.current.count&&!h.size;});
            if(free!=paths.end())selected=&*free;
            else {
                selected=&*std::min_element(paths.begin(),paths.end(),[&](const History& a,const History& b) {
                    return a.current.last<b.current.last;
                });
            }
        }
        auto& h=*selected;
        auto& a=h.current;
        if(a.count&&e.utc-a.last>=separation) {
            if(a.count>=2) {
                if(h.size==h.closed.size()) {
                    std::move(h.closed.begin()+1,h.closed.end(),h.closed.begin());
                    --h.size;
                }
                h.closed[h.size++]=a;
            }
            a={};
        }
        if(!a.count)a.first=e.utc;
        a.last=e.utc;
        if(a.count==a.tones.size()) {
            std::move(a.tones.begin()+1,a.tones.end(),a.tones.begin());
            --a.count;
        }
        a.tones[a.count++]=e.rf_hz;
        h.last_utc=e.utc;h.last_hz=e.rf_hz;h.last_drift=e.drift;
    }
}

Recurrence::Prediction Recurrence::predict(unsigned target,double now) const {
    Prediction result;
    if(target>=history_.size()||!std::isfinite(now))return result;
    const auto& modes=history_[target];
    std::vector<Prediction> candidates;
    for(unsigned mode=0;mode<modes.size();++mode)for(const auto& h:modes[mode]) {
        if(!h.current.count||now<h.current.last)continue;
        std::array<Point,13> pts{};
        unsigned n=0;
        auto append=[&](const Arc& a) {
            if(a.count<2||a.last-a.first>2700||now-a.last>14*86400.)return;
            pts[n++]={(a.first+a.last)*.5,median(std::span(a.tones).first(a.count)),(a.last-a.first)*.5};
        };
        for(unsigned i=0;i<h.size;++i)append(h.closed[i]);
        append(h.current);
        if(n<4)continue;
        // Freeze the strongest cadence for this individual RF path.
        const auto train=std::span(pts).first(n-1);
        Fit best;
        bool conflict=false;
        for(unsigned i=0;i<train.size();++i)for(unsigned j=i+1;j<train.size();++j) {
            const auto interval=train[j].t-train[i].t;
            if(interval<minimum-gate||interval>maximum+gate)continue;
            const auto f=fit(train,train[i],interval);
            if(!f.votes||f.votes<best.votes)continue;
            if(f.votes>best.votes) {best=f;conflict=false;}
            else if(std::abs(f.period-best.period)>gate||std::abs(f.hz-best.hz)>rf_gate||
                    std::abs(std::remainder(f.base-best.base,best.period))>gate)conflict=true;
        }
        Prediction candidate;
        candidate.arcs=n;
        candidate.ft8=mode!=0;
        if(!best.votes||conflict) {
            candidate.state=Prediction::ambiguous;
            candidates.push_back(candidate);
            continue;
        }
        const auto& test=pts[n-1];
        const double cycles=std::round((test.t-best.base)/best.period);
        const double center=best.base+cycles*best.period;
        const double residual=std::abs(test.t-center);
        if(cycles<1||cycles>3||residual>gate||std::abs(test.hz-best.hz)>rf_gate) {
            candidate.state=Prediction::missed;
            candidates.push_back(candidate);
            continue;
        }
        candidate.period=best.period;
        candidate.utc=center+best.period;
        candidate.hz=best.hz;
        candidate.width=std::clamp(60.+std::max({best.width,test.half_span,residual})*1.5,180.,600.);
        candidate.state=now>candidate.utc+candidate.width?Prediction::expired:Prediction::checked;
        candidates.push_back(candidate);
    }
    const Prediction* best_checked=nullptr;
    for(const auto& candidate:candidates)if(candidate.state==Prediction::checked&&
       (!best_checked||candidate.arcs>best_checked->arcs||
        (candidate.arcs==best_checked->arcs&&best_checked->ft8&&!candidate.ft8)||
        (candidate.arcs==best_checked->arcs&&candidate.ft8==best_checked->ft8&&candidate.width<best_checked->width)))
        best_checked=&candidate;
    if(best_checked) {
        result=*best_checked;
        return result;
    }
    if(candidates.empty())return result;
    result=*std::max_element(candidates.begin(),candidates.end(),[](const auto& a,const auto& b) {
        if(a.arcs!=b.arcs)return a.arcs<b.arcs;
        // Preserve the prior single-history distinction when paths have
        // equally much evidence: a withheld slot is more actionable than
        // a stale forecast, and an unresolved fit remains ambiguous.
        auto rank=[](Prediction::State s) {
            switch(s) {
            case Prediction::missed:return 3;
            case Prediction::ambiguous:return 2;
            case Prediction::expired:return 1;
            default:return 0;
            }
        };
        return rank(a.state)<rank(b.state);
    });
    return result;
}
std::optional<double> Recurrence::hint(unsigned target,double now) const {
    const auto p=predict(target,now);
    if(p.state==Prediction::checked&&std::abs(now-p.utc)<=p.width)return p.hz;
    return {};
}
std::string Recurrence::summary(unsigned target,double now) const {
    const auto p=predict(target,now);
    std::ostringstream out;
    out<<"Local RX · "<<p.arcs<<" arcs · ";
    switch(p.state) {
    case Prediction::collecting:out<<"need 3 training + 1 later arc, each with two slots in one mode";break;
    case Prediction::ambiguous:out<<"no unique repeat interval";break;
    case Prediction::missed:out<<"later arc disagrees or gap too large";break;
    case Prediction::expired:out<<"revisit expired · waiting for new evidence";break;
    case Prediction::checked: {
        const auto t=static_cast<long long>(std::round(p.utc))%86400;
        out<<"possible "<<std::setfill('0')<<std::setw(2)<<t/3600<<':'<<std::setw(2)<<t/60%60
           <<" UTC ±"<<int(std::ceil(p.width/60.))<<" min";
        if(now<p.utc-p.width)out<<" in "<<int(std::round((p.utc-now)/60.))<<" min";
        else out<<" now";
        out<<" · "<<std::fixed<<std::setprecision(0)<<p.hz<<" Hz · activity only";
        break;
    }}
    return out.str();
}
}
