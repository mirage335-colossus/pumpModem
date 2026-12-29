#pragma once

// Controlled comparisons at equal minimum elevation over a complete page.
// The cheap screen is deliberately separate from blind waveform decoding.
namespace {
void check_so131_path() {
    const auto m=std::ranges::find(catalog(),101101,&Mode::norad);
    require(m!=catalog().end(),"Missing SO-131");
    const VerticalPageTrial trial(*m,builtin_elements().at(101101));
    const auto tx=trial.site(25.,.7),rx=trial.site(30.,1.8);
    SatelliteSettings settings;
    settings.watts=50.;
    settings.orbit_scenario=OrbitScenario::exact;
    const auto path=[&](So131Conditions c) {
        return so131_path(trial.orbit,*m,tx,rx,settings,trial.start,trial.duration,35.,c);
    };
    const auto c=So131Conditions::rotating(trial.start,false);
    auto smaller=c;
    smaller.output_watts/=4.;
    const auto full=path(c),weak=path(smaller);
    const auto other_tx=trial.site(25.,3.8);
    const auto other=so131_path(trial.orbit,*m,other_tx,rx,settings,trial.start,trial.duration,35.,c);
    // When both projections are identical the two RF sign reversals
    // cancel. Exercise both antenna hemispheres over a full rotation.
    auto parallel=c;
    parallel.separation_deg=0.;
    parallel.vertical_tecu=0.;
    const auto same=so131_path(trial.orbit,*m,rx,rx,settings,trial.start,trial.duration,35.,parallel);
    const VerticalAttitude aligned(parallel.seed,m->uplink_hz,m->downlink_hz,0.,parallel.loss_db);
    bool positive=false,negative=false;
    for(unsigned i=0;i<same.samples.size();++i) {
        const auto v=same.samples[i].downlink_amplitude;
        require(v>=0.,"Parallel common-site limiter retained a spurious phase reversal");
        if(v==0.)continue;
        const auto dt=i*same.interval;
        const auto p=trial.orbit.at(trial.start+dt,rx).value();
        const auto field=aligned.fields(rx,p,rx,p,parallel.initial_turns+dt/parallel.turn_seconds);
        positive|=field.uplink>0.;
        negative|=field.uplink<0.;
    }
    require(positive&&negative,"SO-131 common-site reversal control missed a hemisphere");
    settings.indoor_loss_db=10.;
    const auto indoor=path(c);
    settings.indoor_loss_db=0.;
    settings.watts=.0001;
    const auto closed=path(c);
    unsigned open=0,reversed=0;
    for(unsigned i=0;i<full.samples.size();++i) {
        const auto& a=full.samples[i];
        const auto& b=weak.samples[i];
        const auto& d=indoor.samples[i];
        require(!closed.samples[i].downlink_amplitude,"SO-131 transmitted without uplink capture");
        require(a.uplink_cn0_db_hz==b.uplink_cn0_db_hz&&a.uplink_cn0_db_hz==d.uplink_cn0_db_hz&&
            std::abs(a.downlink_amplitude-2.*b.downlink_amplitude)<1.e-7&&
            std::abs(a.downlink_amplitude-std::sqrt(10.)*d.downlink_amplitude)<1.e-7,
            "SO-131 leaked ground RX loss or PA power into uplink capture");
        if(!a.downlink_amplitude)continue;
        ++open;
        const double dt=i*full.interval;
        const auto up=trial.orbit.at(trial.start+dt,tx).value();
        const auto down=trial.orbit.at(trial.start+dt,rx).value();
        SatelliteSettings reference;
        reference.watts=50.;
        const auto budget=satellite_budget(*m,up,down,reference);
        const VerticalAttitude attitude(c.seed,m->uplink_hz,m->downlink_hz,c.separation_deg,c.loss_db);
        const auto fields=attitude.fields(tx,up,rx,down,c.initial_turns+dt/c.turn_seconds,c.vertical_tecu);
        const auto opposite=attitude.fields(other_tx,trial.orbit.at(trial.start+dt,other_tx).value(),
            rx,down,c.initial_turns+dt/c.turn_seconds,c.vertical_tecu);
        const auto alternate=other.samples[i].downlink_amplitude;
        if(alternate&&fields.uplink*opposite.uplink<0.) {
            require(std::abs(alternate+a.downlink_amplitude)<1.e-7,
                    "Limiter lost the uplink phase reversal at a fixed receiver");
            ++reversed;
        }
        const double projected=std::copysign(1.,fields.uplink)*fields.downlink*
            std::sqrt(c.output_watts/budget.fm_downlink_eirp_watts)*
            std::pow(10.,(budget.downlink_cn0_db_hz+3.-35.)/20.);
        require(std::abs(a.downlink_amplitude-projected)<1.e-7&&
                std::abs(a.uplink_cn0_db_hz-budget.uplink_cn0_db_hz-3.-
                    20.*std::log10(std::abs(fields.uplink)))<1.e-7,
                "SO-131 double counted radiated power, polarization or receiver allowance");
    }
    require(open>50&&reversed>0,"Missing captured SO-131 intervals of opposite polarity");
    bool rejected=false;
    try {auto bad=c;bad.loss_db=-1.;(void)path(bad);}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Invalid antenna loss accepted");
}
void so131_coverage(std::string_view variant,unsigned count,int low,int high) {
    const auto m=std::ranges::find(catalog(),101101,&Mode::norad);
    const bool screen=variant.starts_with("screen-");
    if(screen)variant.remove_prefix(7);
    constexpr std::array<std::string_view,12> cases{"clear","variable","stressed","indoor",
        "remote","zenith","low","high","capture","short","voice","renewal"};
    require(m!=catalog().end()&&std::ranges::find(cases,variant)!=cases.end()&&
            count>0&&count<=(screen?960u:96u)&&low>=1&&high<=80&&low<=high,
            "Use --so131-coverage [screen-]clear|variable|stressed|indoor|remote|zenith|low|high|capture|short|voice|renewal count first[1..80] last[1..80]");
    require(!screen||variant!="voice","AC coupling requires a waveform trial");
    VerticalPageTrial trial(*m,builtin_elements().at(101101),variant=="short"?1:5);
    const auto& p=trial.plan.profile;
    std::cout<<"SO-131 "<<variant<<" words="<<trial.words<<" DATA_s="<<trial.duration
             <<" tone_spacing="<<p.tone_spacing_hz()<<" positions="<<p.position_count()
             <<" actual_orbit_epoch="<<static_cast<long long>(trial.orbit.epoch_utc())<<std::endl;
    SatelliteSettings settings;
    settings.watts=50.;
    settings.orbit_scenario=OrbitScenario::exact;
    settings.indoor_loss_db=variant=="indoor"?10.:0.;
    const bool stressed=variant=="stressed";
    settings.scenario=stressed?SpacecraftScenario::stressed:variant=="variable"?
        SpacecraftScenario::typical:SpacecraftScenario::reference;
    // Normalize to total RF. The direct limiter never refunds its 3 dB
    // implementation reserve. Sweep attitudes and both orbital hemispheres
    // in a fixed prefix order, so increasing count preserves earlier trials.
    constexpr double reference=35.;
    const auto loss=satellite_budget(*m,trial.orbit.at(trial.start,trial.center).value(),
        trial.orbit.at(trial.start,trial.center).value(),settings).fm_loss_db;
    require(loss==3.,"Check limiter normalization");
    for(int el=low;el<=high;++el) {
        unsigned success=0,strong=0,silent=0;
        for(unsigned k=0;k<count;++k) {
            trial.at(trial.orbit.epoch_utc()+trial.orbit.period_seconds()*std::fmod(.31+.61803398875*k,1.));
            const double bearing=std::fmod(1.2+k*1.54327,2.*std::numbers::pi);
            const auto rx=variant=="zenith"?trial.center:trial.site(el,bearing);
            const auto tx=variant=="remote"?trial.site(35.,bearing+1.2):rx;
            constexpr std::array periods{0.,12.,36.,120.};
            auto c=So131Conditions::rotating(trial.start,stressed,0x131a11eULL+k);
            if(settings.scenario==SpacecraftScenario::reference) {
                c.turn_seconds=periods[k%4];
                c.initial_turns=c.turn_seconds?std::remainder(trial.start,c.turn_seconds)/c.turn_seconds:0.;
                c.separation_deg=(k/4)%2?0.:90.;
                c.vertical_tecu=((k%2)^(k/8%2))?5.:20.;
            }
            if(variant=="low")c.output_watts=.025;
            if(variant=="high")c.output_watts=.25;
            if(variant=="capture")c.capture_db_hz+=6.;
            auto path=so131_path(trial.orbit,*m,tx,rx,settings,trial.start,trial.duration,reference,c);
            unsigned open=0,good=0;
            double sum=0.;
            const auto n=path.samples.size()-1;
            for(unsigned j=0;j<=n;++j) {
                auto& row=path.samples[j];
                // Direct renderer replays omit simulation.cpp's separate
                // cyclic gate. Include it here, once, on the trace grid.
                if(std::fmod(trial.start+j*path.interval,60.)<
                        (variant=="renewal"?6.:matrix::fm::renewal_seconds))row.downlink_amplitude=0.;
                if(j==n||row.uplink_cn0_db_hz<matrix::fm::capture_cn0_db_hz||!row.downlink_amplitude)continue;
                ++open;
                const auto power=row.downlink_amplitude*row.downlink_amplitude;
                sum+=power;
                good+=power>=std::pow(10.,(25.+loss-reference)/10.);
            }
            silent+=!open;
            strong+=good*2>=n;
            if(screen)continue;
            matrix::Simulation sim;
            sim.fm_relay=matrix::FmRelay{.path=matrix::FmPath::limiter,
                .deviation_scale=so131_fitted_gain,.ssb_half_width_hz=1600.,
                .sample_seconds=path.interval,.samples=std::move(path.samples),
                .discriminator_highpass_hz=variant=="voice"?300.:so131_fitted_highpass_hz,
                .so131_compensation=true};
            sim.seed=0x131b11eULL+k;
            sim.carrier_hz=k%2?65.:-65.;
            const bool ok=blind_fm_page(*m,trial.plan,trial.opening,std::move(sim),
                                        reference-loss,0,0x131c11eU+k,false,trial.words);
            success+=ok;
            if(variant=="zenith")std::cout<<"centered_overhead";
            else std::cout<<"el="<<el;
            std::cout<<" case="<<k<<" open="<<open<<"/"<<n
                     <<" mean_cn0="<<reference-loss+10.*std::log10(sum/n)
                     <<" page="<<(ok?"yes":"no")<<std::endl;
        }
        std::cout<<"RESULT "<<variant;
        if(variant=="zenith")std::cout<<" centered_overhead";
        else std::cout<<" floor="<<el;
        if(!screen)std::cout<<" complete="<<success<<"/"<<count;
        std::cout<<" half_time_at_25="<<strong<<"/"<<count<<" no_capture="<<silent<<std::endl;
        if(variant=="zenith")break;
    }
}
} // namespace
