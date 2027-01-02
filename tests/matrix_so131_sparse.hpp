#pragma once

// Complete-receiver checks for the coordinated sensitivity calendar. The
// production modulator, inverse, relay and receiver own all signal processing.
namespace {
void check_so131_sparse() {
    using namespace std::chrono_literals;
    using namespace datapump::matrix;
    const auto mode=std::ranges::find(catalog(),101101,&Mode::norad);
    require(mode!=catalog().end(),"Missing SO-131 sensitivity fixture");
    auto gap=matrix_interruption(*mode);
    gap.minimum_word_seconds=so131_sensitive_floor;
    const auto plan=pass_word_plan(SatelliteChannel::scheduled(mode->norad),mode->uplink_hz,gap,1,false);
    require(plan.fits&&plan.profile.so131_narrow&&plan.profile.mfsk_sparse_utc&&
            plan.profile.mfsk_interleave_depth()==2&&plan.word_seconds==24.576,
            "Missing SO-131 sensitivity calendar");
    auto p=plan.profile;
    p.fec_channel=FecChannel::parse("0");
    p.validate();
    const auto key=Crypto::amateur();
    auto old=p;
    old.mfsk_sparse_utc=false;
    old.validate();
    const auto schedule=make_schedule(p,key,173);
    const auto ordinary=make_schedule(old,key,173);
    bool different=false;
    for(unsigned i=0;i<schedule.tones.size();++i)
        different|=schedule.tones[i].position!=ordinary.tones[i].position;
    require(different,"SO-131 sparse calendar reused the ordinary placement domain");
    for(unsigned depth:{1u,3u}) {
        auto invalid=p;
        invalid.mfsk_blind_limit=depth;
        bool rejected=false;
        try {invalid.validate();}catch(const std::invalid_argument&){rejected=true;}
        require(rejected,"SO-131 sparse calendar admitted an unsearched layout");
    }
    auto unrelated=p;
    unrelated.satellite_channel=SatelliteChannel::scheduled(44909);
    bool rejected=false;
    try {unrelated.validate();}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"SO-131 sparse alphabet leaked to another spacecraft");

    const auto opening=utc_data_start_at_or_after(UtcTime{1'800'000'000s+379ms},p);
    const auto first=utc_transmit_word_address(p,opening,0);
    constexpr std::array<std::uint16_t,5> page{173,841,39,388,415};
    const auto run=[&](unsigned count,float carrier,double cn0,bool ordinary_domain=false,bool noise_only=false,
                       double gain=1.20631,double relaxation=.545) {
        const auto words=std::span(page).first(count);
        std::vector<Sample> iq(p.word_offset(first,count));
        matrix::detail::TransmissionWordContext tx(p,key,first,utc_opening_address(opening,p),words);
        for(unsigned i=0;i<count;++i) {
            const auto word=tx.prepare(i);
            const auto start=p.word_offset(first,i),end=p.word_offset(first,i+1);
            modulate_into(p,word.schedule,word.payload,std::span(iq).subspan(start,end-start),1.f,word.adjacent);
        }
        Simulation sim;
        sim.seed=0x1315a0U+count;
        sim.fm_relay=FmRelay{.path=FmPath::limiter,.uplink_cn0_db_hz=155.,.deviation_scale=gain,
            .discriminator_highpass_hz=1./(2.*std::numbers::pi*relaxation),.so131_compensation=true};
        matrix::detail::render_fm_relay(iq,p,key,first,utc_opening_address(opening,p),words,sim,{});
        auto search=plan.search;
        search.compute=Compute::cpu;
        search.workers=1;
        search.keep_detector=false;
        search.clock_sync=ClockSync{};
        search.quiet_slots=satellite_quiet_slots;
        search.satellite_carrier_tracking=true;
        Receiver rx(ordinary_domain?old:p,key,search);
        constexpr std::size_t prefix=8731;
        rx.set_capture_utc(opening-std::chrono::nanoseconds(prefix*p.iq_sample_period_ns())+80ms,.150);
        const auto end=prefix+iq.size()+p.receive_tail_slots(count,satellite_quiet_slots)*p.block_samples()+16000;
        std::mt19937 rng(0x1315b0U+count);
        std::normal_distribution<float> normal(0.f,float(std::sqrt(4000.*std::pow(10.,-.1*cn0))));
        std::array<Sample,4093> block;
        unsigned decoded=0,quiet=0;
        bool complete=false;
        for(std::size_t at=0;at<end&&!complete;at+=block.size()) {
            auto chunk=std::span(block).first(std::min(block.size(),end-at));
            for(std::size_t i=0;i<chunk.size();++i) {
                chunk[i]={normal(rng),normal(rng)};
                const auto k=at+i;
                if(!noise_only&&k>=prefix&&k-prefix<iq.size())
                    chunk[i]+=iq[k-prefix]*std::polar(1.f,float(std::remainder(
                        2.*std::numbers::pi*carrier*(k-prefix)/p.iq_rate_hz(),2.*std::numbers::pi)));
            }
            for(const auto& receipt:rx.push(chunk)) {
                require(receipt.scored_through<=at+chunk.size(),"Sparse SO-131 scored unavailable input");
                if(receipt.decision==Decision::data) {
                    require(!ordinary_domain&&!noise_only&&decoded<count&&quiet==0&&
                            receipt.payload==words[decoded]&&receipt.ordinal==
                            utc_transmit_word_address(p,opening,decoded),
                            "Sparse SO-131 delivered an incorrect word, address or domain");
                    ++decoded;
                } else if(receipt.decision==Decision::quiet||receipt.decision==Decision::complete) {
                    require(!ordinary_domain&&!noise_only&&decoded==count,
                            "Sparse SO-131 closed before receiving the message");
                    ++quiet;
                    complete=receipt.decision==Decision::complete;
                }
            }
        }
        require(!rx.processing().input_gaps,"Sparse SO-131 dropped input");
        if(!ordinary_domain&&!noise_only)
            require(complete&&decoded==count&&quiet==satellite_quiet_slots,
                    "Sparse SO-131 did not recover and physically complete the message");
        else require(!decoded&&!complete&&!quiet,"Sparse SO-131 false-positive control failed");
    };
    run(1,0.f,19.);
    run(2,250.f,21.);
    run(5,-250.f,23.);
    run(1,250.f,21.,false,false,1.04,.8);
    run(2,-250.f,23.,false,false,1.36,.4);
    run(1,0.f,31.,true);
    run(1,0.f,31.,false,true);

    // A smaller reserve can widen the broadcast and change its time.
    // Check the receiver veto separately from that public decision.
    const Orbit orbit(builtin_elements().at(mode->norad));
    const double epoch=orbit.epoch_utc();
    const auto subpoint=orbit.at(epoch,{}).value();
    const Site site{subpoint.latitude_deg,subpoint.longitude_deg,0.};
    const auto passes=predict_passes(orbit,site,epoch-600.,1200.,{},5.);
    require(passes.size()==1,"Missing weak SO-131 overhead pass");
    SatelliteOpportunity op{std::size_t(mode-catalog().begin()),passes.front(),0.,{}};
    SatelliteSettings budget;
    budget.watts=50.;
    budget.fill_pass=true;
    const auto peak=orbit.at(op.window.peak_utc,site).value();
    budget.indoor_loss_db=satellite_budget(*mode,peak,peak,budget).cn0_db_hz-35.;
    op.check_receiver=false;
    const auto fresh=plan_transfer(orbit,op,site,site,budget,epoch-600.,1,
                                  satellite_quiet_slots,{},SatelliteSchedule::conditional);
    require(fresh&&fresh->link.inputs.reserve_db==3.&&fresh->min_margin_db>=3.&&
            fresh->min_margin_db<6.&&fresh->coverage_fraction==.25&&!fresh->link.plan.profile.mfsk_sparse_utc&&
            std::abs(fresh->link.plan.word_seconds-20.48)<.001&&
            live_path_fits(orbit,*fresh,{},site,site,0,budget,fresh->start_utc),
            "SO-131 missed the ordinary calendar at the default reserve");
    op.check_receiver=true;
    bool veto=false;
    require(!plan_transfer(orbit,op,site,site,budget,epoch-600.,1,satellite_quiet_slots,{},
                           SatelliteSchedule::conditional,&veto)&&veto,
            "SO-131 rescheduled a rejected 3 dB broadcast for an explicit receiver");
    budget.margin_db=6.;
    const auto narrow=plan_transfer(orbit,op,site,site,budget,epoch-600.,1,
                                   satellite_quiet_slots,{},SatelliteSchedule::conditional);
    require(narrow&&narrow->coverage_fraction==.0625&&narrow->min_margin_db>=6.&&
            narrow->link.plan.word_seconds==20.48&&
            live_path_fits(orbit,*narrow,{},site,site,0,budget,narrow->start_utc),
            "SO-131 lost the historical 6 dB reservation");
    budget.margin_db=13.;
    const auto automatic=plan_transfer(orbit,op,site,site,budget,epoch-600.,1,
                                      satellite_quiet_slots,{},SatelliteSchedule::conditional);
    const auto options=pass_receive_plans(*mode,mode->uplink_hz,budget);
    const bool deep_auto=std::ranges::any_of(options,[](const auto& entry) {
        return entry.profile.so131_narrow&&entry.profile.mfsk_sparse_utc;
    });
    require(bool(automatic)==deep_auto,"SO-131 automatic forecast disagrees with its sensitivity bank");
    budget.fill_pass=false;
    budget.minimum_word_seconds=so131_sensitive_floor;
    const auto coordinated=[&] {
        return plan_transfer(orbit,op,site,site,budget,epoch-600.,1,satellite_quiet_slots,
                             {},SatelliteSchedule::conditional);
    };
    const auto stronger=coordinated();
    require(stronger&&stronger->broadcast&&stronger->coverage_fraction==0.&&
            stronger->link.plan.profile.mfsk_sparse_utc&&
            stronger->end_utc-stronger->start_utc>=24.&&stronger->min_margin_db>=budget.margin_db&&
            live_path_fits(orbit,*stronger,{},site,site,0,budget,stronger->start_utc),
            "Coordinated SO-131 sensitivity missed a pass with sufficient reserve");
    budget.margin_db=20.;
    require(!coordinated(),"SO-131 sensitivity option ignored the requested reserve");
    budget.margin_db=13.;
    budget.indoor_loss_db+=2.;
    require(!coordinated(),"SO-131 sensitivity option ignored the configured indoor loss");

    // On the same local pass, decreasing the loss must recover successively
    // wider footprints before changing the public sensitivity calendar.
    struct Case {double loss,fraction;};
    for(auto [loss,fraction]:{Case{10.,.0625},Case{7.,.125},Case{4.,.25},Case{0.,.5}}) {
        budget.indoor_loss_db=loss;
        const auto wider=coordinated();
        require(wider&&wider->coverage_fraction==fraction&&wider->receiver_margin_db&&
                *wider->receiver_margin_db>=budget.margin_db&&wider->min_margin_db>=budget.margin_db&&
                wider->link.plan.profile.mfsk_sparse_utc&&
                live_path_fits(orbit,*wider,{},site,site,0,budget,wider->start_utc),
                "SO-131 sensitivity missed the widest affordable area");
    }
}
}
