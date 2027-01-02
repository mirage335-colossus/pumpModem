#pragma once
#include "datapump/satellite/gp.hpp"
#include "matrix_fm_placement.hpp"
#include <fstream>

namespace {
// Every accepted placement must be actionable without selecting a private
// receiver profile. Use two real sites and a fixed epoch relative
// to the bundled elements, not the host clock or a live orbit source.
void check_so50_auto(bool replay=false,const char* archive=nullptr) {
    const auto mode=std::ranges::find(catalog(),27607,&Mode::norad);
    require(mode!=catalog().end(),"Missing SO-50 Auto fixture");
    const Orbit orbit=[&] {
        if(archive) {
            std::ifstream input(archive);
            const std::string kvn{std::istreambuf_iterator<char>(input),{}};
            return Orbit(parse_gp_kvn(kvn).at(27607));
        }
        const auto el=builtin_elements().at(27607);
        return Orbit(el.line1,el.line2);
    }();
    const Site tx{30.5052,-97.8203,240},rx{34.81,-92.21,166};
    constexpr double field_start=1798568026.112; // 2026-12-29, Arkansas A
    const auto from=archive?1798502400.:orbit.epoch_utc();
    SatelliteSettings defaults;
    defaults.margin_db=13.; // Retain the broad-coverage comparison at its original reserve.
    defaults.watts=0.;
    defaults.automatic_power=defaults.fill_pass=true;
    defaults.orbit_scenario=OrbitScenario::exact;
    unsigned standard=0,deep=0,pages=0,singles=0,brief_pages=0;
    const auto week=predict_passes(orbit,tx,from,7*86400.);
    bool half_area=false;
    // Check a second receiver gain at the same 13 dB operating reserve.
    struct Trial {unsigned words;bool directional;};
    for(auto pass:week) {
        SatelliteOpportunity op{std::size_t(mode-catalog().begin()),pass,0.,{}};
        op.launch_slack_seconds=so50_launch_slack_seconds;
        for(auto [words,directional]:{Trial{1,false},Trial{5,false},Trial{1,true}}) {
            if(directional&&half_area)continue;
            auto settings=defaults;
            if(directional)settings.peer_gain_db=6.;
            bool veto=false;
            auto transfer=plan_transfer(orbit,op,tx,rx,settings,from,words,matrix::satellite_quiet_slots,
                                        {},SatelliteSchedule::conditional,&veto);
            if(archive&&words==1&&!directional&&pass.start_utc<field_start&&pass.end_utc>field_start) {
                auto local=op;
                local.check_receiver=false;
                const auto reference=plan_transfer(orbit,local,tx,rx,settings,from,words,
                    matrix::satellite_quiet_slots,{},SatelliteSchedule::conditional);
                require(bool(reference)==(veto||transfer)&&
                        (!transfer||(reference->opening==transfer->opening&&!veto)),
                        "SO-50 archived receiver changed the broadcast opening");
                if(reference)
                    std::cout<<"SO-50 A, delay_s="<<reference->start_utc-field_start
                             <<" DATA_s="<<reference->end_utc-reference->start_utc
                             <<" margin_dB="<<reference->min_margin_db
                             <<" area="<<reference->coverage_fraction<<" receiver_veto="<<veto<<'\n';
            }
            if(!transfer)continue;
            const auto& t=*transfer;
            if(words==1&&!directional)++singles;
            require(t.broadcast&&t.receiver_margin_db&&*t.receiver_margin_db>=13.&&
                    t.min_margin_db>=13.&&t.start_utc>=pass.start_utc&&
                    t.latest_end_utc<=pass.end_utc&&t.latest_end_utc-t.start_utc<=so50_timer_seconds&&
                    t.latest_end_utc-t.end_utc>=so50_launch_slack_seconds-.001&&
                    live_path_fits(orbit,t,{},tx,rx,0,settings,t.start_utc),
                    "SO-50 Auto reservation failed admission or live recheck");
            auto changed=settings;
            changed.indoor_loss_db=30.;
            require(!live_path_fits(orbit,t,{},tx,rx,0,changed,t.start_utc),
                    "SO-50 accepted a stale path after a material loss");
            changed=settings;
            changed.margin_db=20.;
            require(!live_path_fits(orbit,t,{},tx,rx,0,changed,t.start_utc),
                    "SO-50 accepted a stale reservation after a change to Margin");
            const auto& p=t.link.plan.profile;
            if(!p.mfsk_sparse_utc)continue;
            if(directional) {
                half_area=p.fm_half_khz()&&t.coverage_fraction==.5;
                continue;
            }
            if(words==1) {
                if(p.fm_half_khz())++standard;
                else ++deep;
            } else if(p.fm_half_khz()) {
                ++pages;
                if(p.address_step()==1)++brief_pages;
                if(!replay)continue;
                const auto simulated=plan_transfer(orbit,op,tx,rx,settings,from,words,
                    matrix::satellite_quiet_slots,{},SatelliteSchedule::simulated);
                if(!simulated||!simulated->link.plan.profile.mfsk_sparse_utc||
                   !simulated->link.plan.profile.fm_half_khz())continue;
                matrix::Simulation sim;
                apply_transfer(sim,*simulated);
                sim.seed=27607;
                sim.carrier_hz=53.;
                require(blind_fm_page(*mode,simulated->link.plan,simulated->opening,sim,30.,0,27608,
                                      true,words,std::chrono::milliseconds(5500)),
                        "SO-50 failed blind sparse multiword FM replay");
                replay=false;
            }
        }
    }
    require(half_area&&standard&&pages&&!replay,
            "SO-50 Auto missed a public sensitivity class or a five-word page");
    if(archive)
        std::cout<<"SO-50 reference week, local="<<week.size()<<" singles="<<singles
                 <<" standard="<<standard<<" deep="<<deep<<" brief_pages="<<brief_pages<<" standard_pages="<<pages-brief_pages
                 <<" auto_floor_s="<<so50_auto_minimum_seconds<<'\n';
    // Keep the fresh-default result separate from the historical 13 dB
    // comparison. Apply the installed vertical pattern on both legs.
    SatelliteSettings automatic;
    automatic.watts=0.;
    automatic.automatic_power=true;
    automatic.fill_pass=true;
    automatic.automatic_tx_antenna=automatic.automatic_rx_antenna=true;
    automatic.orbit_scenario=OrbitScenario::exact;
    bool single=false,pair=false,long_word=false,short_window=false;
    for(const auto& pass:week) {
        SatelliteOpportunity op{std::size_t(mode-catalog().begin()),pass,0.,{}};
        op.launch_slack_seconds=so50_launch_slack_seconds;
        op.check_receiver=false;
        const auto offer=[&](unsigned words,double floor=0.) {
            auto s=automatic;
            s.minimum_word_seconds=floor;
            auto t=plan_transfer(orbit,op,tx,tx,s,from,words,matrix::satellite_quiet_slots,
                                 {},SatelliteSchedule::conditional);
            if(t)require(t->min_margin_db>=s.margin_db&&live_path_fits(orbit,*t,{},tx,tx,0,s,t->start_utc),
                         "SO-50 lost the requested reserve or live recheck");
            return t;
        };
        for(unsigned words:{1u,2u}) {
            const auto t=offer(words);
            if(!t)continue;
            const auto data=t->end_utc-t->start_utc;
            require(data>=so50_auto_minimum_seconds-1e-6,"SO-50 Auto offered too little DATA");
            if(t->coverage_fraction==.5&&t->min_margin_db>=4.&&
               std::abs(data-24.576)<1e-6&&t->link.plan.profile.address_step()==(words==1?2:1))
                (words==1?single:pair)=true;
        }
        if(!long_word)if(auto t=offer(1,147.456))
            long_word=t->link.plan.word_seconds==147.456;
        // An entire one-opening word fits on this shortened pass. Its
        // activation allowance must not count toward the Auto DATA floor.
        if(!short_window) {
            if(pass.peak_utc-pass.start_utc<23.||pass.end_utc-pass.peak_utc<23.)continue;
            op.window.start_utc=pass.peak_utc-23.;
            op.window.end_utc=pass.peak_utc+23.;
            if(auto brief=offer(1,12.288)) {
                brief->pass_target_seconds=pass_data_target(*mode);
                require(!live_path_fits(orbit,*brief,{},tx,tx,0,automatic,brief->start_utc),
                        "Live preflight accepted a short word relabeled Auto");
                require(!offer(1),"SO-50 squeezed a short Auto word in beside setup");
                short_window=true;
            }
        }
        if(single&&pair&&long_word&&short_window)break;
    }
    require(single&&pair&&long_word&&short_window,
            "SO-50 missed a two-opening train, deep fallback or short-window control");
}

void check_so50_placement() {
    const auto mode=std::ranges::find(catalog(),27607,&Mode::norad);
    require(mode!=catalog().end(),"Missing SO-50 placement fixture");
    const auto el=builtin_elements().at(27607);
    const Orbit orbit(el.line1,el.line2);
    SatelliteSettings settings;
    settings.watts=50.;
    settings.automatic_power=true;
    settings.shared_cn0_db_hz=32.;
    settings.peer_gain_db=3.; // Allow the fixed calendar at half area.
    const auto plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(27607),
        mode->uplink_hz,*settings.shared_cn0_db_hz,settings.margin_db,
        matrix_interruption(*mode,settings.gap_seconds),1,true);
    require(plan.fits&&plan.profile.fm_compact&&!plan.profile.packed(),"Missing fixed SO-50 calendar");
    check_fm_placement(std::size_t(mode-catalog().begin()),orbit,settings,plan,110.,-210.,
                       so50_launch_slack_seconds);
}
}
