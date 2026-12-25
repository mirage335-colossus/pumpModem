#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/beacon_history.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/downlink.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/storage.hpp"
#include "datapump/satellite/traffic.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace datapump::satellite;
namespace {
constexpr char line1[] = "1 44909U 19096E   20121.19801016  .00000010  00000-0  00000+0 0  9993";
constexpr char line2[] = "2 44909  82.5240  27.3787 0217431 339.6534  19.6000 12.79706684 16018";
constexpr double beacon = 435605000;
constexpr double c = 299792.458;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
void scan() {
    const auto modes=catalog();
    for(const auto& mode:modes) {
        for(double q:{1.-30e-6,1.,1.+30e-6}) {
            if(mode.beacon_only) {
                check(!downlink_candidate(mode,mode.downlink_hz*q,q,false),"CW treated as a relay");
                continue;
            }
            const double low=mode.downlink_hz-mode.bandwidth_hz/2;
            const double high=mode.downlink_hz+mode.bandwidth_hz/2;
            for(double rf:{low,high}) {
                check(downlink_candidate(mode,rf*q,q,false)&&downlink_candidate(mode,rf*q,q,true),
                      "Doppler-shifted passband edge lost");
                check(downlink_candidate(mode,(rf+5000)*q,q,false,5000.),
                      "calibrated receive window discarded at evidence gate");
            }
            check(!downlink_candidate(mode,(high+8000)*q,q,false),"unrelated high RF accepted");
            if(mode.norad==44909)
                check(downlink_candidate(mode,(low-2642)*q,q,false)&&
                      blind_downlink(mode,1000).contains((low-2642)*q)&&
                      !downlink_candidate(mode,beacon*q,q,false),"RS-44 field edge or unrelated beacon");
            else if(!mode.fm_only)
                check(!downlink_candidate(mode,(low-2642)*q,q,false),"RS-44 offset leaked to another mode");
            if(mode.fm_only) {
                check(downlink_candidate(mode,(high+5000)*q,q,false)==(mode.norad==27607)&&
                      !downlink_candidate(mode,(high+2500)*q,q,false,5000.),
                      "FM alternate alias or unobserved gap accepted");
            }
        }
    }
    const auto to=std::ranges::find(modes,44881,&Mode::norad);
    const auto jo=std::ranges::find(modes,43803,&Mode::norad);
    check(jo!=modes.end()&&follow_beacon_hz(*jo,0)==145840000&&
          follow_beacon_hz(*jo,30)==145840000&&nearest_beacon_hz(*jo,145840100)==145840000&&
          scan_beacon_hz(*jo,0)==0&&scan_beacon_hz(*jo,40)==0&&
          !direct_carrier(*jo),"historical JO-97 reference must be opt-in only");
    check(to!=modes.end()&&follow_beacon_hz(*to,29.99)==145910000&&
          follow_beacon_hz(*to,30)==145890000&&follow_beacon_hz(*to,60)==145910000,
          "TO-108 did not visit both reported carriers");
    for(const double rf:{145910000.,145890000.}) {
        for(double delta=-4850;delta<=4850;delta+=250) {
            bool covered=false;
            for(int k=0;k<40;++k)
                covered|=std::abs(scan_beacon_hz(*to,40.*k)-rf-delta)<1000;
            check(covered&&nearest_beacon_hz(*to,rf+delta)==rf,"secondary scan skipped a Doppler tile");
        }
    }
    for(const auto& mode:catalog())if(mode.fm_only) {
        const double nominal=scan_center_hz(mode,0);
        check(nominal==mode.downlink_hz&&scan_center_hz(mode,39)==nominal&&
              scan_center_hz(mode,40)!=nominal,"FM channel dwell");
        std::vector<double> fm;
        for(int k=0;k<100;++k)fm.push_back(scan_center_hz(mode,40.*k));
        for(double shift:{-30e-6,-15e-6,0.,15e-6,30e-6})
            check(std::ranges::any_of(fm,[&](double hz) {
                return std::abs(hz-mode.downlink_hz*(1+shift))<1000;
            }),"FM scan missed Doppler interval");
        if(mode.norad==27607) {
            check(fm[1]==436800000.,"SO-50 alternate was not visited early");
            for(double shift:{-30e-6,0.,30e-6})
                check(std::ranges::any_of(fm,[&](double hz) {
                    return std::abs(hz-436800000.*(1+shift))<1000;
                }),"SO-50 alternate Doppler interval was not covered");
        }
        check(scan_center_hz(mode,std::numeric_limits<double>::quiet_NaN())==0&&
              scan_beacon_hz(mode,0)==0,"FM scan invented a beacon");
    }
    Mode m{44909, "RS-44", 145965000, 435640000, 60000, true, beacon, ""};
    auto first = scan_center_hz(m, 0);
    check(first == beacon, "first beacon dwell");
    check(scan_center_hz(m, 39) == first && scan_center_hz(m, 40) != first,
          "40-second dwell");
    std::vector<double> tiles;
    for (int k = 0; k < 60; ++k) tiles.push_back(scan_center_hz(m, 40.0 * k));
    std::sort(tiles.begin(), tiles.end());
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    check(tiles.size() > 35, "scan covers Doppler-expanded passband");
    Mode separated{1, "separate beacon", 145000000, 435000000, 12000,
                   false, 436000000, ""};
    tiles.clear();
    for (int k=0; k<1200; ++k) tiles.push_back(scan_center_hz(separated, 40.0*k));
    for (double f : {435000000.0-6000-435000000.0*30e-6,
                     435000000.0+6000+435000000.0*30e-6,
                     436000000.0*(1-30e-6),436000000.0*(1+30e-6)}) {
        check(std::any_of(tiles.begin(),tiles.end(),[&](double x) {return std::abs(x-f)<1200;}),
              "scan covers separate beacon and passband Doppler limits");
    }
    check(scan_center_hz(m, std::numeric_limits<double>::quiet_NaN()) == 0, "invalid time");
    // Both scan routes must cover the field-offset beacon even at the
    // geometric Doppler extremes. Keep the nominal relay in the sweep too.
    std::vector<double> pass_tiles,beacon_tiles;
    for(int k=0;k<1200;++k) {
        pass_tiles.push_back(scan_center_hz(m,40.*k));
        beacon_tiles.push_back(scan_beacon_hz(m,40.*k));
    }
    for(double doppler:{-30e-6,-15e-6,0.,15e-6,30e-6})
        for(double bias:{-3100.,-2603.,-1900.,-1400.,0.,500.}) {
            const double rf=beacon*(1+doppler)+bias;
            for(const auto* sweep:{&pass_tiles,&beacon_tiles})
                check(std::ranges::any_of(*sweep,[&](double dial){return std::abs(dial-rf)<1000;}),
                      "RS-44 scan missed displaced Doppler edge");
        }
    tiles.clear();
    for (int k=0;k<200;++k) tiles.push_back(scan_beacon_hz(separated,40.0*k));
    for (double f : {436000000.0-(436000000.0*30e-6+500),
                     436000000.0+(436000000.0*30e-6+500),436000000.0}) {
        check(std::any_of(tiles.begin(),tiles.end(),[&](double x) {return std::abs(x-f)<1200;}),
              "beacon-only sweep covers Doppler and guard");
    }
    separated.beacon_hz=0;
    check(scan_beacon_hz(separated,0)==0 &&
          scan_beacon_hz(m,std::numeric_limits<double>::quiet_NaN())==0,
          "missing beacon or invalid time");
}
void compare_incumbent(const Orbit& orbit, Site site, Adjustment truth,
                       const std::vector<std::pair<double,double>>& samples, double previous) {
    const auto [at, rf] = samples.back();
    const auto anchored = [&](double utc) {
        return Adjustment{truth.shift_seconds + truth.rate * (utc - truth.reference_utc),
                          truth.rate, utc};
    };
    const auto trial = [&](std::optional<Adjustment> prior, double frequency = beacon) {
        const auto measured = [&](double hz) { return (hz - 42) * (frequency / beacon) + 42; };
        Recovery r;
        for (const auto& [utc, hz] : samples)
            if (utc < at) r.seed(orbit, site, frequency, utc, measured(hz));
        check(r.ready_passes() == 3, "premature ready pass");
        auto fit = r.prepare(orbit, site, frequency, at, measured(rf), prior);
        check(r.ready_passes() == 4, "missing ready holdout");
        return fit;
    };
    // Identical training and holdout samples, only the prior differs.
    const auto exact = anchored(previous);
    const auto keep = trial(exact);
    check(bool(keep), "no later validation of incumbent");
    const auto retained = keep();
    check(retained && retained->reference_utc == exact.reference_utc &&
          retained->rate == exact.rate && retained->shift_seconds == exact.shift_seconds,
          "replaced or refreshed an unbeaten forecast");
    auto poorer = exact;
    poorer.shift_seconds += .25;
    const auto improve = trial(poorer);
    const auto better = improve ? improve() : std::nullopt;
    check(better && better->reference_utc == at, "failed to improve a poorer forecast");
    check(!trial(anchored(at - 15)), "reused a pass that validated the incumbent");
    const auto stale = trial(anchored(at - 8 * 86400));
    const auto refreshed = stale ? stale() : std::nullopt;
    check(refreshed && refreshed->reference_utc == at, "expired correction blocked fresh fit");

    // At a synthetic 10 m carrier, several phase alternatives lie within
    // the ambiguity gate. The same observations still test a known track.
    const auto ambiguous = trial({}, 29500000);
    check(ambiguous && !ambiguous(), "accepted an ambiguous phase solution");
    const auto verify = trial(exact, 29500000);
    const auto valid = verify ? verify() : std::nullopt;
    check(valid && valid->reference_utc == exact.reference_utc,
          "ambiguous new search erased a verified forecast");
}
void beacon_handoff() {
    const Orbit orbit(line1,line2);
    const auto& mode=*std::ranges::find(catalog(),44909,&Mode::norad);
    const Site site{30,-97,0};
    Predictions data;
    data.site=site;
    data.elements.emplace(mode.norad,Elements{line1,line2});
    data.bind_receiver(123);
    Recovery manual,survey;
    BeaconTrack track(mode.norad,beacon);
    const double start=orbit.epoch_utc();
    const auto submit=[&](Recovery& owner,double t,bool scan) {
        return submit_beacon_measurement(owner,data,orbit,site,mode,track,t,beacon-2600.,
                                         123,scan,true);
    };
    // The motion screen precedes this helper. Alternate the owners every
    // measurement, including within a partially observed validation arc.
    for(int pass=0;pass<5;++pass)for(int k=0;k<3;++k) {
        const bool scan=(3*pass+k)%2;
        auto fit=submit(scan?survey:manual,start+7000*pass+8*k,scan);
        check(bool(fit)==(pass==4&&k==2),"handoff dropped samples or repeated a holdout");
    }
    auto& records=data.observations.at(mode.norad);
    check(records.size()==15&&manual.ready_passes()==5,"split arc lost between owners");
    for(std::size_t k=0;k<records.size();++k)
        check(records[k].receiver_tag==(k%2?0:123),"handoff promoted a blind search hit");
    const double end=records.back().utc;
    check(synchronize_beacon_history(survey,data,orbit,site,mode,end,123)&&
          survey.samples()==manual.samples(),"display did not inherit recent arcs");
    const auto saved=records;
    check(!submit(survey,end-8,true)&&records==saved&&
          !synchronize_beacon_history(survey,data,orbit,site,mode,end-8,123)&&
          survey.samples()==manual.samples(),"delayed measurement truncated newer evidence");
    check(!submit(survey,end+8,true),"other owner reused an already tested holdout");
    for(int pass=5;pass<12;++pass)for(int k=0;k<40;++k)
        submit(k%2?manual:survey,start+7000*pass+4*k,false);
    check(records.size()==96&&manual.ready_passes()==6&&
          records.front().utc==start+6*7000,"handoff defeated bounded decimation");

    const auto before=records;
    const double next=records.back().utc+10;
    auto altered=orbit.gp();
    altered.mean_anomaly_deg+=1;
    const Orbit sibling(altered);
    for(const auto& parent:{orbit,sibling})
        submit_beacon_measurement(manual,data,parent,site,mode,track,next,beacon,
                                   parent.same_propagator(orbit)?444:123,false,true);
    check(records==before,"foreign receiver or same-epoch parent changed evidence");
    manual.seed(sibling,site,beacon,next,beacon);
    check(manual.samples().size()==1,"same-epoch replacement retained old training data");
    data.bind_receiver(444);
    submit_beacon_measurement(survey,data,orbit,site,mode,track,next,beacon,444,false,true);
    check(data.observations.at(mode.norad).size()==1&&survey.samples().size()==1,
          "stale private history reappeared on a new receiver");
}
void rolling_renewal() {
    Orbit orbit(line1,line2);
    Site site{40,-78,0};
    constexpr double frequency=beacon;
    const Adjustment truth{240.,.00007,orbit.epoch_utc()};
    Recovery recovery;
    std::optional<Adjustment> incumbent;
    double last_pass=0;
    int pass_count=0,renewals=0;
    for(int day=1;day<=28;++day) {
        const double begin=orbit.epoch_utc()+day*86400.;
        double first=0;
        for(double t=begin;t<begin+86400;t+=30) {
            const auto p=adjusted_position(orbit,t,site,truth);
            if(p&&p->elevation_deg>20&&t>last_pass+1800) {first=t;break;}
        }
        if(!first)continue;
        bool complete=true;
        for(int j=0;j<3;++j) {
            const double t=first+j*12.;
            const auto p=adjusted_position(orbit,t,site,truth);
            if(!p||p->elevation_deg<5) {complete=false;break;}
            const double rf=frequency*(1-p->range_rate_km_s/c)+42;
            auto job=recovery.prepare(orbit,site,frequency,t,rf,incumbent);
            if(job)if(auto fit=job()) {
                if(incumbent&&fit->reference_utc>incumbent->reference_utc)++renewals;
                incumbent=fit;
            }
        }
        if(complete) {
            ++pass_count;
            last_pass=first+24;
        }
    }
    check(pass_count>=20&&incumbent&&renewals>=2&&
          incumbent->current(orbit.epoch_utc()+28*86400.),
          "validated rolling observations did not maintain the correction for four weeks");
}
void ambiguous_does_not_renew() {
    Orbit orbit(line1,line2);
    Site site{40,-78,0};
    constexpr double frequency=29500000.;
    Adjustment incumbent{240.,.00007,orbit.epoch_utc()+86400.};
    Recovery recovery;
    double last_pass=0;
    int pass_count=0;
    std::optional<Adjustment> returned;
    for(int day=1;day<=5;++day) {
        const double begin=orbit.epoch_utc()+day*86400.;
        double first=0;
        for(double t=begin;t<begin+86400;t+=30) {
            const auto p=adjusted_position(orbit,t,site,incumbent);
            if(p&&p->elevation_deg>20&&t>last_pass+1800) {first=t;break;}
        }
        if(!first)continue;
        for(int j=0;j<3;++j) {
            const double t=first+j*12.;
            const auto p=adjusted_position(orbit,t,site,incumbent);
            if(!p||p->elevation_deg<5)continue;
            const double rf=frequency*(1-p->range_rate_km_s/c)+42;
            auto job=recovery.prepare(orbit,site,frequency,t,rf,incumbent);
            if(job)returned=job();
        }
        ++pass_count;
        last_pass=first+24;
        if(day==3) {
            const double reference=last_pass;
            incumbent.shift_seconds+=incumbent.rate*(reference-incumbent.reference_utc);
            incumbent.reference_utc=reference;
        }
    }
    check(pass_count==5&&returned&&returned->reference_utc==incumbent.reference_utc&&
          returned->shift_seconds==incumbent.shift_seconds&&returned->rate==incumbent.rate,
          "ambiguous low-frequency orbit fit renewed a correction");
}
void recovery() {
    Orbit orbit(line1, line2);
    Site site{40,-78,0};
    Adjustment truth{240, 0.00007, orbit.epoch_utc()};
    Recovery recovery;
    Recovery named_offset;
    Recovery restored;
    Recovery inconsistent;
    Predictions forecast;
    bool retired=false;
    Recovery::Fit detached;
    double holdout_utc = 0;
    std::vector<std::pair<double,double>> saved;
    check(!recovery.observe(orbit,site,beacon,orbit.epoch_utc(),beacon+100000),
          "out of band observation");
    check(!adjusted_position(orbit, 1, {91,0,0}, truth), "invalid site");
    std::optional<Adjustment> result;
    std::optional<Adjustment> named_result;
    double t = orbit.epoch_utc() + 86400;
    int passes = 0;
    while (passes < 5 && t < orbit.epoch_utc() + 12*86400) {
        auto p = adjusted_position(orbit,t,site,truth);
        if (p && p->elevation_deg > 15) {
            int samples = 0;
            for (int j=0; j<9; ++j) {
                double at=t + 15*j;
                auto q=adjusted_position(orbit,at,site,truth);
                if (!q || q->elevation_deg < 0) break;
                ++samples;
                const double rf=beacon*(1-q->range_rate_km_s/c)+42;
                // Four mutually consistent passes, then a conflicting one.
                // A single fresh observation must not erase a validated fit.
                std::optional<Adjustment> prior;
                if (forecast.adjustments.contains(44909)) prior=forecast.adjustments.at(44909);
                auto validate=inconsistent.prepare(orbit,site,beacon,at,rf+(passes==4?400:0),prior);
                if(validate) {
                    auto candidate=validate();
                    const bool changed=forecast.finish_validation(44909,candidate);
                    if(passes==4&&changed&&!candidate)retired=true;
                }
                if(passes==4&&j==0)
                    check(forecast.adjustments.contains(44909),"premature validation expiry");
                auto value = recovery.observe(orbit,site,beacon,at,
                    rf);
                if (value) result=value;
                if(auto shifted=named_offset.observe(orbit,site,beacon,at,
                        rf-42+rs44_reference_rx_trim_hz))named_result=shifted;
                if (passes<3) saved.emplace_back(at,rf);
                else if (passes==3) {
                    if (j==0) {
                        for (auto it=saved.rbegin();it!=saved.rend();++it)
                            restored.seed(orbit,site,beacon,it->first,it->second);
                        const auto values=restored.samples();
                        check(values.size()==saved.size() &&
                              std::is_sorted(values.begin(),values.end()),"sorted restored samples");
                    }
                    if (!detached) {
                        detached=restored.prepare(orbit,site,beacon,at,rf);
                        if(detached) {
                            compare_incumbent(orbit,site,truth,restored.samples(),saved.back().first);
                            holdout_utc=at;
                            restored.reset();
                        }
                    }
                }
            }
            if (samples >= 3) {
                ++passes;
                t += 1800;
            } else t += 60;
        } else t += 60;
    }
    check(passes >= 4, "synthetic pass generation");
    check(result.has_value(), "validated correction");
    check(named_result.has_value(),"field-observed beacon offset blocked orbital validation");
    check(retired&&forecast.adjustments.empty(),"rejected later pass retained a correction");
    const auto spread=recovery.spread(orbit,*result,0);
    const auto displaced=named_offset.spread(orbit,*named_result,0);
    check(spread&&displaced&&spread->seconds>0&&spread->rate>0&&
          std::abs(spread->seconds-displaced->seconds)<.01&&
          !inconsistent.spread(orbit,*result,0),
          "A fixed receiver offset distorted the spread or a conflicting holdout narrowed it");
    check(bool(detached),"restored training data prepares a fit");
    const auto restored_result=detached();
    check(restored_result.has_value(),"detached fit survives reset");
    check(restored_result->reference_utc==holdout_utc,"fit freshness starts at holdout");
    const double future=t+3600;
    auto predicted=adjusted_position(orbit,future,site,*result);
    auto actual=adjusted_position(orbit,future,site,truth);
    check(predicted && actual, "future position");
    check(std::abs(predicted->range_rate_km_s-actual->range_rate_km_s)*beacon/c < 20,
          "future Doppler forecast");
    const auto named_future=adjusted_position(orbit,future,site,*named_result);
    check(named_future&&std::abs(named_future->range_rate_km_s-actual->range_rate_km_s)*beacon/c<20,
          "constant receiver offset changed future Doppler forecast");
    const auto restored_future=adjusted_position(orbit,future,site,*restored_result);
    check(restored_future&&std::abs(restored_future->range_rate_km_s-actual->range_rate_km_s)*beacon/c<20,
          "reanchored detached fit preserves future trajectory");
    recovery.reset();
    check(!recovery.observe(orbit,site,beacon,t,beacon), "reset clears observations");
}
void better_baseline() {
    // Give three training passes a small phase-shaped measurement error.
    // The frozen baseline bias then predicts the fourth pass more accurately
    // than the phase fit, even though both meet the absolute error gates.
    Orbit orbit(line1,line2);
    Site site{40,-78,0};
    Recovery r, with_prior;
    int passes=0,training=0;
    double sum=0;
    Recovery::Fit fitted, compared;
    Adjustment prior{.15,0,orbit.epoch_utc()};
    for(double t=orbit.epoch_utc()+86400;passes<4&&t<orbit.epoch_utc()+10*86400;t+=60) {
        auto p=orbit.at(t,site);
        if(!p||p->elevation_deg<15)continue;
        for(int j=0;j<9;++j) {
            const double at=t+15*j;
            const auto reference=orbit.at(at,site);
            const auto shifted=adjusted_position(orbit,at,site,{.15,0,at});
            check(reference&&shifted,"missing baseline test orbit");
            const double ideal=beacon*(1-reference->range_rate_km_s/c);
            double rf;
            if(passes<3) {
                rf=beacon*(1-shifted->range_rate_km_s/c)+42;
                sum+=rf-ideal;
                ++training;
                prior.reference_utc=at;
            } else rf=ideal+sum/training+.01*(j%2?1:-1);
            if(auto fit=r.prepare(orbit,site,beacon,at,rf))fitted=std::move(fit);
            if(auto fit=with_prior.prepare(orbit,site,beacon,at,rf,prior))compared=std::move(fit);
        }
        ++passes;
        t+=1800;
    }
    check(fitted&&!fitted(),"accepted a phase fit worse than the original forecast");
    check(compared&&!compared(),"kept an incumbent worse than the original forecast");
}
void false_association() {
    Orbit orbit(line1,line2);
    Site site{40,-78,0};
    Recovery r;
    bool accepted=false;
    int passes=0;
    for (double t=orbit.epoch_utc()+86400; passes<5 && t<orbit.epoch_utc()+10*86400; t+=60) {
        auto p=orbit.at(t,site);
        if (!p || p->elevation_deg < 25) continue;
        for (int j=0;j<7;++j) {
            // A moving but unrelated tone. The frequency is not a beacon
            // Doppler curve and should not pass the independent holdout.
            double rf=beacon+400*std::sin(0.09*j+1.7*passes)+40*j*j;
            if (r.observe(orbit,site,beacon,t+j*12,rf)) accepted=true;
        }
        ++passes;
        t+=1800;
    }
    check(passes>=4 && !accepted,"reject unrelated frequency tracks");
}
void long_passes() {
    const auto el=builtin_elements().at(44909);
    Orbit orbit(el.line1,el.line2);
    Site site{30.5129,-97.8187,0};
    Recovery r;
    // Early and late measurements on each of two long RS-44 passes.
    // Formerly the 20 minute cut split both into two independent visits.
    for (double rise : {1797821084.,1797989931.}) {
        for (double offset : {10.,18.,26.,1240.,1248.,1256.}) {
            const double t=rise+offset;
            const auto p=adjusted_position(orbit,t,site,{5,0,t});
            check(p&&p->elevation_deg>0,"missing long-pass visibility");
            const auto rf=435605000.*(1-p->range_rate_km_s/299792.458);
            check(!r.prepare(orbit,site,435605000.,t,rf),"two physical passes authorized a fit");
        }
    }
    check(r.ready_passes()==2,"counted one long pass twice");
    // A single orphaned arc may help steer another survey, but cannot
    // supply an operational phase or bypass any holdout.
    for(double delta:{0.,-280.,315.}) {
        Recovery lost;
        const double arc=1797821084.+590.-delta;
        for(int j=0;j<8;++j) {
            const double utc=arc+8.*j;
            const auto p=adjusted_position(orbit,utc,site,{delta,0.,arc});
            check(p&&p->elevation_deg>5.,"lost-pass fixture");
            const double rf=435605000.*(1.-p->range_rate_km_s/299792.458)-2600.;
            check(!lost.prepare(orbit,site,435605000.,utc,rf),"one arc authorized a correction");
        }
        const auto hint=lost.search_phase(orbit,arc);
        check(delta==0?!hint:hint&&std::abs(*hint-delta)<.2,
              "unambiguous missing pass did not guide the receiver");
        check(!lost.search_phase(orbit,arc+48.),"partial arc authorized search steering");
    }
}
void restored_rejection() {
    const auto el=builtin_elements().at(44909);
    Orbit orbit(el.line1,el.line2);
    Site site{30.5129,-97.8187,0};
    Recovery original,resumed;
    const auto sample=[&](Recovery& r,double t,double error) {
        const auto p=adjusted_position(orbit,t,site,{5,0,t});
        return r.prepare(orbit,site,435605000.,t,435605000.*(1-p->range_rate_km_s/299792.458)+42+error);
    };
    Recovery::Fit first;
    for(double start:{1800138450.,1800145260.,1800183570.,1800190350.})
        for(double dt:{0.,8.,16.})
            first=sample(original,start+dt,start==1800190350.?400:0);
    check(first&&!first(),"missing rejected holdout");
    const auto stored=original.samples();
    for(auto it=stored.rbegin();it!=stored.rend();++it)
        resumed.seed(orbit,site,435605000.,it->first,it->second);
    check(!sample(original,1800190374.,400)&&!sample(resumed,1800190374.,400),
          "restart allowed a second fit on a rejected holdout");
    for(double dt:{0.,8.,16.})first=sample(resumed,1800226290.+dt,0);
    check(bool(first),"restored rejection blocked the next physical pass");
}
void regional_validation() {
    const auto tle=builtin_elements().at(44909);
    Orbit orbit(tle.line1,tle.line2);
    const Site center{30.5129,-97.8187,0};
    auto trial=[&](Site actual,int corrupt) {
        Recovery r;
        Recovery::Fit fit;
        int visit=0;
        for(double t:{1800138450.,1800145260.,1800183570.,1800190350.,1800226290.}) {
            ++visit;
            for(double dt:{0.,8.,16.,24.}) {
                const auto p=adjusted_position(orbit,t+dt,actual,simulated_orbit_error(orbit,t+dt));
                const double rf=beacon*(1-p->range_rate_km_s/c)+42+(visit==corrupt?20:0);
                auto job=r.prepare(orbit,center,beacon,t+dt,rf,{},5);
                if(job) {
                    check(visit==5&&!fit,"early or repeated regional validation");
                    fit=std::move(job);
                }
            }
        }
        check(bool(fit),"no regional attempt after five eligible visits");
        Recovery restored;
        for(const auto& [t,rf]:r.samples())restored.seed(orbit,center,beacon,t,rf);
        check(!restored.prepare(orbit,center,beacon,1800226322.,beacon,{},5),
              "restarted a completed regional comparison");
        return fit();
    };
    // Geographic uncertainty need not defeat a real improvement. Check
    // small displacements in each axis, independent of the simulated disk.
    for(Site actual: {Site{center.latitude_deg+.003,center.longitude_deg,0},
                      Site{center.latitude_deg,center.longitude_deg+.003,0}}) {
        const auto fit=trial(actual,0);
        check(fit&&fit->reference_utc==1800226306.,"lost a valid regional correction");
        const double later=1800233070.;
        const auto physical=adjusted_position(orbit,later,actual,simulated_orbit_error(orbit,later));
        const auto predicted=adjusted_position(orbit,later,center,*fit);
        check(std::abs(predicted->range_rate_km_s-physical->range_rate_km_s)*beacon/c<10,
              "regional fit lost the next independent pass");
    }
    // One 20 Hz error can be hidden by pooling two equal-sized holdouts.
    check(!trial(center,4)&&!trial(center,5),"failed validation pass hidden by averaging or refitting");
}
void persistence() {
    Orbit orbit(line1,line2);
    Site site{40,-78,0};
    Recovery r;
    double t=orbit.epoch_utc();
    for (int pass=0;pass<9;++pass)
        for (int j=0;j<24;++j)
            r.seed(orbit,site,beacon,t+pass*6000+j*8,beacon+j);
    auto samples=r.samples();
    check(samples.size()==96 && std::is_sorted(samples.begin(),samples.end()),
          "bounded chronological retained samples");
    check(r.ready_passes()==6, "bounded ready pass count");
    check(!r.observe(orbit,site,beacon,samples.back().first,beacon),
          "duplicate live input");
    r.seed(orbit,{41,-78,0},beacon,t,beacon);
    check(r.samples().size()==1 && r.ready_passes()==0,"changed site resets history");
    r.reset();
    check(r.samples().empty(),"reset clears persisted samples");
    for(int pass=0;pass<10;++pass)
        for(int j=0;j<(pass%2?2:4);++j)
            r.seed(orbit,site,beacon,t+pass*6000+j*8,beacon-5*j);
    const auto complete=r.samples(Recovery::History::complete);
    check(r.ready_passes()==5&&complete.size()==20&&r.samples().size()==22&&
          complete.front().first==t&&complete.back().first==t+8*6000+24,
          "brief glimpses displaced usable training or validation passes");
    check(bool(r.prepare(orbit,site,beacon,t+9*6000+16,beacon-10,{},5))&&
          r.ready_passes()==6&&r.samples(Recovery::History::complete)==r.samples(),
          "open partial pass could not mature into a fresh holdout");
}
void relay_learning() {
    // Real JO-97 geometry, with controlled, decoded-like slope measurements.
    // No CW reference exists here. Each sender is free to change its absolute
    // tuning, and the observing dial moves on every burst.
    const auto& mode=catalog()[1];
    const auto el=builtin_elements().at(mode.norad);
    const Orbit orbit(el.line1,el.line2);
    const Site site{30.5129,-97.8187,0};
    const double peaks[]={1800031720.,1800074765.,1800115950.,1800159000.,1800205740.,1800243240.};
    enum Scene { diverse, one_sender, seen_only, bias, one_side, wrong_fourth,
                 wrong_fifth, distant_site, impossible_grid, uncertain, no_fit, reversed };
    const auto trial=[&](Scene scene) {
        RelayTracking tracker;
        for(int j=0;j<5;++j) {
            for(int k=0;k<9;++k) {
                const double t=peaks[j]+(scene==one_side?-140.:-80.)+k*(scene==one_side?9.:20.);
                const auto kind=k%2?Detection::ft4:Detection::ft8;
                const double h=RelayTracking::half_interval(kind);
                const auto slope=[&](double seconds) {
                    const auto a=Adjustment{seconds,0,t};
                    const auto before=adjusted_position(orbit,t-h,site,a);
                    const auto after=adjusted_position(orbit,t+h,site,a);
                    return -mode.downlink_hz*(after->range_rate_km_s-before->range_rate_km_s)/(2*h*c);
                };
                const bool altered=(j==3&&scene==wrong_fourth)||(j==4&&scene==wrong_fifth);
                // The same bad caller repeats four times per pass. All other
                // calls on a usable shoulder get equal weight per caller.
                const auto caller=k%2||scene==one_sender?1u:unsigned((scene==seen_only?0:j)*10+k+2);
                const double shift=scene==bias?0.:altered?-4.:scene==reversed?-5.:5.;
                const double dial=slope(0)+.1*k;
                const double error=scene==bias?.24:k%2?.85:.01*std::sin(t);
                Detection d{kind,t,900.+120*k,0};
                if(scene==impossible_grid)d.qth=Site{-30,82,0};
                d.track=FrequencyTrack{slope(shift)+error-dial,scene==uncertain?.3:.06,20,4,caller};
                if(scene==no_fit)d.track.reset();
                for(int duplicate=0;duplicate<3;++duplicate)
                    tracker.observe(orbit,site,mode,scene==distant_site?25:5,d,dial);
            }
            check(!tracker.correction(peaks[j]+500),"partial FT pass leaked into its own forecast");
            tracker.advance(peaks[j]+3000);
            if(j<4)check(!tracker.correction(peaks[j]+3000),"FT training or single holdout authorized tuning");
        }
        return tracker;
    };
    for(const auto scene:{one_sender,seen_only,bias,one_side,wrong_fourth,wrong_fifth,distant_site,
                         impossible_grid,uncertain,no_fit})
        check(!trial(scene).correction(peaks[5]),"ambiguous, contaminated or repeated FT evidence changed tuning");
    for(const auto scene:{diverse,reversed}) {
        auto tracker=trial(scene);
        const auto fit=tracker.correction(peaks[5]);
        check(fit&&fit->shift_seconds==(scene==diverse?5.:-5.)&&fit->rate==0&&tracker.passes()==5,
              "could not separate common FT phase from repeated biased caller");
        check(!tracker.correction(fit->reference_utc+RelayTracking::lifetime),"FT fit outlived local horizon");
        SurveySetup setup;
        setup.operation="listen";
        setup.site=site;
        setup.enabled.resize(catalog().size());
        setup.enabled[1]=true;
        setup.target=1;
        setup.orbits.emplace(mode.norad,orbit);
        setup.relay_tracks.resize(catalog().size());
        setup.relay_tracks[1]=tracker;
        const auto dial=[&](Adjustment a) {
            auto pos=adjusted_position(orbit,peaks[5],site,a);
            return listening_center_hz(mode)*(1-pos->range_rate_km_s/c)-1550.;
        };
        SurveyScene listening(setup,peaks[5]);
        listening.step();
        check(listening.state().adjustments.empty()&&std::abs(dial(*fit)-dial({}))>20&&
              std::abs(listening.state().rx_hz-dial(*fit))<.01,
              "verified FT fit failed to move only the listening dial");
        const Adjustment direct{.25,0,peaks[5]-120};
        setup.adjustments[mode.norad]=direct;
        SurveyScene anchored(setup,peaks[5]);
        anchored.step();
        check(std::abs(anchored.state().rx_hz-dial(direct))<.01,
              "FT estimate overrode a current direct reference");
        for(int k=0;k<3;++k) {
            const double t=peaks[5]+50+k*8;
            const auto a=orbit.at(t-2,site),b=orbit.at(t+2,site);
            Detection d{Detection::ft4,t,1000,0};
            d.track=FrequencyTrack{0.,.05,20.,4.,unsigned(500+k)};
            tracker.observe(orbit,site,mode,5,d,-mode.downlink_hz*(b->range_rate_km_s-a->range_rate_km_s)/(4*c));
        }
        tracker.advance(peaks[5]+3000);
        check(!tracker.correction(peaks[5]+3000)&&tracker.result()==RelayTracking::rejected,
              "adverse FT evidence did not retire an old correction");
    }
}

void recorded_trajectories() {
    // Rounded dial+audio measurements from rs44-live-reception.md. Give
    // both examples the same illustrative slope uncertainty for this gate.
    const Site rx{30.5129,-97.8187,0};
    const Orbit rs("1 44909U 19096E   26354.85551647  .00000034  00000-0  82694-4 0  9992",
                   "2 44909  82.5202 215.6597 0218417  68.0069 294.4082 12.79750881326226");
    const double times[]{1797828467.981,1797828482.984,1797828497.978};
    const double slopes[]{-15.31,-14.80,-15.02},rf[]{435610477,435610251,435610028};
    const Site dm13{33.5,-117.,0};
    for(int grid:{0,1,2}) {
        RelayTracking stable;
        for(int i:{1,0,2}) { // out-of-order decoder delivery
            Detection d{Detection::ft4,times[i],0,0};
            d.track=FrequencyTrack{slopes[i],.15,0,0,1};
            if(grid==i)d.qth=dm13;
            stable.observe(rs,rx,catalog()[0],5,d,0,rf[i]);
        }
        check(stable.motion_summary().downlink==1&&stable.samples()==3,
              "measured RS-44 sequence lost across retunes or partial grids");
        stable.advance(times[2]+3600);
        check(!stable.correction(times[2]+3600)&&!stable.passes(),"one caller generated a fit");
        stable.advance(times[2]+8*86400);
        check(!stable.motion_summary().downlink,"old caller diagnosis did not expire");
    }
    RelayTracking conflict;
    for(int i:{0,1,2}) {
        Detection d{Detection::ft4,times[i],0,0,i==2?Site{32.5,-117.,0}:dm13};
        d.track=FrequencyTrack{slopes[i],.15,0,0,1};
        conflict.observe(rs,rx,catalog()[0],5,d,0,rf[i]);
    }
    check(conflict.motion_summary().ambiguous==1&&!conflict.motion_summary().downlink,
          "caller with conflicting locators supported a downlink");
    // JO-97 post-decode approximations were not accepted native slopes.
    // Even granting them good formal uncertainty must not produce a vote.
    const Orbit jo("1 43803U 18099AX  26354.41881063  .00007959  00000-0  20451-3 0  9991",
                   "2 43803  97.3908  58.4078 0004220 336.2762  23.8289 15.39557772442222");
    const double slot[]{0,15,105,120},rate[]{-14,-16,-34,-34};
    const double carrier[]{145858300,145858240,145858030,145857880};
    RelayTracking varying;
    for(int i=0;i<4;++i) {
        const double t=1797828738.+slot[i];
        Detection d{Detection::ft4,t,0,0,Site{31.5,-107.,0}};
        d.track=FrequencyTrack{rate[i],.15,0,0,2};
        varying.observe(jo,rx,catalog()[1],5,d,0,carrier[i]*(1-jo.at(t,rx)->range_rate_km_s/c));
    }
    check(varying.samples()==4&&varying.motion_summary().inconsistent==1&&
          !varying.motion_summary().downlink,"unstable JO-97 caller accepted as a downlink");
}
void caller_motion() {
    const auto& mode=catalog()[1];
    const auto el=builtin_elements().at(mode.norad);
    const Orbit orbit(el.line1,el.line2);
    const Site site{30.5129,-97.8187,0};
    const double peaks[]={1800031720.,1800074765.,1800115950.,1800159000.,1800205740.,1800243240.};
    enum class Scene { compensated, fixed, stepped, no_grid, mixed_protocol };
    const auto feed=[&](RelayTracking& tracker,Scene scene,int pass,int burst,unsigned caller) {
        const double t=peaks[pass]-80.+burst*20.;
        const double h=2.;
        const auto rate=[&](double at,Site s) {
            return adjusted_position(orbit,at,s,Adjustment{5.,0,t})->range_rate_km_s;
        };
        const double sign=mode.inverting?1.:-1.;
        const auto frequency=[&](double at) {
            double hz=mode.downlink_hz*(1-rate(at,site)/c);
            if(scene==Scene::fixed)hz+=sign*mode.uplink_hz*rate(at,site)/c;
            return hz+10.*(caller%10);
        };
        const double slope=(frequency(t+h)-frequency(t-h))/(2*h);
        const auto a=orbit.at(t-h,site),b=orbit.at(t+h,site);
        const double dial=-mode.downlink_hz*(b->range_rate_km_s-a->range_rate_km_s)/(2*h*c);
        Detection d{scene==Scene::mixed_protocol&&burst%2?Detection::ft8:Detection::ft4,t,1000,0};
        if(d.kind==Detection::ft8) {
            const auto p=orbit.at(t-5,site),q=orbit.at(t+5,site);
            d.track=FrequencyTrack{(frequency(t+5)-frequency(t-5))/10.,.06,20,10,caller};
            const double rate8=-mode.downlink_hz*(q->range_rate_km_s-p->range_rate_km_s)/(10*c);
            d.track->drift_hz_s-=rate8;
            if(scene!=Scene::no_grid)d.qth=site;
            tracker.observe(orbit,site,mode,5,d,rate8,frequency(t));
            return;
        }
        d.track=FrequencyTrack{slope-dial,.06,20,4,caller};
        if(scene!=Scene::no_grid)d.qth=site;
        const double step=scene==Scene::stepped&&burst>0?200.:0.;
        tracker.observe(orbit,site,mode,5,d,dial,frequency(t)+step);
    };
    for(const auto scene:{Scene::compensated,Scene::fixed,Scene::stepped,
                          Scene::no_grid,Scene::mixed_protocol}) {
        RelayTracking tracker;
        for(int k=0;k<(scene==Scene::mixed_protocol?2:3);++k)feed(tracker,scene,0,k,42);
        const auto m=tracker.motion_summary();
        if(scene==Scene::compensated)check(m.downlink==1&&!m.fixed_uplink&&!m.inconsistent,
                                           "compensated caller lost relative trajectory");
        if(scene==Scene::fixed)check(m.fixed_uplink==1&&!m.downlink,
                                    "fixed-ground uplink mistaken for compensated");
        if(scene==Scene::stepped)check(m.inconsistent==1&&!m.downlink,
                                      "stepped caller passed relative trajectory");
        if(scene==Scene::no_grid)check(m.pending==1&&!m.downlink,
                                      "unknown grid claimed fixed uplink discrimination");
        if(scene==Scene::mixed_protocol)check(m.pending==2&&!m.downlink,
                                             "different protocols created a relative pair");
        const auto records=tracker.observations();
        RelayTracking replay;
        replay.seed(orbit,site,mode,5,records,peaks[0]+3000);
        const auto restored=replay.motion_summary();
        check(restored.downlink==m.downlink&&restored.fixed_uplink==m.fixed_uplink&&
              restored.ambiguous==m.ambiguous&&restored.inconsistent==m.inconsistent&&
              restored.pending==m.pending&&!replay.correction(peaks[0]+3000),
              "RF diagnostic replay changed evidence or bypassed phase gates");
    }
    RelayTracking tracker;
    for(int j=0;j<5;++j) {
        for(int k=0;k<8;++k)feed(tracker,Scene::compensated,j,k,100+j*10+k%2);
        tracker.advance(peaks[j]+3000);
        if(j<4)check(!tracker.correction(peaks[j]+3000),"RF alone passed phase holdouts");
    }
    const auto fit=tracker.correction(peaks[5]);
    check(fit&&fit->shift_seconds==5.,"repeated compensated RF did not retain the slope fit");
    const auto records=tracker.observations();
    RelayTracking replay;
    replay.seed(orbit,site,mode,5,records,peaks[4]+3000);
    check(replay.correction(peaks[5])&&replay.motion_summary().downlink==10,
          "relative trajectory and phase did not survive chronological replay");
}
}
int main() {
    try { scan(); beacon_handoff(); rolling_renewal(); ambiguous_does_not_renew(); recovery(); better_baseline(); false_association(); long_passes(); restored_rejection(); regional_validation(); persistence(); relay_learning(); caller_motion(); recorded_trajectories(); std::cout << "Satellite recovery checks passed\n"; }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
