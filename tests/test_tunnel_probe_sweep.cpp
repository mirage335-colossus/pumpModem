#include "gui/tunnel/probe.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/tracking.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

// Bounded paired experiment for scheduled maintenance probes. It uses the
// production Mission, scheduler, and AX.25 waveform duration. The synthetic
// relay response is regenerated at the later receive instant; capture rates
// are explicit fixtures, not estimates of live SONATE-2 availability.
namespace {
using namespace datapump;
using namespace datapump::gui::tunnel_ui;
using Mono=ProbeMonoClock;
constexpr satellite::Site site{69.65,18.96,240.};
constexpr double light=299792.458;
constexpr double relay_turnaround_seconds=.35; // synthetic scenario parameter
constexpr double horizon_days=14.;

void require(bool ok,const char* what) { if(!ok) throw std::runtime_error(what); }

struct Result {
    unsigned passes=0,attempts=0,returns=0,observations=0,checks=0,valid=0;
    unsigned learned=0,active_passes=0,busy_suppressed=0,attempts_on_busy_pass=0;
    double airtime=0.,model_squared_hz=0.,published_squared_hz=0.;
};

ProbeContext context(double utc,double epoch,unsigned pass_number,
                     const satellite::Pass& pass,const tunnel::Forecast& forecast,
                     ProbeHistory& history,ProbeWatch& watch,const tunnel::Mission& mission,
                     bool prior_quiet=false,bool busy=false) {
    ProbeContext c;
    c.utc_now=utc;
    c.mono_now=Mono::time_point{}+std::chrono::duration_cast<Mono::duration>(
        std::chrono::duration<double>(utc-epoch));
    c.pass_id=pass_number;
    c.pass_start_utc=pass.start_utc;c.pass_peak_utc=pass.peak_utc;c.pass_end_utc=pass.end_utc;
    c.relay_id="sonate-2";c.callsign="AB3PI";
    c.prior_quiet=prior_quiet;
    c.live_probe_enabled=c.operator_approval=c.pinned_supported_target=c.operator_monitoring=true;
    c.prediction_valid=forecast.current&&mission.probe_prediction_valid(
        tunnel::relay("sonate-2")->norad,utc,utc+6.);
    c.valid_until_utc=forecast.valid_until_utc;
    c.other_station_activity=busy;
    watch.apply(c);
    c.useful_passive_rf_age_seconds=history.age(utc,mission.last_observation(
        tunnel::relay("sonate-2")->norad));
    c.maintenance_window(forecast);
    return c;
}

double carrier(const satellite::Orbit& orbit,double utc) {
    return 145825000.*(1.-orbit.at(utc,site)->range_rate_km_s/light);
}

// Every arm faces the same complete, later, visible intervals before
// observations on each one can enter its learner. Count stale refusals too.
void score_pass(tunnel::Mission& mission,const satellite::Orbit& truth,
                const satellite::Orbit& published,const satellite::Pass& p,
                Result& result) {
    ++result.checks;
    if(!mission.reference_current(59112,p.start_utc,p.end_utc))return;
    const auto model=mission.tracking_orbit(59112,p.peak_utc);
    if(!model)return;
    if(!model->published())++result.learned;
    double model_sq=0.,published_sq=0.;unsigned n=0;
    for(double t=p.start_utc;t<=p.end_utc;t+=10.) {
        const auto actual=carrier(truth,t);
        model_sq+=std::pow(carrier(*model,t)-actual,2);
        published_sq+=std::pow(carrier(published,t)-actual,2);
        ++n;
    }
    if(n){result.model_squared_hz+=model_sq/n;result.published_squared_hz+=published_sq/n;++result.valid;}
}

Result run(double capture_fraction,bool greetings=false,bool busy_control=false,
           bool prior_quiet=false) {
    const auto* relay=tunnel::relay("sonate-2");
    tunnel::Mission mission;
    mission.station(site);mission.receiver(1234);
    const auto published=mission.orbit(relay->norad).value();
    auto moved=published.gp();
    moved.mean_anomaly_deg=std::fmod(moved.mean_anomaly_deg+.018,360.);
    moved.revs_per_day+=.000002;
    const satellite::Orbit truth(moved);
    const double begin=published.epoch_utc();
    const double end=begin+horizon_days*86400.;
    std::vector<satellite::Pass> all;
    for(double from=begin;from<end;from+=satellite::pass_forecast_seconds) {
        for(const auto& p:satellite::predict_passes(published,site,from,end-from,{},5.)) {
            if(!all.empty()&&p.peak_utc-all.back().peak_utc<1800.)continue;
            all.push_back(p);
        }
    }
    require(!all.empty()&&all.back().peak_utc>begin+13.*86400.,"Second-week sweep missing");
    MaintenanceProbe scheduler;ProbeHistory history;ProbeWatch watch;Result result;
    // All treatments see the same random draw for a physical pass/slot,
    // even if a preceding opportunity was unused.
    unsigned pass_number=0;
    for(const auto& reference:all) {
        if(reference.peak_elevation_deg<12.)continue;
        ++pass_number;++result.passes;
        score_pass(mission,truth,published,reference,result);
        auto forecast=mission.forecast(relay->id,reference.start_utc-60.,5.,1200.);
        const auto matched=std::ranges::find_if(forecast.passes,[&](const auto& p){
            return std::abs(p.peak_utc-reference.peak_utc)<600.;
        });
        if(matched==forecast.passes.end())continue;
        const auto pass=*matched;
        const auto initial=mission.forecast(relay->id,pass.start_utc+.1,5.,86400.);
        auto c=context(pass.start_utc+.1,published.epoch_utc(),pass_number,pass,initial,
                       history,watch,mission,prior_quiet,busy_control);
        // Exercise the production monitor's one-minute pass gate. This is
        // a deterministic continuous audio-presence trace, not a forced
        // quiet_passes count. A later pass completes the current visit.
        if(!greetings)for(unsigned second=0;second<=60;++second) {
            const auto mono=Mono::time_point{}+std::chrono::duration_cast<Mono::duration>(
                std::chrono::duration<double>(pass.start_utc-published.epoch_utc()+second));
            watch.monitor_pass(pass.peak_utc,mono,true,0.);
        }
        if(greetings) {
            // SONATE-2's published 120 s greeting cadence is modeled as
            // sparse unsolicited packet observations during visible passes.
            // No probes are scheduled in this control arm.
            double dial=0.;
            unsigned second=0;
            for(double t=pass.start_utc+1.;t<pass.end_utc-6.;t+=1.,++second) {
                const auto search=mission.search_orbit(relay->norad,t);
                if(!search)continue;
                dial=tunnel::sideband_dial(carrier(*search,t),carrier(*search,t+2.5),dial);
                if(second%120!=pass_number*47%120)continue;
                const double rf=carrier(truth,t)+31.;
                if(rf-dial>=200.&&rf-dial<=3450.) {
                    mission.observe({relay->id,t,rf,rf-dial,-12.});++result.returns;
                    const auto mono=Mono::time_point{}+std::chrono::duration_cast<Mono::duration>(
                        std::chrono::duration<double>(t-published.epoch_utc()));
                    watch.monitor_pass(pass.peak_utc,mono,true,t);
                    mission.poll_learning();
                }
            }
            mission.finish_learning();
            result.observations=unsigned(mission.observation_count(relay->id));
            continue;
        }

        // Visit the current pass once to establish its frozen slot vector.
        watch.apply(c);
        auto status=scheduler.update(c);
        if(!status.planned)continue;
        ++result.active_passes;
        const auto planned=status.planned_utc;
        require(planned.size()<=max_probe_slots,"Scheduler exceeded bounded slot count");
        if(!planned.empty()) {
            require(planned.front()>=pass.start_utc+MaintenanceProbe::minimum_pass_quiet_seconds,
                    "Frozen probe schedule skipped the quiet-listen floor");
            require(planned.back()<pass.end_utc,"Frozen probe schedule crossed the pass end");
            if(planned.size()>1) {
                require(planned.back()-planned.front()>=79.999,
                        "Probe train did not cover its minimum interruption span");
                for(std::size_t i=1;i<planned.size();++i)
                    require(planned[i]-planned[i-1]>=11.999,
                            "Frozen probe slots were closer than the intended cadence");
            }
        }
        const auto before_pass_attempts=result.attempts;
        for(std::size_t planned_index=0;planned_index<planned.size();++planned_index) {
            const double slot_utc=planned[planned_index];
            // Recompute the actual forecast and all eligibility at each slot.
            // This permits a learned/renewed trajectory or completed arc to
            // suppress the remainder of the frozen train before another PTT.
            const auto f=mission.forecast(relay->id,slot_utc,5.,86400.);
            if(!f.current||!mission.probe_prediction_valid(relay->norad,slot_utc,slot_utc+6.))break;
            const bool busy=busy_control;
            c=context(slot_utc,published.epoch_utc(),pass_number,pass,f,history,watch,mission,
                      prior_quiet,busy);
            status=scheduler.update(c);
            if(status.block==ProbeBlock::busy) {
                ++result.busy_suppressed;
                break;
            }
            if(status.block!=ProbeBlock::none)continue;
            const unsigned slot=status.next_slot;
            if(slot>=status.planned_utc.size()||
               std::abs(status.planned_utc[slot]-slot_utc)>1.e-6)continue;
            const auto frame=scheduler.prepare(c,slot);
            if(!frame)continue;
            const std::vector<std::uint8_t> bytes(frame->status_text.begin(),frame->status_text.end());
            const auto pcm=tunnel::transmit(frame->callsign,frame->via,bytes);
            const double airtime=double(pcm.size())/48000.;
            if(!scheduler.reserve(c,frame->slot,frame->sequence,airtime))continue;
            ++result.attempts;result.airtime+=airtime;
            history.expect_return(slot_utc,slot_utc+airtime+relay_turnaround_seconds+2.);
            std::mt19937 rng(0x71a900u+pass_number*max_probe_slots+slot);
            if(double(rng())/(double(rng.max())+1.)>=capture_fraction)continue;
            // The regenerated RF observation is submitted only after native
            // TX duration plus the explicit relay turnaround, with Doppler
            // evaluated at the returned signal's actual UTC.
            const double rx=slot_utc+airtime+relay_turnaround_seconds;
            if(rx>=pass.end_utc)continue;
            const double rf=carrier(truth,rx)+31.;
            const auto model=mission.search_orbit(relay->norad,rx);
            if(!model)continue;
            const double dial=tunnel::sideband_dial(carrier(*model,rx),
                carrier(*model,rx+2.5),0.)+mission.search_bias(relay->id,rx)+probe_rx_offset(slot);
            if(rf-dial<200.||rf-dial>3450.)continue;
            mission.observe({relay->id,rx,rf,rf-dial,-12.});
            ++result.returns;
            result.observations=unsigned(mission.observation_count(relay->id));
            mission.finish_learning();
        }
        if(busy_control)result.attempts_on_busy_pass+=result.attempts-before_pass_attempts;
        mission.finish_learning();
    }
    return result;
}

double link_budget_capture_fraction() {
    tunnel::DownlinkConfig channel;
    tunnel::configure_relay_channel(channel,"sonate-2");
    const double margin=tunnel::planning_margin_db(channel,1);
    // Explicit, illustrative logistic capture model from the native planning
    // margin. The 4 dB scale is a test assumption, not a measured SONATE-2
    // decoder curve. It ensures the case changes if the native budget changes.
    const double p=1./(1.+std::pow(10.,-margin/4.));
    std::cout<<"Link-budget-derived capture fixture: planning margin "<<margin
             <<" dB, logistic proxy "<<100.*p<<"% (not field calibrated)\n";
    return p;
}

} // namespace

int main() try {
    const auto greeting=run(1.,true,false);
    std::cout<<"SONATE 120 s greetings, passive only: "<<greeting.returns
             <<" packet observations, "<<greeting.observations<<" retained, "
             <<greeting.active_passes<<" probe passes, "<<greeting.checks<<" later pass checks, "<<greeting.valid
             <<" full-pass valid fits\n";
    require(greeting.returns>0&&greeting.learned>0,"Passive 120 s greetings did not establish a checked orbit");

    std::array<double,7> fractions{0.,.25,.50,.75,.90,1.,link_budget_capture_fraction()};
    std::array<Result,7> cases{};
    for(std::size_t i=0;i<cases.size();++i) {
        cases[i]=run(fractions[i]);
        const auto& r=cases[i];
        std::cout<<"probe return "<<100.*fractions[i]<<"%: "<<r.passes
                 <<" monitored passes, "<<r.active_passes<<" probe passes, "
                 <<r.attempts<<" attempts, "<<r.returns<<" returned, "
                 <<r.observations<<" observations, "<<r.checks<<" held-out checks, "
                 <<r.valid<<" full-pass valid ("<<r.learned<<" learned), "<<r.airtime<<" s TX airtime";
        if(r.valid)std::cout<<", Doppler RMS published/model "
            <<std::sqrt(r.published_squared_hz/r.valid)<<"/"
            <<std::sqrt(r.model_squared_hz/r.valid)<<" Hz";
        std::cout<<"\n";
    }
    for(unsigned i=1;i<=5;++i)
        require(cases[i].attempts&&cases[i].learned&&cases[i].valid>cases[0].valid,
                "Regular returns failed to extend full-pass availability");
    require(cases[5].returns==cases[5].attempts&&cases[5].model_squared_hz<cases[5].published_squared_hz,
            "Complete returns did not improve independent Doppler forecasts");
    require(cases[0].attempts>0&&cases[0].returns==0,
            "Nonresponding control did not keep attempts separate from returned RF");
    const auto busy=run(1.,false,true);
    require(busy.busy_suppressed>0,"Busy control did not suppress a scheduled slot");
    require(busy.attempts_on_busy_pass==0,"Busy-control pass transmitted a probe");
    const auto confirmed=run(1.,false,false,true);
    require(confirmed.attempts>0,"Explicit prior-quiet confirmation did not enable a probe plan");
    std::cout<<"Fourteen-day deterministic sweep; capture, geometry, and link-budget limits are synthetic.\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<"Tunnel probe sweep failure: "<<e.what()<<'\n';return 1;
}
