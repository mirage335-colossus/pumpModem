#include "recurrence.hpp"
#include "datapump/satellite/catalog.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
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
void Recurrence::clear() {std::fill(history_.begin(),history_.end(),History{});}

void Recurrence::observe(unsigned target,std::span<const legacy::Ft4Evidence> hits) {
    if(target>=history_.size()||satellite::catalog()[target].receive_only())return;
    auto& h=history_[target];
    const auto& mode=satellite::catalog()[target];
    // A checked join may establish *one* arc during periodic outages.
    // Count its actual endpoint slots, never a synthetic extra decode.
    // The complete support lies within one arc. Its newest slot cannot
    // reappear in a later validation arc, even after another combination.
    static_assert(legacy::Ft4Evidence::maximum_span<separation);
    struct Slot {double utc,rf_hz;};
    std::array<Slot,128> batch{};
    unsigned count=0;
    for(const auto& e:hits.first(std::min(hits.size(),batch.size()/2))) {
        if(e.message.empty()||!e.observations||e.observations>12||e.symbols<46||e.symbols>87||
           !std::isfinite(e.utc)||e.utc<0||e.utc>1.e11||
           !std::isfinite(e.rf_hz)||!std::isfinite(e.drift_hz_s)||std::abs(e.drift_hz_s)>300)continue;
        const double radius=mode.bandwidth_hz/2+(mode.uplink_hz+mode.downlink_hz)*100./299792.458+20000.;
        if(std::abs(e.rf_hz-mode.downlink_hz)>radius)continue;
        if(e.observations>1) {
            const double span=e.utc-e.first_utc;
            if(!std::isfinite(e.first_utc)||e.first_utc<=0||!std::isfinite(e.first_rf_hz)||
               span<7.2*(e.observations-1)||span>legacy::Ft4Evidence::maximum_span||
               std::abs(e.first_rf_hz-mode.downlink_hz)>radius)continue;
            batch[count++]={e.first_utc,e.first_rf_hz};
        }
        batch[count++]={e.utc,e.rf_hz};
    }
    std::sort(batch.begin(),batch.begin()+count,[](auto a,auto b){return a.utc<b.utc;});
    auto& a=h.current;
    for(unsigned i=0;i<count;++i) {
        const auto& e=batch[i];
        if(a.count&&e.utc-a.last<6.75)continue; // Same slot, stale or overlapping visit.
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
    }
}

Recurrence::Prediction Recurrence::predict(unsigned target,double now) const {
    Prediction result;
    if(target>=history_.size()||!std::isfinite(now))return result;
    const auto& h=history_[target];
    if(!h.current.count||now<h.current.last)return result;
    std::array<Point,13> pts{};
    auto append=[&](const Arc& a) {
        if(a.count<2||a.last-a.first>2700||now-a.last>14*86400.)return;
        pts[result.arcs++]={(a.first+a.last)*.5,median(std::span(a.tones).first(a.count)),(a.last-a.first)*.5};
    };
    for(unsigned i=0;i<h.size;++i)append(h.closed[i]);
    append(h.current);
    if(result.arcs<4)return result;
    // Freeze the strongest training cadence before testing the newest arc.
    // A tied but incompatible hypothesis needs another listening opportunity.
    const auto train=std::span(pts).first(result.arcs-1);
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
    if(!best.votes||conflict) {result.state=Prediction::ambiguous;return result;}
    const auto& test=pts[result.arcs-1];
    const double cycles=std::round((test.t-best.base)/best.period);
    const double center=best.base+cycles*best.period;
    const double residual=std::abs(test.t-center);
    if(cycles<1||cycles>3||residual>gate||std::abs(test.hz-best.hz)>rf_gate) {
        result.state=Prediction::missed;return result;
    }
    result.period=best.period;
    result.utc=center+best.period;
    result.hz=best.hz;
    // An RX search allowance, not a statistical confidence interval. Expire
    // after one opportunity. A withheld/missed opening cannot renew the fit.
    result.width=std::clamp(60.+std::max({best.width,test.half_span,residual})*1.5,180.,600.);
    result.state=now>result.utc+result.width?Prediction::expired:Prediction::checked;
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
    case Prediction::collecting:out<<"need 3 training + 1 later arc, each with two FT4 slots (checked joins count)";break;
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
