#include "../src/gui/matrix/satellite_transfer.hpp"
#include "datapump/crypto.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
using namespace datapump;
using namespace datapump::gui::matrix_ui;
constexpr std::array<std::uint16_t,2> payloads{173,841};

void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

const satellite::Mode& mode(int norad) {
    const auto modes=satellite::catalog();
    const auto i=std::ranges::find(modes,norad,&satellite::Mode::norad);
    if(i==modes.end())throw std::runtime_error("Missing satellite mode");
    return *i;
}

struct Replay {
    std::vector<std::uint16_t> decoded;
    unsigned completions=0;
    bool premature=false;
};

Replay run(const matrix::LinkPlan& plan,matrix::Simulation sim) {
    check(plan.fits,"No Matrix waveform for replay");
    const auto& p=plan.profile;
    auto search=plan.search;
    search.compute=matrix::Compute::cpu;
    search.workers=2;
    search.quiet_slots=2;
    search.keep_detector=false;
    if(!sim.scheduled_data_utc) {
        // Isolate interruptions from the channel in the phase sweep.
        sim.channel=matrix::Channel::flat;
        sim.carrier_hz=0;
        sim.drift_hz_per_second=0;
        sim.clock_ppm=0;
        sim.arrival_seconds=0;
        sim.delay_ms=0;
        sim.spread_hz=0;
        sim.scheduled_data_utc=matrix::UtcTime{std::chrono::seconds{1'800'000'000}};
        sim.block_en0_db=plan.cn0_db_hz+10*std::log10(p.data_energy_samples()/p.iq_rate_hz());
        sim.path_gains_from_data=true;
    }
    Replay result;
    const auto processing=matrix::simulate(p,Crypto::amateur(),search,payloads,sim,[&](matrix::SessionUpdate update) {
        for(const auto& r:update.receipts) {
            if(r.decision==matrix::Decision::data) {
                if(result.completions)result.premature=true;
                result.decoded.push_back(r.payload.value());
            } else if(r.decision==matrix::Decision::complete) {
                if(result.decoded.size()!=payloads.size())result.premature=true;
                ++result.completions;
            }
        }
    });
    check(processing.input_gaps==0&&processing.gpu_assignments()==0,"Replay lost capture or used GPU");
    return result;
}

void expect_complete(const matrix::LinkPlan& plan,matrix::Simulation sim) {
    const auto result=run(plan,std::move(sim));
    check(!result.premature&&result.completions==1&&std::ranges::equal(result.decoded,payloads),
          "Interrupted replay failed to recover both words and close");
}

void cycle() {
    const auto& relay=mode(44881);
    const auto plan=shared_satellite_plan(relay.uplink_hz,48,8,matrix_interruption(relay));
    check(plan.fits&&plan.word_seconds>=14,"TO-108 waveform does not span two cycles");
    for(const double phase:{0.,2.5,5.75}) {
        matrix::Simulation sim;
        sim.relay_cycle=matrix::SimulationRelayCycle{7,2,phase};
        expect_complete(plan,sim);
    }
    auto unprotected=shared_satellite_plan(relay.uplink_hz,48,8,{});
    check(unprotected.fits&&unprotected.word_seconds<5,"Expected short unprotected reference");
    expect_complete(unprotected,{});
    matrix::Simulation erased;
    erased.relay_cycle=matrix::SimulationRelayCycle{7,2,2};
    const auto failed=run(unprotected,erased);
    check(failed.decoded.empty()&&!failed.completions,"Periodic gate failed to erase short words");
    const auto weak=shared_satellite_plan(relay.uplink_hz,40,13,matrix_interruption(relay));
    expect_complete(weak,erased);
    for(const auto invalid:{matrix::SimulationRelayCycle{0,2,0},matrix::SimulationRelayCycle{7,7,0},
                            matrix::SimulationRelayCycle{7,2,7}}) {
        matrix::Simulation sim;
        sim.relay_cycle=invalid;
        bool rejected=false;
        try {(void)run(plan,sim);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Invalid relay cycle accepted");
    }
}

void fading() {
    const auto& relay=mode(44909);
    const auto plan=shared_satellite_plan(relay.uplink_hz,48,8,matrix_interruption(relay));
    check(plan.fits&&plan.word_seconds>=20,"RS-44 waveform does not span the design fade");
    matrix::Simulation sim;
    sim.path_gains={{{3,10},-20.}};
    expect_complete(plan,sim);
    sim.path_gains={{{plan.word_seconds-5,10},-20.}};
    expect_complete(plan,sim);
    // A prolonged complete outage can still erase the entire message.
    // This is deliberately more severe than a finite-depth 20 dB fade.
    sim.path_gains={{{0,60},std::nullopt}};
    const auto lost=run(plan,sim);
    check(lost.decoded.empty()&&!lost.completions,"Reported DATA through a full blackout");
    const auto longer=shared_satellite_plan(relay.uplink_hz,48,8,matrix_interruption(relay,20.));
    check(longer.word_seconds>=40,"Long fade override failed");
    sim.path_gains={{{3,20},-20.}};
    expect_complete(longer,sim);
    const auto& ao=mode(39444);
    sim.path_gains={{{.25,1},std::nullopt}};
    expect_complete(shared_satellite_plan(ao.uplink_hz,48,8,matrix_interruption(ao)),sim);
}

void scheduled_cycle() {
    // Overhead geometry isolates relay interruption from orbit error.
    // Use the real scheduling, declared oscillators and path renderers.
    using namespace satellite;
    const auto& relay=mode(44881);
    const auto elements=builtin_elements().at(relay.norad);
    const Orbit orbit(elements.line1,elements.line2);
    constexpr double t=1797724800.+5700;
    const auto p=orbit.at(t,{});
    check(p.has_value(),"Missing overhead geometry");
    const Site site{p->latitude_deg,p->longitude_deg,0};
    const auto windows=predict_common_passes(orbit,site,site,t-330,660);
    check(!windows.empty(),"No common window for TO-108");
    const auto offset=matrix_channel(relay).offset_hz;
    const SatelliteOpportunity op{std::size_t(&relay-catalog().data()),windows.front(),offset,{},0};
    SatelliteSettings s{.1,16,8};
    s.shared_cn0_db_hz=45;
    s.orbit_scenario=OrbitScenario::exact;
    const auto transfer=plan_transfer(orbit,op,site,site,s,t-330,payloads.size(),2,0);
    check(transfer&&transfer->link.plan.fits,"No scheduled TO-108 transfer");
    const auto live=plan_transfer(orbit,op,site,site,s,t-330,payloads.size(),2,0,SatelliteSchedule::conditional);
    check(live&&live_path_fits(orbit,*live,{},site,site,0,s,live->start_utc),
          "Matching live profile failed final path check");
    auto continuous=s;
    continuous.gap_seconds=0;
    check(!live_path_fits(orbit,*live,{},site,site,0,continuous,live->start_utc),
          "An incompatible last-minute gap change survived final validation");
    const auto peer=shared_satellite_plan(relay.uplink_hz+offset,45,8,matrix_interruption(relay));
    const auto& tx=transfer->link.plan;
    check(tx.profile.copies==peer.profile.copies&&tx.profile.mfsk_looks==peer.profile.mfsk_looks&&
          tx.profile.waveform==peer.profile.waveform,"Peer and sender disagree on interrupted waveform");
    matrix::Simulation sim;
    sim.seed=44881;
    matrix::apply_declared_simulation(sim,tx);
    apply_transfer(sim,*transfer);
    check(sim.relay_cycle&&sim.oscillators&&sim.scheduled_data_utc,"Missing scheduled channel effects");
    expect_complete(peer,sim);
}

void step() {
    const auto& relay=mode(43803);
    const auto plan=shared_satellite_plan(relay.uplink_hz,48,8,matrix_interruption(relay,1.));
    matrix::Simulation sim;
    // The frequency changes during the interruption near the end of word one.
    const double at=plan.word_seconds-.5;
    sim.path_gains={{{at,1.},std::nullopt}};
    sim.path_frequencies={{0,0},{at+.49,0},{at+.51,90}};
    expect_complete(plan,sim);
}
}

int main() {
    try {
        const auto baseline=shared_satellite_plan(mode(44909).uplink_hz,48,8,{});
        expect_complete(baseline,{});
        cycle();
        scheduled_cycle();
        fading();
        step();
        std::cout<<"Satellite interruption replays passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
