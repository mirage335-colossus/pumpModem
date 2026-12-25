#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/beacon_acquisition.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/traffic.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
#include <thread>
#define DATAPUMP_SURVEY_THREADS
#endif

namespace datapump::satellite {
namespace {
constexpr double light=299792.458;
constexpr double step_seconds=.125;
constexpr double day=86400;
}

bool GridHistory::include(Interval span) {
    // A delayed decode may bridge two previously separate intervals.
    for(auto it=spans_.begin();it!=spans_.end();) {
        if(it->site.latitude_deg!=span.site.latitude_deg||it->site.longitude_deg!=span.site.longitude_deg||
           it->last<span.first||span.last<it->first) {++it;continue;}
        if(it->first<=span.first&&it->last>=span.last)return false;
        span.first=std::min(it->first,span.first);
        span.last=std::max(it->last,span.last);
        it=spans_.erase(it);
    }
    spans_.insert(std::ranges::upper_bound(spans_,span.last,{},&Interval::last),span);
    // At most eight disjoint periods per grid across seven days of review.
    if(spans_.size()>8*256)spans_.erase(spans_.begin());
    return true;
}
void GridHistory::report(Site site,double utc) {
    if(std::isfinite(utc))include({site,utc,utc+day});
}
bool GridHistory::merge(const GridHistory& other) {
    bool changed=false;
    if(this!=&other)for(const auto& span:other.spans_)changed|=include(span);
    return changed;
}
void GridHistory::discard_before(double utc) {
    spans_.erase(spans_.begin(),std::ranges::lower_bound(spans_,utc,{},&Interval::last));
}
std::vector<Site> GridHistory::at(double utc) const {
    std::vector<Site> result;
    for(const auto& span:spans_)if(span.first<=utc&&utc<=span.last)result.push_back(span.site);
    if(result.size()>256)result.erase(result.begin(),result.end()-256);
    return result;
}

// An illustrative mean-motion error, bounded to avoid implying reliable
// extrapolation. Near the TLE epoch the drift is 0.35 s/day for lower LEO
// and 0.10 s/day for longer-period LEO. No assigned error for GEO.
Adjustment simulated_orbit_error(const Orbit& orbit,double utc,OrbitScenario scenario) {
    if(orbit.period_seconds()>7200||scenario==OrbitScenario::exact)return {};
    if(scenario==OrbitScenario::early||scenario==OrbitScenario::late) {
        // Stress a fraction of the fitted quadratic phase scale. No claim
        // of an SGP4 covariance or of a measured drag error. Limit both
        // the coefficient and phase for extreme inputs. See passive-tuning.md.
        const double period=orbit.period_seconds(),age=(utc-orbit.epoch_utc())/day;
        const double quadratic=.60*std::min(.001,std::abs(orbit.tle_half_ndot()))*period;
        const double linear=period<6000?.35:.10;
        const double limit=.2*period;
        const double f=std::tanh((linear*std::abs(age)+quadratic*age*age)/limit);
        const double sign=scenario==OrbitScenario::early?1.:-1.;
        const double slope=age==0?0.:std::copysign(linear,age)+2*quadratic*age;
        return {sign*limit*f,sign*(1-f*f)*slope/day,utc};
    }
    const double drift=(orbit.norad()%2?1:-1)*(orbit.period_seconds()<6000?.35:.10)/day;
    const double fraction=std::tanh(drift*(utc-orbit.epoch_utc())/12.);
    return {12*fraction,drift*(1-fraction*fraction),utc};
}
Site simulated_station(Site nominal,unsigned radius_miles) {
    // Halfway to the edge of the disk along the meridian, toward the equator.
    const double displacement=radius_miles*1.609344*.5/112.;
    nominal.latitude_deg+=nominal.latitude_deg>0?-displacement:displacement;
    return nominal;
}
Selection select_window(std::span<const Candidate> candidates,double utc,bool scan,
                        std::optional<std::size_t> active,double since) {
    if(candidates.empty())return {};
    // Visibility is untrusted during a blind search. Keep one stable
    // per-plan rotation, including receive-only entries, even with a GEO
    // relay above the horizon or the target predicted below it.
    const auto modes=catalog();
    if(scan) {
        // Increment tile number per visit to this mode, including when the
        // mode count and the channel count have a common divisor.
        const auto slot=static_cast<std::uint64_t>(utc/40);
        const auto index=candidates[slot%candidates.size()].index;
        if(index>=modes.size())return {};
        const auto visit=slot/candidates.size();
        const auto& mode=catalog()[index];
        if(mode.beacon_only)return {index,40.*visit,true};
        if(mode.fm_only)return {index,40.*visit,false};
        const bool split=mode.beacon_hz>0&&mode.norad!=43700;
        return {index,40.*(split?visit/2:visit),split&&visit%2==0};
    }
    // Receive-only targets cannot carry a message. Prefer visible relays
    // in ordinary listening. Regional fringe entries may still be visible.
    std::vector<Candidate> relays;
    for(const auto& candidate:candidates)
        if(candidate.index<modes.size()&&!modes[candidate.index].receive_only())
            relays.push_back(candidate);
    const bool relay_above=std::ranges::any_of(relays,[](const auto& c){return c.elevation>=0;});
    std::vector<Candidate> receivers;
    if(!relay_above)for(const auto& candidate:candidates)
        if(candidate.index<modes.size()&&modes[candidate.index].receive_only()&&candidate.elevation>=0)
            receivers.push_back(candidate);
    if(!receivers.empty())candidates=receivers;
    else if(!relays.empty())candidates=relays;
    if(active&&utc>=since) {
        const auto current=std::ranges::find(candidates,*active,&Candidate::index);
        // A regional fringe can still see the relay. Give it a shorter
        // turn when another spacecraft is available, then resume fair rotation.
        if(current!=candidates.end()&&utc-since<(current->elevation<0?40:180))return {active};
    }
    const auto next=std::ranges::min_element(candidates,[](auto a,auto b) {
        if(a.last_use!=b.last_use)return a.last_use<b.last_use;
        return a.elevation>b.elevation;
    });
    return {next->index};
}

double listening_anchor(double utc) {
    return listening_dwell_seconds*std::floor(utc/listening_dwell_seconds);
}
static std::optional<double> receive_center(const Orbit& orbit,Site site,double utc,double rf,
                                            double error,Adjustment correction,double duration) {
    // Hold only the physical oscillator. The audio continues to follow
    // Doppler. Keep the same conservative filter guard for both cadences.
    constexpr double guard=200.;
    if(!(rf>0&&error>=0&&error<guard)||!std::isfinite(utc))return {};
    const double start=duration*std::floor(utc/duration);
    const auto center=adjusted_position(orbit,start+.5*duration,site,correction);
    if(!center)return {};
    for(double t:{start,start+duration}) {
        auto p=adjusted_position(orbit,t,site,correction);
        if(!p||std::abs(center->range_rate_km_s-p->range_rate_km_s)*rf/light+error>guard)
            return {};
    }
    return rf*(1-center->range_rate_km_s/light);
}
std::optional<double> ft_receive_center(const Orbit& orbit,Site site,double utc,double rf,
                                        double error,Adjustment correction) {
    return receive_center(orbit,site,utc,rf,error,correction,15.);
}
std::optional<double> beacon_receive_center(const Orbit& orbit,Site site,double utc,double rf,
                                            double error,Adjustment correction) {
    return receive_center(orbit,site,utc,rf,error,correction,beacon_dwell_seconds);
}
bool listening_reference(const Mode& m,const Orbit& orbit,Site site,double utc,Adjustment a) {
    if(!direct_carrier(m)||!std::isfinite(utc))return false;
    // Visit once on approach, leaving the closest part for other callers.
    // Use only the predicted range-rate crossing and a full UTC-aligned
    // dwell. No detector, simulation clock speed or actual orbit is needed.
    const double start=listening_anchor(utc);
    const auto before=adjusted_position(orbit,start+60,site,a);
    if(!before||before->range_rate_km_s>=0||before->elevation_deg<10)return false;
    const auto after=adjusted_position(orbit,start+90,site,a);
    return after&&after->range_rate_km_s>=0;
}
bool ReferenceDwell::visit(const Mode& mode,const Orbit& orbit,Site site,double utc,Adjustment a) {
    const double anchor=listening_anchor(utc);
    if(norad_!=mode.norad||anchor_!=anchor) {
        norad_=mode.norad;
        anchor_=anchor;
        check_=listening_reference(mode,orbit,site,utc,a);
    }
    return check_;
}
double listening_offset(double hz,double utc) {
    // USB window about 1550 Hz, allowing room for a complete FT signal.
    // Step through adjacent bins around a circle, changing the starting
    // bin each sweep. A periodic caller can otherwise miss the same tile
    // indefinitely. Keep the retunes on UTC FT4 and FT8 slot boundaries.
    if(!std::isfinite(hz)||!std::isfinite(utc)||hz<=1000||utc<0)return 0;
    const int pairs=static_cast<int>(std::clamp(std::ceil((hz-1000)/1800),1.,4096.));
    const int count=2*pairs+1;
    const double k=std::floor(utc/listening_dwell_seconds);
    const int slot=static_cast<int>(std::fmod(k+std::floor(k/count),count));
    return 1800.*(slot<=pairs?slot:slot-count);
}
double ReferenceDwell::offset(const Mode& mode,double hz,double utc,bool intensive) {
    if(!(utc>=0&&std::isfinite(utc)))return 0;
    const double anchor=listening_anchor(utc);
    const bool same=window_norad_==mode.norad&&window_rf_==mode.downlink_hz;
    if(same&&anchor==window_anchor_)return offset_;
    // A skipped dwell (including a beacon visit), a different mode, or a
    // regional sweep breaks continuity. Each held window must earn its own
    // renewal from a decoder result before the next boundary.
    const bool hold=same&&window_==Window::productive&&anchor==window_anchor_+listening_dwell_seconds;
    window_anchor_=anchor;
    window_norad_=mode.norad;
    window_rf_=mode.downlink_hz; // AO-7 has two modes with the same NORAD number.
    window_=hz>=0&&hz<=1000&&!mode.receive_only()&&!mode.geostationary()?Window::quiet:Window::ineligible;
    if(intensive&&window_==Window::quiet&&hold)return offset_;
    offset_=listening_offset(hz,utc);
    // Never replace a regional sweep, even on its central dwell. Where
    // the site already fits, look for callers using nearby audio or RF
    // offsets. Five dwells rotate through all phases of a 120 s caller
    // cycle while leaving three visits on the preferred window.
    if(intensive&&window_==Window::quiet) {
        constexpr double offsets[]={0,1800,0,-1800,0};
        const auto slot=static_cast<unsigned>(std::fmod(std::floor(utc/listening_dwell_seconds),5.));
        const double candidate=offsets[slot];
        const double center=listening_center_hz(mode)+candidate;
        if(std::abs(center-mode.downlink_hz)+200<=.5*mode.bandwidth_hz)offset_=candidate;
    }
    return offset_;
}
void ReferenceDwell::observe_ft(const Mode& mode,const Detection& d) {
    if(window_==Window::quiet&&window_norad_==mode.norad&&window_rf_==mode.downlink_hz&&
       (d.kind==Detection::ft4||d.kind==Detection::ft8)&&listening_anchor(d.utc)==window_anchor_)
        window_=Window::productive;
}

struct SurveyScene::Impl {
    SurveySetup config;
    SurveyState view;
    std::optional<double> spots_cleared_utc;
    std::vector<double> last_use;
    CallerPopulation senders;
    std::vector<Recovery> recovery;
    ReferenceDwell dwell;
    Site receiver;
    double since=0,previous_dial=0,scan_slope=0;
    Adjustment previous_track{};
    double center_anchor=-1,held_center=0;
    Traffic traffic,auxiliary;
    Detector detector;
    std::vector<Candidate> candidates;
    std::array<float,1000> samples{};
    Impl(SurveySetup setup,double start):config(std::move(setup)),last_use(catalog().size()),
        senders(config.site),recovery(catalog().size()) {
        if(!std::isfinite(start)||start<0||config.enabled.size()!=catalog().size()||
           (config.monitor_hz&&(!config.target||config.operation=="scan"||
            !std::isfinite(*config.monitor_hz)||*config.monitor_hz<=0))||
           (config.qo100_rx_gain_db&&!std::isfinite(*config.qo100_rx_gain_db))||
           (config.operation!="listen"&&config.operation!="beacon"&&config.operation!="scan"))
            throw std::invalid_argument("Invalid passive simulation setup");
        view.utc=std::floor(start/step_seconds)*step_seconds;
        detector.set_ft_intensive(config.ft_intensive);
        view.evidence.resize(catalog().size());
        view.activity.resize(catalog().size());
        view.rows.reserve(spectrum_history_rows);
        view.adjustments=std::move(config.adjustments);
        view.references=std::move(config.references);
        view.references.resize(catalog().size());
        view.relay_tracks=std::move(config.relay_tracks);
        view.relay_tracks.resize(catalog().size());
        for(auto& r:view.relay_tracks)r.advance(view.utc);
        for(std::size_t i=0;i<catalog().size();++i) {
            const auto& m=catalog()[i];
            auto& r=view.references[i];
            if(!direct_carrier(m)||!config.orbits.contains(m.norad)) {r={};continue;}
            for(const auto& [t,hz]:r.samples)if(t<view.utc)
                recovery[i].seed(config.orbits.at(m.norad),config.site,m.beacon_hz,t,hz);
            r.samples=recovery[i].samples();
            r.passes=recovery[i].ready_passes();
        }
        receiver=simulated_station(config.site,config.radius_miles);
    }
    Adjustment correction(int id,double t) const {
        const auto a=view.adjustments.find(id);
        return a!=view.adjustments.end()&&a->second.current(t)?a->second:Adjustment{};
    }
    std::optional<Position> position(std::size_t i,double t) const {
        const int id=catalog()[i].norad;
        return adjusted_position(config.orbits.at(id),t,config.site,correction(id,t));
    }
    Selection select(double t) {
        candidates.clear();
        for(std::size_t i=0;i<catalog().size();++i) {
            if(!config.enabled[i]||(config.target&&i!=config.target))continue;
            const auto& mode=catalog()[i];
            if(config.operation=="beacon"&&!(config.target?mode.selected_beacon_hz():mode.beacon_hz))continue;
            const auto p=position(i,t);
            if(!p)continue;
            if(!config.target&&config.operation!="scan"&&
               p->elevation_deg+region_bounds(*p,config.radius_miles).elevation_error_deg<0)continue;
            if(!config.target&&config.operation!="scan"&&catalog()[i].norad==7530&&
               sunlight_fraction(*p,t)==0)continue;
            candidates.push_back({i,p->elevation_deg,last_use[i]});
        }
        return select_window(candidates,t,config.operation=="scan",view.selection.index,since);
    }
    void boundary() {
        detector.reset();
        traffic.reset();
        auxiliary.reset();
        if(previous_dial!=0&&!view.rows.empty()) {
            if(view.rows.size()==spectrum_history_rows)view.rows.erase(view.rows.begin());
            view.rows.emplace_back().fill(160);
        }
        view.residual_hz_s=view.rx_hz=view.listening_offset_hz=previous_dial=0;
        view.beacon_center_hz.reset();center_anchor=-1;held_center=0;
    }
    void remember(const Detection& d) {
        if(!d.qth||d.kind==Detection::power)return;
        if(spots_cleared_utc&&d.utc<=*spots_cleared_utc)return;
        view.grids.discard_before(view.utc);
        view.grids.report(*d.qth,d.utc);
        auto& points=view.locations;
        const auto old=std::ranges::find_if(points,[&](const Detection& other) {
            return other.qth->latitude_deg==d.qth->latitude_deg&&other.qth->longitude_deg==d.qth->longitude_deg;
        });
        if(old!=points.end()) {
            if(old->utc>=d.utc)return;
            points.erase(old);
        }
        points.insert(std::ranges::upper_bound(points,d.utc,{},&Detection::utc),d);
        if(points.size()>64)points.erase(points.begin());
    }
    void observe_reference(std::size_t i,double utc,double rf) {
        const auto& m=catalog()[i];
        auto& r=view.references[i];
        if(!r.samples.empty()&&utc-r.samples.back().first<4)return;
        const auto old=view.adjustments.find(m.norad);
        const std::optional<Adjustment> prior=old==view.adjustments.end()?std::nullopt:
            std::optional{old->second};
        auto fit=recovery[i].prepare(config.orbits.at(m.norad),config.site,m.beacon_hz,utc,rf,prior,config.radius_miles);
        r.samples=recovery[i].samples();
        r.passes=recovery[i].ready_passes();
        if(!fit)return;
        // Run on the simulation worker, in observation order. Never pass
        // the generation model, sender identity or synthetic offset to fit.
        const auto result=fit();
        if(result) {
            r.result=prior&&prior->reference_utc==result->reference_utc?
                ReferenceProgress::retained:ReferenceProgress::accepted;
            view.adjustments[m.norad]=*result;
        } else {
            r.result=ReferenceProgress::rejected;
            view.adjustments.erase(m.norad);
        }
    }
    void receive(std::size_t i,double t) {
        const auto& m=catalog()[i];
        const auto& orbit=config.orbits.at(m.norad);
        const bool scan=config.operation=="scan";
        if(config.operation=="listen")
            view.selection.beacon_tile=m.beacon_only||
                (!config.monitor_hz&&dwell.visit(m,orbit,config.site,t,correction(m.norad,t)));
        const bool beacon=config.operation=="beacon"||(!scan&&view.selection.beacon_tile);
        // A direct reference takes precedence. FT learning never modifies
        // beacon visits, the pass list, the map or either Matrix endpoint.
        auto track=correction(m.norad,t);
        if(!m.receive_only()&&!scan&&!beacon&&track==Adjustment{})
            track=view.relay_tracks[i].correction(t).value_or(Adjustment{});
        const auto tuned=[&](double utc){return adjusted_position(orbit,utc,config.site,track);};
        const auto p=tuned(t),next=tuned(t+step_seconds);
        if(!p||!next){boundary();return;}
        if(previous_dial!=0&&track!=previous_track)boundary();
        previous_track=track;
        const auto trim=config.trims.get(m);
        const double initial=m.norad==44909?rs44_reference_rx_trim_hz:0.;
        // The synthetic station's receiver can move independently of its
        // signal generator. Sweep tiles stay on the absolute RF grid.
        const double shift=scan||beacon?0.:trim.rx_hz.value_or(initial)-initial;
        const double base=beacon?config.monitor_hz.value_or(follow_beacon_hz(m,t)):
            config.monitor_hz.value_or(listening_center_hz(m)-initial)+initial+shift;
        const auto& choice=view.selection;
        const double down=scan?(choice.beacon_tile?scan_beacon_hz(m,choice.tile_time):
                                 scan_center_hz(m,choice.tile_time)):base;
        // Use the same geometric envelope throughout one dwell. Changes in
        // an instantaneous error estimate must not cut a burst in half.
        const auto anchor=config.operation=="listen"?position(i,listening_anchor(t)):p;
        const auto error=rx_region_bounds(anchor?*anchor:*p,config.radius_miles).rate_error_km_s*base/light;
        const double offset=config.operation=="listen"&&!beacon&&!config.monitor_hz?
            dwell.offset(m,error,t,config.ft_intensive):0.;
        const bool cw=!scan&&beacon&&direct_carrier(m);
        auto& ref=view.references[i];
        if(cw&&ref.center_parent!=track) {
            ref.center.reset();
            ref.center_parent=track;
        }
        // Hold a learned center for a dwell. Reconstruct absolute RF with
        // that same offset, even when detections arrive after the samples.
        const double visit=cw?listening_anchor(t):-1;
        const bool primary=cw&&base==m.beacon_hz;
        if(primary)ref.center.reference(m.norad,base);
        const auto next_bias=visit==center_anchor?view.beacon_center_hz:
            primary?ref.center.bias(t):std::nullopt;
        // The reference scenario is the controlled, nominal-frequency
        // experiment used to isolate orbital recovery. Typical/stressed
        // exercise the same cold-start hypothesis search as the radio.
        double center=0.;
        if(primary) {
            if(visit==center_anchor)center=held_center;
            else if(m.beacon_only&&trim.rx_hz)center=*trim.rx_hz*(1-p->range_rate_km_s/light);
            else if(config.scenario==SpacecraftScenario::reference)center=ref.center.bias(t).value_or(0.);
            else center=beacon_tuning_bias(ref.center,m.norad,base,t);
        }
        const double audio=config.monitor_ft&&config.monitor_hz?1500.:1550.;
        const double dial=scan?down-1500:base*(1-p->range_rate_km_s/light)-audio+offset+center;
        const double accel=(next->range_rate_km_s-p->range_rate_km_s)/step_seconds;
        const double slew=-down*accel/light;
        if(previous_dial!=0&&(std::abs(previous_dial-dial)>1000||center!=held_center))boundary();
        center_anchor=visit;
        held_center=center;
        view.beacon_center_hz=next_bias;
        view.listening_offset_hz=offset;
        if(previous_dial==0)scan_slope=scan?slew:0;
        previous_dial=view.rx_hz=dial;

        // The transmitter follows its own orbit solution. The receiver's
        // optional empirical correction is never applied to synthetic truth.
        const bool historical=m.norad==24278&&config.target==i&&config.operation=="listen";
        const auto peer=m.receive_only()?0u:traffic_peer(m,t,historical);
        const auto error_model=config.aging?simulated_orbit_error(orbit,t,config.orbit_scenario):Adjustment{};
        const auto actual=[&](double utc,Site station){return adjusted_position(orbit,utc,station,error_model);};
        const auto rx=actual(t,receiver),rx_next=actual(t+step_seconds,receiver);
        if(!rx||!rx_next){boundary();return;}
        view.receiver_visible=rx->elevation_deg>0;
        const double rx_accel=(rx_next->range_rate_km_s-rx->range_rate_km_s)/step_seconds;
        view.residual_hz_s=-down*rx_accel/light-(scan?0:slew);
        // Representative small residual at the IF after calibration, with
        // a gradual drift. Do not assume a 10 GHz converter shares this LO.
        const double if_hz=m.norad==43700?144e6:down;
        // LASARsat field-like net residual. Its origin is unknown. Only
        // the generated audio sees it, never the tuner or orbit estimator.
        const double oscillator_hz=m.norad==62391&&config.scenario!=SpacecraftScenario::reference?
            -290.+if_hz*5e-9*std::sin(t/120.):if_hz*1e-6*(.045+.005*std::sin(t/120.));
        const auto health=spacecraft_state(orbit,m,t,config.scenario);
        // Independent illustrative RF truths for the exact RS-44 beacon.
        // These scenarios describe net observed offsets, not a diagnosis of
        // spacecraft hardware. Never feed them into the tuner or orbit fit.
        Mode physical_mode=m;
        if(rs44_beacon(m.norad,m.beacon_hz))
            physical_mode.beacon_hz+=config.scenario==SpacecraftScenario::typical?-1900.:
                config.scenario==SpacecraftScenario::stressed?-2603.:0.;
        // The same receive gain applies to both traffic and the independent
        // ground-fed QO-100 beacon in the synthesized downlink.
        const double receive_gain=m.norad==43700?config.qo100_rx_gain_db.value_or(config.gain_db):config.gain_db;
        BeaconUplink beacon_up;
        if(m.norad==43700) {
            // Bochum generates the NB beacon independently of the caller.
            constexpr Site bochum{51.428,7.194,0};
            const auto b=actual(t,bochum),bn=actual(t+step_seconds,bochum);
            if(b&&bn)beacon_up={b->range_km,b->elevation_deg,b->range_rate_km_s,
                                (bn->range_rate_km_s-b->range_rate_km_s)/step_seconds};
            else beacon_up.elevation_deg=-90;
        }
        const auto source=[&](unsigned who,bool extra)->std::optional<TrafficFrame> {
            const auto caller=senders.caller(m,t,who);
            const auto sender=caller.site;
            const auto tx=actual(t,sender),tx_next=actual(t+step_seconds,sender);
            if(!tx||!tx_next)return {};
            TrafficFrame frame{physical_mode,t,dial+oscillator_hz,rx->range_rate_km_s,rx_accel,
                rx->range_km,rx->elevation_deg,tx->elevation_deg>=0,tx->range_rate_km_s,
                (tx_next->range_rate_km_s-tx->range_rate_km_s)/step_seconds,scan?0:slew,
                historical,sender,who,receive_gain,tx->range_km,extra,caller.id,
                config.noise,rx->altitude_km,tx->elevation_deg,health,beacon_up,config.ft4_callers,config.relay_model};
            frame.ft_uplink=config.ft_uplink;
            if(config.ft_uplink==FtUplink::stepped)
                if(auto prior=actual(std::floor(t/30.)*30.,sender))
                    frame.uplink_step_rate_km_s=prior->range_rate_km_s;
            return frame;
        };
        const auto record=[&](const BurstCoverage& frame) {
            view.complete_visible+=frame.complete;
            view.complete_in_band+=frame.in_band;
            if(frame.in_band) {
                auto& counts=view.activity[i];
                if(frame.ft8)++counts.in_band_ft8;
                else {
                    ++counts.in_band_ft4;
                    if(!counts.peak_ft4_db||frame.snr_db>*counts.peak_ft4_db)
                        counts.peak_ft4_db=frame.snr_db;
                }
                if(frame.snr_db<-20)++counts.below_minus20_db;
            }
        };
        if(m.receive_only()) {
            // Direct spacecraft signals have no linear uplink or caller.
            TrafficFrame frame{physical_mode,t,dial+oscillator_hz,rx->range_rate_km_s,rx_accel,
                rx->range_km,rx->elevation_deg,false,0,0,scan?0:slew};
            frame.gain_db=receive_gain;
            frame.noise=config.noise;
            frame.altitude_km=rx->altitude_km;
            frame.health=health;
            traffic.render(frame,samples);
        } else {
            auto main=source(peer,false);
            if(!main){boundary();return;}
            auto extra=concurrent_caller(m,t)?source((peer+1)%3,true):std::nullopt;
            if(extra)share_ft4_load(*main,*extra);
            record(traffic.render(*main,samples));
            if(extra) {
                std::array<float,1000> second;
                record(auxiliary.render(*extra,second));
                for(std::size_t j=0;j<samples.size();++j)samples[j]+=second[j];
            }
        }
        // Only receiver audio and the scheduled compensation enter the DSP.
        // No generated message, level or contact event enters this path.
        auto detections=detector.push(samples,8000,t,scan_slope,0,0,cw?1550.-offset:0.);
        // A step adds 1,000 samples. Six slices (2,304 samples per bank)
        // leave room to catch up when enabled midway through a pass.
        for(unsigned n=0;n<6&&detector.ft_pending();++n) {
            auto extra=detector.replay_ft();
            detections.insert(detections.end(),extra.begin(),extra.end());
        }
        for(const auto& d:detections) {
            if(m.receive_only()&&d.kind!=Detection::power&&d.kind!=Detection::cw)continue;
            const auto when=tuned(d.utc);
            if(!when)continue;
            const double q=1-when->range_rate_km_s/light;
            const double rf=(scan?dial:base*q-audio+offset+center)+d.audio_hz;
            const bool in_band=downlink_candidate(m,rf,q,scan,trim.rx_hz);
            const bool relay=!m.receive_only()&&in_band;
            const double reference_hz=nearest_beacon_hz(m,rf);
            const bool raw_reference=beacon_candidate(m.norad,reference_hz,rf,q,scan);
            const bool reference=(d.kind==Detection::power||d.kind==Detection::cw)&&
                (raw_reference||trimmed_beacon_activity(m,reference_hz,rf,q,scan,trim.rx_hz));
            const bool fm=m.fm_only&&d.kind==Detection::power&&in_band;
            if(!relay&&!reference&&!fm)continue;
            if(relay&&!scan&&!beacon)dwell.observe_ft(m,d);
            if(relay&&!scan&&!beacon&&d.track) {
                const double h=RelayTracking::half_interval(d.kind);
                const auto left=tuned(d.utc-h),right=tuned(d.utc+h);
                if(left&&right)view.relay_tracks[i].observe(orbit,config.site,m,config.radius_miles,d,
                    -base*(right->range_rate_km_s-left->range_rate_km_s)/(2*h*light),rf);
            }
            if(raw_reference&&reference_hz==m.beacon_hz&&d.kind==Detection::power&&direct_carrier(m)&&
               !(m.beacon_only&&trim.rx_hz&&!scan)&&(beacon||(scan&&choice.beacon_tile))) {
                const auto motion=ref.center.observe(d.utc,rf,reference_hz*q,scan,{},d.snr_db);
                if(motion==BeaconTrack::Motion::stationary)continue;
                if(motion==BeaconTrack::Motion::moving) {
                    if(auto start=ref.center.onset())observe_reference(i,start->first,start->second);
                    observe_reference(i,d.utc,rf);
                }
            }
            if(d.kind==Detection::ft4) {++view.ft4;++view.activity[i].decoded_ft4;}
            else if(d.kind==Detection::ft8) {++view.ft8;++view.activity[i].decoded_ft8;}
            else if(d.kind==Detection::power)++view.power;
            remember(d);
            auto& e=view.evidence[i];
            if(!e||(e->kind==Detection::power&&d.kind!=Detection::power)||
               (d.utc>=e->utc&&(e->kind==Detection::power||d.kind!=Detection::power||d.utc-e->utc>900)))e=d;
        }
        auto rows=detector.take_spectrum();
        const auto total=rows.size()+view.rows.size();
        if(total>spectrum_history_rows) {
            const auto remove=total-spectrum_history_rows;
            view.rows.erase(view.rows.begin(),view.rows.begin()+static_cast<std::ptrdiff_t>(remove));
        }
        view.rows.insert(view.rows.end(),rows.begin(),rows.end());
    }
    void step() {
        const double t=view.utc;
        if(std::fmod(t,1.)==0)for(auto& track:view.relay_tracks)track.advance(t);
        // No sampling is skipped for a scheduled window, including a scan
        // below the predicted horizon. Idle periods still evaluate geometry.
        const auto choice=select(t);
        if(choice.index!=view.selection.index) {boundary();dwell={};since=t;}
        view.selection=choice;
        view.receiver_visible=false;
        if(choice.index) {
            last_use[*choice.index]=t;
            receive(*choice.index,t);
        }
        view.utc+=step_seconds;
        for(auto& e:view.evidence)if(e&&view.utc-e->utc>900)e.reset();
        while(!view.locations.empty()&&view.utc-view.locations.front().utc>day)
            view.locations.erase(view.locations.begin());
    }
};
SurveyScene::SurveyScene(SurveySetup config,double utc):impl_(std::make_unique<Impl>(std::move(config),utc)) {}
SurveyScene::~SurveyScene()=default;
void SurveyScene::clear_map_spots() {
    impl_->spots_cleared_utc=impl_->view.utc;
    impl_->view.locations.clear();
    impl_->view.grids={};
}
void SurveyScene::set_ft_intensive(bool enabled) {
    impl_->config.ft_intensive=enabled;
    impl_->detector.set_ft_intensive(enabled);
}
void SurveyScene::step(){impl_->step();}
const SurveyState& SurveyScene::state() const {return impl_->view;}

#ifdef DATAPUMP_SURVEY_THREADS
struct SurveySimulation::Impl {
    bool ft_intensive;
    SurveyScene scene;
    std::mutex mutex;
    std::condition_variable wake;
    SurveyState published;
    double goal;
    unsigned requested=0;
    bool clear_spots=false;
    bool stopping=false;
    std::thread worker;
    Impl(SurveySetup config,double start):ft_intensive(config.ft_intensive),scene(std::move(config),start),
        published(scene.state()),goal(published.utc),
        worker([this]{run();}) {}
    ~Impl() {
        {std::lock_guard lock(mutex);stopping=true;}
        wake.notify_one();
        worker.join();
    }
    void run() noexcept {
        using Clock=std::chrono::steady_clock;
        using namespace std::chrono_literals;
        auto last=Clock::now();
        try {
            std::unique_lock lock(mutex);
            for(;;) {
                wake.wait(lock,[&]{return stopping||clear_spots||scene.state().utc+step_seconds<=goal;});
                if(stopping)return;
                if(clear_spots) {
                    scene.clear_map_spots();
                    clear_spots=false;
                    continue;
                }
                const auto intensive=ft_intensive;
                lock.unlock();
                scene.set_ft_intensive(intensive);
                scene.step();
                lock.lock();
                if(clear_spots)continue; // Do not republish the pre-clear snapshot.
                const auto now=Clock::now();
                if(now-last>=25ms||scene.state().utc+step_seconds>goal) {
                    published=scene.state();
                    last=now;
                }
            }
        } catch(const std::exception& e) {
            std::lock_guard lock(mutex);
            published.error=e.what();
        }
    }
};
SurveySimulation::SurveySimulation(SurveySetup setup,double start)
    :impl_(std::make_unique<Impl>(std::move(setup),start)) {}
void SurveySimulation::clear_map_spots() {
    std::lock_guard lock(impl_->mutex);
    impl_->published.locations.clear();
    impl_->published.grids={};
    impl_->clear_spots=true;
    impl_->wake.notify_one();
}
void SurveySimulation::set_ft_intensive(bool enabled) {
    std::lock_guard lock(impl_->mutex);
    impl_->ft_intensive=enabled;
}
SurveyState SurveySimulation::advance(double elapsed,unsigned speed,std::optional<double> until) {
    auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    speed=std::clamp(speed,1u,1000u);
    if(speed!=s.requested) {s.goal=s.published.utc;s.requested=speed;}
    if(!std::isfinite(elapsed))elapsed=0;
    const double rate=speed;
    s.goal=std::min(s.goal+std::clamp(elapsed,0.,1.)*rate,s.published.utc+std::max(1.,.3*rate));
    if(until&&std::isfinite(*until)) {
        const double cap=std::floor(*until/step_seconds)*step_seconds;
        s.goal=std::clamp(s.goal,s.published.utc,std::max(s.published.utc,cap));
    }
    s.wake.notify_one();
    return s.published;
}
#else
struct SurveySimulation::Impl {};
SurveySimulation::SurveySimulation(SurveySetup,double) {}
void SurveySimulation::clear_map_spots() {}
void SurveySimulation::set_ft_intensive(bool) {}
SurveyState SurveySimulation::advance(double,unsigned,std::optional<double>) {
    SurveyState state;
    state.error="Passive simulation needs native worker threads";
    return state;
}
#endif
SurveySimulation::~SurveySimulation()=default;
}
