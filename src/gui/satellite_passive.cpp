#include "datapump/satellite/passive.hpp"
#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/traffic.hpp"
#include "recovery/initial.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <locale>
#include <sstream>
#include <utility>

namespace datapump::satellite {
namespace {
constexpr double day=86400.,light=299792.458;
using Source=PassiveSource;
using Key=std::pair<std::size_t,double>;
using Orbits=std::map<int,Orbit>;
using gui::recovery_ui::InitialOrbit;
struct Channel {
    Source source;
    double reference;
    bool relay() const {return source==Source::ft||source==Source::passband;}
};
const char* label(Source s) {
    switch(s) {
        case Source::cw:return "CW beacon";
        case Source::carrier:return "Intermittent carrier";
        case Source::telemetry:return "BPSK telemetry";
        case Source::fm:return "FM center";
        case Source::ft:return "FT4 / FT8";
        case Source::passband:return "Passband";
    }
    return "";
}
std::vector<Channel> channels(const Mode& m) {
    std::vector<Channel> result;
    if(m.geostationary())return result;
    if(m.fm_only) {
        result.push_back({Source::fm,m.downlink_hz});
        if(const auto step=alternate_fm_shift_hz(m))result.push_back({Source::fm,m.downlink_hz+step});
        return result;
    }
    for(double hz:{m.beacon_hz,m.auxiliary_beacon_hz})if(hz>0) {
        if(direct_carrier(m)&&hz==m.beacon_hz)result.push_back({Source::cw,hz});
        else if(m.norad==39444||m.norad==43803)result.push_back({Source::telemetry,hz});
        else if(m.norad==44881)result.push_back({Source::carrier,hz});
    }
    if(!m.receive_only()) {
        result.push_back({Source::ft,listening_center_hz(m)});
        // Zero is an internal key for the rotating, non-reference window.
        result.push_back({Source::passband,0});
    }
    return result;
}
struct Evidence {
    BeaconTrack track;
    Recovery recovery;
    std::optional<Adjustment> trained_phase;
    double visit=0,blind_visit=0,heard=0,first_sample=0;
    unsigned visits=0,misses=0,wide=0,blind_tiles=0,passband_tiles=0;
    bool initialized=false;
};
struct LocalOrbit {
    Orbit orbit;
    double verified;
    Key key;
    double bias;
    // Validate a new pass against the frozen RF intercept, without
    // refreshing the lifetime just because a carrier is still present.
    double check_start=0,last_check=0,sum_squared=0;
    unsigned checks=0;
    double last_confirmation=0,first_rf=0;
    bool imported=false;
};
struct Visit {
    Key key;
    Channel channel;
    double start,until,offset;
    bool blind;
    bool productive=false,between_passes=false;
};
struct Result {
    std::optional<Adjustment> phase;
    std::optional<InitialOrbit> updated;
    bool phase_test=false;
};
bool usable(const Mode& mode,const LocalOrbit& model,double utc) {
    // A rolling solution needs frequent independent checks.
    return observed_current(mode.norad,model.verified,utc);
}
double tile(double half,unsigned visit,double step) {
    // Center first, then alternate on both sides. Every tile gets a turn
    // even when the satellite appears at the same UTC phase each day.
    const auto n=static_cast<unsigned>(std::clamp(std::ceil(half/step),1.,128.));
    const auto k=visit%(2*n+1);
    return (k%2?1.:-1.)*((k+1)/2)*half/n;
}
}

struct PassiveSurvey::Impl {
    std::optional<Site> site;
    std::uint64_t receiver=0;
    unsigned radius=0;
    double last=0,last_host=0;
    std::chrono::steady_clock::time_point last_poll{};
    bool changed=false,receive_change=false;
    std::map<Key,Evidence> sources;
    std::map<std::size_t,RelayTracking> relays;
    std::map<Key,Adjustment> auxiliary;
    std::map<int,LocalOrbit> local;
    ObservedStore store;
    std::map<int,double> saved,rejected,retired;
    Orbits parents;
    std::optional<Visit> current;
    std::vector<Reception> incoming;
    std::string message;
    std::uint64_t revision=0,job_revision=0;
    Key job_key{};
    double job_time=0;
    bool direct=false;
    std::optional<Adjustment> previous;
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    std::future<Result> job;
#endif

    void clear() {
        ++revision;
        site.reset();receiver=0;last=last_host=0;changed=receive_change=false;
        sources.clear();relays.clear();auxiliary.clear();local.clear();parents.clear();
        saved.clear();rejected.clear();retired.clear();
        incoming.clear();current.reset();message.clear();
    }
    void bind_parents(const Orbits& all,Site station,unsigned miles,std::uint64_t tag) {
        if(site!=station||receiver!=tag||radius!=miles) {
            clear();parents=all;site=station;receiver=tag;radius=miles;
            return;
        }
        // An incremental update of one spacecraft must not discard the
        // other spacecraft's open dwell, training passes or pending fit.
        const auto stale=[&](std::size_t i) {
            const int id=catalog()[i].norad;
            return !all.contains(id)||!parents.contains(id)||
                   !all.at(id).same_propagator(parents.at(id));
        };
        bool replaced=false;
        for(const auto& [id,o]:parents)if(!all.contains(id)||!all.at(id).same_propagator(o)) {
            replaced=true;
            local.erase(id);saved.erase(id);rejected.erase(id);retired.erase(id);
        }
        if(replaced) {
            if(current&&stale(current->key.first)){current.reset();incoming.clear();}
            if(stale(job_key.first))++revision;
            std::erase_if(sources,[&](const auto& s){return stale(s.first.first);});
            std::erase_if(auxiliary,[&](const auto& s){return stale(s.first.first);});
            std::erase_if(relays,[&](const auto& s){return stale(s.first);});
        }
        if(replaced||all.size()!=parents.size())parents=all;
    }
    void clock_transition(Predictions& data,double host,double utc) {
        const auto now=std::chrono::steady_clock::now();
        const double elapsed=std::chrono::duration<double>(now-last_poll).count();
        last_poll=now;
        if(!last)return;
        const double phase_change=(utc-host)-(last-last_host);
        if(std::abs(phase_change)<=.2)return;
        // A delayed observation straddling a clock step has no trustworthy
        // mapping. If the OS simply took over the correction, the previous
        // arc still has the right dates. Allow ordinary 50 ppm drift.
        incoming.clear();
        if(std::abs((utc-last)-elapsed)<=.2+elapsed*50.e-6)return;
        // An acquired or lost phase is a discontinuity in the dates used
        // for learning. Do not infer orbital acceleration from it. Retire
        // only this survey's training, keeping sweep progress, publications,
        // earlier saved history and independent stations intact.
        ++revision;
        current.reset();relays.clear();auxiliary.clear();
        receive_change=true;
        for(auto& [key,e]:sources) {
            const auto& mode=catalog()[key.first];
            if(e.first_sample&&direct_carrier(mode)&&key.second==mode.beacon_hz) {
                const auto id=mode.norad;
                if(auto h=data.observations.find(id);h!=data.observations.end()) {
                    std::erase_if(h->second,[&](const BeaconSample& s){
                        return s.beacon_hz==key.second&&s.utc>=e.first_sample&&s.utc<=last+1.;
                    });
                    if(h->second.empty())data.observations.erase(h);
                }
                if(auto a=data.adjustments.find(id);a!=data.adjustments.end()&&a->second==e.trained_phase) {
                    data.adjustments.erase(a);
                    data.validations.erase(id);
                }
            }
            e.track.reset();e.recovery.reset();e.trained_phase.reset();e.first_sample=e.heard=0;
        }
        // Prevent an automatic reload of the same locally dated fit.
        // A time reference change is not evidence against a disk record
        // used by a different receiver session. Do not write a rejection.
        std::erase_if(local,[&](const auto& item) {
            const auto& [id,fit]=item;
            if(fit.imported)return false;
            retired[id]=fit.verified;
            saved.erase(id);
            return true;
        });
    }
    const Orbit* refined(int id,double utc) const {
        auto it=local.find(id);
        if(it==local.end()||!usable(catalog()[it->second.key.first],it->second,utc))return nullptr;
        return &it->second.orbit;
    }
    bool exportable(const Predictions& data,int id,const LocalOrbit& fit,double utc) const {
        const auto parent=parents.find(id);
        const auto el=data.elements.find(id);
        return site&&data.site==site&&data.receiver_tag==receiver&&receiver&&radius<=5&&
            data.radius_miles==radius&&usable(catalog()[fit.key.first],fit,utc)&&
            !fit.orbit.published()&&fit.orbit.norad()==id&&parent!=parents.end()&&
            el!=data.elements.end()&&(el->second.precise?*el->second.precise==parent->second.gp():
                parent->second.published()&&el->second==parent->second.tle(id));
    }
    std::optional<Adjustment> receive_fit(int id,double utc) const {
        std::optional<Adjustment> best;
        for(const auto& [key,fit]:auxiliary)
            if(catalog()[key.first].norad==id&&fit.current(utc)&&utc-fit.reference_utc<2*day&&
               (!best||fit.reference_utc>best->reference_utc))best=fit;
        if(best)return best;
        for(const auto& [i,tracker]:relays)if(catalog()[i].norad==id) {
            if(auto a=tracker.correction(utc);a&&(!best||a->reference_utc>best->reference_utc))best=a;
        }
        return best;
    }
    std::pair<Orbit,Adjustment> model(const Predictions& data,int id,double utc) const {
        if(auto fresh=refined(id,utc))return {*fresh,{}};
        auto it=data.adjustments.find(id);
        if(it!=data.adjustments.end()&&it->second.current(utc))return {parents.at(id),it->second};
        return {parents.at(id),receive_fit(id,utc).value_or(Adjustment{})};
    }
    void collect(Predictions& data,bool wait) {
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
        if(!job.valid()||(!wait&&job.wait_for(std::chrono::seconds(0))!=std::future_status::ready))return;
        auto result=job.get();
        if(job_revision!=revision||data.receiver_tag!=receiver||!site||
           (data.site&&*data.site!=*site)||data.radius_miles!=radius)return;
        const int id=catalog()[job_key.first].norad;
        if(data.elements.contains(id)&&Orbit(data.elements.at(id)).gp()!=parents.at(id).gp())return;
        if(result.updated&&(!local.contains(id)||job_time>local.at(id).verified)) {
            receive_change=true;
            local.insert_or_assign(id,LocalOrbit{result.updated->orbit,job_time,job_key,result.updated->bias_hz[0]});
        }
        if(!result.phase_test)return;
        if(!direct) {
            receive_change=true;
            if(result.phase)auxiliary[job_key]=*result.phase;
            else auxiliary.erase(job_key);
            return;
        }
        const auto it=data.adjustments.find(id);
        std::optional<Adjustment> incumbent;
        if(it!=data.adjustments.end())incumbent=it->second;
        if(previous!=incumbent||incumbent==result.phase||(result.phase&&!result.phase->current(last)))return;
        if(data.finish_validation(id,result.phase)) {
            sources.at(job_key).trained_phase=result.phase;
            changed=true;
            if(auto history=data.observations.find(id);history!=data.observations.end())
                for(auto& sample:history->second)sample.receiver_tag=0;
        }
#else
        (void)data;(void)wait;
#endif
    }
    void measure(Predictions& data,const Reception& rx) {
        auto& visit=*current;
        const auto i=visit.key.first;
        const auto& m=catalog()[i];
        const auto& d=rx.detection;
        const double time=d.utc,rf=rx.dial_hz+d.audio_hz;
        if(rx.mode_index!=i||time<visit.start+.35||time>visit.until||time>last+1||
           last-time>90||!std::isfinite(time)||!std::isfinite(rf)||d.audio_hz<180||d.audio_hz>3150)return;
        auto& e=sources.at(visit.key);
        const auto freq=visit.channel.reference;
        const auto [orbit,fit]=model(data,m.norad,time);
        auto p=adjusted_position(orbit,time,*site,fit);
        if(!p)return;
        const double q=1-p->range_rate_km_s/light;
        if(visit.channel.relay()) {
            if(!downlink_candidate(m,rf,q,visit.blind))return;
            if(d.kind!=Detection::ft4&&d.kind!=Detection::ft8)return;
            visit.productive=true;e.heard=time;
            visit.until=std::max(visit.until,visit.start+68.);
            if(!d.track||!rx.virtual_rate_hz_s)return;
            auto [it,created]=relays.try_emplace(i);
            auto& tracker=it->second;
            if(created)tracker.maintenance(true);
            // Deliberately retain only numeric slope evidence. Even a
            // decoded CQ may be uplink-dominated or sent from another site.
            tracker.observe(parents.at(m.norad),*site,m,radius,d,*rx.virtual_rate_hz_s,rf);
            return;
        }
        const auto probe=visit.channel.source==Source::telemetry?CenterProbe::bpsk:
                         visit.channel.source==Source::fm?CenterProbe::fm:CenterProbe::off;
        if(d.kind!=Detection::power||d.center_probe!=probe||!std::isfinite(d.snr_db)||
           !plausible_beacon_sample(m.norad,freq,rf))return;
        const bool wide=visit.blind||!beacon_candidate(m.norad,freq,rf,q,false);
        if(wide&&!beacon_candidate(m.norad,freq,rf,q,true))return;
        const auto motion=e.track.observe(time,rf,freq*q,wide,d.audio_hz,d.snr_db);
        if(motion!=BeaconTrack::Motion::moving||e.track.disputed(time))return;
        visit.productive=true;e.heard=time;
        if(time<visit.start+25)visit.until=std::max(visit.until,visit.start+65.);
        if(auto it=local.find(m.norad);it!=local.end()&&it->second.key==visit.key&&
           time-it->second.verified>1800.&&usable(m,it->second,time)) {
            auto& check=it->second;
            const auto gap=std::max(1800.,.4*orbit.period_seconds());
            if(time-check.last_check>gap) {
                check.check_start=time;check.checks=0;check.sum_squared=0;check.first_rf=rf;
            }
            if(time-check.last_check>=4.) {
                const double residual=rf-freq*q-check.bias;
                check.sum_squared+=residual*residual;
                ++check.checks;check.last_check=time;
                if(check.checks>=4&&time-check.check_start>=15.&&check.sum_squared>check.checks*30.*30.) {
                    rejected[m.norad]=check.verified;
                    local.erase(it);receive_change=true;
                    ++revision; // A stale job must not resurrect this trajectory.
                    e.track.reset();
                    return;
                }
                // A good rolling orbit may already be better than a new
                // refit. Require two fresh arcs with substantial Doppler
                // excursion and the original (unrefitted) intercept.
                if(check.checks>=6&&time-check.check_start>=40.&&
                   std::abs(rf-check.first_rf)>80.&&check.sum_squared<check.checks*10.*10.&&
                   check.check_start-check.verified>gap&&check.check_start-check.last_confirmation>gap) {
                    if(check.last_confirmation>check.verified) {
                        check.verified=time;
                        check.imported=false;
                        receive_change=true;
                    }
                    check.last_confirmation=time;
                }
            }
        }
        const auto& parent=parents.at(m.norad);
        const bool primary=visit.channel.source==Source::cw;
        bool available=false;
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
        available=!job.valid();
#endif
        Recovery::Fit task;
        if(primary) {
            if(!e.first_sample) {
                const auto start=e.track.onset();
                e.first_sample=start?std::max(visit.start,start->first):time;
            }
            task=submit_beacon_measurement(e.recovery,data,parent,*site,m,e.track,time,rf,
                                           receiver,wide,available);
        } else {
            // Keep each actual RF reference in a separate fit. Never mix
            // telemetry, intermittent carriers or FM centers into a CW file.
            if(auto start=e.track.onset())e.recovery.seed(parent,*site,freq,start->first,start->second);
            if(available) {
                std::optional<Adjustment> prior;
                if(auto it=auxiliary.find(visit.key);it!=auxiliary.end())prior=it->second;
                task=e.recovery.prepare(parent,*site,freq,time,rf,prior,std::max(1u,radius));
            } else e.recovery.seed(parent,*site,freq,time,rf);
        }
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
        if(!task)return;
        job_key=visit.key;direct=primary;job_revision=revision;job_time=time;previous.reset();
        if(auto old=data.adjustments.find(m.norad);old!=data.adjustments.end())previous=old->second;
        auto samples=e.recovery.samples();
        const auto seed=refined(m.norad,time);
        job=std::async(std::launch::async,[phase=std::move(task),start=seed?*seed:parent,
            station=*site,freq,samples=std::move(samples),precise=radius<=5]() mutable {
            Result result;
            result.phase_test=true;
            result.phase=phase();
            if(precise)result.updated=gui::recovery_ui::refresh_orbit(start,station,freq,samples);
            return result;
        });
#endif
    }
    void choose(Predictions& data,std::span<const std::size_t> allowed,double utc,double minimum) {
        const auto visible_now=[&](std::size_t i) {
            if(i>=catalog().size())return false;
            const auto& m=catalog()[i];
            if(m.geostationary()||!parents.contains(m.norad))return false;
            const auto [o,a]=model(data,m.norad,utc);
            const auto p=adjusted_position(o,utc,*site,a);
            return p&&p->elevation_deg+region_bounds(*p,radius).elevation_error_deg>=minimum&&
                   (m.norad!=7530||sunlight_fraction(*p,utc)>0);
        };
        if(current&&utc>=current->start&&utc<current->until&&
           std::ranges::find(allowed,current->key.first)!=allowed.end()) {
            // Blind time fills gaps only. Check once per poll so a new pass
            // can preempt even a previously productive out-of-view dwell.
            if(current->between_passes?!std::ranges::any_of(allowed,visible_now):
               visible_now(current->key.first))return;
        }
        if(current) {
            auto& e=sources.at(current->key);
            if(!current->between_passes)
                e.misses=current->productive?0:std::min(10u,e.misses+1);
            current.reset();
        }
        std::pair<bool,double> highest{false,-1.e12};
        for(const auto i:allowed) {
            if(i>=catalog().size())continue;
            const auto& m=catalog()[i];
            if(m.geostationary()||!parents.contains(m.norad))continue;
            const auto [orbit,fit]=model(data,m.norad,utc);
            const auto p=adjusted_position(orbit,utc,*site,fit);
            if(!p)continue;
            double anchor=fit!=Adjustment{}?fit.reference_utc:orbit.epoch_utc();
            if(refined(m.norad,utc))anchor=local.at(m.norad).verified;
            const auto& base=parents.at(m.norad);
            const double age=std::max(0.,utc-anchor);
            const double km=forecast_displacement(base,age).km;
            const double reach=region_bounds(*p,radius).elevation_error_deg;
            const bool visible=p->elevation_deg+reach>=minimum;
            const bool dark=m.norad==7530&&sunlight_fraction(*p,utc)==0;
            // An independently stale orbit can be wrong even about eclipse
            // or visibility. Search the absolute band between plausible passes.
            const bool blind=!visible||dark;
            if(blind&&km<=8.)continue;
            for(const auto ch:channels(m)) {
                const Key key{i,ch.reference};
                auto& e=sources[key];
                const double last_visit=blind?e.blind_visit:e.visit;
                const double elapsed=last_visit?std::max(0.,utc-last_visit):day;
                const double urgency=std::min(36.,8.*std::log1p(km));
                const double value=ch.source==Source::passband?0:ch.source==Source::ft?20:45;
                // Age every channel independently. Even a productive beacon
                // cannot keep other satellites or frequencies off the air.
                // Use separate visibility tiers and uncapped waiting time.
                // A long blind sweep cannot starve low-priority channels
                // or consume a predicted opportunity at the next rise.
                const std::pair score{!blind,(blind?0.:std::min(40.,p->elevation_deg))+
                    elapsed/3.+urgency+value-std::min(40u,e.misses*10)+
                    (e.heard&&utc-e.heard<day?18.:0.)};
                if(score<=highest)continue;
                highest=score;
                // Leave room for a complete FT8 slot after a retune. A
                // confirmed arc can extend, but silence yields promptly.
                current=Visit{key,ch,utc,utc+(ch.relay()?33.:24.),0.,blind,false,blind};
            }
        }
        if(!current)return;
        auto& v=*current;
        auto& e=sources[v.key];
        const auto& m=catalog()[v.key.first];
        const auto& parent=parents.at(m.norad);
        if(!e.initialized) {
            e.initialized=true;
            e.track.reference(m.norad,v.channel.reference);
        }
        if(v.channel.source==Source::cw&&
           synchronize_beacon_history(e.recovery,data,parent,*site,m,utc,receiver)) {
            e.track.reset();
            if(auto history=data.observations.find(m.norad);history!=data.observations.end()) {
                Adjustment a;
                if(auto it=data.adjustments.find(m.norad);it!=data.adjustments.end()&&it->second.current(utc))a=it->second;
                e.track=restore_beacon_track(parent,*site,m,radius,history->second,receiver,a,utc);
            }
        }
        if(v.between_passes)e.blind_visit=utc;
        else {e.visit=utc;++e.visits;}
        const auto [orbit,fit]=model(data,m.norad,utc);
        const double age=utc-(fit==Adjustment{}?orbit.epoch_utc():fit.reference_utc);
        const double km=forecast_displacement(parent,age).km;
        // A stale or silent reference still receives regular nominal visits.
        // Every third unsuccessful visit widens the predicted search. For
        // badly aged elements also take entire fixed-frequency blind arcs.
        if(km>100.&&e.misses>=2&&e.visits%3==0)v.blind=true;
        if(v.channel.source==Source::passband) {
            // Sweep absolute RF once when blind. Advancing separate Doppler
            // and band tiles together can skip entire strips indefinitely.
            // Keep predicted and blind counters independent across passes.
            const auto range=v.blind?blind_downlink(m,500.):
                DownlinkRange{m.downlink_hz-.5*m.bandwidth_hz+lower_relay_shift_hz(m),
                              m.downlink_hz+.5*m.bandwidth_hz};
            const auto visit=v.blind?e.blind_tiles++:e.passband_tiles++;
            v.channel.reference=.5*(range.low+range.high)+tile(.5*(range.high-range.low),visit,1800.);
            return;
        }
        const double hz=v.channel.reference;
        if(v.blind)v.offset=tile(hz*30.e-6+500.,e.blind_tiles++,1350.);
        else if(e.misses>=1&&e.visits%2==0) {
            const auto u=orbit_error(orbit,*site,utc,hz);
            const double half=std::min(hz*30.e-6,std::max(1400.,u?u->hz:hz*30.e-6));
            v.offset=tile(half,1+e.wide++,1400.);
        }
        if(!v.channel.relay()&&!v.blind&&e.visits%4!=0) {
            // Revisit nominal independently. The intercept affects only
            // acquisition, never the absolute RF samples given to the fit.
            if(auto learned=e.track.stable_bias(utc))v.offset+=*learned;
            else if(rs44_beacon(m.norad,hz))v.offset+=rs44_reference_rx_trim_hz;
        }
    }
    std::optional<PassiveWindow> tune(const Predictions& data,double now) {
        if(!current) {
            message="Maintain predictions · waiting for a usable LEO pass";
            return {};
        }
        const auto& v=*current;
        const auto i=v.key.first;
        const auto& m=catalog()[i];
        auto& e=sources.at(v.key);
        const auto [orbit,fit]=model(data,m.norad,now);
        const auto p=adjusted_position(orbit,now,*site,fit);
        if(!p)return {};
        const auto ref=v.channel.reference;
        const double q=1-p->range_rate_km_s/light;
        double slope=0,dial=ref+v.offset-1550.,cw=0;
        const auto source=v.channel.source;
        if(!v.blind) {
            const auto before=adjusted_position(orbit,now-.5,*site,fit);
            const auto after=adjusted_position(orbit,now+.5,*site,fit);
            if(!before||!after)return {};
            slope=ref*(before->range_rate_km_s-after->range_rate_km_s)/light;
            const double guard=ref*rx_region_bounds(*p,radius).rate_error_km_s/light;
            const auto held=v.channel.relay()?ft_receive_center(orbit,*site,now,ref,guard,fit):
                                             beacon_receive_center(orbit,*site,now,ref,guard,fit);
            dial=held.value_or(ref*q)+v.offset-1550.;
            if(source==Source::cw)cw=ref*q+v.offset;
        }
        const auto probe=source==Source::telemetry?CenterProbe::bpsk:
                         source==Source::fm?CenterProbe::fm:CenterProbe::off;
        RigPlan plan{std::round(dial),0,false,true};
        plan.wide_rx=true;
        std::ostringstream s;
        s<<"Maintain predictions · "<<m.name<<" · "<<label(source)
         <<(v.blind?" · blind search":v.offset!=0?" · offset search":" · tracking")
         <<"\nUSB-D RX "<<std::llround(dial)<<" Hz · receive only";
        if(v.channel.relay()) {
            const auto it=relays.find(i);
            s<<" · "<<(it==relays.end()?0:it->second.passes())<<" FT passes";
        } else s<<" · "<<e.recovery.ready_passes()<<" usable arcs";
        if(e.heard)s<<" · last signal "<<static_cast<long long>(now-e.heard)<<" s ago";
        s<<"\n";
        if(refined(m.norad,now))s<<"Checked RX orbit · "<<static_cast<long long>(now-local.at(m.norad).verified)<<" s since validation";
        else if(fit!=Adjustment{})s<<(receive_fit(m.norad,now)==fit?"RX only":"Direct beacon")
            <<" · "<<static_cast<long long>(now-fit.reference_utc)<<" s since validation";
        else s<<"Published orbit · gathering independent passes";
        message=s.str();
        return PassiveWindow{i,plan,*p,slope,cw,probe,source,ref,v.blind};
    }
};

PassiveSurvey::PassiveSurvey():impl_(std::make_unique<Impl>()){}
PassiveSurvey::~PassiveSurvey()=default;
void PassiveSurvey::reset(){impl_->clear();}
void PassiveSurvey::observe(const Reception& r,double now) {
    auto& d=*impl_;
    if(!d.current||d.incoming.size()>=128||!std::isfinite(now)||!std::isfinite(r.detection.utc)||
       r.detection.utc>now+1||now-r.detection.utc>90||r.mode_index!=d.current->key.first)return;
    d.incoming.push_back(r);
}
std::optional<PassiveWindow> PassiveSurvey::step(Predictions& data,const Orbits& orbits,
        Site site,std::span<const std::size_t> allowed,double utc,double minimum,std::uint64_t receiver,double clock_seconds) {
    auto& d=*impl_;
    const double host=utc;
    utc+=clock_seconds;
    if(!std::isfinite(utc)||utc<=0||utc>=253402300800.||std::abs(clock_seconds)>4.320001||!std::isfinite(minimum)||
       minimum<0||minimum>90||!receiver||receiver!=data.receiver_tag||
       (data.site&&*data.site!=site)||!std::isfinite(site.latitude_deg)||std::abs(site.latitude_deg)>90||
       !std::isfinite(site.longitude_deg)||std::abs(site.longitude_deg)>180||!std::isfinite(site.altitude_m)) {
        reset();d.message="Maintain predictions · waiting for a verified receiver and station";return {};
    }
    // A newly acquired phase or an OS step replacing it can move one
    // timescale backwards. Only a rollback on both invalidates the survey.
    if(utc<d.last-2.&&host<d.last_host-2.)reset();
    d.bind_parents(orbits,site,data.radius_miles,receiver);
    d.clock_transition(data,host,utc);
    d.last_host=host;
    d.last=utc;
    d.collect(data,false);
    if(d.current&&std::ranges::find(allowed,d.current->key.first)!=allowed.end())
        for(auto& item:d.incoming) {
            item.detection.utc+=clock_seconds;
            d.measure(data,item);
        }
    d.incoming.clear();
    for(auto& [index,tracker]:d.relays) {
        const auto old=tracker.correction(utc);
        tracker.advance(utc);
        if(old!=tracker.correction(utc))d.receive_change=true;
    }
    d.choose(data,allowed,utc,minimum);
    return d.tune(data,utc);
}
bool PassiveSurvey::take_changed(){return std::exchange(impl_->changed,false);}
bool PassiveSurvey::take_receive_change(){return std::exchange(impl_->receive_change,false);}
std::pair<Orbit,Adjustment> PassiveSurvey::reception(const Predictions& data,const Orbit& parent,double utc) const {
    const auto id=parent.norad();
    if(!parent.published())return {parent,{}};
    const auto it=impl_->parents.find(id);
    if(it!=impl_->parents.end()&&it->second.same_propagator(parent)&&data.receiver_tag==impl_->receiver&&
       data.radius_miles==impl_->radius&&(!data.site||data.site==impl_->site))
        return impl_->model(data,id,utc);
    const auto fit=data.adjustments.find(id);
    return {parent,fit!=data.adjustments.end()&&fit->second.current(utc)?fit->second:Adjustment{}};
}
std::string PassiveSurvey::status() const {return impl_->message;}
std::string PassiveSurvey::export_summary(const Predictions& data,double utc) const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    for(const auto& [id,fit]:impl_->local)if(impl_->exportable(data,id,fit,utc)) {
        if(out.tellp()==0)out<<"\nLocal RX/TX orbit fits · identity unconfirmed · site "<<data.site->latitude_deg
            <<", "<<data.site->longitude_deg<<" · verify on another pass";
        out<<"\n"<<catalog()[fit.key.first].name<<" ("<<id<<") · checked "
           <<static_cast<long long>(utc-fit.verified)<<" s ago";
    }
    if(out.tellp()!=0) {
        try {
            const auto folder=display_prediction_directory();
            out<<"\nChecked TLE + KVN · "<<folder<<"/observed/ · station and receiver specific";
        } catch(const std::exception&) {
            out<<"\nLocal export directory unavailable";
        }
    }
    return out.str();
}
std::filesystem::path PassiveSurvey::export_checked(const std::filesystem::path& root,
        const Predictions& data,double utc) const {
    std::map<int,ObservedOrbit> numeric;
    for(const auto& [id,fit]:impl_->local)if(impl_->exportable(data,id,fit,utc))
        numeric.emplace(id,ObservedOrbit{fit.orbit,fit.verified,fit.key.second,fit.bias});
    if(numeric.empty())return {};
    const auto path=impl_->store.save(root,data,numeric,utc);
    for(const auto& [id,fit]:numeric)impl_->saved[id]=fit.verified;
    return path;
}

bool PassiveSurvey::schedule(const std::filesystem::path& root,const Predictions& data,
        const Orbits& parents,Orbits& operational,double utc,bool automatic_save,bool force) {
    auto& d=*impl_;
    const bool bound=data.site&&data.receiver_tag&&data.radius_miles<=5&&std::isfinite(utc)&&utc>0;
    if(bound)d.bind_parents(parents,*data.site,data.radius_miles,data.receiver_tag);
    // A fit is never a new parent. Keep the catalog, local calibration
    // evidence and scoped numerical model independent across refreshes.
    if(bound&&!root.empty()) {
        if(automatic_save)for(const auto& [id,verified]:d.rejected)if(observed_current(id,verified,utc)&&d.saved[id]&&d.saved[id]<=verified) {
            d.store.reject(root,data,id,verified,utc);
            d.saved.erase(id);
        }
        const auto models=d.store.read(root,data,utc,force);
        std::erase_if(d.local,[&](const auto& entry) {
            const auto& [id,fit]=entry;
            if(!fit.imported&&d.saved[id]!=fit.verified)return false;
            return !models.contains(id)||models.at(id).verified<fit.verified;
        });
        for(const auto& [id,model]:models) {
            if(!parents.contains(id)||(d.rejected.contains(id)&&model.verified<=d.rejected.at(id))||
               (d.retired.contains(id)&&model.verified<=d.retired.at(id))||
               (d.local.contains(id)&&d.local.at(id).verified>=model.verified))continue;
            for(std::size_t i=0;i<catalog().size();++i)if(catalog()[i].norad==id) {
                if(!std::ranges::any_of(channels(catalog()[i]),[&](Channel c){
                    return !c.relay()&&c.reference==model.reference_hz;
                }))continue;
                LocalOrbit fit{model.orbit,model.verified,{i,model.reference_hz},model.bias_hz};
                fit.imported=true;
                d.local.insert_or_assign(id,fit);
                d.saved[id]=model.verified;
                break;
            }
        }
    }
    bool changed=std::erase_if(operational,[&](const auto& e){return !parents.contains(e.first);})!=0;
    std::map<int,ObservedOrbit> to_save;
    for(const auto& [id,parent]:parents) {
        const auto it=d.local.find(id);
        const bool use=bound&&it!=d.local.end()&&d.exportable(data,id,it->second,utc);
        const auto& best=use?it->second.orbit:parent;
        if(!operational.contains(id)||!best.same_propagator(operational.at(id))) {
            operational.insert_or_assign(id,best);
            changed=true;
        }
        if(use&&automatic_save&&!root.empty()&&it->second.verified>d.saved[id]) {
            const auto& fit=it->second;
            to_save.emplace(id,ObservedOrbit{fit.orbit,fit.verified,fit.key.second,fit.bias});
        }
    }
    if(!to_save.empty()) {
        d.store.save(root,data,to_save,utc);
        for(const auto& [id,fit]:to_save)d.saved[id]=fit.verified;
    }
    return changed;
}

std::optional<Adjustment> PassiveSurvey::receive_fit(int id,double utc) const {
    return impl_->receive_fit(id,utc);
}
std::optional<Orbit> PassiveSurvey::receive_orbit(int id,double utc) const {
    if(auto fresh=impl_->refined(id,utc))return *fresh;
    return {};
}
void PassiveSurvey::finish(Predictions& data) {impl_->collect(data,true);}
} // namespace datapump::satellite
