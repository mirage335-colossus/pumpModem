#include "run.hpp"
#include "beacon.hpp"
#include "discovery.hpp"
#include "discovery_fit.hpp"
#include "discovery_sim.hpp"
#include "outlook.hpp"
#include "recurrence.hpp"
#include "relay.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/virtual_radio/device.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <iomanip>
#include <sstream>

namespace datapump::gui::recovery_ui {
namespace {
using namespace std::chrono;
std::string_view name(unsigned i) {
    if(i==discovery_target)return "Uncatalogued RX";
    return satellite::catalog()[i].name;
}
double elapsed(const matrix_ui::SatelliteHardware& h) {
    return duration<double>((h.elapsed_clock?h.elapsed_clock():steady_clock::now()).time_since_epoch()).count();
}
std::string_view kind(VisitKind k) {
    switch(k) {
    case VisitKind::nominal:return "FT window";
    case VisitKind::predicted:return "orbit prediction";
    case VisitKind::follow:return "RF track";
    case VisitKind::sweep:return "blind sweep";
    }
    return {};
}
std::string stamp(double t) {
    const auto s=static_cast<long long>(std::floor(t))%86400;
    std::ostringstream out;
    out<<std::setfill('0')<<std::setw(2)<<s/3600<<':'<<std::setw(2)<<s/60%60<<':'<<std::setw(2)<<s%60;
    return out.str();
}
std::string evidence(const legacy::Ft4Evidence& e,unsigned id,bool reversed=false) {
    std::ostringstream out;
    out<<stamp(e.utc)<<"  "<<name(id)<<(e.ft8?"  FT8  ":"  FT4  ")<<std::fixed<<std::setprecision(0)<<e.rf_hz
       <<" Hz  "<<std::setprecision(1)<<e.drift_hz_s<<" Hz/s  "<<e.symbols<<'/'<<e.data_symbols()<<" × "<<e.observations;
    if(reversed)out<<"  reversed tones";
    if(!e.path_consistent)out<<"  content only · separate RF paths possible";
    if(e.message.empty())out<<"  fragment?";
    else {
        out<<(e.observations>1?"  joined  ":"  decoded  ");
        for(unsigned char c:e.message.substr(0,40))out<<char(c>=32&&c<=126?c:'?');
    }
    return out.str();
}
}

double wall_utc(const matrix_ui::SatelliteHardware& h) {
    return h.satellite_clock?h.satellite_clock():virtual_radio::utc_now();
}
std::optional<satellite::Position> Sky::at(unsigned target,double t) const {
    const int id=satellite::catalog()[target].norad;
    const auto orbit=orbits.find(id);
    if(orbit==orbits.end())return {};
    auto it=adjustments.find(id);
    return satellite::adjusted_position(orbit->second,t,site,
        it!=adjustments.end()&&it->second.current(t)?it->second:satellite::Adjustment{});
}
Report::Report(const Settings& s) {
    if(s.discovery_center_hz!=0.) {
        if(auto w=discovery_window(s.discovery_center_hz,s.discovery_width_hz,s.bands))
            rows.push_back({discovery_target,*w,{0,w->tiles,0},std::vector<unsigned char>(w->tiles),{}});
        return;
    }
    for(auto id:s.targets) {
        const auto w=window(id,s.bands,s.speed);
        rows.push_back({id,w,{0,w.tiles,0},std::vector<unsigned char>(w.tiles),{}});
    }
}

std::string Report::survey() const {
    if(rows.empty())return "Select a relay on Overview to see its receive search range.";
    std::ostringstream o;
    o<<"Rows from top to bottom · tone 0, low → high · each sweep visits every tile once\n";
    for(const auto& r:rows) {
        o<<name(r.target)<<"   "<<std::fixed<<std::setprecision(0)<<r.window.low_hz<<" – "<<r.window.high_hz
         <<" Hz   "<<r.coverage.visited<<'/'<<r.coverage.total<<" tiles + "<<r.coverage.cycles
         <<" sweeps   "<<r.visits<<" visits · "<<r.decodes<<" decoded · "<<r.partials<<" candidates\n";
        if(auto p=r.forecast)
            o<<"  Next RX "<<p->tone0_hz<<" ±"<<p->error_hz<<" Hz   "<<std::setprecision(1)<<p->drift_hz_s
             <<" Hz/s   "<<p->bursts<<" bursts · "<<p->validations<<" later checks passed\n";
    }
    o<<"Tracks predict short-term receive frequency only. A visited tile can still miss a burst.";
    return o.str();
}

// One strip per selected relay. Endpoints match the survey table. Keep
// only one byte per tile and a bounded immutable snapshot for repaints.
BitmapSource plot(std::vector<SweepRow> rows) {
    return BitmapSource([rows=std::move(rows)](const BitmapRequest& r,const BitmapSink& sink,bool color) {
        if(!r.width||!r.height||!r.damage.width||!r.damage.height)return;
        const bool rgb=color&&r.supports_rgb24&&!r.monochrome;
        const unsigned stride=rgb?3:1;
        if(r.damage.x>=r.width||r.damage.y>=r.height)return;
        const unsigned last=r.damage.x+std::min(r.width-r.damage.x,r.damage.width);
        const unsigned end=r.damage.y+std::min(r.height-r.damage.y,r.damage.height);
        std::array<unsigned char,3072> pixels;
        for(unsigned y=r.damage.y;y<end;++y) {
            const auto section=std::uint64_t(y)*rows.size();
            const auto* row=rows.empty()?nullptr:&rows[section/r.height];
            for(unsigned x=r.damage.x;x<last;) {
                const auto n=std::min(last-x,1024u);
                for(unsigned j=0;j<n;++j) {
                    unsigned value=0;
                    if(row&&section%r.height>=rows.size()*2) {
                        const auto frac=(x+j+.5)/r.width;
                        const double span=row->window.high_hz-row->window.low_hz;
                        const auto index=static_cast<std::size_t>(frac*row->tiles.size());
                        value=1+row->tiles[index];
                        if(std::abs(row->window.low_hz+frac*span-row->dial-1500.)<=std::max(800.,span/r.width))
                            value=5;
                    }
                    static constexpr unsigned char palette[][4]={{8,16,22,0},{31,50,67,44},{44,121,167,96},
                        {227,157,65,162},{76,222,161,214},{245,248,255,255}};
                    for(unsigned c=0;c<stride;++c)pixels[j*stride+c]=palette[value][rgb?c:3];
                }
                sink(x,y,{n,1,n*stride,rgb?PixelFormat::rgb24:PixelFormat::gray8,pixels.data()});
                x+=n;
            }
        }
    });
}

bool Maintenance::matches(const Settings& s,std::uint64_t tag,double now) const {
    if(s.live!=live||site!=s.sky.site||radius!=s.seed.radius_miles||utc<=0||!std::isfinite(utc))return false;
    if(live)return tag&&tag==receiver&&now>=utc&&now-utc<=arc_history_seconds;
    return no_orbit(s.scenario)&&scenario==s.scenario&&watts==s.watts&&
           power.watts==s.power.watts&&power.scale==s.power.scale&&antenna==s.antenna;
}
void Maintenance::resume(const Settings& s,std::uint64_t tag,double now,std::map<int,Acquisition>& active) const {
    if(!s.maintain||!matches(s,tag,now))return;
    for(auto& [norad,track]:active) {
        const auto old=tracks.find(norad);
        if(old==tracks.end())continue;
        track=old->second;
        track.resume();
    }
}
void Maintenance::remember(const Settings& s,std::uint64_t tag,double now,std::map<int,Acquisition>& active) {
    if(active.empty()||!std::isfinite(now)||(s.live&&!tag))return;
    if(!matches(s,tag,now)||(!s.live&&!s.maintain))tracks.clear();
    live=s.live;receiver=tag;site=s.sky.site;radius=s.seed.radius_miles;
    utc=now;scenario=s.scenario;watts=s.watts;power=s.power;antenna=s.antenna;
    for(auto& [id,track]:active)tracks.insert_or_assign(id,std::move(track));
}

namespace {
// A probe uses only the operator's transmit interval, fixed power, callsign,
// grid, independent random generator and shared airtime clock. A received
// frame can never select an uplink or trigger a reply.
void discover(const Settings& s,const matrix_ui::SatelliteHardware& h,Budget& station,
              std::stop_token stop,const std::function<void(const Report&)>& publish) {
    Report report(s);
    if(report.rows.empty())throw std::invalid_argument("Invalid discovery receive interval");
    auto& row=report.rows.front();
    const auto w=row.window;
    Discovery paths(w);
    DiscoveryFit fit(s.sky.site,w,s.live?std::span<const DiscoveryOrbit>(s.saved_discoveries):
                                    std::span<const DiscoveryOrbit>{});
    Budget simulated;
    auto& budget=s.live?station:simulated;
    std::optional<DiscoveryProbes> probes;
    if(s.discovery_tx) {
        if(s.discovery_tx->bands!=s.bands||!(s.duty>=.1&&s.duty<=5.)||
           !s.cq.starts_with("CQ ")||s.cq.size()>35||(s.live&&s.power.automatic())||!(s.watts>0&&s.watts<=1500)||
           legacy::transmit_samples({.mode=legacy::Mode::ft4},s.cq)!=legacy::ftx_waveform_samples(legacy::Mode::ft4))
            throw std::invalid_argument("Invalid operator FT4 discovery plan");
        probes.emplace(*s.discovery_tx,s.live?std::random_device{}():71u);
    }
    legacy::Ft4Recovery receiver,mirror;
    Radio radio(h);
    std::optional<DiscoverySim> simulation;
    if(!s.live)simulation.emplace(s.sky.site,s.discovery_center_hz);
    double t=simulation?simulation->start_utc():wall_utc(h);
    const double epoch=s.live?t-elapsed(h):0;
    double previous_end=0;
    auto* const session=s.live?s.discovery_session:nullptr;
    std::deque<std::string> log;
    unsigned step=0;
    try {
        while(!stop.stop_requested()) {
            if(s.live) {
                t=wall_utc(h);
                if(std::abs(t-elapsed(h)-epoch)>.5)
                    throw std::runtime_error("Station clock changed · restart with a stable time reference");
            }
            const auto upcoming=simulation?simulation->next_visit(t):std::optional<double>{t};
            const bool gap=upcoming&&*upcoming>t+1200.;
            // Close the preceding arc using its own timestamps before
            // consuming any measurements from the next recording.
            if(simulation&&(gap||!upcoming))t+=1201.;
            fit.advance(t,stop);
            if(stop.stop_requested())break;
            if(session&&row.visits)session->fit=fit;
            report.discoveries=fit.predictions();
            report.recovered.clear();
            for(const auto& f:report.discoveries)report.recovered.emplace(f.id,f.orbit);
            report.progress=fit.summary()+paths.summary(t+7.5);
            // One mode can recover before the other. Continue the bounded
            // replay until both have an independent check or audio runs out.
            unsigned checked_modes=0;
            for(const auto& p:report.discoveries)if(p.checks)checked_modes|=p.ft8?2u:1u;
            if(simulation&&(!upcoming||checked_modes==3)) {
                report.simulated_utc=t;
                report.status=checked_modes?"Simulation complete · later pass checked · see Predictions":
                                            "Simulation complete · no checked orbit · see Evidence";
                report.status+="\n"+std::to_string(report.probes_sent)+" simulated probes · no radio I/O";
                publish(report);break;
            }
            t=*upcoming;
            if(gap) {receiver.reset();mirror.reset();paths.discontinuity();}
            auto clock=[&]{return s.live?elapsed(h):t;};
            if(probes&&row.visits&&budget.remaining(clock())<=0.) {
                const double rf=probes->take();
                const double probe_watts=s.live?
                    satellite::ic7100_drive_watts(rf-1500.,s.watts):s.watts;
                if(!(probe_watts>0))throw std::runtime_error("Selected TX power is below the IC-7100 setting floor.");
                std::ostringstream line;
                line<<stamp(t)<<(s.live?" UTC":" sim UTC")<<" · FT4 probe · "<<s.cq<<" · "
                    <<std::fixed<<std::setprecision(0)<<rf<<" Hz · "<<std::setprecision(1)<<probe_watts<<" W";
                report.status=line.str()+"\nStop to disarm";
                publish(report);
                if(stop.stop_requested())break;
                if(s.live) {
                    auto charge=[&]{budget.charge(clock(),radio.last_keyed_seconds(),s.duty);};
                    try {radio.transmit_discovery(*s.discovery_tx,rf,probe_watts,s.cq,stop);}
                    catch(...) {charge();throw;}
                    charge();t=wall_utc(h);
                } else {
                    const double duration=legacy::ftx_waveform_samples(legacy::Mode::ft4)/double(legacy::sample_rate);
                    t=std::ceil(t/7.5)*7.5+.452+duration;
                    budget.charge(t,duration,s.duty);
                    t=std::ceil(t/15.)*15.; // no simultaneous reception or self-echo
                }
                ++report.probes_sent;
                log.push_front(line.str()+" · delivery unknown");
                if(log.size()>128)log.pop_back();
                if(stop.stop_requested())break;
            }
            // One optional follow-up between blind tiles. A single strong
            // signal never monopolizes the radio or advances the sweep.
            const auto index=(w.tiles/2+step)%w.tiles;
            const auto middle=w.low_hz+(index+.5)*(w.high_hz-w.low_hz)/w.tiles;
            row.forecast=row.visits%2?paths.follow(t+7.5):std::nullopt;
            // Independent sweeps provide half of all receiver visits.
            const auto aim=row.visits%2&&(!row.forecast||row.visits%4==1)?fit.receive_hz(t+7.5):std::nullopt;
            if(aim)row.forecast=Forecast{*aim,0.,100.,0,0};
            row.dial=std::round(row.forecast?row.forecast->tone0_hz:middle)-1500.;
            const auto source=s.live?"IC-7100 USB":"Simulation";
            report.status=std::string(source)+" · FT4/FT8 discovery · "+
                (probes?std::to_string(report.probes_sent)+" probes · Stop disarms":"RX only")+"\n"+
                stamp(t)+(s.live?" UTC":" sim UTC")+" · USB "+std::to_string(std::llround(row.dial))+
                " Hz · "+(aim?"orbit forecast":row.forecast?"following RF motion":"sweeping")+"\n"+
                std::to_string(row.decodes)+" decoded · "+std::to_string(paths.candidates())+" moving tracks checked";
            report.simulated_utc=s.live?0.:t;
            publish(report);
            if(stop.stop_requested())break;
            auto audio=simulation?Recording{t,row.dial,simulation->visit(t,row.dial)}:
                                  radio.capture(discovery_target,row.dial,stop);
            if(stop.stop_requested())break;
            if(previous_end&&(audio.start_utc<previous_end-1||audio.start_utc>previous_end+120)) {
                receiver.reset();mirror.reset();paths.discontinuity();
            }
            if(session&&!row.visits&&session->matches(s.sky.site,w,radio.receiver_tag(),audio.start_utc)) {
                fit=*session->fit;
                fit.advance(audio.start_utc,stop);
            }
            previous_end=audio.start_utc+15.;
            t=previous_end;
            ++row.visits;
            if(!row.forecast) {
                if(++step==w.tiles) {step=0;++row.coverage.cycles;}
                row.coverage.visited=step;
            }
            const auto tile=static_cast<unsigned>(std::clamp((row.dial+1500.-w.low_hz)/
                (w.high_hz-w.low_hz)*w.tiles,0.,double(w.tiles-1)));
            auto& value=row.tiles[tile];
            if(!value)value=1;
            auto analyze=[&](bool reversed) {
                // Alternating the sign of real PCM maps f to Fs/2 - f.
                // Reflect absolute RF around a fixed origin so the second
                // decoder's history remains consistent across dial changes.
                constexpr double origin=1.1e10;
                double dial=audio.usb_dial_hz;
                if(reversed) {
                    for(std::size_t n=1;n<audio.pcm.size();n+=2)audio.pcm[n]=-audio.pcm[n];
                    dial=origin-dial-legacy::sample_rate/2.;
                }
                auto hits=(reversed?mirror:receiver).analyze(audio.pcm,audio.start_utc,dial,discovery_target,true);
                if(reversed)for(auto& e:hits) {
                    e.rf_hz=origin-e.rf_hz;
                    e.drift_hz_s=-e.drift_hz_s;
                    if(e.observations>1) {
                        e.first_rf_hz=origin-e.first_rf_hz;
                        e.first_drift_hz_s=-e.first_drift_hz_s;
                    }
                }
                std::erase_if(hits,[&](const auto& hit){return !(hit.rf_hz>=w.low_hz&&hit.rf_hz<=w.high_hz);});
                paths.observe(hits,reversed);
                fit.observe(hits,reversed);
                for(const auto& e:hits) {
                    if(e.message.empty()){++row.partials;value=std::max<unsigned>(value,2);}
                    else {++row.decodes;value=3;}
                    log.push_front(evidence(e,discovery_target,reversed));
                    if(log.size()>128)log.pop_back();
                }
            };
            analyze(false);
            if(!stop.stop_requested())analyze(true);
            if(session)*session={s.sky.site,w,radio.receiver_tag(),previous_end,fit};
            report.events.clear();
            for(const auto& line:log)report.events+=line+'\n';
        }
    } catch(...) {
        radio.stop();
        if(!stop.stop_requested())throw;
        return;
    }
    radio.stop();
}
}

void run(const Settings& s,const matrix_ui::SatelliteHardware& h,Budget& station,
         std::stop_token token,const std::function<void(const Report&)>& publish) {
    if(s.discovery_center_hz!=0.)return discover(s,h,station,token,publish);
    Report report(s);
    Radio radio(h);
    Budget simulated;
    Budget& budget=s.live?station:simulated;
    double scene=1798070400.;
    auto now=[&] {return s.live?wall_utc(h):scene;};
    auto monotonic=[&] {return s.live?elapsed(h):scene;};
    const auto random_seed=[&](unsigned fixed) {return s.live?std::random_device{}():fixed;};
    Search search(s.targets,s.bands,s.speed,random_seed(27));
    Probes probes(s.targets,s.bands,random_seed(11));
    legacy::Ft4Recovery receiver;
    Tracker tracker;
    std::deque<std::string> history;
    unsigned visits=0,frames=0,joined=0,candidates=0,sent=0;
    std::map<unsigned,unsigned> forecast_sweeps;
    auto log=[&](std::string line) {
        history.push_front(std::move(line));
        if(history.size()>128)history.pop_back();
        report.events.clear();
        for(const auto& item:history)report.events+=item+'\n';
    };
    const std::string source=s.live?"IC-7100":"Simulation";
    std::string last;
    double previous_end=0;
    Sky sky=s.sky;
    // A saved tag is not a device check. Restore matching phase corrections
    // only after the first capture identifies this receiver below.
    if(s.live)sky.adjustments.clear();
    const bool cold=!s.live&&no_orbit(s.scenario);
    std::map<unsigned,ColdChannel> channels;
    std::map<int,Acquisition> blind;
    const bool solar=cold&&solar_scenario(s.scenario);
    const bool probing=!solar&&!s.cq.empty();
    struct Validation {
        legacy::Ft4Recovery decoder;
        const ColdTrack* owner=nullptr;
        std::optional<satellite::Orbit> frozen;
    };
    std::map<unsigned,Validation> validation;
    if(cold) {
        // Withhold every prior even for callers outside the GUI. Only
        // the channel generator can read its private propagation model.
        sky.orbits.clear();sky.adjustments.clear();
        for(const auto id:s.targets)
            channels.try_emplace(id,id,sky.site,s.scenario,s.antenna,s.watts,1);
    }
    for(const auto id:s.targets) {
        const auto& m=satellite::catalog()[id];
        const auto parent=sky.orbits.find(m.norad);
        if(cold||(s.live&&!m.geostationary()&&(parent==sky.orbits.end()||
           std::abs(parent->second.epoch_utc()-now())>14*86400.)))
            blind.try_emplace(m.norad,id,sky.site,s.maintain);
    }
    if(cold&&s.maintain&&s.maintenance&&s.maintenance->matches(s,0,scene)) {
        scene=s.maintenance->utc;
        s.maintenance->resume(s,0,scene,blind);
    }
    std::uint64_t receiver_tag=0;
    auto remember=[&] {
        if(s.maintenance)s.maintenance->remember(s,receiver_tag,now(),blind);
    };
    Recurrence repeat;
    std::optional<Beacon> beacon;
    std::optional<Relay> relay;
    satellite::Predictions seed=s.live?s.seed:satellite::Predictions{};
    std::vector<unsigned> ordinary(satellite::catalog().size());
    std::optional<unsigned> extra;
    unsigned remaining=0;
    double last_dial=0;
    const double epoch=now()-monotonic();
    auto check_clock=[&] {
        if(s.live&&std::abs(now()-monotonic()-epoch)>.5)
            throw std::runtime_error("Station clock changed · restart with a stable time reference");
    };
    auto progress=[&](double utc) {
        std::ostringstream info;
        for(auto target:s.targets) {
            info<<name(target)<<" · "<<repeat.summary(target,utc)<<'\n';
            if(auto f=blind.find(satellite::catalog()[target].norad);f!=blind.end())info<<"  "<<f->second.summary(target,utc)<<'\n';
            if(beacon)info<<"  "<<beacon->summary(target,utc)<<"\n  "
                          <<relay->summary(target,utc)<<'\n';
        }
        report.progress=info.str();
    };
    try {
        while(!token.stop_requested()) {
            check_clock();
            // The probe schedule depends only on elapsed keying time, the
            // operator's frozen plan and its own RNG. No ACK, echo or reply.
            if(visits&&probing&&budget.remaining(monotonic())<=0.) {
                const auto p=probes.take();
                if(!p)throw std::runtime_error("No probe-capable targets");
                double probe_watts=s.watts;
                if(s.live) {
                    const auto& mode=satellite::catalog()[p->target];
                    double requested=s.power.watts;
                    if(s.power.automatic()) {
                        const auto position=sky.at(p->target,now()+7.5);
                        if(!position)
                            throw std::runtime_error("Auto needs a current satellite position. Select an explicit TX power or wait for a valid prediction.");
                        requested=satellite::power_watts(s.power,mode.uplink_hz,position->elevation_deg,
                                                         satellite::PowerRamp::legacy);
                        if(!(requested>0))
                            throw std::runtime_error("Auto TX power is unavailable at the current elevation. Select an explicit TX power.");
                    }
                    const double dial=std::round(p->tone0_hz)+(mode.inverting?1500.:-1500.);
                    probe_watts=satellite::ic7100_planned_watts(dial,requested,s.power);
                    if(!(probe_watts>0))throw std::runtime_error("Selected TX power is below the IC-7100 setting floor.");
                }
                std::ostringstream line;
                line<<source<<" · single CQ · "<<name(p->target)<<" · "<<std::fixed<<std::setprecision(0)
                    <<p->tone0_hz<<" Hz · "<<std::setprecision(1)<<probe_watts<<" W";
                report.status=line.str()+"\n"+s.cq+" · stop to disarm";
                publish(report);
                if(token.stop_requested())break;
                if(s.live) {
                    auto charge=[&]{budget.charge(monotonic(),radio.last_keyed_seconds(),s.duty);};
                    try {radio.transmit(p->target,p->tone0_hz,probe_watts,s.cq,token,s.power.automatic());}
                    catch(...) {charge();throw;}
                    charge();
                } else {
                    const auto duration=legacy::ftx_baseband(legacy::Mode::ft4,s.cq).size()/double(legacy::sample_rate);
                    scene=std::ceil(scene/7.5)*7.5+.452+duration;
                    budget.charge(scene,duration,s.duty);
                }
                ++sent;
                if(s.live&&!radio.last_drive().empty())log(radio.last_drive());
                log(stamp(now())+"  "+line.str()+" · playback only, delivery unknown");
            }
            if(token.stop_requested())break;
            const auto id=extra.value_or(search.target());
            const double t=now();
            if(cold)report.simulated_utc=t;
            auto track=blind.find(satellite::catalog()[id].norad);
            std::optional<double> intercept;
            const ColdTrack* steering=nullptr;
            bool refresh=!solar||visits%20==0;
            if(!blind.empty()) {
                report.recovered.clear();
                report.checked_orbits.clear();
                for(auto& [norad,acquisition]:blind) {
                    acquisition.advance(t,token);
                    if(token.stop_requested())break;
                    const auto& fit=acquisition.preferred();
                    append_checked(report.checked_orbits,acquisition,s.targets);
                    const bool split=acquisition.relation()==Relation::different;
                    for(auto target:s.targets)if(satellite::catalog()[target].norad==norad) {
                        const auto& p=split?acquisition.independent(target)->progress():fit.progress();
                        auto& old=report.cold[target];
                        refresh|=p.frozen_utc!=old.frozen_utc||p.verified_utc!=old.verified_utc||
                                 p.last_slot_utc!=old.last_slot_utc;
                        old=p;
                    }
                    if(cold&&fit.best()&&!split)report.recovered.emplace(norad,fit.best()->orbit);
                }
                if(token.stop_requested())break;
                if(track!=blind.end())steering=track->second.steering(id,t+7.5);
                if(steering)intercept=steering->aim(id,t+7.5);
                if(refresh)progress(t);
                if(cold&&!s.maintain&&std::ranges::all_of(blind,[solar](const auto& entry) {
                    const auto& p=entry.second.preferred().progress();
                    return entry.second.relation()!=Relation::different&&p.checked&&!p.aged&&
                           (!solar||p.longest_gap>=3*86400.);
                })) {
                    if(!refresh)progress(t);
                    report.status="Simulation · spacecraft predictions checked on later passes.";
                    for(const auto target:s.targets) {
                        const auto& fit=blind.at(satellite::catalog()[target].norad).preferred();
                        if(!(fit.progress().checked_mask&fit.mask(target)))
                            report.status+="\nUnverified mode · "+std::string(name(target));
                    }
                    report.status+="\nSee Predictions for forecasts and measured errors.";
                    publish(report);
                    break;
                }
            }
            if(previous_end&&(t<previous_end-1||t>previous_end+120)) {
                receiver.reset();tracker.clear();validation.clear();
                log("Clock or capture discontinuity · fragment history reset");
            }
            for(auto& row:report.rows)row.forecast=tracker.predict(row.target,t+7.5);
            auto& row=*std::ranges::find(report.rows,id,&SweepRow::target);
            auto pos=sky.at(id,t+7.5);
            const auto& mode=satellite::catalog()[id];
            const auto prior=sky.adjustments.find(mode.norad);
            if(relay&&(prior==sky.adjustments.end()||!prior->second.current(t+7.5))) {
                // A validated relay correction remains station-, mode- and RX-only.
                auto fit=relay->correction(id,t+7.5);
                if(fit&&sky.orbits.contains(mode.norad))
                    pos=satellite::adjusted_position(sky.orbits.at(mode.norad),t+7.5,sky.site,*fit);
            }
            // Beacon dwells augment the ordinary schedule. They never
            // advance the coverage ledger or replace a pending sweep tile.
            const bool cw=extra.has_value();
            auto visit=cw?Visit{id,beacon->dial(id,t).value_or(last_dial),VisitKind::nominal}:
                search.next(pos?pos->range_rate_km_s:NAN,
                    row.forecast?std::optional<double>(row.forecast->tone0_hz):repeat.hint(id,t+7.5));
            // Validate using a separate decoder and a frozen forecast,
            // with no steering from hits on the evaluation pass.
            // A competing path can be the only useful one. Preserve every
            // live sweep and at least one in four even in accelerated trials.
            const bool testing=!cw&&intercept.has_value()&&(visit.kind!=VisitKind::sweep||
                               (cold&&++forecast_sweeps[id]%4!=0));
            if(testing)visit={id,std::round(*intercept)-1500.,VisitKind::predicted};
            if(!intercept)validation.erase(id);
            else {
                auto& check=validation[id];
                const auto& orbit=steering->best()->orbit;
                if(check.owner!=steering||!check.frozen||!check.frozen->same_propagator(orbit)) {
                    check.decoder.reset();check.owner=steering;check.frozen=orbit;
                }
            }
            row.dial=visit.dial_hz;
            if(refresh) {
                std::ostringstream status;
                status<<source<<" · "<<stamp(t)<<(s.live?" UTC":" sim UTC")<<" · "<<name(id)<<" · "<<(cw?"CW reference":kind(visit.kind))
                      <<"\nUSB "<<std::fixed<<std::setprecision(0)<<row.dial<<" Hz · 15 s · "<<visits<<" visits\n"
                      <<frames<<" decoded ("<<joined<<" joined) · "<<candidates<<" fragment candidates\n";
                if(!probing)status<<(s.maintain?"Maintaining · RX only":"RX only");
                else status<<(s.maintain?"Maintaining · ":"")<<sent<<" probes · "<<std::setprecision(2)<<s.duty<<"% total · next eligible in "
                           <<std::ceil(budget.remaining(monotonic()))<<" s";
                status<<"\n"<<last;
                report.status=status.str();
                publish(report);
            }
            if(token.stop_requested())break;
            Recording audio;
            if(s.live) {
                const auto lo=satellite::catalog()[id].geostationary()?s.lo_hz:0.;
                audio=radio.capture(id,row.dial-lo,token);
                audio.usb_dial_hz+=lo;
            } else if(cold) {
                auto sim=channels.at(id).visit(scene,row.dial);
                audio={scene,row.dial,std::move(sim.pcm)};
                scene+=15.;
            } else {
                auto sim=simulate(id,s.scenario,s.antenna,s.watts,scene,row.dial,1);
                audio={scene,row.dial,std::move(sim.pcm)};
                scene+=15.;
                std::ostringstream metrics;
                metrics<<"Last simulated arc · "<<name(id)<<" · "<<std::fixed<<std::setprecision(1)
                       <<sim.cn0_db_hz<<" dB-Hz · "<<sim.signal_seconds<<" s in band";
                last=metrics.str();
            }
            if(token.stop_requested())break;
            check_clock();
            auto hits=(testing?validation[id].decoder:receiver).analyze(audio.pcm,audio.start_utc,audio.usb_dial_hz,id,s.live);
            previous_end=audio.start_utc+15.;
            bool moving=false;
            if(s.live) {
                if(!beacon) {
                    if(!radio.receiver_tag())throw std::runtime_error("No receiver identity for learning");
                    receiver_tag=radio.receiver_tag();
                    if(s.maintenance)s.maintenance->resume(s,receiver_tag,audio.start_utc,blind);
                    seed.bind_receiver(receiver_tag);
                    sky.adjustments=seed.adjustments;
                    beacon.emplace(seed,audio.start_utc);
                    relay.emplace(seed,audio.start_utc);
                }
                relay->observe(id,audio.pcm,audio.start_utc,audio.usb_dial_hz,hits,token);
                if(token.stop_requested())break;
                relay->advance(previous_end);
                if(hits.empty()) {
                    beacon->observe(id,audio.pcm,audio.start_utc,audio.usb_dial_hz);
                    const auto& data=beacon->data();
                    sky.adjustments=data.adjustments;
                    auto samples=data.observations.find(mode.norad);
                    moving=samples!=data.observations.end()&&!samples->second.empty()&&
                           samples->second.back().utc>=audio.start_utc;
                }
                auto fresh=beacon->data();
                fresh.relay_observations=relay->data().relay_observations;
                // Confirm the actual receiver even if the first tile is
                // silent and its tag happens to match the stored seed.
                // Compare with the last published state so retirement of
                // the last new observation also reaches the map and Save.
                if(!report.learned||session_learning_changed(fresh,*report.learned))
                    report.learned=std::make_shared<const satellite::Predictions>(std::move(fresh));
            }
            tracker.observe(id,hits);
            repeat.observe(id,hits);
            if(track!=blind.end())track->second.observe(id,hits,testing,t+7.5);
            if(blind.empty()||token.stop_requested())progress(previous_end);
            ++visits;++row.visits;
            unsigned strength=1;
            // Keep verified messages above the (possibly numerous) weak hypotheses.
            std::stable_sort(hits.begin(),hits.end(),[](const auto& a,const auto& b){
                return a.message.empty()&&!b.message.empty();
            });
            for(const auto& hit:hits) {
                if(hit.message.empty()) {++candidates;++row.partials;strength=std::max(strength,2u);}
                else {++frames;++row.decodes;joined+=hit.observations>1;strength=3;}
                log(evidence(hit,id));
            }
            const auto& w=row.window;
            const auto k=std::clamp((row.dial+1500-w.low_hz)/(w.high_hz-w.low_hz)*w.tiles,0.,double(w.tiles-1));
            auto& tile=row.tiles[static_cast<unsigned>(k)];
            tile=std::max<unsigned>(tile,strength);
            last_dial=row.dial;
            if(cw) {
                if(!--remaining)extra.reset();
            } else {
                search.complete(visit,!testing&&tracker.predict(id,previous_end+7.5).has_value());
                // Two or more separated captures can establish motion on
                // the same pass. Follow a blind moving carrier even outside
                // the predicted horizon. Bound time away from FT4.
                if(beacon&&(moving||(++ordinary[id]%3==1&&beacon->dial(id,now())))) {
                    extra=id;remaining=moving?1:2;
                }
            }
            row.coverage=search.coverage(id);
            if(token.stop_requested())publish(report);
        }
    } catch(...) {
        remember();
        radio.stop();
        if(!token.stop_requested())throw;
        return;
    }
    remember();
    radio.stop();
}
}
