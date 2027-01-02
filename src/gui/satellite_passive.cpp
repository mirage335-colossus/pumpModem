#include "datapump/satellite/passive.hpp"
#include "datapump/receive_tuning.hpp"
#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/observed.hpp"
#include "datapump/satellite/observation_exchange.hpp"
#include "datapump/satellite/orbit_check.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/traffic.hpp"
#include "recovery/initial.hpp"
#include "../satellite/packet_history.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <limits>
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
using gui::recovery_ui::ReceiveCurve;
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
std::vector<Channel> channels(const Mode& m,SurveySources selection=SurveySources::all) {
    std::vector<Channel> result;
    if(m.geostationary())return result;
    if(selection!=SurveySources::traffic)
        visit_references(m,[&](Source type,double hz){result.push_back({type,hz});});
    if(selection!=SurveySources::direct&&!m.receive_only()) {
        result.push_back({Source::ft,listening_center_hz(m)});
        // Zero is an internal key for the rotating, non-reference window.
        result.push_back({Source::passband,0});
    }
    return result;
}
struct Evidence {
    BeaconTrack track;
    std::optional<std::pair<Orbit,Adjustment>> reference_model;
    Recovery recovery;
    std::optional<PacketHistory> packets;
    std::optional<Adjustment> trained_phase;
    double visit=0,blind_visit=0,heard=0,first_sample=0;
    unsigned visits=0,misses=0,wide=0,blind_tiles=0,passband_tiles=0;
    bool initialized=false;
};
// Keep the complete shared numerical result across imports and exports.
// The survey adds only its choice of observing channel and live checks.
struct LocalOrbit : ObservedOrbit {
    Key key;
    // Validate later passes against the frozen RF intercept.
    OrbitCheck check{};
    bool imported=false;
};
struct Visit {
    Key key;
    Channel channel;
    double start,until,offset;
    bool blind;
    bool productive=false,between_passes=false;
    // Receive-only, valid for this dwell. A fixed absolute search tile
    // can lose a fast carrier before the pass has enough usable samples.
    double held_rf=0,held_at=0;
    Adjustment trial{};
    double first_rf=0,first_audio=0;
    // Put the predicted signal on the other side of the filter midpoint.
    // This independently tests the physical audio, even when Doppler
    // tracking alone would keep it at exactly the same center.
    double trial_offset() const {return first_audio>=1550.?250.:-250.;}
    bool nominal=false,reserved=false,interrupted=false;
};
struct Result {
    std::optional<Adjustment> phase;
    std::optional<InitialOrbit> updated;
    std::optional<ReceiveCurve> curve;
    bool phase_test=false;
};
bool usable(const Mode& mode,const LocalOrbit& model,double utc) {
    // A rolling solution needs frequent independent checks.
    return observed_usable(mode.norad,model,utc);
}
double tile(double half,unsigned visit,double step) {
    // Center first, then alternate on both sides. Every tile gets a turn
    // even when the satellite appears at the same UTC phase each day.
    const auto n=static_cast<unsigned>(std::clamp(std::ceil(half/step),1.,128.));
    const auto k=visit%(2*n+1);
    return (k%2?1.:-1.)*((k+1)/2)*half/n;
}
// A typed FM or BPSK center can cross the whole filter between sparse
// bursts. Look for one visible phase that would put it at the observed RF.
// This zero-bias approximation is only a way to aim the next listen.
std::optional<double> center_phase(const Orbit& orbit,Site site,double hz,double rf,double utc) {
    const double period=orbit.period_seconds();
    if(!(period>=3000.&&period<=9000.))return {};
    const auto residual=[&](double shift) {
        const auto p=adjusted_position(orbit,utc,site,{shift,0.,utc});
        return p&&p->elevation_deg>=-2.?hz*(1.-p->range_rate_km_s/light)-rf:
                                         std::numeric_limits<double>::quiet_NaN();
    };
    std::optional<double> result;
    double previous=residual(-period/2.);
    for(int j=1;j<=128;++j) {
        double high=period*(j/128.-.5);
        const double current=residual(high);
        if(previous>=0.&&current<0.) {
            if(result)return {};
            double low=high-period/128.;
            for(int n=0;n<11;++n) {
                const double mid=(low+high)/2.;
                if(residual(mid)>0.)low=mid;
                else high=mid;
            }
            result=(low+high)/2.;
        }
        previous=current;
    }
    return result;
}
}

struct PassiveSurvey::Impl {
    SurveySources selection=SurveySources::all;
    std::optional<Site> site;
    std::uint64_t receiver=0;
    unsigned radius=0;
    double last=0,last_host=0;
    std::chrono::steady_clock::time_point last_poll{};
    bool changed=false,receive_change=false;
    std::map<Key,Evidence> sources;
    std::map<std::size_t,RelayTracking> relays;
    std::map<Key,Adjustment> auxiliary;
    std::map<int,Adjustment> search_hints;
    // Prior orbital plane and rate from a locally checked fit. Never
    // returned by model(), even when the published pass is far away.
    std::map<int,std::pair<Orbit,double>> seeds;
    std::map<int,LocalOrbit> local;
    // No promotion to LocalOrbit, validation seed, publication or uplink.
    struct Temporary {ReceiveCurve fit;Key key;double checked=0.;unsigned misses=0;};
    std::map<int,Temporary> temporary;
    ObservedStore store;
    std::shared_ptr<ObservationExchange> exchange;
    std::map<int,Adjustment> shared_phases;
    bool shared_view=false;
    const std::map<int,Adjustment>& phases(const Predictions& data) const {
        return shared_view&&site==data.site&&receiver==data.receiver_tag&&radius==data.radius_miles?
            shared_phases:data.adjustments;
    }
    void phase_result(const Predictions& data,int id,std::optional<Adjustment> result) {
        if(!exchange)return;
        if(result)exchange->publish_phase(data,id,*result);
        else if(const auto it=phases(data).find(id);it!=phases(data).end())
            exchange->reject_phase(data,id,it->second.reference_utc);
        if(shared_view) {
            if(result)shared_phases.insert_or_assign(id,*result);
            else shared_phases.erase(id);
        }
    }
    std::map<int,double> saved,rejected,retired;
    Orbits parents;
    std::optional<Visit> current;
    double silent_seconds=0.;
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
        search_hints.clear();seeds.clear();temporary.clear();
        saved.clear();rejected.clear();retired.clear();shared_phases.clear();shared_view=false;
        incoming.clear();current.reset();silent_seconds=0.;message.clear();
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
            search_hints.erase(id);seeds.erase(id);temporary.erase(id);
            local.erase(id);saved.erase(id);rejected.erase(id);retired.erase(id);
        }
        if(replaced) {
            if(current&&stale(current->key.first)){current.reset();silent_seconds=0.;incoming.clear();}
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
        current.reset();silent_seconds=0.;relays.clear();auxiliary.clear();search_hints.clear();seeds.clear();temporary.clear();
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
                    phase_result(data,id,{});
                    data.adjustments.erase(a);
                    data.validations.erase(id);
                }
            }
            e.track.reset();e.recovery.reset();e.packets.reset();e.trained_phase.reset();e.first_sample=e.heard=0;
        }
        // Prevent an automatic reload of the same locally dated fit.
        // A time reference change is not evidence against a disk record
        // used by a different receiver session. Do not write a rejection.
        std::erase_if(local,[&](const auto& item) {
            const auto& [id,fit]=item;
            if(fit.imported)return false;
            retired[id]=fit.verified;
            if(exchange&&saved[id]<fit.verified)exchange->reject(data,id,fit.verified,false);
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
    void publish(const Predictions& data,int id,const LocalOrbit& fit) {
        if(exchange&&exportable(data,id,fit,fit.verified))
            exchange->publish(data,id,fit);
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
        if(auto t=temporary.find(id);t!=temporary.end()&&utc>=t->second.fit.verified&&
           utc<=t->second.fit.expires)return {t->second.fit.orbit,{}};
        auto it=phases(data).find(id);
        if(it!=phases(data).end()&&it->second.current(utc))return {parents.at(id),it->second};
        return {parents.at(id),receive_fit(id,utc).value_or(Adjustment{})};
    }
    const Orbit* prior(int id,double utc) const {
        const auto it=seeds.find(id);
        if(it==seeds.end()||!observed_seed_current(id,it->second.second,utc))return nullptr;
        return &it->second.first;
    }
    double search_displacement_km(const Predictions& data,int id,double utc) const {
        const auto [o,a]=model(data,id,utc);
        const double anchor=refined(id,utc)?local.at(id).verified:
                            a!=Adjustment{}?a.reference_utc:o.epoch_utc();
        const double age=std::max(0.,utc-anchor);
        const double km=forecast_displacement(parents.at(id),age).km;
        // Use Tunnel's SONATE-2 drag scenario to widen the receive search.
        // The generic linear scenario alone can miss a displaced pass.
        const double days=age/day;
        return id==59112?std::max(km,1.+drift_curvature(id)*days*days):km;
    }
    // A single falling arc may point to the next pass. It must never
    // change the operational map, validation baseline, FT slope model,
    // clock, Matrix window or any transmit decision.
    std::pair<Orbit,Adjustment> search_model(const Predictions& data,int id,double utc) const {
        auto result=model(data,id,utc);
        auto it=search_hints.find(id);
        // A checked trajectory can go stale before its nominal expiry.
        // Keep a confirmed, displaced arc as a competing search center.
        if(it!=search_hints.end()&&utc>=it->second.reference_utc&&utc-it->second.reference_utc<day)
            return {parents.at(id),it->second};
        if(!result.first.published()||result.second!=Adjustment{})return result;
        if(const auto seed=prior(id,utc))result.first=*seed;
        return result;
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
            temporary.erase(id);
            search_hints.erase(id);
            seeds.insert_or_assign(id,std::pair{result.updated->orbit,job_time});
            local.insert_or_assign(id,LocalOrbit{{result.updated->orbit,job_time,job_key.second,
                                                  result.updated->bias_hz[0],result.updated->tested_span_seconds,
                                                  result.updated->rms_hz},job_key});
            publish(data,id,local.at(id));
        } else if(result.curve&&!refined(id,job_time)&&job_time<=last&&last<=result.curve->expires) {
            temporary.insert_or_assign(id,Temporary{*result.curve,job_key});
            search_hints.erase(id);
            receive_change=true;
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
        phase_result(data,id,result.phase);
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
    bool ambiguous(const Predictions& data,const Orbits& catalog_orbits,Site station,
                   int id,double hz,double utc,double rf) const {
        const int rival=competing_reference(id,hz);
        if(!rival)return false;
        const bool packet=sonate_packet(id,hz);
        const auto it=catalog_orbits.find(rival);
        if(it==catalog_orbits.end()&&!data.elements.contains(rival))return !packet;
        const auto base=it==catalog_orbits.end()?data.tracking_orbit(rival):it->second;
        const bool bound=site==station&&receiver==data.receiver_tag&&radius==data.radius_miles;
        const auto matches=[&](const Orbit& other,Adjustment phase={}) {
            if(!packet)return reference_overlap(other,station,utc,hz,rf,phase);
            if(!catalog_orbits.contains(id))return true;
            const auto& target=catalog_orbits.at(id);
            const auto [own,adjustment]=bound&&parents.contains(id)&&parents.at(id).same_propagator(target)?
                model(data,id,utc):std::pair{target,Adjustment{}};
            return packet_overlap(own,adjustment,other,phase,station,utc,rf);
        };
        if(matches(base))return true;
        if(!bound||!parents.contains(rival)||!parents.at(rival).same_propagator(base)) {
            const auto a=data.adjustments.find(rival);
            return a!=data.adjustments.end()&&a->second.current(utc)&&matches(base,a->second);
        }
        const auto [active,phase]=model(data,rival,utc);
        if((!active.same_propagator(base)||phase!=Adjustment{})&&matches(active,phase))return true;
        const auto [search,hint]=search_model(data,rival,utc);
        return (!search.same_propagator(active)||hint!=phase)&&matches(search,hint);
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
           !plausible_beacon_sample(m.norad,freq,rf)||
           ambiguous(data,parents,*site,m.norad,freq,time,rf))return;
        // An abrupt change can still be inside the normal oscillator
        // window, but hundreds of Hz away from the checked intercept.
        // Try an alternate physical dial before the signal leaves the
        // filter. A lone outlier cannot retire the checked solution.
        const auto known=local.find(m.norad);
        const bool packet=sonate_packet(m.norad,freq);
        const auto* checked=known!=local.end()&&usable(m,known->second,time)?&known->second:nullptr;
        const auto match=packet?sonate_match(orbit,*p,time,rf,radius,checked,fit):PacketMatch::compatible;
        if(match==PacketMatch::reject)return;
        const bool search=match==PacketMatch::acquisition;
        const bool displaced=probe!=CenterProbe::off&&known!=local.end()&&
            known->second.key==visit.key&&orbit.same_propagator(known->second.orbit)&&
            std::abs(rf-freq*q-known->second.bias_hz)>150.;
        const bool wide=displaced||visit.blind||visit.held_rf||visit.trial.reference_utc||
                        !beacon_candidate(m.norad,freq,rf,q,false);
        if(!packet&&wide&&!beacon_candidate(m.norad,freq,rf,q,true))return;
        if(visit.trial.reference_utc&&time>visit.trial.reference_utc) {
            // The commanded dial alone can manufacture a falling RF arc
            // from a fixed audio artifact. Require resolved audio motion
            // in the direction of the deliberate 250 Hz displacement.
            if((visit.first_audio-d.audio_hz)*std::copysign(1.,visit.trial_offset())<32.)return;
        }
        double acquisition_rf=freq*q;
        if(packet) {
            if(!e.packets)e.packets.emplace();
            e.packets->use_reference(e.track,orbit,fit);
            if(!search) {
                const auto trial=e.packets->arc.predict(orbit,*site,time,freq,rf,acquisition_rf,!checked,match);
                if(!trial)return;
                if(trial->restart) {
                    e.track.reset();
                    e.packets->pending.clear();
                }
                acquisition_rf=trial->hz;
            }
        } else if(probe!=CenterProbe::off&&wide&&last-time<=5.&&
           (displaced||visit.trial.reference_utc||(orbit.published()&&fit==Adjustment{}))) {
            const auto& base=parents.at(m.norad);
            if(!visit.trial.reference_utc) {
                if(auto shift=center_phase(base,*site,freq,rf,time)) {
                    visit.trial={*shift,0.,time};
                    visit.first_rf=rf;
                    visit.first_audio=d.audio_hz;
                    // Sparse bursts can be more than one FM search tile
                    // apart. Give a candidate one bounded visit to prove
                    // motion. Silent visits still yield to visible passes.
                    visit.until=std::max(visit.until,visit.start+65.);
                }
            }
            if(visit.trial.reference_utc) {
                if(auto test=adjusted_position(base,time,*site,visit.trial);test&&test->elevation_deg>=0.) {
                    acquisition_rf=freq*(1.-test->range_rate_km_s/light);
                    if(time-visit.trial.reference_utc>=5.&&visit.first_rf-rf>80.&&
                       std::abs(acquisition_rf-rf)<=100.) {
                        search_hints[m.norad]=visit.trial;
                        e.heard=time;visit.productive=true;
                        visit.until=std::max(visit.until,visit.start+65.);
                    }
                }
            }
        }
        if(rs44_beacon(m.norad,freq)&&(!e.reference_model||
           !e.reference_model->first.same_propagator(orbit)||e.reference_model->second!=fit)) {
            if(e.reference_model)e.track.reset();
            e.reference_model.emplace(orbit,fit);
        }
        auto motion=search?BeaconTrack::Motion::provisional:
            e.track.observe(time,rf,acquisition_rf,!packet&&wide,d.audio_hz,d.snr_db,packet);
        std::vector<PacketHistory::Point> early;
        const double gap=std::max(1800.,.4*orbit.period_seconds());
        if(packet) {
            const bool curve=fit==Adjustment{}&&orbit.published()&&
                !(rejected.contains(m.norad)&&observed_seed_current(m.norad,rejected.at(m.norad),time));
            early=e.packets->contributors(e.track,motion,{time,rf,rf-acquisition_rf,d.audio_hz},
                orbit,*site,freq,true,receiver&&radius<=5,curve,match,checked);
            // At the shoulder the first 16 s tile can end before the
            // carrier moves 32 Hz. Two consistent, distinct onsets can
            // extend this listen, without counting as a confirmed arc.
            const auto& pending=e.packets->pending;
            if(visit.blind&&e.packets->arc.horizon&&pending.size()>=2&&
               pending.front().utc>=visit.start&&pending.back().utc==time&&
               pending.front().rf-rf>=16.&&pending.front().audio&&
               std::abs(*pending.front().audio-d.audio_hz)>=16.&&
               std::abs(pending.front().residual-pending.back().residual)<=12.)
                visit.until=std::max(visit.until,visit.start+65.);
        }
        if(motion!=BeaconTrack::Motion::moving||e.track.disputed(time))return;
        if(wide&&!visit.trial.reference_utc&&time>=visit.held_at+2.&&time>=last-5.&&
           std::abs(rf-(visit.held_rf?visit.held_rf:rx.dial_hz+1550.))>145.) {
            // Follow the measured falling arc with some room on the low
            // side. Do not learn the search offset as an oscillator trim
            // or assign it to the next pass. Keep the original RF for fits.
            visit.held_rf=rf-130.;
            visit.held_at=time;
        }
        visit.productive=true;e.heard=time;
        visit.until=std::max(visit.until,visit.start+65.);
        if(auto entry=temporary.find(m.norad);!packet&&orbit.receive_only()&&entry!=temporary.end()) {
            auto& t=entry->second;
            if(t.key==visit.key&&time-t.checked>=4.) {
                t.checked=time;
                t.misses=std::abs(rf-freq*q-t.fit.bias_hz)>50.?t.misses+1:0;
                if(t.misses>=3) {
                    temporary.erase(m.norad);
                    ++revision;receive_change=true;
                    e.track.reset();
                    return;
                }
            }
        }
        if(auto it=local.find(m.norad);!search&&it!=local.end()&&it->second.key==visit.key&&
           time-it->second.verified>1800.&&usable(m,it->second,time)) {
            auto& model=it->second;
            auto outcome=OrbitCheck::Result::pending;
            if(packet) {
                const auto support=e.packets->corroborating_pairs(orbit,*site,freq,model.bias_hz,
                                                                  model.verified,time,gap);
                const auto check=[&](double utc,double hz) {
                    if(utc<=model.verified||outcome!=OrbitCheck::Result::pending)return;
                    const auto point=orbit.at(utc,*site);
                    if(!point||point->elevation_deg<0.)return;
                    const double error=hz-freq*(1.-point->range_rate_km_s/light)-model.bias_hz;
                    if(std::abs(error)<=packet_check_limit_hz)
                        outcome=model.check.observe(model.verified,orbit.period_seconds(),utc,hz,error,true,support);
                };
                for(const auto& [utc,hz]:early)check(utc,hz);
                check(time,rf);
            } else {
                const double residual=rf-freq*q-model.bias_hz;
                outcome=model.check.observe(model.verified,orbit.period_seconds(),time,rf,residual);
            }
            if(outcome==OrbitCheck::Result::retire) {
                rejected[m.norad]=model.verified;
                if(exchange)exchange->reject(data,m.norad,model.verified);
                seeds.erase(m.norad);
                local.erase(it);receive_change=true;
                ++revision; // A stale job must not resurrect this trajectory.
                e.track.reset();
                return;
            }
            if(outcome==OrbitCheck::Result::renew) {
                model.tested_span_seconds+=time-model.verified;
                model.tested_error_hz=std::max(model.tested_error_hz,model.check.qualifying_error_hz());
                model.verified=time;
                seeds.insert_or_assign(m.norad,std::pair{model.orbit,time});
                model.imported=false;
                publish(data,m.norad,model);
                receive_change=true;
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
            std::optional<Adjustment> prior;
            if(auto it=auxiliary.find(visit.key);it!=auxiliary.end())prior=it->second;
            const auto submit=[&](double utc,double hz) {
                if(available) {
                    auto fit=e.recovery.prepare(parent,*site,freq,utc,hz,prior,std::max(1u,radius));
                    if(fit)task=std::move(fit);
                } else e.recovery.seed(parent,*site,freq,utc,hz);
            };
            if(packet) {
                for(const auto& [utc,hz]:early)submit(utc,hz);
            } else if(auto start=e.track.onset())e.recovery.seed(parent,*site,freq,start->first,start->second);
            submit(time,rf);
        }
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
        if(!available||(!task&&!packet))return;
        auto samples=e.recovery.samples(Recovery::History::complete);
        std::vector<PacketHistory::Point> supplemented;
        if(packet&&radius<=5) {
            const auto recent=PacketHistory::recent(samples,time,gap);
            if(checked&&!PacketHistory::fresh_holdouts(samples,checked->verified,gap))return;
            supplemented=e.packets->training(samples,recent,time,gap);
        }
        if(!task&&supplemented.empty())return;
        job_key=visit.key;direct=primary;job_revision=revision;job_time=time;previous.reset();
        if(auto old=data.adjustments.find(m.norad);old!=data.adjustments.end())previous=old->second;
        const auto active=refined(m.norad,time);
        std::optional<Orbit> seed;
        if(!active)if(auto prior_orbit=prior(m.norad,time))seed=*prior_orbit;
        job=std::async(std::launch::async,[phase=std::move(task),start=active?*active:parent,seed,
            station=*site,freq,samples=std::move(samples),precise=radius<=5,packet,time,
            supplemented=std::move(supplemented)]() mutable {
            Result result;
            result.phase_test=bool(phase);
            const auto* initial=seed?&*seed:nullptr;
            if(phase) {
                result.phase=phase();
                const auto mode=packet&&time-start.epoch_utc()>=.5*catalog_span(start)?
                    fitting::PublicationCheck::packet:fitting::PublicationCheck::none;
                if(precise)result.updated=fitting::refresh_orbit(start,station,freq,samples,{},
                    initial,&result.curve,mode);
            }
            if(!result.updated&&!supplemented.empty())
                result.updated=fitting::refresh_packet_orbit(start,station,freq,supplemented,initial);
            return result;
        });
#endif
    }
    void choose(Predictions& data,std::span<const std::size_t> allowed,double utc,double minimum) {
        const auto visible=[&](const auto& p,int id) {
            return p&&p->elevation_deg+region_bounds(*p,radius).elevation_error_deg>=minimum&&
                   (id!=7530||sunlight_fraction(*p,utc)>0);
        };
        const auto visible_now=[&](std::size_t i) {
            if(i>=catalog().size())return false;
            const auto& m=catalog()[i];
            if(m.geostationary()||!parents.contains(m.norad))return false;
            if(selection!=SurveySources::all&&channels(m,selection).empty())return false;
            const auto [o,a]=search_model(data,m.norad,utc);
            if(visible(adjusted_position(o,utc,*site,a),m.norad))return true;
            if(!search_hints.contains(m.norad)&&!prior(m.norad,utc))return false;
            const auto [base,fit]=model(data,m.norad,utc);
            return visible(adjusted_position(base,utc,*site,fit),m.norad);
        };
        if(current&&utc>=current->start&&utc<current->until&&
           std::ranges::find(allowed,current->key.first)!=allowed.end()) {
            // Finish a bounded arc once real motion is present. An ordinary silent
            // blind visit yields immediately. Matrix preempts either one
            // outside the survey, regardless of the remaining dwell.
            if((current->productive||current->reserved)&&current->between_passes)return;
            if(current->between_passes?!std::ranges::any_of(allowed,[&](auto i) {
                return (i!=current->key.first||!current->trial.reference_utc)&&visible_now(i);
            }):
               visible_now(current->key.first))return;
        }
        if(current) {
            auto& e=sources.at(current->key);
            const auto id=catalog()[current->key.first].norad;
            if(current->productive&&!current->channel.relay()&&utc-e.heard<90.&&
               !refined(id,utc)&&model(data,id,utc).second==Adjustment{}) {
                if(auto shift=e.recovery.search_phase(parents.at(id),current->start))
                    search_hints[id]={*shift,0.,e.heard};
            }
            if(!current->between_passes)
                e.misses=current->productive?0:std::min(10u,e.misses+1);
            // Count only completed, silent predicted listening time.
            // Never turn suspension or a protected Matrix window into
            // credit for a blind visit.
            if(current->productive||current->between_passes||current->interrupted||utc>current->until+5.||
               utc<current->until||std::ranges::find(allowed,current->key.first)==allowed.end())
                silent_seconds=0.;
            else silent_seconds+=current->until-current->start;
            current.reset();
        }
        std::pair<int,double> highest{-1,-1.e12};
        for(const auto i:allowed) {
            if(i>=catalog().size())continue;
            const auto& m=catalog()[i];
            if(m.geostationary()||!parents.contains(m.norad))continue;
            const auto [orbit,fit]=search_model(data,m.norad,utc);
            const auto p=adjusted_position(orbit,utc,*site,fit);
            if(!p)continue;
            const double km=search_displacement_km(data,m.norad,utc);
            const auto [nominal,correction]=model(data,m.norad,utc);
            const bool alternate=fit!=correction||!orbit.same_propagator(nominal);
            const auto original=alternate?adjusted_position(nominal,utc,*site,correction):p;
            const bool predicted=visible(original,m.norad),hinted=visible(p,m.norad);
            // An independently stale orbit can be wrong even about eclipse
            // or visibility. Search the absolute band between plausible passes.
            const bool blind=!predicted&&!hinted;
            if(blind&&km<=8.)continue;
            for(const auto ch:channels(m,selection)) {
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
                const bool use_parent=alternate&&predicted&&(!hinted||e.visits%4==3);
                const auto& target=use_parent?original:p;
                // A previously active FM channel can be one of several
                // mutually exclusive modes on the same spacecraft. Cover
                // its lost Doppler envelope faster without starving the
                // other modes, even after a day without a usable arc.
                const bool returning=ch.source==Source::fm&&e.heard&&utc-e.heard<14*day;
                // With overlapping, stale, silent passes there may never
                // be a gap. Reserve one complete overdue blind dwell after
                // three silent minutes, only for a channel unvisited
                // for roughly half a LEO orbit. Matrix still preempts it.
                const bool overdue=blind&&silent_seconds>=180.&&
                    utc-std::max(e.visit,e.blind_visit)>=45.*60.;
                const std::pair score{overdue?2:blind?0:1,(blind?0.:std::min(40.,target->elevation_deg))+
                    elapsed/(returning?1.:3.)+urgency+value-std::min(40u,e.misses*10)+
                    (e.heard&&utc-e.heard<day?(ch.source==Source::fm?65.:18.):0.)};
                if(score<=highest)continue;
                highest=score;
                // Leave room for a complete FT8 slot after a retune. A
                // confirmed arc can extend, but silence yields promptly.
                // Allow a pulsed reference a full first cycle after tuning
                // and another four for a falling arc with one missed burst.
                const bool sweep=blind||(e.misses>=2&&km>8.);
                const double dwell=ch.source==Source::carrier?38.:ch.source==Source::fm?(sweep?16.:45.):
                                   ch.relay()?33.:24.;
                current=Visit{key,ch,utc,utc+dwell,0.,blind,false,blind};
                current->nominal=use_parent;
                current->reserved=overdue;
            }
        }
        if(!current){silent_seconds=0.;return;}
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
        const auto [orbit,fit]=v.nominal?model(data,m.norad,utc):search_model(data,m.norad,utc);
        const double km=search_displacement_km(data,m.norad,utc);
        // A provisional packet may be followed by a long silence. Give
        // its normal Doppler track another visit before stepping away by
        // a whole search tile. No change to dwell time or survey priority.
        const bool follow_packet=e.packets&&!v.blind&&!e.packets->arc.shift&&
            !e.packets->pending.empty()&&e.packets->pending.size()<3&&
            utc-e.packets->pending.front().utc<=BeaconTrack::packet_window;
        // A stale or silent reference still receives regular nominal visits.
        // Every third unsuccessful visit widens the predicted search. For
        // badly aged elements also take entire fixed-frequency blind arcs.
        const bool lost=km>100.||(v.channel.source==Source::fm&&km>8.);
        if(!follow_packet&&!v.nominal&&lost&&e.misses>=2&&e.visits%3==0)v.blind=true;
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
        if(v.blind) {
            const auto low=-hz*30.e-6+beacon_search_low_hz(m.norad,hz);
            const auto high=hz*30.e-6+beacon_search_radius_hz;
            v.offset=.5*(high+low)+tile(.5*(high-low),e.blind_tiles++,
                v.channel.source==Source::cw?700.:1350.);
        }
        else if(!follow_packet&&!v.nominal&&e.misses>=1&&e.visits%2==0&&
                !(search_hints.contains(m.norad)&&search_hints.at(m.norad)==fit)) {
            const auto u=orbit_error(orbit,*site,utc,hz);
            const double half=std::min(hz*30.e-6,std::max(1400.,u?u->hz:hz*30.e-6));
            v.offset=tile(half,1+e.wide++,1400.);
        }
        if(!v.channel.relay()&&!v.blind&&e.visits%4!=0) {
            // Revisit nominal independently. The intercept affects only
            // acquisition, never the absolute RF samples given to the fit.
            if(auto learned=e.track.stable_bias(utc);learned&&!(e.packets&&e.packets->arc.shift))v.offset+=*learned;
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
        auto [orbit,fit]=v.nominal?model(data,m.norad,now):search_model(data,m.norad,now);
        if(v.trial.reference_utc) {
            orbit=parents.at(m.norad);fit=v.trial;
        }
        const auto p=adjusted_position(orbit,now,*site,fit);
        if(!p)return {};
        const auto ref=v.channel.reference;
        const double q=1-p->range_rate_km_s/light;
        double slope=0,dial=ref+v.offset-1550.,cw=0;
        const auto source=v.channel.source;
        if(v.held_rf) {
            dial=v.held_rf-1550.;
        } else if(!v.blind||v.trial.reference_utc) {
            const auto before=adjusted_position(orbit,now-.5,*site,fit);
            const auto after=adjusted_position(orbit,now+.5,*site,fit);
            if(!before||!after)return {};
            slope=ref*(before->range_rate_km_s-after->range_rate_km_s)/light;
            const double guard=ref*rx_region_bounds(*p,radius).rate_error_km_s/light;
            const auto held=v.channel.relay()?ft_receive_center(orbit,*site,now,ref,guard,fit):
                                             beacon_receive_center(orbit,*site,now,ref,guard,fit);
            dial=held.value_or(ref*q)+(v.trial.reference_utc?v.trial_offset():v.offset)-1550.;
            if(source==Source::cw)cw=ref*q+v.offset;
        }
        const auto probe=source==Source::telemetry?CenterProbe::bpsk:
                         source==Source::fm?CenterProbe::fm:CenterProbe::off;
        RigPlan plan{std::round(dial),0,false,true};
        plan.wide_rx=true;
        std::ostringstream s;
        s<<"Maintain predictions · "<<m.name<<" · "<<label(source)
         <<(v.held_rf||v.trial.reference_utc?" · following measured RF":v.blind?" · blind search":v.offset!=0?" · offset search":" · tracking")
         <<"\nUSB-D RX "<<std::llround(dial)<<" Hz · receive only";
        if(v.channel.relay()) {
            const auto it=relays.find(i);
            s<<" · "<<(it==relays.end()?0:it->second.passes())<<" FT passes";
        } else s<<" · "<<e.recovery.ready_passes()<<" usable arcs";
        if(e.heard)s<<" · last signal "<<static_cast<long long>(now-e.heard)<<" s ago";
        s<<"\n";
        if(v.trial.reference_utc||(search_hints.contains(m.norad)&&search_hints.at(m.norad)==fit))
            s<<"Unverified search only";
        else if(refined(m.norad,now))s<<"Checked RX orbit · "<<static_cast<long long>(now-local.at(m.norad).verified)<<" s since validation";
        else if(auto it=temporary.find(m.norad);orbit.receive_only()&&it!=temporary.end())
            s<<"Short-term RX fit · "<<int((it->second.fit.expires-now)/60.)<<" min left";
        else if(!orbit.published())s<<"Unverified search only";
        else if(fit!=Adjustment{})s<<(receive_fit(m.norad,now)==fit?"RX only":"Direct beacon")
            <<" · "<<static_cast<long long>(now-fit.reference_utc)<<" s since validation";
        else s<<"Published orbit · gathering independent passes";
        message=s.str();
        return PassiveWindow{i,plan,*p,slope,cw,probe,source,ref,v.blind};
    }
};

PassiveSurvey::PassiveSurvey():impl_(std::make_unique<Impl>()){}
PassiveSurvey::~PassiveSurvey()=default;
void PassiveSurvey::exchange(std::shared_ptr<ObservationExchange> models) {
    impl_->exchange=std::move(models);
}
void PassiveSurvey::sources(SurveySources selection) {
    auto& d=*impl_;
    if(d.selection==selection)return;
    d.selection=selection;
    d.silent_seconds=0.;
    if(d.current&&selection!=SurveySources::all&&
       d.current->channel.relay()!=(selection==SurveySources::traffic)) {
        // Discard queued detections with their old tuning context. A policy
        // change should never count as an unproductive completed dwell.
        d.current.reset();
        d.incoming.clear();
        d.message.clear();
    }
}
void PassiveSurvey::phase_result(const Predictions& data,int id,std::optional<Adjustment> result) {
    impl_->phase_result(data,id,result);
}
void PassiveSurvey::persisted_phases(const Predictions& baseline) {
    if(impl_->exchange)for(const auto& [id,fit]:baseline.adjustments)
        impl_->exchange->persisted_phase(baseline,id,fit.reference_utc);
}
const std::map<int,Adjustment>& PassiveSurvey::phases(const Predictions& data) const {
    return impl_->phases(data);
}
void PassiveSurvey::reset(){impl_->clear();}
bool PassiveSurvey::ambiguous(const Predictions& data,const Orbits& parents,Site site,
                              int id,double hz,double utc,double rf) const {
    return impl_->ambiguous(data,parents,site,id,hz,utc,rf);
}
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
    if(!std::isfinite(utc)||utc<=0||utc>=253402300800.||
       std::abs(clock_seconds)>audio::max_capture_correction_ms*.001+.000001||!std::isfinite(minimum)||
       minimum< -5||minimum>90||!receiver||receiver!=data.receiver_tag||
       (data.site&&*data.site!=site)||!std::isfinite(site.latitude_deg)||std::abs(site.latitude_deg)>90||
       !std::isfinite(site.longitude_deg)||std::abs(site.longitude_deg)>180||!std::isfinite(site.altitude_m)) {
        reset();d.message="Maintain predictions · waiting for a verified receiver and station";return {};
    }
    // A newly acquired phase or an OS step replacing it can move one
    // timescale backwards. Only a rollback on both invalidates the survey.
    if(utc<d.last-2.&&host<d.last_host-2.)reset();
    d.bind_parents(orbits,site,data.radius_miles,receiver);
    d.clock_transition(data,host,utc);
    if(d.current&&host-d.last_host>5.)d.current->interrupted=true;
    d.last_host=host;
    d.last=utc;
    d.collect(data,false);
    if(std::erase_if(d.temporary,[&](const auto& entry){return utc>entry.second.fit.expires;}))
        d.receive_change=true;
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
const BeaconTrack* PassiveSurvey::receive_beacon(const Predictions& data,std::size_t index,
        const Orbit& parent,double utc) const {
    const auto modes=catalog();
    if(index>=modes.size()||modes[index].norad!=parent.norad()||!impl_->receiver||
       impl_->receiver!=data.receiver_tag||impl_->site!=data.site||impl_->radius!=data.radius_miles||
       !std::isfinite(utc))return nullptr;
    const auto entry=impl_->sources.find({index,modes[index].beacon_hz});
    if(entry==impl_->sources.end()||!entry->second.reference_model)return nullptr;
    const auto& measured=*entry->second.reference_model;
    const auto [orbit,fit]=reception(data,parent,utc);
    if(!measured.first.same_propagator(orbit)||measured.second!=fit)return nullptr;
    return &entry->second.track;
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
        numeric.emplace(id,fit);
    if(numeric.empty())return {};
    const auto path=impl_->store.save(root,data,numeric,utc);
    for(const auto& [id,fit]:numeric) {
        impl_->saved[id]=fit.verified;
        if(impl_->exchange)impl_->exchange->persisted(data,id,fit.verified);
    }
    return path;
}

bool PassiveSurvey::schedule(const std::filesystem::path& root,const Predictions& data,
        const Orbits& parents,Orbits& operational,double utc,bool automatic_save,bool force) {
    auto& d=*impl_;
    const bool bound=observed_scope(data)&&std::isfinite(utc)&&utc>0;
    if(bound)d.bind_parents(parents,*data.site,data.radius_miles,data.receiver_tag);
    else if(d.site&&(d.site!=data.site||d.receiver!=data.receiver_tag||d.radius!=data.radius_miles))
        d.clear();
    bool phase_change=false;
    if(bound&&d.exchange) {
        auto view=data.adjustments;
        d.exchange->overlay_phases(data,utc,view);
        phase_change=view!=d.phases(data);
        d.shared_phases=std::move(view);
        d.shared_view=true;
    } else d.shared_view=false;
    // A fit is never a new parent. Keep the catalog, local calibration
    // evidence and scoped numerical model independent across refreshes.
    if(bound&&(!root.empty()||d.exchange)) {
        if(automatic_save&&!root.empty())for(const auto& [id,verified]:d.rejected)if(observed_seed_current(id,verified,utc)&&d.saved[id]&&d.saved[id]<=verified) {
            d.store.reject(root,data,id,verified,utc);
            d.saved.erase(id);
        }
        std::map<int,ObservedOrbit> models,hints;
        if(!root.empty()) {
            models=d.store.read(root,data,utc,force);
            hints=d.store.seeds();
            if(d.exchange) {
                d.exchange->superseded(data,hints);
                for(const auto& [id,verified]:d.store.rejected())d.exchange->reject(data,id,verified,false);
            }
            for(const auto& [id,fit]:models)d.saved[id]=fit.verified;
        }
        if(d.exchange)d.exchange->overlay(data,utc,models,hints);
        const auto refused=[&](const auto& entry) {
            const auto& [id,fit]=entry;
            const auto& disk=d.store.rejected();
            return !parents.contains(id)||(d.rejected.contains(id)&&fit.verified<=d.rejected.at(id))||
                (d.retired.contains(id)&&fit.verified<=d.retired.at(id))||
                (!root.empty()&&disk.contains(id)&&fit.verified<=disk.at(id));
        };
        std::erase_if(models,refused);
        std::erase_if(hints,refused);
        // Retain unsaved locally trained results in standalone surveys.
        // In an application all such results must still exist in the
        // exchange. An expired, removed or rejected model cannot linger
        // in an importing panel after its producer changes modes.
        std::erase_if(d.local,[&](const auto& entry) {
            const auto& [id,fit]=entry;
            if(!d.exchange&&!fit.imported&&d.saved[id]!=fit.verified&&!refused(entry))return false;
            return !models.contains(id)||models.at(id).verified<fit.verified;
        });
        d.seeds.clear();
        for(const auto& [id,model]:hints)
            d.seeds.emplace(id,std::pair{model.orbit,model.verified});
        if(!d.exchange)for(const auto& [id,fit]:d.local)
            if(observed_seed_current(id,fit.verified,utc)&&
               (!d.seeds.contains(id)||d.seeds.at(id).second<fit.verified))
                d.seeds.insert_or_assign(id,std::pair{fit.orbit,fit.verified});
        for(const auto& [id,model]:models) {
            if(const auto old=d.local.find(id);old!=d.local.end()) {
                const auto& fit=old->second;
                if(fit.verified>model.verified||
                   (fit.verified==model.verified&&fit.orbit.gp()==model.orbit.gp()&&
                    fit.reference_hz==model.reference_hz&&fit.bias_hz==model.bias_hz&&
                    fit.tested_span_seconds==model.tested_span_seconds&&fit.tested_error_hz==model.tested_error_hz))continue;
            }
            for(std::size_t i=0;i<catalog().size();++i)if(catalog()[i].norad==id) {
                if(!std::ranges::any_of(channels(catalog()[i]),[&](Channel c){
                    return !c.relay()&&c.reference==model.reference_hz;
                }))continue;
                LocalOrbit fit{model,{i,model.reference_hz},{},true};
                d.temporary.erase(id);
                if(auto it=d.search_hints.find(id);it!=d.search_hints.end()&&it->second.reference_utc<=model.verified)
                    d.search_hints.erase(it);
                d.local.insert_or_assign(id,fit);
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
            to_save.emplace(id,fit);
        }
    }
    if(!to_save.empty()) {
        d.store.save(root,data,to_save,utc);
        for(const auto& [id,fit]:to_save) {
            d.saved[id]=fit.verified;
            if(d.exchange)d.exchange->persisted(data,id,fit.verified);
        }
    }
    return changed||phase_change;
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
