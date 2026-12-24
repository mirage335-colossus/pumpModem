void quick_timing() {
    using namespace gui::legacy_ui;
    using Source=legacy::TimeSource;
    using Cue=TimeChoices::Cue;
    Fake f;
    TimeChoices clocks;
    const legacy::TimeCorrection now{0,f.steady(),f.wall*1000};
    const auto date=[&](unsigned rf,std::int64_t offset_us) {
        return clocks.calendar({Source::wwvb_am,f.wall,f.steady(),true},
                               {0,now.observed,now.wall_us-offset_us},rf);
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
    clocks.finish_scan({0,now.observed,now.wall_us-5000001},true);
    require(!clocks.checked()&&clocks.cue_since(0)==Cue::dated,"Unconfirmed large correction was checked or lost");
    clocks.begin_scan();
    require(phase(2500000,1000),"Clock step fixture failed");
    clocks.finish_scan({0,now.observed,now.wall_us+50001},true);
    require(!clocks.checked()&&clocks.cue_since(0)==Cue::none,"Clock step left a stale Quick suggestion");
}

void quick_budget() {
    using namespace gui::legacy_ui;
    Fake f;
    TimeChoices clocks;
    FrequencyChoices refs;
    TimeScanGoal goal{0,0,f.steady()};
    require(goal.aim(clocks,refs)==QuickAim::scale&&!goal.done(refs,clocks),"Fresh Quick scan skipped acquisition");
    goal.advance(f.steady()+seconds(20));
    goal.advance(f.steady()+seconds(220),true);
    require(goal.remaining==seconds(100),"Physical PTT consumed Quick listening time");
    goal.advance(f.steady()+seconds(319));
    require(!goal.done(refs,clocks),"Budget expired early");
    goal.advance(f.steady()+seconds(320));
    require(goal.done(refs,clocks)&&goal.expired(),"Missing signals allowed Quick to run past the shared budget");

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
    require(late_modulation.settled()&&late_modulation.revisit(legacy::TimePreset::wwv_usb,
            QuickAim::scale,true)&&
            !late_modulation.ready(17,legacy::TimePreset::wwv_usb,QuickAim::scale,true)&&
            late_modulation.ready(25,legacy::TimePreset::wwv_usb,QuickAim::scale,true),
            "A settled retry carrier left before its bounded late-modulation check");
    late_modulation.observe(markers);
    require(late_modulation.revisit(legacy::TimePreset::wwv_usb,QuickAim::scale,true)&&
            !late_modulation.revisit(legacy::TimePreset::wwv_usb,QuickAim::scale,false)&&
            !late_modulation.revisit(legacy::TimePreset::wwv_usb,QuickAim::carrier,true),
            "WWV revisit did not follow whether a qualified scale is still needed");
    auto time_hunt=TimeDwell::target("quick",true);
    require(time_hunt.revisit(legacy::TimePreset::wwv_usb,QuickAim::time,true),
            "Quick + time stopped a revisit before finding its timing cue");

    FrequencyChoices scales;
    scales.begin_scan();
    TimeScanGoal scale_goal{0,scales.generation(),f.steady(),false};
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
    TimeScanGoal after_scale{0,scales.generation(),f.steady(),false};
    require(after_scale.aim(clocks,scales)==QuickAim::scale,
            "A previous scan's qualified scale ended a new scan prematurely");

    // Three steady USB carriers, no time modulation. Keep the ten-update
    // final carrier check, then release the radio without a calendar wait.
    const auto queue=time_queue("hf",30.5,-97.8);
    goal={0,0,f.steady()};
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
        } while(!dwell.ready(elapsed,row.time_preset,goal.aim(clocks,refs),!refs.agreed_since(0)));
        require(dwell.settled(),"Quick accepted a transient final beat");
        seconds_used+=elapsed;
        goal.advance(f.steady()+seconds(seconds_used));
        require(goal.done(refs,clocks)==(i==2),"Quick ignored frequency evidence or required a date");
    }
    require(seconds_used==51&&refs.checked()==3&&!clocks.selected(),"Clear carriers took too long or implied a date");
    TimeScanGoal timed{0,0,f.steady(),true};
    require(!timed.done(refs,clocks)&&timed.aim(clocks,refs)==QuickAim::time,
            "Quick + time stopped on frequency alone");
    timed.advance(f.steady()+seconds(239));
    require(!timed.done(refs,clocks),"Quick + time lost its extra listening budget");
    auto timeout=timed;
    timeout.advance(f.steady()+seconds(240));
    require(timeout.done(refs,clocks)&&timeout.expired(),"Quick + time waited indefinitely");
    require(clocks.phase({-14000,1,f.steady(),f.wall*1000},2500000)&&timed.done(refs,clocks),
            "Quick + time required a second cue or a full calendar");
}
