#pragma once

// Bounded, deterministic planner diagnostic for the published SO-131 orbit.
// It asks the production scheduler whether a five-word (50-bit) page fits
// each local pass. This is deliberately a planning check, not a simulated
// probability of reception: SO-131 antenna attitude, output EIRP, capture
// threshold and packet/telemetry timing are not characterized well enough
// to support such a probability.

#include <algorithm>
#include <iomanip>
#include <vector>

namespace {

void so131_passes(bool replay) {
    const auto found=std::ranges::find(catalog(),101101,&Mode::norad);
    require(found!=catalog().end(),"Missing SO-131 / UNNE-1B");
    const auto index=static_cast<std::size_t>(found-catalog().begin());
    const Orbit orbit(builtin_elements().at(101101));
    // Approximate Cedar Park station from the user-provided local station.
    // Zero net antenna gain is the reference vertical; elevation is AMSL.
    const Site station{30.5052,-97.8203,240.};
    const double first=orbit.epoch_utc();
    constexpr double horizon=7.*86400.;
    const auto passes=predict_common_passes(orbit,station,station,first,horizon,{},5.);
    require(!passes.empty(),"SO-131 has no local common pass in the seven-day fixture");

    SatelliteSettings outdoor;
    outdoor.watts=50.;
    outdoor.fm_max_watts=50.;
    outdoor.gain_db=0.;
    outdoor.margin_db=13.;
    outdoor.automatic_power=true;
    outdoor.fill_pass=true;
    outdoor.scenario=SpacecraftScenario::reference;
    if(replay) {
        outdoor.scenario=SpacecraftScenario::typical;
        outdoor.orbit_scenario=OrbitScenario::exact;
    }
    SatelliteSettings indoor=outdoor;
    indoor.indoor_loss_db=10.;

    struct Result {
        unsigned scheduled=0,decoded=0;
        std::vector<double> floors;
        double shortest=std::numeric_limits<double>::infinity(),longest=0.;
        double min_margin=std::numeric_limits<double>::infinity();
        double min_cn0=std::numeric_limits<double>::infinity();
    };
    const auto evaluate=[&](const SatelliteSettings& settings) {
        Result out;
        for(const auto& pass:passes) {
            SatelliteOpportunity op{index,pass,0.,{}};
            // The simulated plan renders the physical path at the
            // scheduled UTC with no knowledge of the actual antenna pose.
            const auto plan=plan_transfer(orbit,op,station,station,settings,
                pass.start_utc,5,matrix::satellite_quiet_slots,{},replay?
                SatelliteSchedule::simulated:SatelliteSchedule::conditional);
            if(!plan)continue;
            ++out.scheduled;
            const double seconds=plan->end_utc-plan->start_utc;
            out.shortest=std::min(out.shortest,seconds);
            out.longest=std::max(out.longest,seconds);
            out.min_margin=std::min(out.min_margin,plan->min_margin_db);
            out.min_cn0=std::min(out.min_cn0,plan->link.cn0_db_hz);
            double floor=90.;
            for(int n=0;n<=16;++n) {
                const double t=plan->start_utc+(plan->end_utc-plan->start_utc)*n/16.;
                const auto position=orbit.at(t,station);
                if(position)floor=std::min(floor,position->elevation_deg);
            }
            out.floors.push_back(floor);
            if(replay) {
                matrix::Simulation sim;
                apply_transfer(sim,*plan);
                require(sim.fm_relay&&!sim.fm_relay->samples.empty()&&sim.relay_cycle&&
                        std::abs(plan->residual_hz)<.01,"Unexpected SO-131 replay path");
                auto& fm=*sim.fm_relay;
                const auto cycle=*sim.relay_cycle;
                for(unsigned j=0;j<fm.samples.size();++j)
                    if(std::fmod(cycle.phase_seconds+j*fm.sample_seconds,cycle.period_seconds)>=cycle.on_seconds)
                        fm.samples[j].downlink_amplitude=0.;
                sim.seed=0x131e000U+out.scheduled;
                sim.carrier_hz=out.scheduled%2?65.:-65.;
                const bool ok=blind_fm_page(*found,plan->link.plan,plan->opening,std::move(sim),
                    plan->link.cn0_db_hz,0,0x131f000U+out.scheduled);
                out.decoded+=ok;
                std::cout<<"Replay t="<<static_cast<long long>(plan->start_utc)<<" peak="<<pass.peak_elevation_deg
                         <<" floor="<<floor<<" page="<<(ok?"yes":"no")<<std::endl;
            }
        }
        std::ranges::sort(out.floors);
        return out;
    };
    const auto summarize=[&](std::string_view label,const Result& r) {
        std::cout<<"SO-131 "<<label<<" passes="<<passes.size()<<" scheduled_50bit="
                 <<r.scheduled<<"/"<<passes.size();
        if(replay&&r.scheduled)std::cout<<" exact="<<r.decoded<<"/"<<r.scheduled;
        if(!r.floors.empty()) {
            const auto n=r.floors.size();
            const double median=.5*(r.floors[(n-1)/2]+r.floors[n/2]);
            std::cout<<" scheduled_train_s="<<std::fixed<<std::setprecision(2)<<r.shortest<<".."<<r.longest
                     <<" accepted_min_elevation_deg="<<std::setprecision(1)<<r.floors.front()
                     <<" median_elevation_deg="<<median
                     <<" planner_min_margin_db="<<std::setprecision(2)<<r.min_margin
                     <<" min_cn0_db_hz="<<std::setprecision(1)<<r.min_cn0;
        } else std::cout<<" no_scheduled_page";
        std::cout<<"\n";
    };
    const auto out=evaluate(outdoor);
    const auto inside=evaluate(indoor);
    std::cout<<"SO-131 site=30.5052,-97.8203,240m orbit_epoch_unix="
             <<std::fixed<<std::setprecision(0)<<first<<" horizon_days=7 minimum_pass_deg=5"
             <<" tx_ceiling_w=50 antenna_gain_dbi=0 reserve_db=13"
             <<" model="<<(replay?"variable":"planner_only")<<" attitude_power_capture_and_outages_unmeasured\n";
    summarize("outdoor",out);
    summarize("indoor_extra_10db",inside);
}

} // namespace
