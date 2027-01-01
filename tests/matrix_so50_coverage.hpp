#pragma once

// Optional, seeded end-to-end experiment. Deliberately run the public
// 500 Hz calendar even below the scheduler's requested design reserve.
// A rate here is a count of specified cases, not a field probability.
#include <charconv>

namespace {
struct VerticalPageTrial {
    Orbit orbit;
    matrix::LinkPlan plan;
    matrix::UtcTime opening;
    double start, duration;
    Site center;
    unsigned words;
    explicit VerticalPageTrial(const Mode& mode,const Elements& el,unsigned count=5)
        :orbit(mode.norad==27607?Orbit(el.line1,el.line2):Orbit(el)),words(count) {
        SatelliteSettings settings;
        settings.fill_pass=true;
        const auto plans=pass_receive_plans(mode,mode.uplink_hz,settings);
        require(!plans.empty(),"No public page calendar");
        plan=*std::ranges::min_element(plans,{},[&](const auto& item) {
            const double seconds=item.word_seconds*words;
            return std::pair{std::abs(seconds-pass_data_target(mode)),-seconds};
        });
        require(plan.fits&&plan.profile.coded_mfsk&&
                (mode.norad!=27607||plan.profile.fm_half_khz()),"Missing FM page calendar");
        // A high-altitude segment of the fixture orbit. Use true SGP4
        // motion and angular rates throughout the page, including at peak.
        double peak=orbit.epoch_utc();
        for(double t=peak;t<orbit.epoch_utc()+orbit.period_seconds();t+=5.)
            if(orbit.at(t,{})->altitude_km>orbit.at(peak,{})->altitude_km)peak=t;
        at(peak);
        if(mode.norad==27607)require(std::abs(duration-25.6)<.001,"Unexpected SO-50 page duration");
    }
    void at(double midpoint) {
        const auto& p=plan.profile;
        const auto approximate=matrix::UtcTime{std::chrono::seconds{static_cast<long long>(midpoint-plan.word_seconds*words*.5)}};
        opening=matrix::utc_data_start_at_or_after(approximate,p);
        start=std::chrono::duration<double>(opening.time_since_epoch()).count();
        duration=satellite_airtime(p,words,0,matrix::satellite_quiet_slots,
                                   matrix::utc_transmit_word_address(p,opening,0));
        const auto mid=orbit.at(start+.5*duration,{}).value();
        center={mid.latitude_deg,mid.longitude_deg,0.};
    }
    // Place stations around the subpoint. A rising, setting or grazing
    // page is classified by the lower of its two endpoint elevations.
    Site site(double floor,double bearing) const {
        double lo=0.,hi=2300.;
        for(int i=0;i<32;++i) {
            const double miles=.5*(lo+hi);
            const auto s=circle_site(center,miles,bearing);
            const double el=std::min(orbit.at(start,s)->elevation_deg,
                                     orbit.at(start+duration,s)->elevation_deg);
            if(el>=floor)lo=miles;
            else hi=miles;
        }
        return circle_site(center,lo,bearing);
    }
};

void check_so50_path() {
    const auto found=std::ranges::find(catalog(),27607,&Mode::norad);
    require(found!=catalog().end(),"Missing SO-50");
    const VerticalPageTrial t(*found,builtin_elements().at(27607));
    const auto station=t.site(20.,.4),peer=t.site(10.,1.8);
    const auto up=t.orbit.at(t.start,station).value(),down=t.orbit.at(t.start,peer).value();
    const So50Attitude body(34);
    const auto a=body.fields(station,up,peer,down,0.);
    const auto b=body.fields(station,up,peer,down,1.);
    const auto rotated=body.fields(station,up,peer,down,0.,5.);
    require(std::abs(rotated.uplink-a.uplink)>.001&&std::abs(rotated.downlink-a.downlink)>.001,
            "SO-50 lost Faraday rotation on a leg");
    require(std::abs(a.uplink-b.uplink)<1.e-10&&std::abs(a.downlink-b.downlink)<1.e-10,
            "SO-50 antenna pose is not periodic");
    Position zenith=down;
    zenith.elevation_deg=90.;
    const auto z=body.fields(station,up,peer,zenith,0.);
    require(a.uplink==z.uplink&&std::abs(z.downlink)<1.e-10,"Lost independent ground vertical null");
    SatelliteSettings s;
    s.watts=50.;
    s.orbit_scenario=OrbitScenario::exact;
    constexpr double reference=35.;
    const auto path=[&](So50Conditions c) {
        return so50_path(t.orbit,*found,station,peer,s,t.start,t.duration,reference,c);
    };
    const auto full=path({34,12.}),half=path({34,12.,.125}),expired=path({34,12.,.25,2.});
    const auto budget=satellite_budget(*found,up,down,s);
    const double expected=a.downlink*std::pow(10.,(budget.downlink_cn0_db_hz+3.-reference)/20.);
    require(std::abs(full.samples.front().downlink_amplitude-expected)<1.e-8&&
            std::abs(full.samples.front().uplink_cn0_db_hz-budget.uplink_cn0_db_hz-3.-
                     20.*std::log10(std::abs(a.uplink)))<1.e-8,
            "SO-50 physical path double charged polarization, path or projection loss");
    // Compare a 5 dBi vertical with a 6 dBi tracking antenna separately
    // on each leg. The field already includes cos(elevation) in amplitude.
    const auto mixed=[&](double tx,double rx) {
        auto settings=s;
        settings.gain_db=tx;
        settings.peer_gain_db=rx;
        settings.automatic_tx_antenna=uses_vertical_antenna(tx);
        settings.automatic_rx_antenna=uses_vertical_antenna(rx);
        return so50_path(t.orbit,*found,station,peer,settings,t.start,t.duration,reference,{34,12.});
    };
    const auto both=mixed(5.,5.),tracked_tx=mixed(6.,5.),tracked_rx=mixed(5.,6.);
    const auto gain_step=[](double el) {
        return 4.-20.*std::log10(std::cos(el*std::numbers::pi/180.));
    };
    unsigned comparisons=0;
    for(std::size_t i=0;i<both.samples.size();++i) {
        const auto& base=both.samples[i];
        if(std::abs(base.downlink_amplitude)<.01)continue;
        const auto& tx=tracked_tx.samples[i];
        const auto& rx=tracked_rx.samples[i];
        const auto when=t.start+i*both.interval;
        require(tx.downlink_amplitude==base.downlink_amplitude&&
                rx.uplink_cn0_db_hz==base.uplink_cn0_db_hz&&
                std::abs(tx.uplink_cn0_db_hz-base.uplink_cn0_db_hz-
                         gain_step(t.orbit.at(when,station)->elevation_deg))<1.e-7&&
                std::abs(20.*std::log10(rx.downlink_amplitude/base.downlink_amplitude)-
                         gain_step(t.orbit.at(when,peer)->elevation_deg))<1.e-7,
                "SO-50 mixed antennas applied loss on the wrong leg or counted the projection twice");
        ++comparisons;
    }
    const auto pointed=body.fields(station,up,peer,zenith,0.,0.,true,false);
    require(comparisons>50&&a.uplink==pointed.uplink&&std::abs(pointed.downlink)>1.e-6,
            "missing captured mixed antenna comparison or a tracking antenna inherited the zenith null");
    s.indoor_loss_db=10.;
    const auto indoors=path({34,12.});
    unsigned open=0;
    for(std::size_t i=0;i<full.samples.size();++i) {
        const auto& f=full.samples[i];
        const auto& h=half.samples[i];
        const auto& d=indoors.samples[i];
        open+=std::abs(f.downlink_amplitude)>.01;
        require(f.uplink_cn0_db_hz==h.uplink_cn0_db_hz&&f.uplink_cn0_db_hz==d.uplink_cn0_db_hz&&
                std::abs(f.downlink_amplitude-h.downlink_amplitude*std::sqrt(2.))<1.e-7&&
                std::abs(f.downlink_amplitude-d.downlink_amplitude*std::sqrt(10.))<1.e-7,
                "SO-50 output power or indoor RX attenuation leaked across legs");
        require(expired.samples[i].downlink_amplitude==(i*full.interval<2.?f.downlink_amplitude:0.),
                "SO-50 access timeout lost");
    }
    require(open>50,"SO-50 power ratio fixture was silent");
}

void so50_coverage(std::string_view condition,unsigned count,int first_elevation,int last_elevation) {
    const auto found=std::ranges::find(catalog(),27607,&Mode::norad);
    require(found!=catalog().end(),"Missing SO-50");
    VerticalPageTrial trial(*found,builtin_elements().at(27607));
    constexpr std::array<std::string_view,12> cases{"clear","half","indoor","remote","gap","busy","zenith",
                                                  "screen","orbit","iono","variable","stressed"};
    const bool combined=condition=="variable"||condition=="stressed";
    const bool screen=condition=="screen"||condition=="orbit"||combined;
    const bool varied=condition=="orbit"||condition=="iono"||combined;
    require(std::ranges::find(cases,condition)!=cases.end()&&count>=1&&count<=(screen?960u:96u)&&
            first_elevation>=1&&last_elevation>=first_elevation&&last_elevation<=80,
            "Use --so50-coverage clear|half|indoor|remote|gap|busy|zenith|screen|orbit|iono|variable|stressed count first[1..80] last[1..80]");
    const auto& orbit=trial.orbit;
    const auto& p=trial.plan.profile;
    const auto mid=orbit.at(trial.start+.5*trial.duration,{}).value();
    std::cout<<"SO-50 "<<condition<<" DATA_s="<<trial.duration;
    if(varied)std::cout<<" distributed orbital phases";
    else std::cout<<" altitude_km="<<mid.altitude_km<<" opening="<<static_cast<long long>(trial.start);
    std::cout<<" output ceiling 250 mW"<<std::endl;
    for(int elevation=first_elevation;elevation<=last_elevation;++elevation) {
        unsigned success=0,half_time=0,no_capture=0,reserved=0;
        for(unsigned k=0;k<count;++k) {
            if(varied)trial.at(orbit.epoch_utc()+orbit.period_seconds()*(k+.5)/count);
            const double bearing=2.*std::numbers::pi*((k%3)/3.+(k/12)*.137);
            const auto rx=condition=="zenith"?trial.center:trial.site(elevation,bearing);
            const auto tx=condition=="remote"?trial.site(35.,bearing+1.2):rx;
            SatelliteSettings settings;
            settings.watts=50.;
            settings.orbit_scenario=OrbitScenario::exact;
            if(condition=="indoor")settings.indoor_loss_db=10.;
            constexpr std::array<double,4> periods{0.,12.,36.,120.};
            So50Conditions body{0x50a11eULL+k,periods[k%4],condition=="half"?.125:.25};
            if(combined) {
                const bool stress=condition=="stressed";
                settings.scenario=stress?SpacecraftScenario::stressed:SpacecraftScenario::typical;
                body=So50Conditions::rotating(trial.start,stress,body.seed);
            } else if(varied)body.vertical_tecu=(k/2+k/4)%2?20.:5.;
            constexpr double reference=35.; // arbitrary total C/N0 normalization
            auto path=so50_path(orbit,*found,tx,rx,settings,trial.start,trial.duration,reference,body);
            unsigned captured=0,strong=0;
            double energy=0.;
            for(std::size_t i=0;i<path.samples.size();++i) {
                auto& row=path.samples[i];
                const double dt=i*path.interval;
                // Impose short and long outages without assuming a cause.
                const double gap=condition=="gap"?2.:condition=="busy"?10.:0.;
                const double begin=(trial.duration-gap)*(k%3)*.5;
                if(dt>=begin&&dt<begin+gap)row.downlink_amplitude=0.;
                if(row.uplink_cn0_db_hz>=matrix::fm::capture_cn0_db_hz&&row.downlink_amplitude!=0.) {
                    ++captured;
                    energy+=row.downlink_amplitude*row.downlink_amplitude;
                    // 25 dB-Hz total RF is 10 dB below the 35 dB-Hz normalization.
                    strong+=row.downlink_amplitude*row.downlink_amplitude>=.1;
                }
            }
            no_capture+=captured==0;
            half_time+=2*strong>=path.samples.size();
            if(combined)continue;
            if(screen) {
                // Separate flat reference, fixed page and 13 dB design reserve.
                settings.margin_db=13.;
                settings.fill_pass=true;
                settings.minimum_word_seconds=5.;
                const auto fits=[&](double t) {
                    const auto pos=orbit.at(t,rx).value();
                    return pos.elevation_deg>=5.&&satellite_link(*found,pos,pos,settings,0.).plan.fits;
                };
                reserved+=fits(trial.start)&&fits(trial.start+trial.duration);
                continue;
            }
            matrix::Simulation sim;
            sim.fm_relay=matrix::FmRelay{.uplink_error_hz=100.,.sample_seconds=path.interval,
                                        .samples=std::move(path.samples)};
            sim.seed=0x50b11eULL+k;
            sim.carrier_hz=(k%2?.5:-.5)*matrix::Search::mfsk_center(trial.plan.search.spread_bins,3)*
                p.mfsk_frequency_bin_hz();
            const auto n=sim.fm_relay->samples.size();
            const bool ok=blind_fm_page(*found,trial.plan,trial.opening,std::move(sim),reference,0,0x50c11eU+k);
            success+=ok;
            std::cout<<"el="<<elevation<<" case="<<k<<" T="<<body.turn_seconds<<" s"
                     <<" available="<<captured<<"/"<<n<<" mean_cn0="<<reference+10.*std::log10(energy/n)
                     <<" page="<<(ok?"yes":"no")<<std::endl;
        }
        std::cout<<"RESULT "<<condition;
        if(condition=="zenith")std::cout<<" centered_overhead";
        else std::cout<<" floor="<<elevation;
        if(!screen)std::cout<<" complete="<<success<<"/"<<count;
        else if(!combined)std::cout<<" endpoints_with_reserve="<<reserved<<"/"<<count;
        std::cout<<" half_time_at_25="<<half_time<<"/"<<count<<" no_capture="<<no_capture<<std::endl;
        if(condition=="zenith")break;
    }
}
int coverage_argument(std::string_view input) {
    int value=0;
    const auto [end,ec]=std::from_chars(input.data(),input.data()+input.size(),value);
    require(ec==std::errc{}&&end==input.data()+input.size(),"Expected integer coverage trial parameter");
    return value;
}
} // namespace
