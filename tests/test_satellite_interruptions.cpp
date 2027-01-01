#include "../src/gui/matrix/satellite_transfer.hpp"
#include "datapump/crypto.hpp"
#include "matrix_blind_timing.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numeric>
#include <span>
#include <stdexcept>
#include <string_view>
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
    std::vector<std::uint64_t> addresses;
    unsigned quiet_before_close=0;
    unsigned completions=0;
    bool premature=false;
};

bool continuous_replay = false;

Replay run(const matrix::LinkPlan& plan,matrix::Simulation sim,
           std::span<const std::uint16_t> data=payloads) {
    check(plan.fits,"No Matrix waveform for replay");
    const auto& p=plan.profile;
    auto search=plan.search;
    search.compute=matrix::Compute::cpu;
    search.workers=2;
    search.quiet_slots=matrix::satellite_quiet_slots;
    search.keep_detector=false;
    if(!sim.scheduled_data_utc) {
        // Isolate interruptions from the channel in the phase sweep.
        // The injected opening is at zero. Vary relay phase, not the
        // search time long after an entirely lost reference transmission.
        // Keep the real scheduled path below and the timing probe blind.
        if(!continuous_replay)search.acquisition_window_samples=p.iq_rate();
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
    unsigned quiet=0;
    const auto processing=matrix::simulate(p,Crypto::amateur(),search,data,sim,[&](matrix::SessionUpdate update) {
        for(const auto& r:update.receipts) {
            if(r.decision==matrix::Decision::data) {
                if(result.completions)result.premature=true;
                result.decoded.push_back(r.payload.value());
                result.addresses.push_back(r.ordinal);
                quiet=0;
            } else if(r.decision==matrix::Decision::quiet) {
                ++quiet;
            } else if(r.decision==matrix::Decision::complete) {
                if(result.decoded.size()!=data.size())result.premature=true;
                result.quiet_before_close=quiet;
                ++result.completions;
            } else quiet=0;
        }
    });
    check(processing.input_gaps==0&&processing.gpu_assignments()==0,"Replay lost capture or used GPU");
    return result;
}

void expect_complete(std::string_view scenario,const matrix::LinkPlan& plan,matrix::Simulation sim) {
    const auto phase=sim.relay_cycle;
    const double shift=sim.path_frequencies.empty()?0.:sim.path_frequencies.back().hz;
    const auto result=run(plan,std::move(sim));
    if (result.premature || result.completions!=1 || !std::ranges::equal(result.decoded,payloads)) {
        std::cerr<<scenario;
        if(phase)std::cerr<<", gate phase "<<phase->phase_seconds<<" s";
        if(shift)std::cerr<<", final offset "<<shift<<" Hz";
        std::cerr<<", "<<plan.cn0_db_hz<<" dB-Hz, "<<plan.profile.copies
                 <<" copies, "<<plan.profile.mfsk_looks<<" looks, maximum width "
                 <<plan.profile.mfsk_interleave_depth()<<", decoded";
        for (auto word:result.decoded) std::cerr<<' '<<word;
        std::cerr<<", closures "<<result.completions<<", premature "<<result.premature<<'\n';
        throw std::runtime_error("Interrupted replay failed to recover both words and close");
    }
}

void check_cycle_bound(const matrix::LinkPlan& plan) {
    check(plan.fits&&plan.word_seconds>=56,"TO-108 waveform does not span eight cycles");
    // Independent whole-tone check. A simple seven-copy stride with 1.024 s
    // copies can put a lane entirely inside the recurring 5 s blackout.
    // Test every phase at which a switching edge can touch a tone boundary.
    const auto& p=plan.profile;
    check(p.mfsk_interleave_depth()>1,"TO-108 lost its cross-word layout");
    const auto tone=p.tone_samples();
    const auto rate=std::size_t(p.iq_rate());
    const auto step=std::gcd(tone,rate);
    auto least=p.tone_count();
    for(unsigned depth=2;depth<=p.mfsk_interleave_depth();++depth) {
        for(unsigned lane=0;lane<depth;++lane) {
            for(std::size_t phase=0;phase<7*rate;phase+=step) {
                std::size_t usable=0;
                for(std::size_t i=0;i<p.tone_count();++i) {
                    const auto t=(phase+tone*p.mfsk_interleaved_tone(lane,i,depth))%(7*rate);
                    if(t>0&&t+tone<2*rate)++usable;
                }
                const auto opening=(2*rate+tone-1)/tone;
                const auto reserve=1+(opening+depth-2)/depth;
                least=std::min(least,usable>reserve?usable-reserve:0);
            }
        }
    }
    const auto tail=matrix_interruption(mode(44881)).surviving_fraction(plan.word_seconds,double(tone)/rate);
    const auto retained=std::min(tail,double(least)/p.tone_count());
    check(least>0&&std::abs(1.-plan.modeled_outage_fraction-retained)<1.e-9,
          "TO-108 link budget missed a worst-phase lane or short tail");
}

void cycle() {
    const auto& relay=mode(44881);
    const auto channel=matrix::SatelliteChannel::scheduled(relay.norad);
    const auto plan=shared_satellite_plan(channel,relay.uplink_hz,48,8,matrix_interruption(relay));
    check_cycle_bound(plan);
    for(const double phase:{0.,2.5,5.75}) {
        matrix::Simulation sim;
        sim.relay_cycle=matrix::SimulationRelayCycle{7,2,phase};
        expect_complete("TO-108 periodic gate",plan,sim);
    }
    auto unprotected=shared_satellite_plan(channel,relay.uplink_hz,48,8,{});
    check(unprotected.fits&&unprotected.word_seconds<5,"Expected short unprotected reference");
    expect_complete("TO-108 without interruptions",unprotected,{});
    matrix::Simulation erased;
    erased.relay_cycle=matrix::SimulationRelayCycle{7,2,2};
    const auto failed=run(unprotected,erased);
    check(failed.decoded.empty()&&!failed.completions,"Periodic gate failed to erase short words");
    const auto weak=shared_satellite_plan(channel,relay.uplink_hz,40,13,matrix_interruption(relay));
    expect_complete("TO-108 weak periodic gate",weak,erased);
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
    const auto channel=matrix::SatelliteChannel::scheduled(relay.norad);
    const auto plan=shared_satellite_plan(channel,relay.uplink_hz,48,8,matrix_interruption(relay));
    check(plan.fits&&plan.word_seconds>=20&&plan.profile.mfsk_interleave_depth()>1,
          "RS-44 lost fade protection for groups or individual words");
    matrix::Simulation sim;
    sim.path_gains={{{3,10},-20.}};
    expect_complete("RS-44 early fade",plan,sim);
    sim.path_gains={{{plan.word_seconds-5,10},-20.}};
    expect_complete("RS-44 central fade",plan,sim);
    // A prolonged complete outage can still erase the entire message.
    // This is deliberately more severe than a finite-depth 20 dB fade.
    sim.path_gains={{{0,60},std::nullopt}};
    const auto lost=run(plan,sim);
    check(lost.decoded.empty()&&!lost.completions,"Reported DATA through a full blackout");
    const auto longer=shared_satellite_plan(channel,relay.uplink_hz,48,8,matrix_interruption(relay,20.));
    check(longer.word_seconds>=40,"Long fade override failed");
    sim.path_gains={{{3,20},-20.}};
    expect_complete("RS-44 extended fade",longer,sim);
    const auto& ao=mode(39444);
    sim.path_gains={{{.25,1},std::nullopt}};
    expect_complete("AO-73 early dropout",shared_satellite_plan(matrix::SatelliteChannel::scheduled(ao.norad),
                    ao.uplink_hz,48,8,matrix_interruption(ao)),sim);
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
    const auto windows=predict_passes(orbit,site,t-330,660);
    check(!windows.empty(),"No local window for TO-108");
    const auto offset=matrix_channel(relay).offset_hz;
    const SatelliteOpportunity op{std::size_t(&relay-catalog().data()),windows.front(),offset,{},0};
    SatelliteSettings s{.1,16,8};
    s.shared_cn0_db_hz=45;
    s.orbit_scenario=OrbitScenario::exact;
    const auto transfer=plan_transfer(orbit,op,site,site,s,t-330,payloads.size(),matrix::satellite_quiet_slots,0);
    check(transfer&&transfer->link.plan.fits&&transfer->coverage_fraction==.0625&&
          transfer->receiver_margin_db>=s.margin_db,"No scheduled TO-108 transfer");
    const auto live=plan_transfer(orbit,op,site,site,s,t-330,payloads.size(),matrix::satellite_quiet_slots,0,
                                  SatelliteSchedule::conditional);
    check(live&&live->opening==transfer->opening&&live->coverage_fraction==transfer->coverage_fraction&&
          live_path_fits(orbit,*live,{},site,site,0,s,live->start_utc),
          "Matching live profile failed final path check");
    auto continuous=s;
    continuous.gap_seconds=0;
    check(!live_path_fits(orbit,*live,{},site,site,0,continuous,live->start_utc),
          "An incompatible last-minute gap change survived final validation");
    const auto peer=shared_satellite_plan(matrix::SatelliteChannel::scheduled(relay.norad),
                                          relay.uplink_hz+offset,45,8,matrix_interruption(relay));
    const auto& tx=transfer->link.plan;
    check(tx.profile.channel_address()==peer.profile.channel_address()&&
          tx.profile.copies==peer.profile.copies&&tx.profile.mfsk_looks==peer.profile.mfsk_looks&&
          tx.profile.mfsk_interleave_depth()==peer.profile.mfsk_interleave_depth()&&
          tx.profile.waveform==peer.profile.waveform,"Peer and sender disagree on interrupted waveform");
    matrix::Simulation sim;
    sim.seed=44881;
    matrix::apply_declared_simulation(sim,tx);
    apply_transfer(sim,*transfer);
    check(sim.relay_cycle&&sim.oscillators&&sim.scheduled_data_utc,"Missing scheduled channel effects");
    expect_complete("TO-108 scheduled path",peer,sim);
}

void to108_sparse_page(const matrix::LinkPlan& plan) {
    using namespace std::chrono_literals;
    const auto& p=plan.profile;
    check(p.mfsk_sparse_utc&&p.mfsk_interleave_depth()==2&&p.utc_opening_period()==12288ms&&
          p.utc_slot()==98304ms&&p.address_step()==8&&!plan.search.configured_start&&
          plan.search.quiet_slots==matrix::satellite_quiet_slots,
          "TO-108 lost its blind two-word UTC calendar");
    check_cycle_bound(plan);

    // Miss a legal opening by one millisecond. The simulated transmitter
    // must round up, and RX sees a clock close to the +6 s search edge.
    const auto previous=matrix::utc_data_start_at_or_after(matrix::UtcTime{1'800'000'000s},p);
    const auto opening=previous+12288ms;
    matrix::Simulation sim;
    sim.scheduled_data_utc=previous+1ms;
    sim.capture_clock_offset=5500ms;
    sim.seed=4488198;
    sim.channel=matrix::Channel::flat;
    sim.delay_ms=sim.spread_hz=0.;
    sim.clock_ppm=0.;
    sim.block_en0_db=34.+10*std::log10(p.data_energy_samples()/p.iq_rate_hz());
    sim.carrier_hz=-125.;
    sim.drift_hz_per_second=.03;
    sim.arrival_seconds=.317;
    sim.relay_cycle=matrix::SimulationRelayCycle{7.,2.,4.75};
    sim.path_gains_from_data=true;
    sim.path_gains={{{0.,7.},std::nullopt}};
    for(unsigned n:{1u,2u}) {
        const auto data=std::span(payloads).first(n);
        const auto result=run(plan,sim,data);
        check(!result.premature&&result.completions==1&&
              result.quiet_before_close+1==matrix::satellite_quiet_slots&&
              std::ranges::equal(result.decoded,data),
              "TO-108 sparse page lost interrupted DATA or failed to score five quiet slots");
        for(std::size_t i=0;i<n;++i)
            check(result.addresses[i]==matrix::utc_transmit_word_address(p,opening,i),
                  "TO-108 sparse receiver recovered a different UTC opening or word address");
    }
}

void to108_public_pages() {
    // On this high local pass, the longer sparse page extends beyond
    // both edges of the 35 W plateau, even before the 15 s launch slack.
    using namespace satellite;
    const auto& relay=mode(44881);
    const auto elements=builtin_elements().at(relay.norad);
    const Orbit orbit(elements.line1,elements.line2);
    const Site tx{30.52,-97.83,210},rx{32.75,-97.33,200};
    constexpr double peak=1798604640.;
    const auto windows=predict_passes(orbit,tx,peak-420,840);
    check(!windows.empty(),"Missing TO-108 local pass");
    const auto offset=matrix_channel(relay).offset_hz;
    SatelliteOpportunity op{std::size_t(&relay-catalog().data()),windows.front(),offset,{},5};
    op.launch_slack_seconds=15.;
    SatelliteSettings settings{0,0,13};
    settings.automatic_power=true;
    settings.fill_pass=true;
    const auto schedule=[&](SatelliteSettings s) {
        return plan_transfer(orbit,op,tx,rx,s,op.window.start_utc,1,matrix::satellite_quiet_slots,0,
                             SatelliteSchedule::conditional);
    };
    // The 13 dB reserve used to reject Fort Worth on both calendars.
    // A brief loss near the edge of the high-power plateau no longer
    // determines whether a complete, interleaved DATA word fits.
    auto broadcast=op;
    broadcast.check_receiver=false;
    for(double floor:{0.,45.}) {
        auto s=settings;
        s.minimum_word_seconds=floor;
        const auto general=[&] {
            return plan_transfer(orbit,broadcast,tx,tx,s,op.window.start_utc,1,
                matrix::satellite_quiet_slots,0,SatelliteSchedule::conditional);
        };
        const auto assessed=[&] {
            return assess_transfer(orbit,op,tx,rx,s,op.window.start_utc,1,
                matrix::satellite_quiet_slots,0,SatelliteSchedule::conditional);
        };
        const auto local=general();
        const auto admitted=schedule(s);
        const double opening=floor?1798604587.52:1798604562.432;
        const double duration=floor?56.32:98.304;
        check(local&&local->broadcast&&local->coverage_fraction==(floor?0.:.0625)&&!local->receiver_margin_db&&
              std::abs(local->start_utc-opening)<.001&&std::abs(local->end_utc-local->start_utc-duration)<.001&&
              local->weakest_sample_margin_db&&std::abs(local->min_margin_db-(floor?14.351:13.452))<.01&&
              (floor||*local->weakest_sample_margin_db<s.margin_db)&&
              admitted&&admitted->opening==local->opening&&admitted->end_utc==local->end_utc&&
              admitted->coverage_fraction==local->coverage_fraction&&admitted->min_margin_db==local->min_margin_db&&
              admitted->receiver_margin_db&&std::abs(*admitted->receiver_margin_db-(floor?13.018:13.367))<.01&&
              live_path_fits(orbit,*admitted,{},tx,rx,0,s,admitted->start_utc)&&
              live_path_fits(orbit,*admitted,{},tx,rx,0,s,admitted->start_utc+op.launch_slack_seconds),
              "TO-108 lost a complete word or let the receiver change its Auto schedule");
        // A 50-mile disk fails at the original opening. A stricter
        // reserve forces a Self fallback which still cannot cover 100 miles.
        op.reception_radius_miles=50;
        const auto area=assessed();
        check(!area.transfer&&area.failure==SatellitePassAssessment::receiver_unreachable&&
              !area.sensitivity_deficit_db&&!live_path_fits(orbit,*admitted,{},tx,rx,50,s,admitted->start_utc),
              "TO-108 accepted a point forecast for a wider reception area");
        op.reception_radius_miles=100;
        s.margin_db=14.;
        const auto fallback=general();
        const auto checked=assessed();
        check(fallback&&fallback->broadcast&&fallback->coverage_fraction==0.&&!fallback->receiver_margin_db&&
              fallback->min_margin_db>=s.margin_db&&
              std::abs(fallback->start_utc-(floor?opening:1798604574.72))<.001&&
              std::abs(fallback->end_utc-fallback->start_utc-duration)<.001&&
              live_path_fits(orbit,*fallback,{},tx,tx,0,s,fallback->start_utc)&&
              !checked.transfer&&checked.failure==SatellitePassAssessment::receiver_unreachable&&
              !checked.sensitivity_deficit_db,
              "TO-108 receiver changed the local fallback or became a sensitivity deficit");
        // Compare both calendars at the same reserve, just above the
        // integrated limit of the more sensitive sparse page.
        op.reception_radius_miles=0;
        s.margin_db=15.;
        const auto near=assessed();
        check(!near.transfer&&near.sensitivity_deficit_db==(floor?.75:.25),
              "TO-108 lost the short page advantage at the reserve boundary");
    }
    const auto automatic=settings;
    settings.watts=35.;
    const auto live=schedule(settings);
    check(live&&live->coverage_fraction==.0625&&live->link.plan.profile.mfsk_sparse_utc&&
          live->min_margin_db>=settings.margin_db&&live->receiver_margin_db>=settings.margin_db&&
          live->link.effective_watts==35.&&std::abs(live->end_utc-live->start_utc-98.304)<.001&&
          satellite_pass_watts(orbit,op,tx,automatic,live->start_utc)==25.2&&
          satellite_pass_watts(orbit,op,tx,automatic,(live->start_utc+live->end_utc)/2)==35.&&
          satellite_pass_watts(orbit,op,tx,automatic,live->latest_end_utc)==25.2&&
          live_path_fits(orbit,*live,{},tx,rx,0,settings,live->start_utc),
          "TO-108 failed to admit a viable omnidirectional page");
    settings.watts=0.;
    settings.auto_scale=1.5;
    const auto scaled=schedule(settings);
    check(scaled&&scaled->coverage_fraction==live->coverage_fraction&&
          scaled->opening==live->opening&&scaled->end_utc==live->end_utc&&
          scaled->min_margin_db==live->min_margin_db&&
          live_path_fits(orbit,*scaled,{},tx,rx,0,settings,scaled->start_utc),
          "TO-108 scaled Auto and fixed full power disagree after the USB limit");
    settings.watts=4.;
    check(!schedule(settings),"TO-108 admitted a page without the physical reserve");
    const auto plans=pass_receive_plans(relay,relay.uplink_hz+offset,settings);
    const auto& sent=live->link.plan.profile;
    const auto match=std::ranges::find_if(plans,[&](const auto& plan) {
        return plan.profile.mfsk_sparse_utc==sent.mfsk_sparse_utc&&
               plan.profile.copies==sent.copies&&plan.profile.mfsk_looks==sent.mfsk_looks&&
               plan.profile.mfsk_interleave_depth()==sent.mfsk_interleave_depth()&&
               plan.profile.waveform==sent.waveform;
    });
    double work=0.;
    for(const auto& plan:plans)work+=plan.estimated_receiver_work;
    check(match!=plans.end()&&work<=1.,
          "TO-108 public RX calendars disagree with TX or exceed the work budget");
    const auto sparse=std::ranges::find_if(plans,[](const auto& plan){return plan.profile.mfsk_sparse_utc;});
    const auto fast=std::ranges::find_if(plans,[](const auto& plan){
        return !plan.profile.mfsk_sparse_utc&&plan.profile.mfsk_interleave_depth()>=5&&
               plan.profile.utc_slot()==std::chrono::milliseconds{56320};
    });
    check(sparse!=plans.end()&&fast!=plans.end()&&std::ranges::any_of(plans,[](const auto& plan){
        return !plan.profile.mfsk_sparse_utc&&plan.profile.utc_slot()==std::chrono::milliseconds{286720};
    }),"TO-108 short-page calendar displaced a full-pass or five-word profile");
    to108_sparse_page(*sparse);
    check_cycle_bound(*fast);

    // Unknown opening phase, residual drift and a relay worse than the
    // nominal two seconds in seven. The receiver has no gate information.
    constexpr std::array<std::uint16_t,5> words{1004,871,493,517,993};
    for(unsigned n:{1u,5u}) {
        auto plan=*fast;
        plan.cn0_db_hz=n==1?28.:38.;
        matrix::Simulation sim;
        sim.seed=44882+n;
        sim.relay_cycle=n==1?matrix::SimulationRelayCycle{7.,2.,.63}:
                             matrix::SimulationRelayCycle{7.2,1.6,5.75};
        const double offset_hz=n==1?281.25:-187.5;
        const double seconds=plan.word_seconds*n;
        sim.path_frequencies={{0.,offset_hz},{seconds,offset_hz+.1*seconds}};
        if(n==5)sim.path_gains={{{0.,11.},std::nullopt},{{102.,14.},-22.},{{204.,5.},std::nullopt}};
        const auto data=std::span(words).first(n);
        const auto result=run(plan,sim,data);
        check(!result.premature&&result.completions==1&&std::ranges::equal(result.decoded,data),
              "TO-108 public page lost DATA or closed incorrectly");
    }
}

void long_pass_message() {
    const auto& rs=mode(44909);
    SatelliteSettings settings{40,12,13};
    settings.fill_pass=true;
    const auto plans=pass_receive_plans(rs,rs.uplink_hz+matrix_channel(rs).offset_hz,settings);
    constexpr std::array<std::uint16_t,13> words{173,841,39,388,415,899,901,92,68,121,812,1,1023};
    const auto choice=std::ranges::find_if(plans,[&](const auto& plan) {
        return plan.profile.mfsk_group(words.size(),0).depth==words.size() &&
               plan.word_seconds*words.size()<=pass_data_target(rs);
    });
    check(choice!=plans.end(),"No full-width thirteen-word RS-44 calendar");
    auto plan=*choice;
    plan.cn0_db_hz=37.;
    const double half=plan.word_seconds*words.size()/2;
    for(double start:{0.,half/2,half}) {
        matrix::Simulation sim;
        sim.path_gains={{{start,half},std::nullopt}};
        sim.path_frequencies={{0.,37.},{2.*half,37.}};
        const auto result=run(plan,sim,words);
        check(!result.premature&&result.completions==1&&std::ranges::equal(result.decoded,words),
              "RS-44 lost DATA or closure during a half-pass fade");
        std::cout<<"RS-44 "<<words.size()<<" words, blackout "<<start<<" + "<<half<<" s passed\n";
    }
}

void step() {
    const auto& relay=mode(43803);
    const auto gap=matrix_interruption(relay,1.);
    // Exercise both the high-level saturation limit and a weaker path
    // consuming all 8 dB of requested reserve without replanning the word.
    for(const auto [rated,received]:{std::pair{48.,48.},std::pair{37.,29.}}) {
        auto plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(relay.norad),relay.uplink_hz,rated,8,gap);
        const double jump=.8*plan.search.carrier_radius_hz;
        check(jump>0&&jump<plan.search.carrier_radius_hz,"JO-97 jump left the declared acquisition range");
        // A local frequency window sees only one side of this jump.
        // Check the full-aperture saturation ceiling independently of
        // the fresh noise draw and of the other windows' scores.
        const auto& p=plan.profile;
        const double n=p.tone_count()*gap.surviving_fraction(plan.word_seconds,p.tone_samples()/p.iq_rate_hz());
        const double cutoff=plan.search.energy_cutoff_for(p,true);
        const double k=1.+std::floor(2.*plan.search.spread_bins*p.mfsk_frequency_bin_hz()/p.tone_spacing_hz());
        check(plan.fits&&plan.margin_db>=8.&&n*(p.position_count()-k)/(2.*k)>cutoff*cutoff,
              "JO-97 restart misses full-width reserve or saturates below acquisition");
        plan.cn0_db_hz=received;
        const double at=plan.word_seconds-.5;
        for(const double sign:{-1.,1.}) {
            matrix::Simulation sim;
            sim.path_gains={{{at,1.},std::nullopt}};
            sim.path_frequencies={{0,0},{at+.49,0},{at+.51,sign*jump}};
            expect_complete("JO-97 mid-train restart",plan,sim);
        }
    }
}

void severe_satellite_paths(double extra_loss_db=0.) {
    // Fix the TX geometry, then reduce only the simulated ground C/N0.
    // The receiver must not be handed a new waveform for each loss.
    const auto stressed=[&](const satellite::Mode& relay,matrix::LinkPlan tx,matrix::Simulation sim) {
        tx.cn0_db_hz-=extra_loss_db;
        const auto result=run(tx,std::move(sim));
        if(result.premature||result.completions!=1||!std::ranges::equal(result.decoded,payloads)) {
            std::cerr<<"NORAD "<<relay.norad<<" at "<<relay.uplink_hz<<" Hz, "<<tx.word_seconds
                     <<" s/word, "<<extra_loss_db<<" dB extra loss, "<<result.completions
                     <<" completions, DATA count "<<result.decoded.size()<<'\n';
            throw std::runtime_error("Interrupted replay failed to recover both words and close");
        }
    };
    // These cases intentionally exceed the single-gap defaults in the
    // planner. They exercise the rendered waveform and the native blind
    // receiver rather than only checking the predicted retained energy.
    const auto& rs44=mode(44909);
    auto plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(rs44.norad),
                              rs44.uplink_hz,48,8,matrix_interruption(rs44,20.));
    matrix::Simulation fades;
    fades.path_gains={{{2.5,14.},-23.},{{plan.word_seconds+1.0,17.},-27.},
                      {{1.65*plan.word_seconds+3.0,12.},-22.}};
    stressed(rs44,plan,fades);

    // AO-73's temperature-driven displacement is a separate concern from
    // fades. A residual linear motion after the modeled correction checks
    // that the tones remain trackable during a long word.
    const auto& ao73=mode(39444);
    plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(ao73.norad),
                              ao73.uplink_hz,48,8,matrix_interruption(ao73,10.));
    matrix::Simulation thermal;
    thermal.path_gains={{{1.5,13.},-22.},{{plan.word_seconds+2.,10.},-24.}};
    thermal.path_frequencies={{0.,0.},{plan.word_seconds,35.},{2*plan.word_seconds,70.}};
    stressed(ao73,plan,thermal);

    // TO-108 combines a shorter, phase-shifted gate with one fully erased
    // opening and a separate deep fade. The receiver still needs the real
    // quiet tail after the train before it can report completion.
    const auto& to108=mode(44881);
    plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(to108.norad),
                              to108.uplink_hz,48,8,matrix_interruption(to108));
    matrix::Simulation compound;
    constexpr double period=7., on=1.6, phase=5.75;
    compound.relay_cycle=matrix::SimulationRelayCycle{period,on,phase};
    double lost_opening=std::fmod(period-phase,period);
    while(lost_opening<plan.word_seconds*.75)lost_opening+=period;
    check(lost_opening+on<2*plan.word_seconds,"TO-108 lost opening is outside the keyed train");
    compound.path_gains={{{plan.word_seconds*.18,11.},-25.},
                         {{lost_opening,on+.1},std::nullopt}};
    stressed(to108,plan,compound);

    // AO-7 A and B are mutually exclusive operating modes. Each branch must
    // work as an independently selected path through a stressed pass. Do not
    // model them as simultaneous diversity on one radio or one spacecraft.
    std::vector<const satellite::Mode*> ao7;
    for(const auto& candidate:satellite::catalog())
        if(candidate.norad==7530)ao7.push_back(&candidate);
    check(ao7.size()==2&&ao7[0]->uplink_hz!=ao7[1]->uplink_hz&&
          ao7[0]->inverting!=ao7[1]->inverting,"AO-7 A/B mode identity was lost");
    for(unsigned i=0;i<ao7.size();++i) {
        plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(ao7[i]->norad),
                                  ao7[i]->uplink_hz,48,8,matrix_interruption(*ao7[i],10.));
        matrix::Simulation mode_path;
        mode_path.path_gains=i==0?std::vector<matrix::SimulationPathGain>{{{3.,10.},-24.}}:
                                     std::vector<matrix::SimulationPathGain>{{{plan.word_seconds+1.,12.},-26.}};
        stressed(*ao7[i],plan,mode_path);
    }
}
}

int main(int argc, char** argv) {
    try {
        if(argc==2 && std::string_view(argv[1])=="--long-pass") {
            long_pass_message();
            return 0;
        }
        if(argc==2 && std::string_view(argv[1])=="--loss-sweep") {
            for(double db:{3.,6.,10.,15.,20.}) {
                severe_satellite_paths(db);
                std::cout<<"Five stressed paths recovered at "<<db<<" dB additional RX loss"<<std::endl;
            }
            return 0;
        }
        if(argc==2 && std::string_view(argv[1])=="--calendars") {
            SatelliteSettings settings{40,12,13};
            settings.fill_pass=true;
            for(const auto& m:satellite::catalog()) {
                if(!pass_data_target(m))continue;
                double total=0;
                for(const auto& plan:pass_receive_plans(m,m.uplink_hz+matrix_channel(m).offset_hz,settings)) {
                    const auto& p=plan.profile;
                    total+=plan.estimated_receiver_work;
                    std::cout<<m.norad<<" up="<<m.uplink_hz<<" word="<<plan.word_seconds
                             <<" copies="<<p.copies<<" looks="<<p.mfsk_looks<<" positions="<<p.position_count()
                             <<" hold_s="<<1./p.fsk_rate_hz()<<" radius_hz="<<plan.search.carrier_radius_hz
                             <<" min_cn0_at_13db="<<plan.cn0_db_hz-plan.margin_db+13.
                             <<" depth="<<p.mfsk_interleave_depth()<<" work="<<plan.estimated_receiver_work
                             <<" retained="<<1-plan.modeled_outage_fraction<<" total="<<total<<'\n';
                }
                check(total>0.&&total<=1.,"No bounded satellite bank");
            }
            return 0;
        }
        if (const auto compute=matrix::test::timing_compute(argc,argv)) {
            // Use the planner's actual aperture and adaptive group widths.
            for (auto [norad,cn0] : {std::pair{44909,28},std::pair{44881,33}}) {
                const auto& relay=mode(norad);
                const auto plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(relay.norad),
                                                      relay.uplink_hz,cn0,3,matrix_interruption(relay));
                check(plan.fits&&plan.profile.mfsk_interleave_depth()>1,"Expected interleaved Auto plan");
                std::cout<<"NORAD "<<norad<<" C/N0 "<<cn0<<" dB-Hz · max depth "
                         <<plan.profile.mfsk_interleave_depth()<<'\n';
                matrix::test::measure_blind(plan.profile,plan.search,*compute);
            }
            return 0;
        }
        continuous_replay=argc==2&&std::string_view(argv[1])=="--continuous-replay";
        check(argc==1||continuous_replay,"Expected no arguments, --long-pass, --loss-sweep, --calendars, --continuous-replay, --timing, --timing-auto or --timing-gpu");
        const auto& rs44=mode(44909);
        const auto baseline=shared_satellite_plan(matrix::SatelliteChannel::scheduled(rs44.norad),rs44.uplink_hz,48,8,{});
        expect_complete("RS-44 without interruptions",baseline,{});
        cycle();
        scheduled_cycle();
        to108_public_pages();
        fading();
        step();
        severe_satellite_paths();
        std::cout<<"Satellite interruption replays passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
