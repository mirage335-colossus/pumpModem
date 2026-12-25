#include "run.hpp"
#include "beacon.hpp"
#include "outlook.hpp"
#include "recurrence.hpp"
#include "relay.hpp"
#include "datapump/legacy/ftx.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <iomanip>
#include <sstream>

namespace datapump::gui::recovery_ui {
namespace {
using namespace std::chrono;
std::string_view name(unsigned i) {return satellite::catalog()[i].name;}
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
std::string evidence(const legacy::Ft4Evidence& e,unsigned id) {
    std::ostringstream out;
    out<<stamp(e.utc)<<"  "<<name(id)<<"  "<<std::fixed<<std::setprecision(0)<<e.rf_hz
       <<" Hz  "<<std::setprecision(1)<<e.drift_hz_s<<" Hz/s  "<<e.symbols<<"/87 × "<<e.observations;
    if(e.message.empty())out<<"  fragment?";
    else {
        out<<(e.observations>1?"  joined  ":"  decoded  ");
        for(unsigned char c:e.message.substr(0,40))out<<char(c>=32&&c<=126?c:'?');
    }
    return out.str();
}
}

double wall_utc(const matrix_ui::SatelliteHardware& h) {
    return h.satellite_clock?h.satellite_clock():duration<double>(system_clock::now().time_since_epoch()).count();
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

void run(const Settings& s,const matrix_ui::SatelliteHardware& h,Budget& station,
         std::stop_token token,const std::function<void(const Report&)>& publish) {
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
    const bool cold=!s.live&&no_orbit(s.scenario);
    std::map<unsigned,ColdChannel> channels;
    std::map<unsigned,Acquisition> blind;
    std::map<unsigned,legacy::Ft4Recovery> validation;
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
            blind.try_emplace(id,id,sky.site);
    }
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
            if(auto f=blind.find(target);f!=blind.end())info<<"  "<<f->second.summary(utc)<<'\n';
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
            if(visits&&!s.cq.empty()&&budget.remaining(monotonic())<=0.) {
                const auto p=probes.take();
                if(!p)throw std::runtime_error("No probe-capable targets");
                std::ostringstream line;
                line<<source<<" · single CQ · "<<name(p->target)<<" · "<<std::fixed<<std::setprecision(0)
                    <<p->tone0_hz<<" Hz · "<<std::setprecision(1)<<s.watts<<" W";
                report.status=line.str()+"\n"+s.cq+" · stop to disarm";
                publish(report);
                if(token.stop_requested())break;
                if(s.live) {
                    auto charge=[&]{budget.charge(monotonic(),radio.last_keyed_seconds(),s.duty);};
                    try {radio.transmit(p->target,p->tone0_hz,s.watts,s.cq,token);}
                    catch(...) {charge();throw;}
                    charge();
                } else {
                    const auto duration=legacy::ftx_baseband(legacy::Mode::ft4,s.cq).size()/double(legacy::sample_rate);
                    scene=std::ceil(scene/7.5)*7.5+.452+duration;
                    budget.charge(scene,duration,s.duty);
                }
                ++sent;
                log(stamp(now())+"  "+line.str()+" · playback only, delivery unknown");
            }
            if(token.stop_requested())break;
            const auto id=extra.value_or(search.target());
            const double t=now();
            if(cold)report.simulated_utc=t;
            auto track=blind.find(id);
            std::optional<double> intercept;
            if(!blind.empty()) {
                report.recovered.clear();
                for(auto& [target,acquisition]:blind) {
                    acquisition.advance(t,token);
                    if(token.stop_requested())break;
                    const auto& fit=acquisition.preferred();
                    report.cold[target]=fit.progress();
                    if(cold&&fit.best()) {
                        const auto norad=satellite::catalog()[target].norad;
                        // Modes on one spacecraft share a pin. Prefer
                        // an independently checked fit for that pin.
                        if(fit.progress().checked)report.recovered.insert_or_assign(norad,fit.best()->orbit);
                        else report.recovered.try_emplace(norad,fit.best()->orbit);
                    }
                }
                if(token.stop_requested())break;
                if(track!=blind.end())intercept=track->second.aim(t+7.5);
                progress(t);
                if(cold&&std::ranges::all_of(blind,[](const auto& entry) {
                    return entry.second.preferred().progress().checked>0;
                })) {
                    report.status="Simulation · reacquired all selected relays on later passes.\n"
                                  "See Predictions for local forecasts and measured errors.";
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
            const bool testing=!cw&&intercept.has_value()&&(cold||visit.kind!=VisitKind::sweep);
            if(testing)visit={id,std::round(*intercept)-1500.,VisitKind::predicted};
            if(!intercept)validation.erase(id);
            row.dial=visit.dial_hz;
            std::ostringstream status;
            status<<source<<" · "<<stamp(t)<<(s.live?" UTC":" sim UTC")<<" · "<<name(id)<<" · "<<(cw?"CW reference":kind(visit.kind))
                  <<"\nUSB "<<std::fixed<<std::setprecision(0)<<row.dial<<" Hz · 15 s · "<<visits<<" visits\n"
                  <<frames<<" decoded ("<<joined<<" joined) · "<<candidates<<" fragment candidates\n";
            if(s.cq.empty())status<<"RX only";
            else status<<sent<<" probes · "<<std::setprecision(2)<<s.duty<<"% total · next eligible in "
                       <<std::ceil(budget.remaining(monotonic()))<<" s";
            status<<"\n"<<last;
            report.status=status.str();
            publish(report);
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
            auto hits=(testing?validation[id]:receiver).analyze(audio.pcm,audio.start_utc,audio.usb_dial_hz,id);
            previous_end=audio.start_utc+15.;
            bool moving=false;
            if(s.live) {
                if(!beacon) {
                    if(!radio.receiver_tag())throw std::runtime_error("No receiver identity for learning");
                    seed.bind_receiver(radio.receiver_tag());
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
                // Publish a receiver change even on a silent first tile.
                // Compare with the last published state so retirement of
                // the last new observation also reaches the map and Save.
                const auto& previous=report.learned?*report.learned:s.seed;
                if(fresh.receiver_tag!=previous.receiver_tag||learning_changed(fresh,previous))
                    report.learned=std::make_shared<const satellite::Predictions>(std::move(fresh));
            }
            tracker.observe(id,hits);
            repeat.observe(id,hits);
            if(track!=blind.end())track->second.observe(hits,testing);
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
        radio.stop();
        if(!token.stop_requested())throw;
        return;
    }
    radio.stop();
}
}
