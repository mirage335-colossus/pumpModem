#pragma once
#include "datapump/satellite/gp.hpp"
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
    SatelliteSettings settings;
    settings.watts=0.;
    settings.automatic_power=settings.fill_pass=true;
    settings.orbit_scenario=OrbitScenario::exact;
    unsigned brief=0,deep=0,pages=0,singles=0;
    const auto week=predict_common_passes(orbit,tx,rx,from,7*86400.);
    for(auto pass:week) {
        SatelliteOpportunity op{std::size_t(mode-catalog().begin()),pass,0.,{}};
        op.launch_slack_seconds=so50_launch_slack_seconds;
        for(unsigned words:{1u,5u}) {
            auto transfer=plan_transfer(orbit,op,tx,rx,settings,from,words,matrix::satellite_quiet_slots,
                                        {},SatelliteSchedule::conditional);
            if(!transfer)continue;
            const auto& t=*transfer;
            if(words==1) {
                ++singles;
                if(archive&&pass.start_utc<field_start&&pass.end_utc>field_start)
                    std::cout<<"SO-50 A, delay_s="<<t.start_utc-field_start<<" DATA_s="<<t.end_utc-t.start_utc
                             <<" margin_dB="<<t.min_margin_db<<'\n';
            }
            require(t.min_margin_db>=13.&&t.start_utc>=pass.start_utc&&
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
            if(words==1) {
                if(p.fm_half_khz())++brief;
                else ++deep;
            } else if(p.fm_half_khz()) {
                ++pages;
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
    require(brief&&deep&&pages&&!replay,"SO-50 Auto missed a public sensitivity class or a five-word page");
    if(archive)
        std::cout<<"SO-50 reference week, common="<<week.size()<<" singles="<<singles
                 <<" brief="<<brief<<" deep="<<deep<<" brief_pages="<<pages<<'\n';
}

// Independent small grid oracle. Offset the two stations along the ground
// track, then set the loss just at the best complete word's boundary. A
// coarse search around common culmination misses this opportunity.
void check_so50_placement() {
    const auto mode=std::ranges::find(catalog(),27607,&Mode::norad);
    require(mode!=catalog().end(),"Missing SO-50 placement fixture");
    const auto el=builtin_elements().at(27607);
    const Orbit orbit(el.line1,el.line2);
    const double t=orbit.epoch_utc();
    const auto site=[&](double at) {
        const auto p=orbit.at(at,{}).value();
        return Site{p.latitude_deg,p.longitude_deg,0.};
    };
    const auto tx=site(t-110.),rx=site(t+110.);
    constexpr unsigned radius=25;
    const auto passes=predict_common_passes(orbit,tx,rx,t-600.,1200.,{},5.,radius);
    require(passes.size()==1,"Missing asymmetric SO-50 pass");
    SatelliteOpportunity op{std::size_t(mode-catalog().begin()),passes.front(),0.,{}};
    op.reception_radius_miles=radius;
    op.launch_slack_seconds=so50_launch_slack_seconds;
    SatelliteSettings settings;
    settings.watts=50.;
    settings.automatic_power=true;
    settings.shared_cn0_db_hz=32.;
    const auto plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(27607),
        mode->uplink_hz,*settings.shared_cn0_db_hz,settings.margin_db,
        matrix_interruption(*mode,settings.gap_seconds),1,true);
    require(plan.fits&&plan.profile.fm_compact&&!plan.profile.packed(),"Missing fixed SO-50 calendar");
    const auto& p=plan.profile;
    const double span=plan.word_seconds+op.launch_slack_seconds;
    const auto first=matrix::utc_data_start_at_or_after(matrix::UtcTime{
        std::chrono::ceil<std::chrono::nanoseconds>(std::chrono::duration<double>(
            op.window.start_utc+.25))},p);
    double strongest=-std::numeric_limits<double>::infinity();
    matrix::UtcTime best{};
    for(auto at=first;;at+=p.utc_opening_period()) {
        const double begin=std::chrono::duration<double>(at.time_since_epoch()).count();
        if(begin+span>op.window.end_utc-.25)break;
        // Sample more finely than the production 5 s grid. The clear path
        // on this fixture has a single maximum, with the weaker edge
        // limiting each reservation. Check the uplink and RX disk too.
        double worst=std::numeric_limits<double>::infinity();
        for(int n=0;n<=64;++n) {
            const double when=begin+span*n/64.;
            const auto up=orbit.at(when,tx).value();
            const auto down=reception_bound(orbit.at(when,rx).value(),rx,radius).value();
            if(std::min(up.elevation_deg,down.elevation_deg)<5.) {
                worst=-std::numeric_limits<double>::infinity();
                break;
            }
            worst=std::min(worst,satellite_budget(*mode,up,down,settings).cn0_db_hz);
            if(worst<=strongest)break;
        }
        if(worst>strongest) {strongest=worst;best=at;}
    }
    const double loss=strongest-*settings.shared_cn0_db_hz;
    const double start=std::chrono::duration<double>(best.time_since_epoch()).count();
    require(loss>0.&&std::abs(start+span*.5-op.window.peak_utc)>30.,
            "SO-50 fixture lacks a separate downlink optimum");
    const auto schedule=[&] {
        return plan_transfer(orbit,op,tx,rx,settings,t-600.,1,matrix::satellite_quiet_slots,
                             {},SatelliteSchedule::conditional);
    };
    settings.indoor_loss_db=loss-.00001;
    const auto found=schedule();
    require(found&&found->opening==best&&found->min_margin_db>=settings.margin_db&&
            std::abs(found->latest_end_utc-start-span)<1.e-5&&
            live_path_fits(orbit,*found,{},tx,rx,radius,settings,start),
            "SO-50 missed the marginal full reservation on the UTC grid");
    auto edge=op;
    edge.window={start-.25,start+span+.251,start+.5*span,op.window.peak_elevation_deg,false};
    edge.prefer_current=true;
    const auto late=[&](double now) {
        return plan_transfer(orbit,edge,tx,rx,settings,now,1,matrix::satellite_quiet_slots,
                             {},SatelliteSchedule::conditional);
    };
    const auto exact=late(start);
    require(exact&&exact->opening==best&&!late(start+.01),
            "SO-50 lost an aligned opening or borrowed time after its last launch");
    settings.indoor_loss_db=loss+.00001;
    require(!schedule(),"SO-50 admitted a weaker-than-required endpoint");
}
}
