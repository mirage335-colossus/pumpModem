#include "discovery_fit.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/passes.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <numbers>
#include <sstream>

namespace datapump::gui::recovery_ui {
namespace {
constexpr double light=299792.458,day=86400.,gap=1200.;
constexpr unsigned max_families=12;
struct Curve {double rest=0;Arc arc;};

// A straight flyby is used only for grouping, never for propagation.
// f = f0 - F*x/hypot(tau,x), x = t - t_closest. A trial f0, speed
// and a measured (frequency, derivative) give both tau and t_closest.
// Count distinct slots, not decoder candidates or matching message bits.
Curve extract(const Arc& data) {
    Curve best;
    double best_cost=1.e30;
    if(data.size()<discovery_min_slots)return best;
    for(const auto& p:data) {
        const double slope=-p.drift;
        if(slope<.002*p.hz/light)continue;
        for(double speed:{6.,6.5,7.,7.5,8.}) {
            const double scale=p.hz*speed/light;
            for(int i=-32;i<=32;++i) {
                const double u=i/40.,rest=p.hz+u*scale;
                const double k=scale*(1-u*u)/slope;
                const double tau=k*std::sqrt(1-u*u),t0=p.utc-u*k;
                if(tau<18||tau>550)continue;
                Arc arc;
                double cost=0,last=0;
                for(const auto& r:data) {
                    const double x=r.utc-t0,h=std::hypot(tau,x);
                    const double err=std::abs(r.hz-rest+scale*x/h);
                    const double rate=scale*tau*tau/(h*h*h);
                    const double change=std::abs(rate+r.drift);
                    const double gate=std::max(24.,scale*.032);
                    if(err>gate||change>1.4+.27*rate)continue;
                    const double penalty=err/gate+change/(1.4+.27*rate);
                    if(!arc.empty()&&r.utc-arc.back().utc<(r.ft8?14.25:6.75)) {
                        if(penalty>=last)continue;
                        cost-=last;arc.pop_back();
                    }
                    arc.push_back(r);cost+=penalty;last=penalty;
                }
                if(arc.size()<discovery_min_slots||arc.size()<best.arc.size()||
                   (arc.size()==best.arc.size()&&cost>=best_cost))continue;
                if(arc.back().utc-arc.front().utc<40.||
                   arc.front().hz-arc.back().hz<scale*.08)continue;
                best={rest,std::move(arc)};best_cost=cost;
            }
        }
    }
    return best;
}
std::optional<double> predicted(const DiscoveryOrbit& f,satellite::Site site,double utc) {
    auto pos=f.orbit.at(utc,site);
    if(!pos||pos->elevation_deg<0)return {};
    return f.reference_hz*(1.-pos->range_rate_km_s/light);
}
std::string stamp(double utc) {
    using namespace std::chrono;
    const sys_seconds s{seconds{std::llround(utc)}};
    const auto d=floor<days>(s);
    const year_month_day ymd{d};
    const hh_mm_ss clock{s-d};
    std::ostringstream os;
    os<<int(ymd.year())<<'-'<<std::setfill('0')<<std::setw(2)<<unsigned(ymd.month())<<'-'
      <<std::setw(2)<<unsigned(ymd.day())<<" "<<std::setw(2)<<clock.hours().count()<<':'
      <<std::setw(2)<<clock.minutes().count()<<':'<<std::setw(2)<<clock.seconds().count();
    return os.str();
}
}

DiscoveryFit::DiscoveryFit(satellite::Site site,Window w,std::span<const DiscoveryOrbit> saved)
    :site_(site),window_(w) {
    for(const auto& f:saved) {
        reserved_ids_.push_back(f.id);
        if(f.site!=site||families_.size()>=max_families||
           f.reference_hz<w.low_hz-f.reference_hz*30.e-6||
           f.reference_hz>w.high_hz+f.reference_hz*30.e-6)continue;
        families_.push_back({f.id,f.ft8,f.reversed,f.reference_hz,{},{f},f.verified_utc});
    }
}
void DiscoveryFit::observe(std::span<const legacy::Ft4Evidence> hits,bool reversed) {
    for(const auto& h:hits.first(std::min<std::size_t>(hits.size(),64))) {
        // A joined decode can supply a useful short-term path, but may
        // share observations with the forecast. Require fresh full frames
        // and measured motion for this more restrictive orbit estimator.
        if(h.message.empty()||!h.path_consistent||h.observations!=1||
           h.symbols<h.checked_symbols()||h.symbols>h.data_symbols()||
           !(h.utc>0&&h.utc<7.e9&&h.rf_hz>=window_.low_hz&&h.rf_hz<=window_.high_hz&&
             h.rf_hz>=1.e7&&h.rf_hz<=1.e9&&h.drift_hz_s<=-.8&&h.drift_hz_s>=-300.))continue;
        auto& data=samples_[2*reversed+h.ft8];
        if(data.size()>=128||(!data.empty()&&h.utc<data.front().utc-16.))continue;
        if(std::ranges::any_of(data,[&](const Reading& r) {
            return std::abs(h.utc-r.utc)<.35&&std::abs(h.rf_hz-r.hz)<(h.ft8?2.:6.)&&
                   std::abs(h.drift_hz_s-r.drift)<1.;
        }))continue;
        Reading r{h.utc,h.rf_hz,0,h.drift_hz_s,h.ft8};
        data.insert(std::ranges::lower_bound(data,r.utc,{},&Reading::utc),r);
    }
}
void DiscoveryFit::fit(Family& f,double now,std::stop_token stop) {
    if(f.arcs.size()<discovery_min_arcs||f.arcs.back().back().utc-f.arcs.front().front().utc<21600.)return;
    // The offset is common to all passages. Try adjacent carrier hypotheses
    // if the coarse flyby seeds miss the SGP4 fitter's 600 Hz capture range.
    const double step=std::min(900.,f.center*3.e-6);
    for(double offset:{0.,-step,step}) {
        const double ref=f.center+offset;
        auto fits=fit_initial(f.id,site_,ref,f.arcs,stop);
        if(stop.stop_requested())return;
        if(fits.empty()||fits.front().rms_hz>discovery_max_rms_hz)continue;
        for(const auto& fit:fits) {
            if(fit.rms_hz>std::min(discovery_max_rms_hz,fits.front().rms_hz*1.3+4.))break;
            f.alternatives.push_back({f.id,fit.orbit,site_,ref+fit.bias_hz[0],0,fit.rms_hz,
                                      0,unsigned(f.arcs.size()),0,f.ft8,f.reversed});
        }
        f.frozen=now;
        return;
    }
}
void DiscoveryFit::close(Arc data,bool ft8,bool reversed,double now,std::stop_token stop) {
    std::vector<Curve> curves;
    for(unsigned path=0;path<4&&!stop.stop_requested();++path) {
        auto [rest,arc]=extract(data);
        if(arc.empty())break;
        std::erase_if(data,[&](const Reading& p) {
            return std::ranges::any_of(arc,[&](const Reading& r) {
                return std::abs(p.utc-r.utc)<1.&&std::abs(p.hz-r.hz)<20.;
            });
        });
        if(!(rest>=1.e7&&rest<=1.e9))continue;
        curves.push_back({rest,std::move(arc)});
    }
    // Compare whole, disjoint curves before allowing the strongest signal
    // to claim a family. A longer nearby transmission must not suppress
    // the weaker one that actually followed our frozen prediction.
    auto error=[&](const Family& f,const Arc& arc) {
        double result=1.e9;
        if(f.ft8!=ft8||f.reversed!=reversed)return result;
        for(const auto& cand:f.alternatives) {
            double worst=0;
            for(const auto& p:arc) {
                const auto hz=predicted(cand,site_,p.utc);
                if(!hz) {worst=1.e9;break;}
                worst=std::max(worst,std::abs(*hz-p.hz));
            }
            result=std::min(result,worst);
        }
        return result;
    };
    auto priority=[&](const Curve& c) {
        double distance=discovery_max_check_hz+1.;
        for(const auto& f:families_)distance=std::min(distance,error(f,c.arc));
        return distance;
    };
    std::stable_sort(curves.begin(),curves.end(),[&](const auto& a,const auto& b){return priority(a)<priority(b);});
    for(auto& [rest,arc]:curves) {
        auto best=families_.end();
        double nearest=std::max(350.,rest*4.e-6);
        double matched=discovery_max_check_hz+1.;
        for(auto it=families_.begin();it!=families_.end();++it) {
            if(it->ft8!=ft8||it->reversed!=reversed)continue;
            const double residual=error(*it,arc);
            if(residual<=discovery_max_check_hz&&residual<matched) {best=it;matched=residual;}
            // A different station can be the only one heard for many
            // passes. Frequency proximity alone cannot refute a checked
            // orbit. Give that other curve its own unverified family.
            if(matched<=discovery_max_check_hz||
               (!it->alternatives.empty()&&it->alternatives.front().checks))continue;
            const double diff=std::abs(rest-it->center);
            if(diff<nearest){nearest=diff;best=it;}
        }
        if(best==families_.end()) {
            if(families_.size()>=max_families)continue;
            int id=1;
            while(std::ranges::find(reserved_ids_,id)!=reserved_ids_.end()||
                  std::ranges::find(families_,id,&Family::id)!=families_.end())++id;
            families_.push_back({id,ft8,reversed,rest,{},{}});
            best=std::prev(families_.end());
        }
        auto& f=*best;
        if((!f.arcs.empty()&&arc.front().utc-f.arcs.back().back().utc<gap)||
            arc.front().utc<=f.frozen)continue;
        if(!f.alternatives.empty()) {
            if(arc.front().utc<f.alternatives.front().verified_utc+gap)continue;
            auto trial=f.alternatives;
            // Score a later arc without changing any orbital parameter,
            // time or carrier bias. Distinct phase aliases must agree.
            std::erase_if(trial,[&](auto& cand) {
                double worst=0.;
                for(const auto& p:arc) {
                    const auto expected=predicted(cand,site_,p.utc);
                    if(!expected)return true;
                    worst=std::max(worst,std::abs(*expected-p.hz));
                }
                if(worst>discovery_max_check_hz)return true;
                cand.worst_hz=std::max(cand.worst_hz,worst);
                cand.verified_utc=arc.back().utc;
                cand.checks+=arc.size();
                return false;
            });
            if(!trial.empty()) {
                std::ranges::sort(trial,{},&DiscoveryOrbit::worst_hz);
                f.alternatives=std::move(trial);
                f.center=f.alternatives.front().reference_hz;
            } else f.alternatives.clear();
        }
        if(f.alternatives.empty())f.center+=(rest-f.center)/(f.arcs.size()+1);
        f.arcs.push_back(std::move(arc));
        if(f.arcs.size()>maximum_arcs)f.arcs.erase(f.arcs.begin());
        if(f.alternatives.empty())fit(f,now,stop);
    }
}
void DiscoveryFit::advance(double utc,std::stop_token stop) {
    if(!(utc>0&&utc<7.e9))return;
    for(auto& f:families_) {
        std::erase_if(f.arcs,[&](const Arc& a){return utc-a.front().utc>arc_history_seconds;});
        std::erase_if(f.alternatives,[&](const auto& a){
            return utc-std::max(f.frozen,a.verified_utc)>28.*day||utc-a.orbit.epoch_utc()>28.*day;
        });
    }
    std::erase_if(families_,[](const auto& f){return f.arcs.empty()&&f.alternatives.empty();});
    for(unsigned i=0;i<samples_.size();++i) {
        auto& data=samples_[i];
        if(data.empty()||(utc-data.back().utc<gap&&utc-data.front().utc<=2400.))continue;
        close(std::move(data),i%2,i>=2,utc,stop);data.clear();
    }
}
std::vector<DiscoveryOrbit> DiscoveryFit::predictions() const {
    std::vector<DiscoveryOrbit> result;
    for(const auto& f:families_)if(!f.alternatives.empty()) {
        auto top=f.alternatives.front();
        for(const auto& alt:f.alternatives) {
            // A coincident Doppler curve can conceal different ground
            // tracks. Don't publish a checked solution until they converge.
            for(unsigned j=0;j<3;++j) {
                const double t=top.verified_utc+j*top.orbit.period_seconds()/3.;
                if(!top.checks)break;
                const auto a=top.orbit.at(t,site_),b=alt.orbit.at(t,site_);
                if(!a||!b||std::abs(a->latitude_deg-b->latitude_deg)>1.||
                   std::abs(std::remainder(a->longitude_deg-b->longitude_deg,360.))>1.||
                   std::abs(a->altitude_km-b->altitude_km)>50.) {
                    top.checks=0;top.verified_utc=0;break;
                }
            }
        }
        result.push_back(top);
    }
    return result;
}
std::optional<double> DiscoveryFit::receive_hz(double utc) {
    for(unsigned k=0;k<families_.size();++k) {
        auto& f=families_[(visit_++)%families_.size()];
        if(f.alternatives.empty())continue;
        const auto hz=predicted(f.alternatives.front(),site_,utc);
        if(hz&&*hz>=window_.low_hz&&*hz<=window_.high_hz)return hz;
    }
    return {};
}
std::string DiscoveryFit::summary() const {
    std::ostringstream out;
    out<<"Anonymous LEO search · stable downlink assumption · 4 passes over ≥6 h + later check\n";
    for(const auto& f:families_) {
        out<<"Orbit #"<<f.id<<(f.ft8?" FT8":" FT4")<<" · "<<std::fixed<<std::setprecision(0)<<f.center
           <<" Hz · "<<(f.reversed?"reversed tones · ":"")<<f.arcs.size()<<(f.arcs.size()==1?" arc":" arcs");
        if(f.alternatives.size()>1)out<<" · "<<f.alternatives.size()<<" retained solutions";
        out<<'\n';
    }
    return out.str();
}
std::string discovery_neighbors(const DiscoveryOrbit& f,const std::map<int,satellite::Orbit>& local) {
    if(!f.checks)return {};
    // Compare simultaneous 3D positions in one topocentric frame. A
    // one-time crossing or a similar period alone is a poor identifier.
    auto xyz=[](const satellite::Position& p) {
        constexpr double rad=std::numbers::pi/180.;
        const auto h=p.range_km*std::cos(p.elevation_deg*rad);
        return std::array{h*std::sin(p.azimuth_deg*rad),h*std::cos(p.azimuth_deg*rad),
                          p.range_km*std::sin(p.elevation_deg*rad)};
    };
    std::ostringstream out;
    for(const auto& [id,other]:local) {
        if(std::abs(other.epoch_utc()-f.verified_utc)>14*day)continue;
        double worst=0;
        for(int k=0;k<8;++k) {
            const double t=f.verified_utc+f.orbit.period_seconds()*k/8.;
            const auto a=f.orbit.at(t,f.site),b=other.at(t,f.site);
            if(!a||!b) {worst=1.e9;break;}
            const auto x=xyz(*a),y=xyz(*b);
            worst=std::max(worst,std::hypot(x[0]-y[0],x[1]-y[1],x[2]-y[2]));
            if(worst>200.)break;
        }
        if(worst>200.)continue;
        out<<"  Orbit comparison only · NORAD "<<id<<" · max "<<std::fixed<<std::setprecision(1)
           <<worst<<" km apart at 8 epochs";
        for(const auto& m:satellite::catalog())if(m.norad==id) {
            out<<" · "<<m.name;
            if(m.bandwidth_hz>0)out<<(std::abs(f.reference_hz-m.downlink_hz)<=m.bandwidth_hz/2.
                ?" (inside nominal downlink)":" (outside nominal downlink)");
        }
        out<<'\n';
    }
    return out.str();
}
std::string discovery_forecast(const DiscoveryOrbit& f,satellite::Site site,double now) {
    const auto e=f.orbit.mean_elements();
    std::ostringstream out;
    out<<std::fixed<<"Unknown #"<<f.id<<(f.ft8?" · FT8":" · FT4")<<" · "<<std::setprecision(1)
       <<f.reference_hz<<" Hz estimated rest frequency · "<<(f.reversed?"reversed tones · ":"")<<(f.checks?"later pass checked":"provisional")
       <<"\n  "<<f.arcs<<" training arcs · "<<f.rms_hz<<" Hz RMS · "<<f.checks<<" later slots";
    if(f.checks)out<<" · worst "<<f.worst_hz<<" Hz · last "<<stamp(f.verified_utc)<<" UTC";
    out<<"\n  "<<std::setprecision(3)<<f.orbit.period_seconds()/60.
       <<" min · inclination "<<e.inclination_deg<<"° · node "<<e.node_deg<<"° · e "<<std::setprecision(6)<<e.eccentricity
       <<"\n  Epoch "<<stamp(f.orbit.epoch_utc())<<" UTC · argument of perigee "<<e.perigee_deg
       <<"° · mean anomaly "<<e.mean_anomaly_deg<<"° · "<<e.revs_per_day<<" rev/day\n";
    unsigned shown=0;
    for(const auto& p:satellite::predict_passes(f.orbit,site,now,day,{},3.)) {
        if(shown++==3)break;
        out<<"  "<<stamp(p.start_utc)<<" – "<<stamp(p.end_utc)<<" UTC · peak "<<std::setprecision(1)
           <<p.peak_elevation_deg<<"° at "<<stamp(p.peak_utc)<<" UTC · RX Hz ";
        for(double t:{p.start_utc,p.peak_utc,p.end_utc})
            if(auto hz=predicted(f,site,t))out<<std::setprecision(0)<<*hz<<" ";
        out<<'\n';
    }
    if(!shown)out<<"  No pass above 3° in the next day.\n";
    return out.str();
}
}
