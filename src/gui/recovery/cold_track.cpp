#include "cold_track.hpp"
#include "plan.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/illumination.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace datapump::gui::recovery_ui {
namespace {
constexpr double light=299792.458, gap=1200.,day=86400.,lifetime=28*day;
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
    if(arc.size()>=384)return;
    const double separation=p.ft8?14.25:6.75;
    auto it=std::ranges::lower_bound(arc,p.utc-separation,{},&Reading::utc);
    unsigned nearby=0;
    for(;it!=arc.end()&&it->utc<p.utc+separation;++it) {
        if(it->ft8!=p.ft8)continue;
        if(std::abs(it->hz-p.hz)<(p.ft8?5.:14.)&&std::abs(it->drift-p.drift)<4.)return;
        if(++nearby>=8)return;
    }
    arc.insert(std::ranges::lower_bound(arc,p.utc,{},&Reading::utc),p);
}
// Find disjoint moving sequences before testing any frozen prediction.
// A simultaneous direct signal, two paths crossing or a retune must
// not turn a shared payload into a single fictitious falling curve.
std::vector<Arc> motion(Arc a,double ref) {
    std::vector<Arc> paths;
    if(a.size()<2||a.back().utc-a.front().utc>2400)return paths;
    const bool crowded=std::adjacent_find(a.begin(),a.end(),[](const auto& p,const auto& q) {
        return p.ft8!=q.ft8||q.utc-p.utc<(q.ft8?14.25:6.75);
    })!=a.end();
    for(unsigned attempt=0;attempt<(crowded?4u:1u)&&a.size()>=2;++attempt) {
        std::vector<unsigned> parent(a.size()),length(a.size(),1);
        std::vector<double> cost(a.size(),0.);
        unsigned best=0;
        for(unsigned i=0;i<a.size();++i) {
            parent[i]=i;
            for(unsigned j=0;j<i;++j) {
                const auto& x=a[j];
                const auto& y=a[i];
                const double dt=y.utc-x.utc;
                if(x.ft8!=y.ft8||dt<(x.ft8?14.25:6.75)||length[j]>=128)continue;
                const double speed=(x.hz-y.hz)*light/ref;
                if(speed<.001*dt||speed>.195*dt+.05||length[j]+1<length[i])continue;
                // A measured in-frame slope identifies otherwise identical
                // paths. Zero may also mean the decoder lacked a slope.
                double penalty=0.;
                if(x.drift&&y.drift) {
                    const double mismatch=std::abs(y.hz-x.hz-.5*(x.drift+y.drift)*dt);
                    const double gate=12.+2.5*dt+.065*dt*dt;
                    if(crowded&&(mismatch>gate||std::max(x.drift,y.drift)>3.))continue;
                    penalty=mismatch/gate;
                } else if(crowded) {
                    if((x.drift==0)!=(y.drift==0))continue;
                    penalty=1.;
                }
                const auto next=cost[j]+penalty;
                if(length[j]+1==length[i]&&next>=cost[i])continue;
                parent[i]=j;length[i]=length[j]+1;cost[i]=next;
            }
            if(length[i]>length[best]||(length[i]==length[best]&&cost[i]<cost[best]))best=i;
        }
        if(length[best]<2||(!crowded&&length[best]*2<a.size()))break;
        Arc path;
        for(unsigned j=best;;j=parent[j]) {
            path.push_back(a[j]);
            if(parent[j]==j)break;
        }
        std::ranges::reverse(path);
        if(path.front().hz-path.back().hz>=ref*.10/light)paths.push_back(path);
        if(!crowded)break;
        for(unsigned j=best;;) {
            const auto prev=parent[j];
            a.erase(a.begin()+j);
            if(prev==j)break;
            j=prev;
        }
    }
    return paths;
}
double prediction(const InitialOrbit& f,BandsHz refs,unsigned b,const satellite::Position& p) {
    return refs[b]*(1.-p.range_rate_km_s/light)+f.bias_hz[b];
}
struct Score {double worst=0,sum=0;};
Score score(const std::vector<InitialOrbit>& fits,BandsHz refs,satellite::Site site,const Arc& held) {
    Score result;
    for(const auto& p:held) {
        if(fits.empty()||!(fits.front().trained_mask&(1u<<p.band)))return {1.e9,1.e20};
        const auto pos=fits.front().orbit.at(p.utc,site);
        if(!pos||pos->elevation_deg<0)return {1.e9,1.e20};
        const double error=prediction(fits.front(),refs,p.band,*pos)-p.hz;
        result.worst=std::max(result.worst,std::abs(error));result.sum+=error*error;
        for(const auto& fit:fits) {
            const auto alt=fit.orbit.at(p.utc,site);
            if(!alt||alt->elevation_deg<0||
               std::abs(prediction(fit,refs,p.band,*alt)-p.hz-error)>650.)return {1.e9,1.e20};
        }
    }
    return result;
}
}

ColdTrack::ColdTrack(unsigned target,satellite::Site site,bool fixed_uplink,bool maintain,bool mixed)
    :id_(satellite::catalog()[target].norad),station_(site),fixed_(fixed_uplink),maintain_(maintain),mixed_(mixed) {
    for(unsigned i=0;i<satellite::catalog().size();++i) {
        const auto& m=satellite::catalog()[i];
        if(m.norad!=id_||targets_.size()>=refs_.size())continue;
        const unsigned b=targets_.size();
        targets_.push_back(i);
        centers_[b]=ft_center(i);
        // A fixed nearby uplink can reverse the apparent downlink slope.
        const bool fixed=fixed_!=(mixed_&&b==1);
        const double slope=centers_[b]+(fixed?(m.inverting?-1.:1.)*m.uplink_hz+
                                          (centers_[b]-m.downlink_hz):0.);
        refs_[b]=std::abs(slope);invert_[b]=slope<0;
    }
}
void ColdTrack::observe(unsigned target,std::span<const Hit> hits,bool forecast_dial) {
    const unsigned b=std::ranges::find(targets_,target)-targets_.begin();
    if(b>=targets_.size()||refs_[b]<1.e7||refs_[b]>1.e9)return;
    auto valid=[&](double utc,double hz) {
        return std::isfinite(utc)&&utc>0&&utc<7.e9&&std::isfinite(hz)&&
               std::abs(hz-centers_[b])<=refs_[b]*35.e-6;
    };
    for(const auto& h:hits.first(std::min<std::size_t>(64,hits.size()))) {
        if(h.message.empty()||!h.path_consistent||h.symbols<h.checked_symbols()||
           h.symbols>h.data_symbols()||!h.observations||h.observations>12||
           !(std::abs(h.drift_hz_s)<=300.&&std::abs(h.first_drift_hz_s)<=300.)||
           !valid(h.utc,h.rf_hz))continue;
        if(h.observations>1&&(!valid(h.first_utc,h.first_rf_hz)||
            h.utc-h.first_utc<(h.slot_seconds()-.3)*(h.observations-1)||h.utc-h.first_utc>Hit::maximum_span))continue;
        const double first=h.observations>1?h.first_utc:h.utc;
        if((!arcs_.empty()&&first<arcs_.back().back().utc+gap)||
           (conflict_utc_&&first<conflict_utc_+gap))continue;
        // A mode switch cannot create a second independent pass.
        if(!latest_.empty()&&latest_.front().band!=b)continue;
        auto add=[&](double utc,double hz,double slope) {
            Reading p{utc,refs_[b]+(invert_[b]?centers_[b]-hz:hz-centers_[b]),b,invert_[b]?-slope:slope,h.ft8};
            record(latest_,p);
            if(forecast_dial&&best()&&p.utc>=progress_.frozen_utc)record(validation_,p);
        };
        if(h.observations>1)add(h.first_utc,h.first_rf_hz,h.first_drift_hz_s);
        add(h.utc,h.rf_hz,h.drift_hz_s);
    }
}
void ColdTrack::retire() {
    fits_.clear();pending_.clear();held_.clear();
    conflict_utc_=0;progress_.conflicts=0;
    progress_.checked_slot_utc=progress_.longest_gap=0;
    backups_.clear();
    progress_.training=progress_.checked=progress_.checks=0;
    progress_.training_mask=progress_.checked_mask=0;
    progress_.frozen_utc=progress_.verified_utc=progress_.training_rms=progress_.worst_hz=0;
    progress_.aged=false;progress_.pending_utc=0;
    progress_.next.reset();last_window_=0;
}
void ColdTrack::install(std::vector<InitialOrbit> fits,double utc,unsigned count) {
    retire();
    fits_=std::move(fits);
    progress_.frozen_utc=utc;progress_.training=count;progress_.training_rms=best()->rms_hz;
    progress_.training_mask=best()->trained_mask;
}
void ColdTrack::freeze(double now,std::stop_token stop) {
    if(arcs_.size()<4||progress_.measurements<12||arcs_.back().back().utc<=last_fit_)return;
    last_fit_=arcs_.back().back().utc;
    auto fits=fit_initial(id_,station_,refs_,arcs_,stop);
    // Sites can alternate which one supplies the most complete arc.
    // Try the RF ordering close to a common instant in each pass as
    // well as the longest-path history. Never splice path endpoints.
    for(unsigned lane=0;lane<4&&!stop.stop_requested();++lane) {
        auto trial=arcs_;
        bool changed=false,available=false;
        for(auto& arc:trial) {
            const auto it=alternatives_.find(arc.front().utc);
            if(it==alternatives_.end()||it->second.size()<lane)continue;
            available=true;
            const double mid=arc[arc.size()/2].utc;
            auto frequency=[&](const Arc* path) {
                const auto& p=*std::ranges::min_element(*path,{},[&](const Reading& r) {
                    return std::abs(r.utc-mid);
                });
                return p.hz+p.drift*std::clamp(mid-p.utc,-15.,15.);
            };
            std::vector<const Arc*> order{&arc};
            for(const auto& other:it->second)order.push_back(&other);
            std::ranges::sort(order,{},frequency);
            if(order[lane]==&arc)continue;
            arc=*order[lane];changed=true;
        }
        if(!available)break;
        if(!changed)continue;
        auto other=fit_initial(id_,station_,refs_,trial,stop);
        if(!other.empty()&&(fits.empty()||other.front().rms_hz<fits.front().rms_hz))fits=std::move(other);
    }
    if(fits.empty())return;
    const double rms=fits.front().rms_hz;
    std::erase_if(fits,[=](auto& f){return f.rms_hz>rms*1.30+4.;});
    if(!best())install(std::move(fits),now,arcs_.size());
    else {
        pending_=std::move(fits);progress_.pending_utc=now;pending_count_=arcs_.size();
    }
}
void ColdTrack::prune(double now) {
    while(!arcs_.empty()&&now-arcs_.front().front().utc>arc_history_seconds)
        arcs_.erase(arcs_.begin());
    // Preserve the long baseline and rare modes. Drop a redundant
    // interior arc in a dense cluster before an isolated observation.
    if(arcs_.size()>maximum_arcs) {
        auto cost=[&](const Arc& a) {
            const auto i=&a-arcs_.data();
            const auto count=std::ranges::count_if(arcs_,[&](const auto& b){
                return b.front().band==a.front().band;
            });
            return (count<3?arc_history_seconds:0.)+
                   arcs_[i+1].front().utc-arcs_[i-1].back().utc;
        };
        arcs_.erase(std::min_element(arcs_.begin()+1,arcs_.end()-1,
            [&](auto& a,auto& b){return cost(a)<cost(b);}));
    }
    std::erase_if(alternatives_,[&](const auto& entry) {
        return std::ranges::none_of(arcs_,[&](const auto& arc){return arc.front().utc==entry.first;});
    });
    progress_.passes=arcs_.size();progress_.measurements=0;
    for(const auto& a:arcs_)progress_.measurements+=a.size();
}
// Compare forecasts fixed before the held arc. A short-term winner can
// extrapolate poorly after weeks of silence. Keep up to three previously
// checked alternatives for the same station, constellation and RF model.
void ColdTrack::select_update(const Arc& held,double now) {
    if(!maintain_||!progress_.checked)return;
    std::erase_if(backups_,[&](const auto& old){return now-old.verified>lifetime;});
    auto winner=score(fits_,refs_,station_,held);
    auto better=[&](const auto& other) {
        if(other.empty()||(other.front().trained_mask&progress_.training_mask)!=progress_.training_mask)
            return false;
        const auto trial=score(other,refs_,station_,held);
        if(trial.worst>350.||trial.worst>winner.worst||trial.sum>=winner.sum)return false;
        winner=trial;
        return true;
    };
    const bool ready=!pending_.empty()&&held.front().utc>=progress_.pending_utc;
    const bool promote=ready&&better(pending_);
    auto index=backups_.size();
    for(std::size_t i=0;i<backups_.size();++i)
        if(better(backups_[i].fits))index=i;
    const bool restore=index<backups_.size();
    if(ready&&(!promote||restore)) {
        ++progress_.declined;
        pending_.clear();progress_.pending_utc=0;
    }
    if(!restore&&!promote)return;
    auto saved=std::move(backups_);
    if(score(fits_,refs_,station_,held).worst<=350.)
        saved.push_back({std::move(fits_),progress_.frozen_utc,progress_.verified_utc,progress_.training});
    if(restore) {
        auto& old=saved[index];
        install(std::move(old.fits),old.frozen,old.training);
        saved.erase(saved.begin()+index);
        ++progress_.restored;
    } else {
        install(std::move(pending_),progress_.pending_utc,pending_count_);
        ++progress_.updates;
    }
    if(saved.size()>3)saved.erase(saved.begin());
    backups_=std::move(saved);
}
void ColdTrack::close_arc(double now) {
    const unsigned b=latest_.front().band,bit=1u<<b;
    const double last=latest_.back().utc;
    auto paths=motion(std::move(latest_),refs_[b]);
    auto checks=motion(std::move(validation_),refs_[b]);
    latest_.clear();validation_.clear();
    if(dormant_&&!progress_.checked&&(dormant_mask_&bit)) {
        for(const auto& path:paths) {
            if(path.size()<3||path.back().utc-path.front().utc<14.5||
               score(dormant_->fits,refs_,station_,path).worst>175.)continue;
            if(best()&&score(fits_,refs_,station_,path).worst<=175.)break;
            // This only restores an RX hypothesis. Keep the original
            // expiration, and require a separate later forecast pass.
            install(dormant_->fits,dormant_->verified,dormant_->training);
            ++progress_.restored;
            conflict_utc_=last;
            last_fit_=std::max(last_fit_,last);
            return;
        }
    }
    auto select=[&](std::vector<Arc>& options) -> Arc {
        if(options.empty())return {};
        if(best()&&(progress_.training_mask&bit)&&options.size()>1) {
            auto quality=[&](const Arc& path) {
                const auto e=score(fits_,refs_,station_,path);
                return e.worst+std::sqrt(e.sum/path.size());
            };
            const auto chosen=std::ranges::min_element(options,{},quality);
            std::iter_swap(chosen,options.begin());
        }
        Arc selected=std::move(options.front());
        options.erase(options.begin());
        return selected;
    };
    auto a=select(paths);
    const auto held=select(checks);
    // One unrelated transmission can occur on the same frequencies at
    // any time. Quarantine a contradictory pass and keep sweeping. A
    // second separated contradiction suspends steering. Retain one
    // checked alternative in case the actual relay is dormant.
    auto quarantine=[&] {
        if(!progress_.checked)return false;
        if(progress_.conflicts) {
            dormant_=Backup{std::move(fits_),progress_.frozen_utc,progress_.verified_utc,progress_.training};
            dormant_mask_=progress_.checked_mask;
            retire();
            ++progress_.rejected;
            last_fit_=std::max(last_fit_,last);
            conflict_utc_=last;
            return true;
        }
        conflict_utc_=last;progress_.conflicts=1;
        return true;
    };
    if(best()&&!held.empty()) {
        select_update(held,now);
        const auto error=score(fits_,refs_,station_,held);
        if(error.worst<=350.) {
            // Keep the winning forecast frozen. Discard secondary cycle
            // aliases only when they predict these later readings much
            // worse, before comparing independent transponders.
            const double bound=std::max(5.,error.worst*2.+2.);
            fits_.erase(std::remove_if(fits_.begin()+1,fits_.end(),[&](const InitialOrbit& f) {
                for(const auto& p:held) {
                    const auto pos=f.orbit.at(p.utc,station_);
                    if(!pos||pos->elevation_deg<0||
                       std::abs(prediction(f,refs_,p.band,*pos)-p.hz)>bound)return true;
                }
                return false;
            }),fits_.end());
            progress_.conflicts=0;conflict_utc_=0;dormant_.reset();
            held_=held;
            progress_.checked_slot_utc=held[held.size()/2].utc;
            ++progress_.checked;progress_.checks+=held.size();
            progress_.verified_utc=now;progress_.checked_mask|=bit;
            progress_.worst_hz=std::max(progress_.worst_hz,error.worst);
            if(!arcs_.empty())progress_.longest_gap=std::max(progress_.longest_gap,
                                                        held.front().utc-arcs_.back().back().utc);
        } else {if(quarantine())return;retire();++progress_.rejected;}
    } else if(best()&&!a.empty()) {
        // A newly heard transponder needs an offset of its own. An
        // off-dial arc on a trained band cannot validate a forecast.
        if(!(progress_.training_mask&bit)) {
            if(!progress_.checked||!maintain_)retire();
        } else if(score(fits_,refs_,station_,a).worst>350.||(!progress_.checked&&!progress_.aged)) {
            if(quarantine())return;
            retire();++progress_.rejected;
        }
    }
    if(a.empty()&&!held.empty())a=held;
    if(!a.empty()) {
        if(!paths.empty())alternatives_[a.front().utc]=std::move(paths);
        progress_.last_slot_utc=a.back().utc;
        arcs_.push_back(std::move(a));
    }
    prune(now);
}
void ColdTrack::advance(double now,std::stop_token stop) {
    if(!std::isfinite(now))return;
    if(dormant_&&now-dormant_->verified>lifetime)dormant_.reset();
    if(best()&&now-std::max(progress_.frozen_utc,progress_.verified_utc)>lifetime)retire();
    if(!arcs_.empty()&&now-arcs_.front().front().utc>arc_history_seconds)prune(now);
    if(!latest_.empty()&&now-latest_.back().utc>=gap)close_arc(now);
    if((!best()||(maintain_&&progress_.checked))&&latest_.empty())freeze(now,stop);
    if(!best())return;
    const double age=now-std::max(progress_.frozen_utc,progress_.verified_utc);
    progress_.aged=age>day;
    if(progress_.next?now>progress_.next->end_utc:now-last_window_>=600.) {
        last_window_=now;progress_.next.reset();
        const auto passes=satellite::predict_passes(best()->orbit,station_,now,
            std::clamp(lifetime-age,1.,day),{},3.);
        if(!passes.empty())progress_.next=passes.front();
    }
}
std::optional<double> ColdTrack::aim(unsigned target,double t) const {
    const unsigned b=std::ranges::find(targets_,target)-targets_.begin();
    if(!best()||b>=targets_.size()||t<progress_.frozen_utc||
       t>std::max(progress_.frozen_utc,progress_.verified_utc)+lifetime)return {};
    const auto& candidates=(progress_.training_mask&(1u<<b))?fits_:pending_;
    if(candidates.empty()||!(candidates.front().trained_mask&(1u<<b)))return {};
    const auto p=candidates.front().orbit.at(t,station_);
    if(!p||p->elevation_deg<3.)return {};
    const double hz=prediction(candidates.front(),refs_,b,*p);
    for(const auto& fit:candidates) {
        auto alternative=fit.orbit.at(t,station_);
        if(!alternative||alternative->elevation_deg<0||
           std::abs(hz-prediction(fit,refs_,b,*alternative))>650.)return {};
    }
    return centers_[b]+(invert_[b]?refs_[b]-hz:hz-refs_[b]);
}
std::string ColdTrack::summary(unsigned target,double now) const {
    std::ostringstream out;
    out<<"Blind LEO · "<<timestamp(now)<<" UTC · "<<progress_.passes<<" arcs · "<<progress_.measurements<<" readings";
    if(!latest_.empty())out<<" + "<<latest_.size()<<" this arc";
    if(progress_.rejected)out<<" · "<<progress_.rejected<<" fits retired";
    if(dormant_)out<<"\n  Previous orbit held until "<<timestamp(dormant_->verified+lifetime)
                    <<" UTC · needs fresh reception";
    if(!best()) {
        out<<(progress_.passes<4?" · need 4 separated arcs, 12 readings and 6 h":" · collecting more consistent motion");
        return out.str();
    }
    const bool verified=progress_.checked_mask&mask(target);
    const bool trained=progress_.training_mask&mask(target);
    out<<std::fixed<<std::setprecision(1)<<"\n  "<<(verified?"Later reception verified":
       trained?"Candidate · awaiting a later pass":"Unverified mode · searching for an offset")
       <<(mixed_?(fixed_?" · A fixed, B compensated":" · A compensated, B fixed"):
                    (fixed_?" · nearby fixed uplink":" · compensated uplink"))
       <<" · "<<progress_.training<<" training arcs · "<<progress_.training_rms<<" Hz RMS · "
       <<best()->orbit.period_seconds()/60.<<" min period";
    if(progress_.checked)out<<"\n  Orbit checks · passes "<<progress_.checked<<" · "<<progress_.checks<<" distinct slots · worst error "
                            <<progress_.worst_hz<<" Hz";
    if(targets_.size()>1) {
        auto bands=[](unsigned mask) {return mask==3?"A+B":mask==2?"B":mask==1?"A":"none";};
        out<<"\n  Orbit fit · trained "<<bands(progress_.training_mask)<<" · verified "<<bands(progress_.checked_mask);
    }
    if(progress_.longest_gap>day)out<<" · returned after "<<progress_.longest_gap/day<<" d";
    if(maintain_)out<<"\n  Maintaining · "<<progress_.updates<<" improvements · "<<progress_.declined
                    <<" declined · "<<progress_.restored<<" restored"<<(progress_.pending_utc?" · testing update":"");
    if(progress_.conflicts)out<<"\n  Conflicting RF path · rechecking previous prediction";
    if(progress_.aged)out<<"\n  Aged search estimate · check again on reception";
    if(progress_.next) {
        const auto& p=*progress_.next;
        out<<"\n  Geometric RX "<<timestamp(p.start_utc)<<" to "<<timestamp(p.end_utc)<<" UTC · peak "<<p.peak_elevation_deg<<"°";
        if(auto hz=aim(target,p.peak_utc))out<<" · "<<std::setprecision(0)<<*hz<<" Hz at peak";
        else out<<" · continue sweeping";
        if(id_==7530)if(const auto pos=best()->orbit.at(p.peak_utc,station_))
            out<<"\n  At peak · "<<std::setprecision(0)<<100.*satellite::sunlight_fraction(*pos,p.peak_utc)
               <<"% sunlight estimated · bus power and mode unknown";
    }
    out<<"\n  Local listening only · expires "<<timestamp(std::max(progress_.frozen_utc,progress_.verified_utc)+lifetime)<<" UTC";
    return out.str();
}

}
