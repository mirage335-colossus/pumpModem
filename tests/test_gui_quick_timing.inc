void quick_timing() {
    using namespace gui::legacy_ui;
    using Cue=TimeChoices::Cue;
    Fake f;
    TimeChoices clocks;
    const legacy::TimeCorrection now{0,f.steady(),f.wall*1000};
    const auto date=[&](unsigned rf,std::int64_t offset_us) {
        return clocks.calendar(received_edge(f,offset_us),now,rf);
    };
    const auto phase=[&](unsigned rf,int us) {
        return clocks.phase({us,1,now.observed,now.wall_us},rf);
    };
    require(clocks.ft8(0,now)&&clocks.cue_since(0)==Cue::none,
            "An unrelated FT8 tick ended the time search");
    require(phase(2500000,-41000)&&clocks.cue_since(0)==Cue::phase,
            "Quick missed a live phase correction");
    clocks.finish_scan(now,true);
    require(clocks.checked()==1&&clocks.preview().find("single source")!=std::string::npos&&
            clocks.preview().find("nearest cycle")!=std::string::npos,
            "Quick missed or overstated one usable phase correction");
    const auto first=clocks.generation();
    clocks.begin_scan();
    require(clocks.cue_since(first)==Cue::none&&!clocks.checked(),"Earlier timing satisfied a new Quick run");
    require(date(60000,40000)&&clocks.cue_since(first)==Cue::dated,"Missing first live calendar");
    clocks.finish_scan(now);
    require(!clocks.checked(),"Standard or Fine accepted an uncorroborated calendar");
    clocks.finish_scan(now,true);
    require(clocks.checked()==1&&clocks.preview().starts_with("+40.000 ms · single source")&&
            clocks.preview().find("Agreement")==std::string::npos,"Single date reported as consensus");
    require(date(2500000,2000)&&clocks.checked()==2,"Quick discarded additional agreeing evidence");
    clocks.begin_scan();
    require(phase(2500000,2000)&&phase(5000000,-250000),"Split phase fixture failed");
    clocks.finish_scan(now,true);
    require(!clocks.checked(),"Quick offered a single source to break a split");
    clocks.begin_scan();
    require(phase(2500000,3000),"Manual phase fixture failed");
    gui::ui::FieldState rows;clocks.publish(rows);
    require(clocks.toggle(rows.records.front().id)&&clocks.toggle(rows.records.front().id),"Manual toggle failed");
    clocks.finish_scan(now,true);
    require(!clocks.checked(),"Quick overwrote a manual exclusion");
    clocks.begin_scan();
    require(date(60000,5000001),"Large clock fixture failed");
    clocks.finish_scan(now,true);
    require(!clocks.checked()&&clocks.cue_since(0)==Cue::dated,"Unconfirmed large correction was checked or lost");
    const legacy::TimeCorrection advanced{0,now.observed,now.wall_us+35000};
    clocks.expire(advanced);
    require(clocks.reviewable_since(0,true)==Cue::dated,"Quick ignored the smaller remaining adjustment");
    clocks.finish_scan(advanced,true);
    require(clocks.checked()==1,"Quick stopped without selecting the remaining small adjustment");
    clocks.begin_scan();
    require(date(60000,4990000),"Near-limit clock fixture failed");
    const legacy::TimeCorrection delayed{0,now.observed,now.wall_us-35000};
    clocks.expire(delayed);
    require(clocks.reviewable_since(0,true)==Cue::none,"Quick stopped on a now oversized adjustment");
    clocks.finish_scan(delayed,true);
    require(!clocks.checked(),"Quick selected an oversized remaining adjustment");
    clocks.begin_scan();
    require(phase(2500000,1000),"Clock step fixture failed");
    clocks.finish_scan({0,now.observed,now.wall_us+50001},true);
    require(!clocks.checked()&&clocks.cue_since(0)==Cue::none,"Clock step left a stale Quick suggestion");
}

void quick_goals() {
    using namespace gui::legacy_ui;
    Fake f;
    TimeChoices clocks;
    FrequencyChoices refs;
    TimeScanGoal goal;
    require(goal.aim(clocks,refs)==QuickAim::scale&&!goal.done(refs,clocks),"Fresh Quick scan skipped acquisition");
    auto carrier_only=TimeDwell::target("quick",true);
    legacy::TimeProgress unmodulated;unmodulated.live=true;unmodulated.seconds=8;
    unmodulated.carrier={20000,0,8};
    carrier_only.observe(unmodulated);
    auto code_retry=TimeDwell::target("quick",true);
    legacy::TimeProgress markers;markers.live=true;markers.seconds=8;
    markers.notice.evidence=legacy::TimeIndicator::code_markers;
    code_retry.observe(markers);
    require(code_retry.priority()<carrier_only.priority()&&
            code_retry.limit(legacy::TimePreset::wwv_usb,QuickAim::scale)==50&&
            !code_retry.ready(17,legacy::TimePreset::wwv_usb,QuickAim::scale,true)&&
            code_retry.ready(50,legacy::TimePreset::wwv_usb,QuickAim::scale,true),
            "A WWV code retry lost its bounded audio-scale acquisition window");
    auto late_modulation=TimeDwell::target("quick",true);
    for(unsigned second=8;second<=17;++second) {
        legacy::TimeProgress s;s.live=true;s.seconds=second;s.carrier={20000,0,static_cast<std::uint16_t>(second)};
        late_modulation.observe(s);
    }
    require(late_modulation.settled()&&
            !late_modulation.ready(17,legacy::TimePreset::wwv_usb,QuickAim::scale,true)&&
            late_modulation.ready(25,legacy::TimePreset::wwv_usb,QuickAim::scale,true),
            "A settled retry carrier left before its bounded late-modulation check");
    // The 2.5 MHz recording first had a four-second lock at 20 s,
    // an eight-second fit at 33 s and its best carrier fit at 42 s.
    auto weak=TimeDwell::target("quick",true);
    legacy::TimeProgress faded;faded.live=true;faded.activity=true;faded.seconds=10;
    weak.observe(faded);
    using T=legacy::TimePreset;
    require(!weak.ready(10,T::wwv_usb,QuickAim::scale)&&weak.ready(10,T::lf60,QuickAim::scale),
            "Weak WWV revisit got no opportunity to acquire a late carrier");
    faded.seconds=20;faded.carrier={-101438,0,4};weak.observe(faded);
    faded.seconds=25;faded.carrier={};weak.observe(faded);
    require(!weak.ready(25,T::wwv_usb,QuickAim::scale)&&
            !weak.ready(42,T::wwv_usb,QuickAim::scale)&&weak.ready(45,T::wwv_usb,QuickAim::scale),
            "Weak carrier acquisition was curtailed or unbounded");

    FrequencyChoices scales;
    scales.begin_scan();
    TimeScanGoal scale_goal{0,scales.generation()};
    auto add_scale=[&](unsigned dial,int sample_ppm,unsigned uncertainty_ppm,unsigned second) {
        legacy::TimeProgress s;s.live=true;s.seconds=second;
        s.sample_ppb=sample_ppm*1000;s.sample_uncertainty_ppb=static_cast<std::uint16_t>(uncertainty_ppm*1000);
        return scales.observe({"Time","",dial,"AM",100,{},"",legacy::TimePreset::wwv},s);
    };
    require(add_scale(2500000,45,45,45)&&scale_goal.aim(clocks,scales)==QuickAim::scale&&
            add_scale(5000000,150,3,40)&&scale_goal.aim(clocks,scales)==QuickAim::scale,
            "A poorly constrained or out-of-class scale stopped acquisition");
    require(add_scale(10000000,-6,3,40)&&scale_goal.aim(clocks,scales)==QuickAim::carrier&&
            !scale_goal.done(scales,clocks)&&scales.audio_only(),
            "A qualified scale did not trigger the search for a reliable RF shift");
    scales.begin_scan();
    TimeScanGoal after_scale{0,scales.generation()};
    require(after_scale.aim(clocks,scales)==QuickAim::scale,
            "A previous scan's qualified scale ended a new scan prematurely");

    // Three steady USB carriers, no time modulation. Use three stable updates
    // per dial after lock and avoid a calendar wait.
    const auto queue=time_queue("hf",30.5,-97.8);
    goal={};
    unsigned seconds_used=0;
    for(unsigned i=0;i<3;++i) {
        const auto& row=legacy::frequencies()[queue[i]];
        auto dwell=TimeDwell::target("quick");
        unsigned elapsed=0;
        do {
            ++elapsed;
            legacy::TimeProgress s;s.seconds=elapsed;s.live=true;s.activity=true;
            s.carrier={20000,0,static_cast<std::uint16_t>(elapsed)};
            dwell.observe(s);
            refs.observe(row,s);
            require(elapsed<=65,"Unbounded carrier visit");
        } while(!(goal.done(refs,clocks)&&dwell.stable>=3)&&
                !dwell.ready(elapsed,row.time_preset,goal.aim(clocks,refs),!refs.agreed_since(0)));
        require(dwell.stable>=3&&elapsed>=10,"Quick accepted a transient final beat");
        seconds_used+=elapsed;
        require(goal.done(refs,clocks)==(i==2),"Quick ignored frequency evidence or required a date");
    }
    require(seconds_used==30&&refs.checked()==3&&!clocks.selected(),"Clear carriers took too long or implied a date");
    TimeScanGoal timed{0,0,true};
    require(!timed.done(refs,clocks)&&timed.aim(clocks,refs)==QuickAim::time,
            "Quick + time stopped on frequency alone");
    require(clocks.phase({-14000,1,f.steady(),f.wall*1000},2500000)&&timed.done(refs,clocks),
            "Quick + time required a second cue or a full calendar");
    require(clocks.phase({275000,1,f.steady(),f.wall*1000},5000000)&&
            !timed.done(refs,clocks)&&timed.aim(clocks,refs)==QuickAim::time,
            "A split between timing sources falsely ended the scan");
    require(clocks.phase({-11000,1,f.steady(),f.wall*1000},10000000)&&timed.done(refs,clocks),
            "A later agreeing timing reference did not resolve the split");
    TimeScanGoal survey{0,0,true,true};
    require(!survey.done(refs,clocks),"Relative phase substituted for a dated survey");
    clocks.begin_scan();
    const auto date=[&](unsigned rf,int us) {
        return clocks.calendar({legacy::TimeSource::wwv,f.wall-1000,f.steady(),true},
                               {0,f.steady(),(f.wall-1000)*1000-us},rf);
    };
    require(date(2500000,5000001)&&!timed.done(refs,clocks),
            "An unchecked large single clock step ended Quick + time");
    clocks.begin_scan();
    require(date(2500000,34000)&&timed.done(refs,clocks)&&!survey.done(refs,clocks)&&
            date(5000000,33000)&&survey.done(refs,clocks),"Survey time consensus lost");
    clocks.expire({0,f.steady()+hours(2),f.wall*1000+7200000000LL});
    require(!timed.done(refs,clocks),"Expired time observations ended a later scan round");

    // Elapsed time alone never satisfies either goal. RF history must
    // age out while time is sought, then reacquire without another Start.
    FrequencyChoices aged;
    const auto visit=[&](int idx,int minute) {
        legacy::TimeProgress s;s.live=true;s.seconds=18;s.carrier={0,0,18};
        return aged.observe(legacy::frequencies()[queue[idx]],s,1307,minute+1,
                           f.steady()+minutes(minute),"radio",&gui::ic7100);
    };
    require(visit(0,0)&&visit(1,1)&&visit(2,2)&&goal.done(aged,clocks)&&aged.apply(),
            "A credible zero calibration was treated as failure");
    require(visit(0,27)&&aged.expire_scan(f.steady()+minutes(32))&&!goal.done(aged,clocks)&&
            aged.active()&&aged.shift_measured()==f.steady(),
            "A new row ID refreshed an old observation or expiry erased applied settings");
    require(visit(1,33)&&visit(2,34)&&goal.done(aged,clocks)&&!timed.done(aged,clocks),
            "A later retry could not complete the missing frequency check");
}
