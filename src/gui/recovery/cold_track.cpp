#include "cold_track.hpp"
#include "plan.hpp"
#include "datapump/satellite/catalog.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace datapump::gui::recovery_ui {
namespace {
constexpr double light=299792.458, gap=1200.,lifetime=86400.;
using Hit=legacy::Ft4Evidence;
std::string timestamp(double utc) {
    using namespace std::chrono;
    const sys_seconds s{seconds{std::llround(utc)}};
    const auto d=floor<days>(s);
    const year_month_day ymd{d};
    const hh_mm_ss clock{s-d};
    std::ostringstream out;
    out<<std::setfill('0')<<std::setw(2)<<unsigned(ymd.month())<<'-'<<std::setw(2)<<unsigned(ymd.day())
       <<" "<<std::setw(2)<<clock.hours().count()<<':'<<std::setw(2)<<clock.minutes().count()
       <<':'<<std::setw(2)<<clock.seconds().count();
    return out.str();
}
void record(Arc& arc,Reading p) {
    if(arc.size()>=128)return;
    auto it=std::ranges::lower_bound(arc,p.utc,{},&Reading::utc);
    if(it!=arc.end()&&it->utc-p.utc<6.75)return;
    if(it!=arc.begin()&&p.utc-std::prev(it)->utc<6.75)return;
    arc.insert(it,p);
}
// A short step in an operator's tuning is not an instantaneous change in
// orbital speed. Keep the longest physically plausible falling sequence.
Arc motion(const Arc& a,double ref) {
    if(a.size()<2||a.back().utc-a.front().utc>2400)return {};
    std::vector<unsigned> parent(a.size()),length(a.size(),1);
    unsigned best=0;
    for(unsigned i=0;i<a.size();++i) {
        parent[i]=i;
        for(unsigned j=0;j<i;++j) {
            const double speed=(a[j].hz-a[i].hz)*light/ref;
            const double dt=a[i].utc-a[j].utc;
            if(speed<.001*dt||speed>.195*dt+.05||length[j]+1<=length[i])continue;
            parent[i]=j;length[i]=length[j]+1;
        }
        if(length[i]>length[best])best=i;
    }
    if(length[best]<2||length[best]*2<a.size())return {};
    Arc result;
    for(unsigned j=best;;j=parent[j]) {
        result.push_back(a[j]);
        if(parent[j]==j)break;
    }
    std::ranges::reverse(result);
    if(result.front().hz-result.back().hz<ref*.10/light)return {};
    return result;
}
double prediction(const InitialOrbit& f,double ref,const satellite::Position& p) {
    return ref*(1.-p.range_rate_km_s/light)+f.bias_hz;
}
}

ColdTrack::ColdTrack(unsigned target,satellite::Site site,bool fixed_uplink)
    :id_(satellite::catalog()[target].norad),station_(site),center_(ft_center(target)),
     sensitivity_(center_),fixed_(fixed_uplink) {
    const auto& m=satellite::catalog()[target];
    // First-order two-leg Doppler for nearby stations. Inverting U/v
    // relays can *rise* in received frequency as range rate increases.
    if(fixed_)sensitivity_+=(m.inverting?-1.:1.)*m.uplink_hz+(center_-m.downlink_hz);
    reference_=std::abs(sensitivity_);
}
void ColdTrack::observe(std::span<const Hit> hits,bool forecast_dial) {
    if(reference_<1.e7||reference_>1.e9)return;
    auto valid=[&](double utc,double hz) {
        return std::isfinite(utc)&&utc>0&&utc<7.e9&&std::isfinite(hz)&&
               std::abs(hz-center_)<=reference_*35.e-6;
    };
    for(const auto& h:hits.first(std::min<std::size_t>(64,hits.size()))) {
        if(h.message.empty()||h.symbols<46||h.symbols>87||!h.observations||h.observations>12||
           !valid(h.utc,h.rf_hz))continue;
        if(h.observations>1&&(!valid(h.first_utc,h.first_rf_hz)||
            h.utc-h.first_utc<7.2*(h.observations-1)||h.utc-h.first_utc>Hit::maximum_span))continue;
        if(!arcs_.empty()&&(h.observations>1?h.first_utc:h.utc)<arcs_.back().back().utc+gap)continue;
        auto add=[&](Reading p) {
            // Normalize both hypotheses to a positive Doppler scale.
            // Absolute errors and residuals are still measured in Hz.
            p.hz=reference_+(sensitivity_<0?center_-p.hz:p.hz-center_);
            record(latest_,p);
            if(forecast_dial&&best()&&p.utc>=progress_.frozen_utc)record(validation_,p);
        };
        if(h.observations>1)add({h.first_utc,h.first_rf_hz});
        add({h.utc,h.rf_hz});
    }
}
void ColdTrack::retire() {
    fits_.clear();progress_.training=progress_.checked=progress_.checks=0;
    progress_.frozen_utc=progress_.verified_utc=progress_.training_rms=progress_.worst_hz=0;
    progress_.next.reset();last_window_=0;
}
void ColdTrack::freeze(double now,std::stop_token stop) {
    if(arcs_.size()<4||progress_.measurements<12||arcs_.back().back().utc<=last_fit_)return;
    last_fit_=arcs_.back().back().utc;
    fits_=fit_initial(id_,station_,reference_,arcs_,stop);
    if(fits_.empty())return;
    const double rms=best()->rms_hz;
    std::erase_if(fits_,[=](auto& f){return f.rms_hz>rms*1.30+4.;});
    progress_.frozen_utc=now;progress_.training=arcs_.size();progress_.training_rms=rms;
}
void ColdTrack::advance(double now,std::stop_token stop) {
    if(!std::isfinite(now))return;
    if(best()&&now-progress_.frozen_utc>lifetime)retire();
    if(!latest_.empty()&&now-latest_.back().utc>=gap) {
        if(best()) {
            // Freeze the whole solution (including RF bias) before the
            // next arc. No future samples participate in seed selection.
            const auto held=motion(validation_,reference_);
            if(!held.empty()) {
                double worst=0;
                for(const auto& p:held) {
                    const auto pos=best()->orbit.at(p.utc,station_);
                    if(!pos||pos->elevation_deg<0) {worst=1.e9;break;}
                    worst=std::max(worst,std::abs(prediction(*best(),reference_,*pos)-p.hz));
                }
                if(worst<=350.) {
                    ++progress_.checked;progress_.checks+=held.size();
                    progress_.verified_utc=now;
                    progress_.worst_hz=std::max(progress_.worst_hz,worst);
                } else {retire();++progress_.rejected;}
            } else if(!motion(latest_,reference_).empty()) {
                // Independently heard an arc outside the forecast window.
                retire();++progress_.rejected;
            }
        }
        auto a=motion(latest_,reference_);
        if(!a.empty())arcs_.push_back(std::move(a));
        latest_.clear();validation_.clear();
        while(!arcs_.empty()&&(arcs_.size()>10||now-arcs_.front().front().utc>7*86400.))
            arcs_.erase(arcs_.begin());
        progress_.passes=arcs_.size();progress_.measurements=0;
        for(const auto& a:arcs_)progress_.measurements+=a.size();
    }
    if(!best()&&latest_.empty())freeze(now,stop);
    if(best()&&(progress_.next?now>progress_.next->end_utc:now-last_window_>=600.)) {
        last_window_=now;progress_.next.reset();
        const auto passes=satellite::predict_passes(best()->orbit,station_,now,
            std::max(1.,progress_.frozen_utc+lifetime-now),{},3.);
        if(!passes.empty())progress_.next=passes.front();
    }
}
std::optional<double> ColdTrack::aim(double t) const {
    if(!best()||t<progress_.frozen_utc||t>progress_.frozen_utc+lifetime)return {};
    const auto p=best()->orbit.at(t,station_);
    if(!p||p->elevation_deg<3.)return {};
    const double hz=prediction(*best(),reference_,*p);
    // Near-tied revolution counts or planes may agree on training and
    // disagree on the next footprint. Abstain outside the common envelope.
    for(const auto& fit:fits_) {
        auto alternative=fit.orbit.at(t,station_);
        if(!alternative||alternative->elevation_deg<0||
           std::abs(hz-prediction(fit,reference_,*alternative))>650.)return {};
    }
    return center_+(sensitivity_<0?reference_-hz:hz-reference_);
}
std::string ColdTrack::summary(double now) const {
    std::ostringstream out;
    out<<"Blind LEO · "<<timestamp(now)<<" UTC · "<<progress_.passes<<" arcs · "<<progress_.measurements<<" readings";
    if(!latest_.empty())out<<" + "<<latest_.size()<<" this arc";
    if(progress_.rejected)out<<" · "<<progress_.rejected<<" fits retired";
    if(!best()) {
        out<<(progress_.passes<4?" · need 4 separated arcs, 12 readings and 6 h":" · collecting more consistent motion");
        return out.str();
    }
    out<<std::fixed<<std::setprecision(1)<<"\n  "<<(progress_.checked?"Later reception verified":"Candidate · awaiting a later pass")
       <<(fixed_?" · nearby fixed uplink":" · compensated uplink")
       <<" · "<<progress_.training<<" training arcs · "<<progress_.training_rms<<" Hz RMS · "
       <<best()->orbit.period_seconds()/60.<<" min period";
    if(progress_.checked)out<<"\n  Later passes "<<progress_.checked<<" · "<<progress_.checks<<" distinct slots · worst error "
                            <<progress_.worst_hz<<" Hz";
    if(progress_.next) {
        const auto& p=*progress_.next;
        out<<"\n  RX "<<timestamp(p.start_utc)<<" to "<<timestamp(p.end_utc)<<" UTC · peak "<<p.peak_elevation_deg<<"°";
        if(auto hz=aim(p.peak_utc))out<<" · "<<std::setprecision(0)<<*hz<<" Hz at peak";
        else out<<" · competing estimates, continue sweeping";
    }
    out<<"\n  Local listening only · expires "<<timestamp(progress_.frozen_utc+lifetime)<<" UTC";
    return out.str();
}

const ColdTrack& Acquisition::preferred() const {
    const auto& a=compensated_.progress();
    const auto& b=fixed_.progress();
    if(bool(a.checked)!=bool(b.checked))return a.checked?compensated_:fixed_;
    if(compensated_.best()&&fixed_.best())return a.training_rms<=b.training_rms?compensated_:fixed_;
    if(compensated_.best())return compensated_;
    if(fixed_.best())return fixed_;
    return b.passes>a.passes?fixed_:compensated_;
}
void Acquisition::observe(std::span<const Hit> hits,bool forecast_dial) {
    const bool first=&preferred()==&compensated_;
    compensated_.observe(hits,forecast_dial&&first);
    fixed_.observe(hits,forecast_dial&&!first);
}
std::optional<double> Acquisition::aim(double utc) const {
    const auto& chosen=preferred();
    const auto& other=&chosen==&compensated_?fixed_:compensated_;
    const auto hz=chosen.aim(utc);
    if(hz&&other.best()&&!chosen.progress().checked&&
       other.best()->rms_hz<=chosen.best()->rms_hz*1.30+4.) {
        const auto second=other.aim(utc);
        if(!second||std::abs(*second-*hz)>650.)return {};
    }
    return hz;
}
std::string Acquisition::summary(double now) const {
    const auto& fit=preferred();
    auto text=fit.summary(now);
    const auto& p=fit.progress();
    if(p.next&&fit.aim(p.next->peak_utc)&&!aim(p.next->peak_utc))
        text+="\n  Uplink models disagree · continue sweeping";
    return text;
}
}
