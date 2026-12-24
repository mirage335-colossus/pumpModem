void quick_timing() {
    using gui::legacy_ui::TimeChoices;
    using Source=legacy::TimeSource;
    Fake f;
    TimeChoices c;
    const legacy::TimeCorrection now{0,f.steady(),f.wall*1000};
    const auto date=[&](unsigned rf,std::int64_t age_us) {
        return c.calendar({Source::wwvb_am,f.wall,f.steady()-microseconds(age_us),true},now,rf);
    };
    require(c.phase({0,60,now.observed,now.wall_us},2500000)&&c.ft8(0,now)&&
            !c.dated_since(0,2500000)&&!c.until_minute(0,now),
            "Partial phase or FT8 scheduled a time-code gap");
    require(date(60000,0)&&date(60000,1000)&&c.dated_since(0,60000)&&
            !c.quick_timing(0).settled()&&c.until_minute(0,now)==microseconds(59999000),
            "Single dated RF did not schedule a gap or manufactured quorum");
    require(date(2500000,21000)&&c.quick_timing(0).dates==2&&c.quick_timing(0).settled(),
            "Two dates at the 10 ms influence limit were not enough");
    require(date(2500000,41000)&&c.agreed_since(0)&&!c.quick_timing(0).settled()&&
            c.quick_timing(0).target==4,"Wide pair did not ask for more evidence");
    require(date(5000000,21000)&&c.quick_timing(0).target==3&&c.quick_timing(0).settled(),
            "A middle date failed to reduce the largest leave-one-out shift");
    require(date(10000000,100000)&&c.quick_timing(0).target==4&&c.quick_timing(0).settled(),
            "Quick budget exceeded four agreeing dates");
    const auto first=c.generation();
    c.begin_scan();
    require(!c.quick_timing(first).dates&&!c.dated_since(0,60000)&&!c.until_minute(0,now),
            "A previous scan influenced the next schedule");

    // WWV announces at second 59. Project from sample time even if the host
    // calendar differs by a day and the host minute starts 17 seconds late.
    auto wrong=now;wrong.wall_us-=86417000000LL;
    require(c.calendar({Source::wwv,f.wall-1000,now.observed,true},wrong,5000000)&&
            c.until_minute(first,wrong)==seconds(1),"Host time overrode the decoded WWV minute");
    const auto later=[&](milliseconds dt) {
        auto v=wrong;v.observed+=dt;v.wall_us+=dt.count()*1000;return v;
    };
    require(c.until_minute(first,later(seconds(5)))==seconds(56)&&
            !c.until_minute(first,later(minutes(5)+milliseconds(1)))&&
            !c.until_minute(first,later(milliseconds(-1))),"Minute scheduler ignored age or a future observation");
    auto stepped=wrong;stepped.wall_us+=50001;
    require(!c.until_minute(first,stepped),"A local clock step left the schedule in force");
    gui::ui::FieldState rows;c.publish(rows);
    require(c.toggle(rows.records.front().id)&&!c.until_minute(first,wrong)&&
            !c.dated_since(first,5000000)&&!c.quick_timing(first).dates,
            "Manual choices controlled automatic scheduling");
    c.clear();
    require(date(60000,59900000)&&date(2500000,100000)&&c.until_minute(0,now)==milliseconds(100),
            "Nearby phases across the minute boundary missed the earlier window");
    require(date(5000000,160000)&&!c.until_minute(0,now),
            "A contradictory third phase allowed a retune");
}

void quick_carrier_windows() {
    using namespace gui::legacy_ui;
    Fake f;
    TimeChoices dates;
    FrequencyChoices refs;
    TimeScanGoal goal;
    const auto queue=time_queue("hf",30.5,-97.8);
    const auto pending=std::span(queue).subspan(1); // Reserve 5 MHz after a date at 2.5.
    std::vector<std::size_t> tried;
    const auto plan=[&](microseconds elapsed) {
        const auto at=f.steady()+elapsed;
        return QuickCarrierGap::plan(at,pending,tried,goal,dates,refs,{0,at,f.wall*1000+elapsed.count()});
    };
    require(!plan(seconds(2)),"Host clock alone scheduled a detour");
    const auto date=[&](unsigned hz,int offset) {
        return dates.calendar({legacy::TimeSource::wwv,f.wall-1000,f.steady()-seconds(1)-milliseconds(offset),true},
                              {0,f.steady(),f.wall*1000},hz);
    };
    require(date(2500000,0),"No schedule anchor");
    const auto visit=plan(seconds(12));
    require(visit&&visit->index==queue.back()&&visit->leave==f.steady()+seconds(44)&&
            !plan(seconds(12)+microseconds(1)),"Carrier reservation lost the two handovers or pre-roll");
    tried.push_back(visit->index);
    require(plan(seconds(1))&&plan(seconds(1))->index==queue[4],"Repeated a gap probe");
    legacy::TimeProgress progress;progress.live=true;progress.seconds=20;
    progress.carrier={20000,0,20};
    const auto catalog=legacy::frequencies();
    refs.observe(catalog[queue[4]],progress);
    const auto next=plan(seconds(1));
    require(next&&next->index!=queue[4]&&next->index!=queue.back()&&next->index!=pending.front(),
            "Duplicated a measured RF or displaced the reserved time setting");
    require(date(5000000,50)&&!plan(seconds(1)),"Reserved a calendar already obtained on this RF");
    for(auto i:{0,1})refs.observe(catalog[queue[i]],progress);
    require(!goal.reached(dates,refs)&&goal.reached(dates,refs,true)&&
            !goal.revisit(false,true,dates,refs),"Optional timing refinement caused a whole extra sweep");
}
