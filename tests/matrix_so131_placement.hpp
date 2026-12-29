#pragma once

// Independent opening oracle for an asymmetric two-station path. Shared
// C/N0 fixes the geometry. The declared threshold is then just below the
// strongest complete reservation, away from common culmination.
namespace {
void check_so131_placement() {
    const auto mode=std::ranges::find(catalog(),101101,&Mode::norad);
    require(mode!=catalog().end(),"Missing SO-131 placement fixture");
    const Orbit orbit(builtin_elements().at(101101));
    const double t=orbit.epoch_utc();
    const auto site=[&](double at) {
        const auto p=orbit.at(at,{}).value();
        return Site{p.latitude_deg,p.longitude_deg,0.};
    };
    constexpr unsigned radius=25;
    for(double asymmetry:{70.,150.}) {
        const auto tx=site(t-asymmetry),rx=site(t+asymmetry);
        const auto passes=predict_common_passes(orbit,tx,rx,t-600.,1200.,{},5.,radius);
        require(passes.size()==1,"Missing asymmetric SO-131 pass");
        SatelliteOpportunity op{std::size_t(mode-catalog().begin()),passes.front(),0.,{}};
        op.reception_radius_miles=radius;
        op.launch_slack_seconds=15.;
        SatelliteSettings settings;
        settings.fill_pass=true;
        settings.minimum_word_seconds=20.;
        settings.shared_cn0_db_hz=55.;
        settings.peer_gain_db=15.;
        settings.watts=50.;
        settings.automatic_power=true;
        auto gap=matrix_interruption(*mode,settings.gap_seconds);
        gap.minimum_word_seconds=settings.minimum_word_seconds;
        const auto plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(mode->norad),
            mode->uplink_hz,*settings.shared_cn0_db_hz,settings.margin_db,gap,satellite_page_depth,false);
        require(plan.fits&&plan.profile.so131_narrow&&!plan.profile.packed(),
                "Missing fixed SO-131 calendar");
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
            // The reference has one downlink maximum. Finer samples than
            // the production quote confirm both edges and the RX disk.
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
        require(loss>0.&&std::abs(start+span*.5-op.window.peak_utc)>60.,
                "SO-131 fixture lacks a separate downlink optimum");
        const auto forecast=[&] {
            return plan_transfer(orbit,op,tx,rx,settings,t-600.,1,matrix::satellite_quiet_slots,
                                 {},SatelliteSchedule::conditional);
        };
        settings.indoor_loss_db=loss-.00001;
        const auto found=forecast();
        require(found&&found->opening==best&&found->min_margin_db>=settings.margin_db&&
                std::abs(found->latest_end_utc-start-span)<1.e-5&&
                live_path_fits(orbit,*found,{},tx,rx,radius,settings,start),
                "SO-131 missed the marginal complete reservation on the UTC grid");
        auto edge=op;
        edge.window={start-.25,start+span+.251,start+.5*span,op.window.peak_elevation_deg,false};
        edge.prefer_current=true;
        const auto late=[&](double now) {
            return plan_transfer(orbit,edge,tx,rx,settings,now,1,matrix::satellite_quiet_slots,
                                 {},SatelliteSchedule::conditional);
        };
        const auto exact=late(start);
        require(exact&&exact->opening==best&&!late(start+.01),
                "SO-131 lost an aligned opening or borrowed time after its last launch");
        settings.indoor_loss_db=loss+.00001;
        require(!forecast(),"SO-131 admitted a weaker-than-required endpoint");
        settings.indoor_loss_db=0.;
        settings.watts=.0001;
        require(!forecast(),"SO-131 opening search bypassed uplink capture");
    }
}
}
