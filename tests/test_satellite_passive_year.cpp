// Chronological passive-maintenance replay. The receiver sees only its frozen
// starting elements and generated downlink observations. Later archive TLEs
// are reserved for the private held-out score.
#include "datapump/satellite/passive.hpp"
#include "datapump/satellite/passes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace datapump::satellite;
namespace {
constexpr double day=86400., c=299792.458;
constexpr Site station{30.503322,-97.801092,275};
constexpr std::uint64_t receiver=0x5a7e2020ULL;
void check(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}

struct Published {double epoch; Elements elements;};
std::map<int,std::vector<Published>> archive() {
    std::ifstream in(FORECAST_ARCHIVE);
    check(bool(in),"cannot open fixed forecast archive");
    std::map<int,std::vector<Published>> out;
    std::string a,b;
    while(std::getline(in,a)) {
        check(bool(std::getline(in,b)),"odd TLE line count");
        Orbit orbit(a,b);
        out[orbit.norad()].push_back({orbit.epoch_utc(),Elements{a,b}});
    }
    check(in.eof(),"archive read failure");
    return out;
}

void verify_export(const PassiveSurvey& survey,const Predictions& data,const Orbit& orbit,double utc) {
    namespace fs=std::filesystem;
    const int id=orbit.norad();
    const auto root=fs::temp_directory_path()/("datapump-passive-"+std::to_string(id)+"-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(root),"temporary orbit export");
    struct Cleanup {
        fs::path root;
        ~Cleanup(){std::error_code ignored;fs::remove_all(root,ignored);}
    } cleanup{root};
    auto changed=data;
    changed.site->latitude_deg+=1;
    check(survey.export_checked(root,changed,utc).empty()&&survey.export_checked(root,data,utc+8*day).empty()
          &&fs::is_empty(root),"exported a stale or displaced observation");
    check(survey.export_summary(data,utc).find("identity unconfirmed")!=std::string::npos,
          "checked fit was not offered for manual review");
    const auto path=survey.export_checked(root,data,utc);
    check(path.parent_path().parent_path()==root/"observed"&&path.extension()==".tle"&&fs::is_regular_file(path)&&
          std::distance(fs::directory_iterator(path.parent_path()),fs::directory_iterator{})==3,
          "manual export did not produce a separate numeric pair");
    PassiveSurvey other;
    const std::map<int,Orbit> parents{{id,data.tracking_orbit(id)}};
    auto operational=parents;
    check(other.schedule(root,data,parents,operational,utc,false,true)&&!operational.at(id).published()&&
          operational.at(id).gp()==orbit.gp()&&other.reception(data,operational.at(id),utc).second==Adjustment{},
          "the second modem did not adopt the checked full orbit cleanly");
    check(!other.schedule(root,data,parents,operational,utc+1,true,true),
          "a cached orbit was needlessly reloaded or revoked");
    check(other.schedule(root,data,parents,operational,utc+8*day,false,true)&&
          operational.at(id).same_propagator(parents.at(id)),"scoped scheduling fit did not expire");
    const auto saved=load_latest(path.parent_path());
    const auto gp=saved.elements.at(id).precise;
    check(saved.warnings.empty()&&!saved.site&&saved.observations.empty()&&gp&&
          std::abs(gp->epoch_utc-orbit.epoch_utc())<.00001&&
          std::abs(gp->revs_per_day-orbit.gp().revs_per_day)<1.e-10,
          "manual export lost precision or included local metadata");
    check(load_latest(root).elements==builtin_elements(),"manual RX export automatically changed the active catalog");
}

struct Result {
    int matched=0,missed=0,acquisition_losses=0,observations=0,improved=0,renewed=0;
    double raw_sum=0,maintained_sum=0,raw_max=0,maintained_max=0;
    double raw_rf_max=0,maintained_rf_max=0;
    double raw_peak=0,kept_peak=0,raw_start=0,kept_start=0;
    int missed_pass=0;
};
struct ScorePoint {double utc; std::size_t truth_index; Pass pass;};

Result replay(int id,const std::vector<Published>& series,int days,int silence_start_day,
              int silence_length_days,int cold_days=0) {
    check(series.size()>2,"too few truth orbits");
    const auto mode=std::ranges::find_if(catalog(),[&](const Mode& m){return m.norad==id&&direct_carrier(m);});
    check(mode!=catalog().end(),"year fixture needs a stable direct beacon");
    const auto index=static_cast<std::size_t>(mode-catalog().begin());
    const auto initial=series.front();
    Orbit initial_orbit(initial.elements);
    check(initial.epoch>=1577836800.&&initial.epoch<1609459200.,
          "forecast archive no longer begins with the required frozen 2020 orbit");
    Predictions predictions;
    predictions.elements.emplace(id,initial.elements);
    predictions.site=station;
    predictions.bind_receiver(receiver);
    PassiveSurvey survey;
    std::map<int,Orbit> orbits{{id,initial_orbit}};
    const std::array<std::size_t,1> allowed{index};
    const double from=initial.epoch;
    const double stop=from+days*day;
    Result result;
    std::size_t truth_index=0;
    double last_signal=-1e100;
    double silence_revisits=0;
    const auto mode_bias=[&](double utc) {
        // A stable calibration offset and a small, slow source wander. These
        // are not derived from the truth orbit and remain nuisance frequency.
        return (id==44909?-2600.:0.)+1.25*std::sin(2*std::numbers::pi*(utc-from)/(83*day));
    };

    while(truth_index+1<series.size()&&series[truth_index+1].epoch<=from)++truth_index;
    // The harness consults later elements only to choose hidden score times.
    // They never enter the receiver's step() or observe() calls.
    std::vector<ScorePoint> scores;
    for(double checkpoint=from+(cold_days+7)*day;checkpoint<stop;checkpoint+=7*day) {
        auto later=std::ranges::upper_bound(series,checkpoint,{},&Published::epoch);
        if(later==series.begin())continue;
        const auto source=static_cast<std::size_t>(later-series.begin()-1);
        const Orbit heldout(series[source].elements);
        const auto pass=next_excellent_pass(predict_passes(heldout,station,checkpoint,2*day),
                                             checkpoint,5.);
        if(pass&&pass->start_utc>checkpoint)scores.push_back({pass->start_utc,source,*pass});
    }
    std::size_t next_score=0;
    bool active_last_step=false,export_checked=false;
    std::optional<Orbit> truth;
    std::size_t loaded=series.size();
    for(double utc=from+cold_days*day;utc<stop;) {
        while(next_score<scores.size()&&scores[next_score].utc<=utc) {
            const auto point=scores[next_score++];
            survey.finish(predictions);
            const Orbit heldout(series[point.truth_index].elements);
            const auto p=heldout.at(point.utc,station);
            const auto raw=initial_orbit.at(point.utc,station);
            // Freeze before processing this pass. Do not apply a parent
            // timing adjustment a second time to newly fitted elements.
            const auto [updated,fit]=survey.reception(predictions,initial_orbit,point.utc);
            if(!export_checked&&!updated.published()) {
                verify_export(survey,predictions,updated,point.utc);
                export_checked=true;
            }
            const auto kept=adjusted_position(updated,point.utc,station,fit);
            if(p&&raw&&kept) {
                const double scale=mode->downlink_hz/c;
                const double raw_hz=std::abs(raw->range_rate_km_s-p->range_rate_km_s)*scale;
                const double maintained_hz=std::abs(kept->range_rate_km_s-p->range_rate_km_s)*scale;
                const double fixed_bias=id==44909?-2600.:0.;
                const double observed_rf=mode->beacon_hz*(1.-p->range_rate_km_s/c)+mode_bias(point.utc);
                const double raw_rf=mode->beacon_hz*(1.-raw->range_rate_km_s/c)+fixed_bias;
                const double maintained_rf=mode->beacon_hz*(1.-kept->range_rate_km_s/c)+fixed_bias;
                const double raw_center_error=std::abs(raw_rf-observed_rf);
                const double maintained_center_error=std::abs(maintained_rf-observed_rf);
                result.raw_sum+=raw_hz;result.maintained_sum+=maintained_hz;
                result.raw_max=std::max(result.raw_max,raw_hz);
                result.maintained_max=std::max(result.maintained_max,maintained_hz);
                result.raw_rf_max=std::max(result.raw_rf_max,raw_center_error);
                result.maintained_rf_max=std::max(result.maintained_rf_max,maintained_center_error);
                ++result.matched;
                if(maintained_hz<raw_hz)++result.improved;
                if(fit!=Adjustment{}||updated.epoch_utc()>initial_orbit.epoch_utc())++result.renewed;
                const double peak=point.pass.peak_utc;
                const auto truth_rate=heldout.at(peak,station).value().range_rate_km_s;
                result.raw_peak+=scale*std::abs(initial_orbit.at(peak,station).value().range_rate_km_s-truth_rate);
                result.kept_peak+=scale*std::abs(adjusted_position(updated,peak,station,fit).value().range_rate_km_s-truth_rate);
                const auto rise=[&](const Orbit& orbit,Adjustment a) {
                    const auto passes=predict_passes(orbit,station,point.utc-1800.,3600.,a);
                    return passes.empty()?1800.:std::abs(passes.front().start_utc-point.utc);
                };
                result.raw_start+=rise(initial_orbit,{});
                const double error=rise(updated,fit);
                result.kept_start+=error;
                if(error>=1800)++result.missed_pass;
                if(maintained_hz>250.)++result.missed;
                // A 2.4 kHz USB receive window centered at 1500 Hz has
                // 1200 Hz nominal RF-center allowance. Count it separately
                // from the tighter 250 Hz tracking score above.
                if(maintained_center_error>1200.)++result.acquisition_losses;
            }
        }
        while(truth_index+1<series.size()&&series[truth_index+1].epoch<=utc)++truth_index;
        if(loaded!=truth_index){truth.emplace(series[truth_index].elements);loaded=truth_index;}
        auto plan=survey.step(predictions,orbits,station,allowed,utc,5.,receiver);
        const auto actual=plan&&plan->source==PassiveSource::cw?truth->at(utc,station):std::nullopt;
        const bool outage=(utc-from)/day>=silence_start_day&&
            (utc-from)/day<silence_start_day+silence_length_days;
        const bool active=plan&&plan->index==index&&plan->source==PassiveSource::cw;
        if(active&&actual&&actual->elevation_deg>=5.&&!outage) {
            const double doppler=1.-actual->range_rate_km_s/c;
            const double rf=mode->beacon_hz*doppler+mode_bias(utc);
            const double predicted=plan->beacon_hz>0?plan->beacon_hz:plan->plan.rx_dial_hz+1550.;
            // Require a frequency that really lies in this physical USB
            // receiver window. Apply the tracked aperture even during a blind search.
            if(std::abs(rf-predicted)<360.&&utc-last_signal>=1.) {
                const double audio=rf-plan->plan.rx_dial_hz;
                Detection d{Detection::power,utc,audio,12.};
                // A clean one-second CW carrier observation. Survey progression
                // depends only on the receiver plan, including during silence.
                d.level=SignalLevel{12.,11.,13.,0.5,2400.,1.0};
                d.center_probe=plan->probe;
                survey.observe(Reception{index,plan->plan.rx_dial_hz,std::move(d),{}},utc);
                last_signal=utc;++result.observations;
            }
        }
        if(outage)++silence_revisits;
        if(outage) {
            // Silence means no Detection is fed to the survey.
            last_signal=utc;
        }
        if(active_last_step&&!active)survey.finish(predictions);
        active_last_step=active;
        utc+=active?(plan->blind?4.:2.):10.;
    }
    survey.finish(predictions);
    check(export_checked,"no checked orbit available for export");
    check(result.matched>0,"no held-out pass");
    std::cout<<mode->name<<" "<<days-cold_days<<"-day replay · initial age "<<cold_days
             <<" d · observations "<<result.observations
             <<" · heldout weeks "<<result.matched<<" · improved "<<result.improved
             <<" · renewed weeks "<<result.renewed
             <<" · raw Doppler error sum/max "<<result.raw_sum<<"/"<<result.raw_max
             <<" Hz · maintained "<<result.maintained_sum<<"/"<<result.maintained_max
             <<" Hz · over 250 Hz "<<result.missed
             <<" · RF-center max raw/maintained "<<result.raw_rf_max<<"/"
             <<result.maintained_rf_max<<" Hz · acquisition losses >1200 Hz "
             <<result.acquisition_losses
             <<" · mean peak raw/maintained "<<result.raw_peak/result.matched<<"/"<<result.kept_peak/result.matched
             <<" Hz · mean rise raw/maintained "<<result.raw_start/result.matched<<"/"<<result.kept_start/result.matched
             <<" s · missing rises "<<result.missed_pass
             <<" · no-signal survey steps "<<silence_revisits<<'\n';
    return result;
}

// Exercise a single radio scheduling competing, aged LEO predictions. The
// receiver gets only in-aperture synthetic beacon observations after each
// retune. Later archive elements are used solely for truth and holdout scoring.
void constellation_replay(const std::map<int,std::vector<Published>>& rows,
                          std::span<const int> ids,bool fleet=false,bool shifted=false) {
    std::map<int,std::size_t> indexes;
    std::map<int,Orbit> parents,operational;
    std::map<int,std::vector<ScorePoint>> scores;
    std::map<int,std::size_t> truth_index,score_index;
    std::map<int,double> last_signal;
    std::vector<std::size_t> allowed;
    Predictions data;
    data.site=station;
    data.bind_receiver(receiver);
    double from=-std::numeric_limits<double>::infinity();
    for(const auto id:ids) {
        const auto& series=rows.at(id);
        check(series.size()>2,"constellation archive has too few updates");
        from=std::max(from,series.front().epoch);
    }
    for(const auto id:ids) {
        const auto& series=rows.at(id);
        const auto mode=std::ranges::find_if(catalog(),[&](const Mode& m){
            return m.norad==id&&!m.geostationary()&&
                (direct_carrier(m)||m.beacon_hz>0||m.auxiliary_beacon_hz>0||m.fm_only);
        });
        check(mode!=catalog().end(),"constellation target has no passive reference");
        indexes.emplace(id,static_cast<std::size_t>(mode-catalog().begin()));
        // Keep the original 3-target baseline frozen at its oldest row. The
        // fleet experiment starts every target from its latest published row
        // at the common epoch, so later first epochs do not make a target
        // artificially stale before the replay begins.
        auto start=series.begin();
        if(fleet) {
            const auto next=std::ranges::upper_bound(series,from,{},&Published::epoch);
            if(next!=series.begin())start=next-1;
        }
        const auto start_index=static_cast<std::size_t>(start-series.begin());
        parents.emplace(id,Orbit(start->elements));
        data.elements.emplace(id,start->elements);
        truth_index[id]=start_index;
        last_signal[id]=-1.e100;
    }
    for(std::size_t i=0;i<catalog().size();++i) {
        const auto& m=catalog()[i];
        if(std::ranges::find(ids,m.norad)!=ids.end()&&!m.geostationary()&&
           (direct_carrier(m)||m.beacon_hz>0||m.auxiliary_beacon_hz>0||m.fm_only))
            allowed.push_back(i);
    }
    // Score one later true pass each week. This history is never given to
    // the passive receiver or used in its scan schedule.
    for(const auto id:ids) {
        const auto& series=rows.at(id);
        for(double checkpoint=from+7*day;checkpoint<from+70*day;checkpoint+=7*day) {
            const auto later=std::ranges::upper_bound(series,checkpoint,{},&Published::epoch);
            if(later==series.begin())continue;
            auto ti=static_cast<std::size_t>(later-series.begin()-1);
            // Use the same hidden orbit for scoring as for the simulated
            // emitter at rise, even if a bulletin arrives between the
            // weekly checkpoint and that pass. Keep the original three-
            // satellite experiment comparable with its published results.
            auto pass=next_excellent_pass(predict_passes(Orbit(series[ti].elements),
                                          station,checkpoint,day),checkpoint,5.);
            while(fleet&&pass&&ti+1<series.size()&&series[ti+1].epoch<=pass->start_utc) {
                const auto begin=series[++ti].epoch;
                const auto passes=predict_passes(Orbit(series[ti].elements),station,begin,day);
                const auto rise=std::ranges::find_if(passes,[&](const auto& p){return p.start_utc>begin;});
                check(rise!=passes.end(),"no full pass in new archive interval");
                pass=*rise;
            }
            if(pass)
                scores[id].push_back({pass->start_utc,ti,*pass});
        }
    }
    struct Score {
        int checked=0,improved=0,missing=0,observations=0,missed_rises=0;
        double raw=0,kept=0,raw_rise=0,kept_rise=0;
        double worst_rf=0,worst_rise=0;
        int outside=0,restored=0,short_term=0;
    };
    std::map<int,Score> totals;
    PassiveSurvey survey;
    const double stop=from+70*day;
    std::optional<std::size_t> previous_direct;
    double previous_reference=0.;
    double dwell_start=from;
    bool overlapping=false;
    unsigned overlap_windows=0;
    double overlap_seconds=0.;
    auto truth=parents;
    for(double utc=from;utc<stop;) {
        for(const auto id:ids) {
            const auto& series=rows.at(id);
            auto& ti=truth_index[id];
            const auto old=ti;
            while(ti+1<series.size()&&series[ti+1].epoch<=utc)++ti;
            if(ti!=old)truth.insert_or_assign(id,Orbit(series[ti].elements));
        }
        unsigned visible_targets=0;
        for(const auto id:ids) {
            if(const auto p=truth.at(id).at(utc,station);p&&p->elevation_deg>=5.)++visible_targets;
        }
        const bool overlap=visible_targets>=2;
        if(overlap&&!overlapping)++overlap_windows;
        overlapping=overlap;
        // Commit completed receiver work before comparing a held-out pass.
        for(const auto id:ids) {
            auto& points=scores[id];
            while(score_index[id]<points.size()&&points[score_index[id]].utc<=utc) {
                const auto point=points[score_index[id]++];
                survey.finish(data);
                survey.schedule({},data,parents,operational,point.utc,false);
                const auto& mode=catalog()[indexes.at(id)];
                const Orbit heldout(rows.at(id)[point.truth_index].elements);
                const auto reference=heldout.at(point.utc,station);
                const auto raw=parents.at(id).at(point.utc,station);
                const auto [updated,phase]=survey.reception(data,parents.at(id),point.utc);
                check(!operational.at(id).receive_only(),"temporary RX curve changed the scheduled orbit");
                if(updated.receive_only()) {
                    ++totals[id].short_term;
                    check(!survey.receive_orbit(id,point.utc),"short-term curve became a checked orbit");
                }
                const auto kept=adjusted_position(updated,point.utc,station,phase);
                if(!reference||!raw||!kept) {++totals[id].missing;continue;}
                const double scale=mode.downlink_hz/c;
                const double e0=std::abs(raw->range_rate_km_s-reference->range_rate_km_s)*scale;
                const double e1=std::abs(kept->range_rate_km_s-reference->range_rate_km_s)*scale;
                totals[id].raw+=e0;totals[id].kept+=e1;
                ++totals[id].checked;
                if(e1<e0)++totals[id].improved;
                const auto rise_error=[&](const Orbit& orbit,Adjustment correction)
                        ->std::optional<double> {
                    const auto passes=predict_passes(orbit,station,point.pass.start_utc-1800.,
                                                     3600.,correction);
                    if(passes.empty())return {};
                    const auto nearest=std::ranges::min_element(passes,[&](const Pass& a,const Pass& b) {
                        return std::abs(a.start_utc-point.pass.start_utc)<
                               std::abs(b.start_utc-point.pass.start_utc);
                    });
                    const double error=std::abs(nearest->start_utc-point.pass.start_utc);
                    return error<=1800.?std::optional<double>{error}:std::nullopt;
                };
                const auto r0=rise_error(parents.at(id),{});
                const auto r1=rise_error(updated,phase);
                if(!r0||!r1)++totals[id].missed_rises;
                else {
                    totals[id].raw_rise+=*r0;
                    totals[id].kept_rise+=*r1;
                    auto& score=totals[id];
                    score.worst_rf=std::max(score.worst_rf,e1);
                    score.worst_rise=std::max(score.worst_rise,*r1);
                    if(e1>250.||*r1>15.)++score.outside;
                    else if(score.outside&&e1<e0&&*r1<*r0)++score.restored;
                }
            }
        }
        survey.schedule({},data,parents,operational,utc,false);
        // Use the latest local fit when predicting its next measurement.
        // The live panels always pass immutable published parents into step.
        // schedule() updates the operational map for external use, while the
        // survey itself applies its checked local fit to each frozen parent.
        const auto window=survey.step(data,parents,station,allowed,utc,5.,receiver);
        // Finish the fit before advancing simulated time by several
        // seconds. Host thread scheduling must not select the next dial.
        if(fleet)survey.finish(data);
        std::optional<std::size_t> current_direct;
        if(window&&window->source!=PassiveSource::ft&&window->source!=PassiveSource::passband&&
           window->index<catalog().size())
            current_direct=window->index;
        const auto reference=current_direct?window->reference_hz:0.;
        if(previous_direct!=current_direct||previous_reference!=reference) {
            if(previous_direct)survey.finish(data);
            dwell_start=utc;
        }
        previous_direct=current_direct;
        previous_reference=reference;
        if(window&&current_direct) {
            const auto& mode=catalog()[*current_direct];
            const int id=mode.norad;
            const auto position=truth.at(id).at(utc,station);
            const double cycle=std::fmod((utc-from)/day,19.);
            const bool scripted_gap=(id==7530&&cycle>=10.&&cycle<12.)||
                (id==44881&&std::fmod((utc-from)/day,7.)>=2.&&std::fmod((utc-from)/day,7.)<2.35)||
                (id==39444&&std::fmod((utc-from)/day,11.)>=5.&&std::fmod((utc-from)/day,11.)<5.5)||
                (id==24278&&std::fmod((utc-from)/day,13.)>=8.&&std::fmod((utc-from)/day,13.)<8.4);
            // TO-108's reported carrier is intermittent on a seconds-scale
            // cycle. Model only a sparse received carrier observation here;
            // this is not an RF waveform or a decoded FT4/telemetry packet.
            const bool emission_window=id!=44881||std::fmod(utc+(shifted?4.75:1.25),7.)<2.;
            // Deterministic weak-signal dropout, independent of orbital truth.
            const auto phase=static_cast<unsigned>(std::fmod(std::floor(utc/2.)+(shifted?7.:0.),17.));
            const bool faded=fleet&&((id==25544&&phase%5!=0)||(id==27607&&phase%4==0));
            if(position&&position->elevation_deg>=5.&&!scripted_gap&&!faded&&emission_window&&utc-dwell_start>=2.&&
               utc-last_signal[id]>=1.) {
                const double bias=(id==44909?-2600.:id==7530?0.:id==39444?220.:
                                   id==44881?-460.:id==43803?95.:id==27607?160.:-80.)+
                    (fleet?2.5:0.8)*std::sin(2*std::numbers::pi*(utc-from)/(31*day));
                // The synthetic source is a predeclared satellite emission,
                // not the receiver's selected tuning reference. In
                // particular, TO-108 has two candidate carrier frequencies:
                // this fixture emits only the published primary one (145.910
                // MHz), so a 145.890 MHz receiver visit gets no observation.
                const double reference=mode.fm_only?mode.downlink_hz:mode.selected_beacon_hz();
                check(reference>0,"missing synthetic reference");
                const double observed_rf=reference*(1.-position->range_rate_km_s/c)+bias;
                const double audio=observed_rf-window->plan.rx_dial_hz;
                const bool in_aperture=(window->source==PassiveSource::cw)?
                    std::abs(audio-1550.)<360.:(audio>=700.&&audio<=2300.);
                if(in_aperture) {
                    // Deterministic fading and receiver noise floor variation.
                    // SNR describes an already-found carrier observation; it
                    // does not imply this fixture decodes the underlying mode.
                    const double ripple=2.2*std::sin(2*std::numbers::pi*utc/43.)+
                                        1.1*std::sin(2*std::numbers::pi*utc/17.);
                    const double snr=fleet?std::clamp((id==25544||id==27607?8.5:11.5)+ripple,
                                                       2.5,17.):12.;
                    Detection d{Detection::power,utc,audio,snr};
                    d.level=SignalLevel{d.snr_db,d.snr_db-1.,d.snr_db+1.,0.5,2400.,1.};
                    d.center_probe=window->probe;
                    survey.observe(Reception{*current_direct,window->plan.rx_dial_hz,std::move(d),{}},utc);
                    last_signal[id]=utc;
                    ++totals[id].observations;
                }
            }
        }
        const double elapsed=window?(window->blind?4.:2.):10.;
        if(overlap)overlap_seconds+=elapsed;
        utc+=elapsed;
    }
    survey.finish(data);
    for(const auto id:ids) {
        const auto& result=totals[id];
        std::cout<<catalog()[indexes.at(id)].name<<" shared-radio maintenance · "<<result.observations
                 <<" beacon readings · 2 s retune settling · "<<result.checked<<" heldouts · "<<result.improved
                 <<" improved · mean Doppler "<<result.raw/std::max(1,result.checked)<<"/"
                 <<result.kept/std::max(1,result.checked)<<" Hz · mean rise error "
                 <<result.raw_rise/std::max(1,result.checked-result.missed_rises)<<"/"
                 <<result.kept_rise/std::max(1,result.checked-result.missed_rises)<<" s · "
                 <<result.missed_rises<<" missed rises · "<<result.missing<<" invalid · worst "
                 <<result.worst_rf<<" Hz / "<<result.worst_rise<<" s · outside 250 Hz or 15 s "
                 <<result.outside<<" · later recovered "<<result.restored<<" · short-term "<<result.short_term<<'\n';
    }
    std::cout<<"shared-radio overlapping pass opportunities · "<<overlap_windows
             <<" intervals · "<<overlap_seconds<<" sampled seconds\n";
    check(overlap_windows>0&&overlap_seconds>0.,"fixture did not exercise overlapping passes");
    for(const auto id:ids) {
        const auto& result=totals[id];
        check(result.observations>(fleet?8:20),"shared receiver starved a satellite reference");
        check(result.checked>=(fleet?9:3),"too few shared-radio heldout passes");
        // Keeping every prediction within 1 Hz and 1 second is preferable
        // to chasing source wander when the publication is already accurate.
        const bool accurate=fleet&&result.worst_rf<1.&&result.worst_rise<1.;
        const bool improved=result.improved>result.checked/2&&result.kept<result.raw&&
                            result.kept_rise<result.raw_rise;
        if(fleet)check(!result.outside,"a held-out LEO pass was outside the tuning or time margin");
        check(result.missing==0&&result.missed_rises==0&&(accurate||improved),
              (fleet?"all-satellite passive surveys did not maintain a trajectory":
                     "competing passive surveys did not maintain an orbit"));
    }
}
}

int main(int argc,char** argv) try {
    const bool year=argc>1&&std::string_view(argv[1])=="--year";
    const auto rows=archive();
    if(argc>1&&std::string_view(argv[1])=="--cold") {
        // Start the receiver with no observations and a 330-day-old TLE.
        // Compare four future passes, before admitting any measurements
        // from the pass being scored. No visibility oracle in the survey.
        for(int id:{44909,24278}) {
            const auto r=replay(id,rows.at(id),359,0,0,330);
            check(r.matched==4&&r.renewed==4&&!r.missed_pass&&!r.acquisition_losses&&
                  r.maintained_sum<r.raw_sum&&r.kept_peak<r.raw_peak&&r.kept_start<r.raw_start,
                  "cold acquisition did not restore pass and Doppler forecasts");
        }
        return 0;
    }
    if(argc>1&&std::string_view(argv[1])=="--constellation") {
        constexpr std::array ids{44909,24278,7530};
        constellation_replay(rows,ids);
        return 0;
    }
    const bool shifted=argc>1&&std::string_view(argv[1])=="--fleet-shifted";
    if(shifted||(argc>1&&std::string_view(argv[1])=="--fleet")) {
        constexpr std::array ids{44909,24278,7530,43803,39444,44881,27607,25544};
        constellation_replay(rows,ids,true,shifted);
        return 0;
    }
    // The short default exercises long aging and outage without turning the
    // ordinary unit suite into an expensive year-long campaign. --year covers
    // the full frozen 2020 series and its held-out update history.
    const int days=year?365:70;
    const auto rs=replay(44909,rows.at(44909),days,21,3);
    const auto fo=replay(24278,rows.at(24278),days,21,3);
    check(rs.observations>0&&fo.observations>0,"no direct-beacon evidence reached maintenance");
    for(const auto& r:{rs,fo}) {
        check(r.matched>=(year?40:8),"too few weekly check passes");
        check(!r.missed_pass&&!r.acquisition_losses,"lost a predicted rise or RF aperture");
        check(r.renewed>r.matched/2&&r.maintained_sum<r.raw_sum&&r.kept_peak<r.raw_peak&&
              r.kept_start<r.raw_start,"maintenance did not improve held-out passes");
    }
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
