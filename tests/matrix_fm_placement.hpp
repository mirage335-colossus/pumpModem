#pragma once

namespace {
// Independent half-area reference for the 5-degree footprint. A spherical
// cap's area is proportional to sin²(theta/2), not to its angular radius.
Position half_area_downlink(double altitude) {
    constexpr double radius=6400.,rad=std::numbers::pi/180.;
    const double r=radius+altitude;
    const double outer=std::acos(radius*std::cos(5.*rad)/r)-5.*rad;
    const double theta=2.*std::asin(std::sin(outer*.5)/std::sqrt(2.));
    const double x=r*std::sin(theta),y=r*std::cos(theta)-radius;
    Position down{};
    down.altitude_km=altitude;
    down.elevation_deg=std::atan2(y,x)/rad;
    down.range_km=std::hypot(x,y);
    return down;
}

// Exhaust every legal UTC opening with a fixed public calendar, including
// the entire launch allowance. Price the actual uplink against the cap
// before bringing in a displaced receiver with a different optimum.
void check_fm_placement(std::size_t index,const Orbit& orbit,SatelliteSettings settings,
                        const matrix::LinkPlan& plan,double shift,double offset,double slack) {
    const auto& mode=catalog()[index];
    const double t=orbit.epoch_utc();
    const auto site=[&](double at) {
        const auto p=orbit.at(at,{}).value();
        return Site{p.latitude_deg,p.longitude_deg,0.};
    };
    const auto tx=site(t-shift),rx=site(t-shift+offset);
    constexpr unsigned radius=25;
    const auto passes=predict_passes(orbit,tx,t-600.,1200.);
    require(passes.size()==1,"Missing local FM placement pass");
    SatelliteOpportunity op{index,passes.front(),0.,{}};
    op.reception_radius_miles=radius;
    op.launch_slack_seconds=slack;
    const auto& p=plan.profile;
    const double span=plan.word_seconds+slack;
    const auto first=matrix::utc_data_start_at_or_after(matrix::UtcTime{
        std::chrono::ceil<std::chrono::nanoseconds>(std::chrono::duration<double>(
            op.window.start_utc+.25))},p);
    constexpr double inf=std::numeric_limits<double>::infinity(),epsilon=.00001;
    double strongest=-inf,runner_up=-inf,peer_best=-inf,peer_level=-inf;
    matrix::UtcTime best{};
    for(auto at=first;;at+=p.utc_opening_period()) {
        const double begin=std::chrono::duration<double>(at.time_since_epoch()).count();
        if(begin+span>op.window.end_utc-.25)break;
        double worst=inf,peer=inf;
        // A finer grid than the production quote, including both edges.
        for(int n=0;n<=64;++n) {
            const double when=begin+span*n/64.;
            const auto up=orbit.at(when,tx).value();
            const auto down=half_area_downlink(up.altitude_km);
            const auto disk=reception_bound(orbit.at(when,rx).value(),rx,radius).value();
            worst=std::min(worst,up.elevation_deg<5.?-inf:
                satellite_budget(mode,up,down,settings).cn0_db_hz);
            peer=std::min(peer,std::min(up.elevation_deg,disk.elevation_deg)<5.?-inf:
                satellite_budget(mode,up,disk,settings).cn0_db_hz);
        }
        peer_best=std::max(peer_best,peer);
        if(worst>strongest) {
            runner_up=strongest;
            strongest=worst;
            best=at;
            peer_level=peer;
        } else runner_up=std::max(runner_up,worst);
    }
    const double loss=strongest-*settings.shared_cn0_db_hz;
    const double start=std::chrono::duration<double>(best.time_since_epoch()).count();
    require(loss>0.&&strongest-runner_up>epsilon&&peer_best>peer_level&&peer_level>strongest&&
            std::abs(start+span*.5-op.window.peak_utc)>60.,
            "FM fixture lacks a unique broadcast optimum distinct from the receiver");
    const auto forecast=[&](SatelliteOpportunity pass,Site peer,double now,bool* veto=nullptr) {
        return plan_transfer(orbit,pass,tx,peer,settings,now,1,matrix::satellite_quiet_slots,
                             {},SatelliteSchedule::conditional,veto);
    };
    settings.indoor_loss_db=loss-epsilon;
    auto local=op;
    local.check_receiver=false;
    const auto broadcast=forecast(local,tx,t-600.);
    const auto found=forecast(op,rx,t-600.);
    require(broadcast&&broadcast->broadcast&&broadcast->coverage_fraction==.5&&
            !broadcast->receiver_margin_db&&broadcast->opening==best&&
            broadcast->min_margin_db>=settings.margin_db&&
            std::abs(broadcast->latest_end_utc-start-span)<epsilon,
            "Missed marginal half-area FM reservation on the UTC grid");
    require(found&&found->receiver_margin_db&&found->coverage_fraction==.5&&
            found->opening==best&&found->end_utc==broadcast->end_utc&&
            found->latest_end_utc==broadcast->latest_end_utc&&found->power==broadcast->power&&
            found->min_margin_db==broadcast->min_margin_db&&
            found->link.plan.profile.copies==p.copies&&found->link.plan.profile.mfsk_looks==p.mfsk_looks&&
            found->link.plan.profile.mfsk_sparse_utc==p.mfsk_sparse_utc&&
            std::abs(*found->receiver_margin_db-(peer_level-settings.indoor_loss_db-
                     found->link.plan.cn0_db_hz+found->link.plan.margin_db))<epsilon&&
            live_path_fits(orbit,*found,{},tx,rx,radius,settings,start),
            "FM receiver disk changed the broadcast or mispriced its reservation");

    // A disk around the transmitter would pass at a different time with
    // narrower coverage. A veto must skip the original pass, never retry it.
    auto center=op;
    const double half=span*.5+broadcast->grid_seconds()+1.;
    center.window.start_utc=center.window.peak_utc-half;
    center.window.end_utc=center.window.peak_utc+half;
    const auto alternative=forecast(center,tx,t-600.);
    bool veto=false;
    require(alternative&&alternative->coverage_fraction==.25&&alternative->opening!=best&&
            !forecast(op,tx,t-600.,&veto)&&veto,
            "FM destination veto failed or triggered a narrower retry");

    auto edge=op;
    edge.window={start-.25,start+span+.251,start+.5*span,op.window.peak_elevation_deg,false};
    edge.prefer_current=true;
    const auto exact=forecast(edge,rx,start);
    require(exact&&exact->opening==best&&exact->coverage_fraction==.5&&!forecast(edge,rx,start+.01),
            "FM lost an aligned opening or borrowed time after its last launch");
    settings.indoor_loss_db=loss+epsilon;
    const auto reduced=forecast(local,tx,t-600.);
    require(reduced&&reduced->coverage_fraction==.25&&
            !live_path_fits(orbit,*found,{},tx,rx,radius,settings,start),
            "FM admitted a weaker-than-required half-area endpoint");
    settings.indoor_loss_db=0.;
    settings.watts=.0001;
    require(!forecast(local,tx,t-600.),"FM opening search bypassed uplink capture");
}
}
