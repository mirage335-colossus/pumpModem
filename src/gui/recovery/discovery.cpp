#include "discovery.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace datapump::gui::recovery_ui {
using Hit=legacy::Ft4Evidence;

Discovery::Discovery(Window window):window_(window) {
    if(!(window.low_hz>0&&window.high_hz>window.low_hz&&window.high_hz<=1.e10&&
         window.tiles&&window.tiles<=1250))throw std::invalid_argument("Invalid discovery interval");
}
void Discovery::discontinuity() {
    paths_={};
    recent_={};
    confirmed_=turn_=0;
}
bool Discovery::Path::moving() const {
    return slots>=2&&std::abs(rate)>=.8&&std::abs(hz-start_hz)>=30.;
}
std::optional<Forecast> Discovery::Path::predict(double t) const {
    const double dt=t-utc;
    if(!id||!std::isfinite(dt)||dt<0||dt>90.)return {};
    const double error=12.+dt*(slots==1?2.5:1.5)+.09*dt*dt;
    if(error>1050.)return {};
    return Forecast{hz+rate*dt,rate,error,slots,checks};
}
void Discovery::observe(std::span<const Hit> hits,bool reversed) {
    std::array<const Hit*,64> sorted{};
    unsigned count=0;
    for(const auto& h:hits.first(std::min(hits.size(),sorted.size()))) {
        if(!(std::isfinite(h.utc)&&h.utc>0&&h.utc<7.e9&&h.rf_hz>=window_.low_hz&&
             h.rf_hz<=window_.high_hz&&std::abs(h.drift_hz_s)<=300.&&
             h.observations&&h.observations<=12&&h.symbols<=h.data_symbols()&&
             h.path_consistent))continue;
        if(h.observations>1&&!(h.first_utc>0&&std::abs(h.first_drift_hz_s)<=300.&&
           std::abs(std::remainder(h.utc-h.first_utc,h.slot_seconds()))<=.3&&h.first_rf_hz>=window_.low_hz&&
           h.first_rf_hz<=window_.high_hz&&h.utc-h.first_utc<=Hit::maximum_span&&
           h.utc-h.first_utc>=(h.slot_seconds()-.3)*(h.observations-1)))continue;
        // A fragment can motivate another listen. It cannot establish
        // a path or confirm a forecast without a checked codeword.
        if(h.message.empty()?h.symbols<h.data_symbols()/3:h.symbols<h.checked_symbols())continue;
        sorted[count++]=&h;
    }
    std::sort(sorted.begin(),sorted.begin()+count,[](const Hit* a,const Hit* b){
        if(a->utc!=b->utc)return a->utc<b->utc;
        if(a->message.empty()!=b->message.empty())return b->message.empty();
        return a->rf_hz<b->rf_hz;
    });
    for(unsigned i=0;i<count;++i)add(*sorted[i],reversed);
}
void Discovery::add(const Hit& h,bool reversed) {
    Path* best=nullptr;
    const bool decoded=!h.message.empty();
    const double first=h.observations>1?h.first_utc:h.utc;
    double cost=1.e6,second=cost;
    for(auto& p:paths_) {
        if(!p.id||p.ft8!=h.ft8||p.reversed!=reversed)continue;
        const double dt=h.utc-p.utc;
        const auto forecast=p.predict(h.utc);
        if(!forecast)continue;
        const double delta=std::abs(h.rf_hz-forecast->tone0_hz);
        const double change=std::abs(h.drift_hz_s-p.rate);
        if(dt<1.&&delta<(h.ft8?6.:18.)&&change<4.) {
            // A full decoder may independently resolve a sync candidate.
            if(decoded&&!p.slots&&dt<.2) {p.slots=1;p.last_support=h.utc;}
            return;
        }
        if(dt<h.slot_seconds()-.5||std::abs(std::remainder(dt,h.slot_seconds()))>.48||
           delta>forecast->error_hz||change>5.+dt*.45)continue;
        // Trapezoidal integration catches different paths crossing at the
        // same frequency. Missing slope estimates do not prove motion.
        const double residual=std::abs(h.rf_hz-p.hz-.5*dt*(h.drift_hz_s+p.rate));
        const double gate=12.+1.6*dt+.018*dt*dt;
        if(residual>gate)continue;
        const double distance=residual/gate+change/(5.+dt*.45);
        if(distance<cost) {second=cost;cost=distance;best=&p;}
        else second=std::min(second,distance);
    }
    if(best) {
        if(!decoded||second-cost<.20)return;
        auto& p=*best;
        const double dt=h.utc-p.utc;
        const auto predicted=*p.predict(h.utc);
        const double secant=(h.rf_hz-p.hz)/dt;
        const bool independent=first>p.last_support+h.slot_seconds()-.5;
        if(p.slots&&!independent)return;
        // Prequential check. No retrospective combination of a fragment
        // already used to form the prediction can validate that prediction.
        // Stepping a stationary transmitter between slots can produce a
        // convincing secant. Require motion measured *inside* both bursts.
        const auto moving_with=[&](double rate) {
            return rate*secant>0&&std::abs(rate)>=.8&&
                   std::abs(rate-secant)<=1.5+.5*std::abs(secant);
        };
        if(p.moving()&&independent&&std::abs(h.rf_hz-predicted.tone0_hz)<=
           std::min(80.,predicted.error_hz)&&std::abs(secant)>=.8&&
           moving_with(p.measured_rate)&&moving_with(h.drift_hz_s))++p.checks;
        if(!p.slots)p.start_hz=h.rf_hz;
        p.rate=.75*h.drift_hz_s+.25*secant;
        p.measured_rate=h.drift_hz_s;
        p.hz=h.rf_hz;p.utc=h.utc;
        if(independent)++p.slots;
        p.last_support=h.utc;
        if(p.checks) {
            auto it=std::ranges::find(recent_,p.id,&Path::id);
            if(it==recent_.end()) {
                ++confirmed_;
                it=std::ranges::min_element(recent_,{},&Path::utc);
            }
            *it=p;
        }
        return;
    }
    auto rank=[&](const Path& p) {
        if(!p.id||h.utc-p.utc>90.)return -1.;
        if(h.utc<p.utc)return 1.e9;
        return 3.*p.checks+2.*p.moving()+std::min(p.slots,3u)-(h.utc-p.utc)/120.;
    };
    auto victim=std::ranges::min_element(paths_,{},rank);
    if(rank(*victim)>=(decoded?1.:0.))return;
    *victim={++serial_,unsigned(decoded),0,h.ft8,h.rf_hz,h.utc,h.rf_hz,h.drift_hz_s,
             decoded?h.utc:0.,h.drift_hz_s,reversed};
}
std::optional<Forecast> Discovery::follow(double utc) {
    // Rotate among all moving candidates. A persistent direct station
    // cannot take every revisit away from a new signal.
    for(unsigned pass=0;pass<2;++pass)
        for(unsigned k=0;k<paths_.size();++k) {
            const auto i=(turn_+k)%paths_.size();
            const auto& p=paths_[i];
            if(!p.moving()&&(!pass||std::abs(p.rate)<.8))continue;
            auto prediction=p.predict(utc);
            if(!prediction||prediction->tone0_hz<window_.low_hz||prediction->tone0_hz>window_.high_hz)continue;
            turn_=(i+1)%paths_.size();
            return prediction;
        }
    return {};
}
std::string Discovery::summary(double utc) const {
    std::ostringstream out;
    out<<"Unidentified moving signals · "<<confirmed_<<" tracks with later checks\n"
       <<"Local paths only. A bounce, moving source or interference can mimic a relay.\n";
    auto show=[&](const Path& p) {
        out<<'#'<<p.id<<(p.ft8?" FT8  ":" FT4  ")<<std::fixed<<std::setprecision(1)<<p.hz
           <<" Hz · "<<p.rate<<" Hz/s · "<<(p.reversed?"reversed tones · ":"")<<p.slots<<" independent bursts · "<<p.checks<<" later checks";
        if(auto f=p.predict(utc);f&&f->tone0_hz>=window_.low_hz&&f->tone0_hz<=window_.high_hz)
            out<<" · next RX "<<std::setprecision(0)<<f->tone0_hz<<" ±"<<f->error_hz<<" Hz";
        else out<<" · last heard "<<std::setprecision(0)<<std::max(0.,utc-p.utc)<<" s ago";
        out<<'\n';
    };
    for(const auto& p:recent_)if(p.id)show(p);
    unsigned tentative=0;
    for(const auto& p:paths_)if(!p.checks&&p.moving()&&p.predict(utc)&&tentative++<6) {
        out<<"Tentative ";show(p);
    }
    return out.str();
}
}
