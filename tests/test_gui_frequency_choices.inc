void frequency_defaults() {
    using gui::legacy_ui::FrequencyChoices;
    using T=legacy::TimePreset;
    FrequencyChoices c;
    legacy::Settings settings;
    gui::ui::FieldState rows;
    const auto checked=[&] {
        c.publish(rows);
        return std::count_if(rows.records.begin(),rows.records.end(),[](const auto& row) {
            return row.cells.front().text.starts_with("[x]");
        });
    };
    const auto audio=[&](unsigned hz,int ppb,double km=0.) {
        legacy::TimeProgress s;s.live=true;s.seconds=60;s.sample_ppb=ppb;
        return c.observe({"Time","",hz,"AM",100,{},"",T::wwv},s,km);
    };
    const auto carrier=[&](unsigned dial,double error=0.,double km=0.,unsigned window=30) {
        const double nominal=dial==65667?200000./3.-65667.:1000.;
        const double observed=(nominal-dial*.25e-6)/(1+30e-6)+error;
        legacy::TimeProgress s;s.live=true;s.seconds=60;
        s.carrier={int(std::lround((observed-1000)*1e6)),0,std::uint16_t(window)};
        return c.observe({"Time","",dial,"USB",1000,{},"",dial==65667?T::rbu:T::wwv_usb},s,km);
    };
    require(carrier(2499000,0,800)&&carrier(4999000,0,1300)&&checked()==0&&!c.can_apply(),
            "A bare pair was suggested as independent agreement");
    require(carrier(9999000,0,2000)&&checked()==3&&c.can_apply()&&!c.active(),
            "Three coherent carriers should suggest, never apply");
    require(c.agreed_since(0)&&!c.agreed_since(c.generation()),
            "Old frequency readings incorrectly satisfied a fresh scan");
    require(carrier(14999000,0,8000)&&carrier(19999000,.4,400)&&checked()==4&&
            c.preview().find("Suggested")!=std::string::npos,
            "Distant corroboration lost or carrier outlier accepted");
    require(carrier(2499000,.001,800,60)&&checked()==4,"Automatic readings could not improve");
    const auto id=rows.records.back().id;
    require(c.toggle(id)&&checked()==3&&carrier(224000)&&checked()==3,
            "New evidence overrode manual choices");
    require(!carrier(4999000,.2,1300,60)&&checked()==3,"Manual checked reading changed");
    c.clear();
    require(audio(2500000,29000,700)&&checked()==0&&audio(5000000,31000,800)&&
            audio(10000000,32000,6000)&&audio(15000000,-120000,100)&&checked()==3,
            "Independent scale agreement or proximity failed");
    require(carrier(2499000)&&carrier(9999000)&&carrier(4999000,.3)&&checked()==5&&
            c.can_apply()&&!c.active()&&c.apply(),"Agreeing audio and RF estimates were not combined");
    c.configure(settings,"10000000","USB");
    // The distant 32 ppm observation contributes one quarter of a local
    // reference. The 30 ppm carrier pair pulls the weighted 30.222 ppm
    // audio mean toward the jointly supported value.
    require(std::abs(settings.rx_sample_ppm-30.18)<.003&&
            std::abs(settings.rx_shift_hz-2.49979)<.00001&&c.preview().find("7 pairs")!=std::string::npos,
            "Distant reference weight, joint proposal or pair count changed");
    c.clear();c.reset();
    require(audio(2500000,1000)&&audio(5000000,2000)&&audio(10000000,90000)&&
            audio(15000000,91000)&&checked()==0&&!c.can_apply(),"A tied scale cluster was suggested");
    c.clear();
    require(carrier(2499000)&&carrier(4999000)&&carrier(9999000)&&audio(5000000,-150000)&&
            checked()==0&&!c.can_apply(),"Conflicting independent evidence ignored");
    require(audio(2500000,30000)&&checked()==4&&c.can_apply(),
            "Three-carrier consensus did not resolve conflicting audio references");
    c.clear();
    require(carrier(4999000)&&carrier(4995000)&&carrier(4993000)&&checked()==0,
            "Poor carrier geometry accepted");
    c.clear();
    require(carrier(65667)&&carrier(39000)&&carrier(59000)&&checked()==3&&c.apply(),
            "RBU fractional nominal beat not preserved");
    c.configure(settings,"10000000","USB");
    require(std::abs(settings.rx_sample_ppm-30.)<.01&&std::abs(settings.rx_shift_hz-2.5)<.001,
            "RBU and LF combination introduced calibration bias");
    c.clear();c.reset();

    // The first two unverified carriers alone are provisional. WWV
    // spacing independently checks the pair, even without a calendar.
    require(carrier(59000)&&!c.can_apply()&&c.preview().find("time code")!=std::string::npos&&
            carrier(2499000)&&!checked()&&c.preview().find("Provisional")!=std::string::npos,
            "Early carrier status confused frequency evidence and time");
    require(audio(2500000,32000)&&checked()==3&&c.agreed_since(0)&&!c.active()&&
            c.preview().find("3 pairs")!=std::string::npos&&c.apply(),
            "Two beats and a corroborating WWV scale were not proposed together");
    c.configure(settings,"10000000","USB");
    require(settings.rx_sample_ppm>30.9&&settings.rx_sample_ppm<31.1,
            "A single WWV reading overrode the carrier constraint");
    c.reset();
    const auto start=c.generation();c.begin_scan();
    require(checked()==0&&carrier(59000)&&!checked()&&!c.agreed_since(start)&&
            carrier(2499000)&&!checked()&&audio(2500000,32000)&&c.agreed_since(start),
            "Stale inputs contaminated a fresh scan or identical fresh evidence was lost");
    c.clear();
    require(carrier(4999000)&&carrier(4995000)&&audio(5000000,30000)&&!checked()&&
            audio(10000000,30000)&&checked()==4&&c.can_apply(),
            "WWV scale corroboration with closely spaced beats changed");

    c.clear();
    // The whole catalog, including manual VLF references, repeated
    // labels and WWV's two modes, must fit without evicting the first RF.
    std::uint64_t segment=0;
    for(const auto& f:legacy::frequencies())if(f.group=="Time") {
        legacy::TimeProgress s;s.live=true;s.seconds=60;
        if(f.radio_mode=="USB") {
            const double n=f.dial_hz==65667?200000./3.-65667.:1000.;
            s.carrier={int(std::lround(((n-f.dial_hz*.25e-6)/(1+30e-6)-1000)*1e6)),0,60};
        }
        if(f.time_preset==T::wwv||f.time_preset==T::wwv_usb)s.sample_ppb=30000;
        c.observe(f,s,0.,++segment);
    }
    require(checked()==29&&rows.records.size()==29&&c.preview().find("391 pairs")!=std::string::npos,
            "Full catalog incorrectly evicted or duplicated frequency evidence");
    c.clear();
    // Repeated minute windows strengthen one estimate without adding votes.
    auto repeat=[&](unsigned second,int ppb,unsigned segment=1) {
        legacy::TimeProgress s;s.live=true;s.seconds=second;s.sample_ppb=ppb;
        return c.observe({"Time","",2500000,"AM",100,{},"",T::wwv},s,0,segment);
    };
    require(repeat(60,30000)&&!repeat(60,30000)&&repeat(120,34000)&&repeat(180,-93000)&&
            !checked()&&rows.records.size()==1&&repeat(60,32000,2)&&audio(5000000,32000)&&
            checked()==2&&c.apply(),"Repeated fit drift or RF duplication");
    c.configure(settings,"10000000","USB");
    require(std::abs(settings.rx_sample_ppm-32.)<.001,"An isolated bad minute skewed the scale");
    c.clear();c.reset();
    require(repeat(60,30000)&&repeat(120,-130000)&&audio(5000000,30000)&&
            !checked()&&!c.can_apply(),"An unstable scale row supplied a deciding vote");
}

void coarse_wwv_shift() {
    using gui::legacy_ui::FrequencyChoices;
    using T=legacy::TimePreset;
    const auto start=steady_clock::time_point{}+hours(1);
    const auto beat=[&](FrequencyChoices& c,unsigned rf,int offset,unsigned duration) {
        legacy::TimeProgress s;s.live=true;s.seconds=duration;
        s.carrier={offset,0,static_cast<std::uint16_t>(duration)};
        require(c.observe({"Time","",rf-1000,"USB",1000,{},"",T::wwv_usb},s,1307,rf,
                          start+seconds(rf/1000000),"radio"),"Missing WWV beat");
    };
    const auto pair=[&](FrequencyChoices& c) {
        beat(c,10000000,-1265600,12);beat(c,15000000,-1792800,10);
    };
    // The reported 2.5 MHz value was unavailable. Exercise compatible and
    // contradictory possibilities without treating either as a measurement.
    FrequencyChoices c;
    pair(c);c.finish_scan();
    require(!c.checked()&&!c.can_apply()&&c.preview().find("limit ±200")!=std::string::npos&&
            c.preview().find("No calibration applied")!=std::string::npos,
            "Unusable pair presented as calibrated or failed without a reason");
    beat(c,2500000,-300000,27);
    require(!c.checked()&&!c.can_apply(),"Coarse estimate cut off a still-running scan");
    c.finish_scan();
    require(c.shift_only()&&c.checked()==3&&!c.agreed_since(0)&&c.can_apply()&&!c.active()&&
            c.preview().find("Suggested RF only")!=std::string::npos,
            "WWV RF evidence was lost or mistaken for a precise fit");
    require(c.apply()&&c.shift_ppm()>.10&&c.shift_ppm()<.14&&!c.sample_measured()&&
            c.shift_measured()==start+seconds(2)&&c.applied("other").shift_ppm==0&&
            !c.can_apply()&&!c.apply(),"Coarse correction affected audio, age or another receiver");
    gui::OscillatorAccess access{{"test","test","test","test","crystal","cb-ssb"}};
    c.allow(access,"radio",start+minutes(1));
    require(!access.permits(false,"ic-7100"),"Coarse RF correction tightened oscillator declarations");
    legacy::Settings settings;
    c.configure(settings,"10000000","USB-D","radio");
    require(settings.rx_sample_ppm==0&&settings.rx_shift_hz>1.&&settings.rx_shift_hz<1.4,
            "Wrong USB translation of RF-only estimate");
    c.configure(settings,"10000000","LSB-D","radio");
    require(settings.rx_shift_hz< -1.,"Wrong LSB translation of RF-only estimate");
    c.begin_scan();c.finish_scan();
    require(!c.shift_only()&&!c.checked()&&c.active(),"Stale RF-only proposal carried into another scan");
    c.reset();c.clear();
    pair(c);beat(c,2500000,1000000,27);c.finish_scan();
    require(!c.checked()&&!c.can_apply(),"Contradictory 2.5 MHz reading ignored");
    c.clear();
    beat(c,2500000,155505,60);beat(c,5000000,111989,10);beat(c,10000000,173123,39);c.finish_scan();
    require(!c.checked()&&!c.can_apply(),"Near-zero historical survey justified a coarse correction");
    c.clear();
    pair(c);beat(c,2500000,-300000,27);
    gui::ui::FieldState list;c.publish(list);
    require(c.toggle(list.records.front().id),"Manual selection failed");
    c.finish_scan();
    require(!c.shift_only()&&c.checked()==1&&!c.can_apply(),"Coarse proposal overrode manual review");
    c.clear();
    legacy::TimeProgress scale;scale.live=true;scale.seconds=60;scale.sample_ppb=12000;
    for(unsigned rf:{2500000,5000000})
        require(c.observe({"Time","",rf,"AM",100,{},"",T::wwv},scale,1307,1,start,"radio"),"Missing scale");
    pair(c);beat(c,2500000,-300000,27);c.finish_scan();
    require(!c.shift_only()&&c.agreed_since(0)&&c.checked()==4,
            "Coarse RF displaced an independently checked full fit");
    // A different third beat no longer agrees with the two audio scales.
    // Preserve their independent audio-only suggestion.
    beat(c,2500000,-400000,30);c.finish_scan();
    require(!c.shift_only()&&c.apply()&&c.sample_ppm()==12&&!c.shift_measured(),
            "An independent audio estimate was overwritten");
    c.begin_scan();pair(c);beat(c,2500000,-300000,27);c.finish_scan();
    require(c.shift_only()&&c.apply()&&c.sample_ppm()==12&&c.sample_measured()==start,
            "RF-only calibration replaced or refreshed a previously applied audio fit");
}

void partial_wwv_shift() {
    using gui::legacy_ui::FrequencyChoices;
    using T=legacy::TimePreset;
    const auto start=steady_clock::time_point{}+hours(2);
    const auto add=[&](FrequencyChoices& c,unsigned rf,int offset,unsigned duration,
                       T preset=T::wwv_usb) {
        legacy::TimeProgress s;s.live=true;s.seconds=duration;
        s.carrier={offset,0,static_cast<std::uint16_t>(duration)};
        return c.observe({"Time","",rf-1000,"USB",1000,{},"",preset},s,1307,rf,
                         start+seconds(rf/1000000),"radio",&gui::ic7100);
    };
    const auto verify=[&](unsigned dial10,int beat10,unsigned seconds10,unsigned dial2,int beat2,
                          unsigned seconds2,double expected) {
        FrequencyChoices c;c.begin_scan();
        require(add(c,dial10,beat10,seconds10)&&add(c,dial2,beat2,seconds2),
                "Two-carrier fixture did not retain both beats");
        require(!c.checked()&&!c.can_apply()&&!c.agreed_since(0),
                "Two carriers claimed complete calibration before Stop");
        c.finish_scan();
        require(c.shift_only()&&c.checked()==2&&c.can_apply()&&!c.agreed_since(0)&&
                c.preview().find("2-carrier partial")!=std::string::npos&&
                c.preview().find("Suggested RF only")!=std::string::npos,
                "Plausible two-carrier result was not offered as a partial RF review");
        require(c.shift_ppm()==0&&c.apply()&&
                std::abs(c.shift_ppm()-expected)<.00005&&!c.sample_measured()&&
                c.applied("radio").sample_ppm==0,
                "Partial result did not preserve an RF-only limited correction");
        gui::OscillatorAccess access{{"test","test","test","test","crystal","cb-ssb"}};
        c.allow(access,"radio",start+minutes(1));
        require(!access.permits(false,"ic-7100"),"Partial RF step upgraded oscillator access");
    };

    // Operator screenshot, with a short/high-frequency point and a long
    // low-frequency point. The estimate remains a deliberate incomplete step.
    verify(10000000,-1202900,10,2500000,-194100,30,.0503);
    // A fresh receive-only capture also points to a bounded positive RF step.
    verify(10000000,-1218046,10,2500000,-217310,17,.0518);

    FrequencyChoices c;c.begin_scan();
    require(add(c,10000000,-1202900,15)&&add(c,2500000,-194100,15),"Short pair fixture failed");
    c.finish_scan();require(!c.shift_only()&&!c.can_apply(),"Short carrier locks enabled a partial step");
    c.clear();c.begin_scan();
    require(add(c,10000000,-1202900,30)&&add(c,2500000,194100,30),"Opposing pair fixture failed");
    c.finish_scan();require(!c.shift_only()&&!c.can_apply(),"Opposing carriers were averaged into a step");
    c.clear();c.begin_scan();
    require(add(c,10000000,-1202900,30)&&add(c,6000000,-194100,30),"Narrow pair fixture failed");
    c.finish_scan();require(!c.shift_only()&&!c.can_apply(),"Closely spaced carriers enabled a partial step");
    c.clear();c.begin_scan();
    require(add(c,10000000,-1202900,30)&&add(c,2500000,-194100,30,T::wwv),
            "Non-WWV fixture failed");
    c.finish_scan();require(!c.shift_only()&&!c.can_apply(),"Non-WWV beat counted toward partial WWV step");

    c.clear();c.begin_scan();
    require(add(c,10000000,-1202900,10)&&add(c,2500000,-194100,30),"No-op fixture failed");
    c.finish_scan();require(c.shift_only()&&c.apply(),"First partial step failed");
    const auto applied=c.shift_ppm();
    c.begin_scan();require(add(c,10000000,-1202900+int(std::lround(applied*9999000)),10)&&
                           add(c,2500000,-194100+int(std::lround(applied*2499000)),30),
                           "Repeated partial fixture failed");
    c.finish_scan();require(!c.shift_only()&&!c.can_apply(),"Repeated evidence reapplied an unchanged correction");

    c.reset();c.clear();c.begin_scan();
    require(add(c,10000000,-1202900,10)&&add(c,2500000,-194100,30),"Manual exclusion fixture failed");
    gui::ui::FieldState rows;c.publish(rows);
    require(c.toggle(rows.records.front().id),"Two-carrier manual exclusion failed");
    c.finish_scan();require(!c.shift_only()&&!c.can_apply()&&c.checked()==1,
                            "Manual review was overwritten by the partial fallback");

    c.clear();c.begin_scan();
    require(add(c,10000000,1202900,10)&&add(c,2500000,194100,30),"Negative-sign fixture failed");
    c.finish_scan();require(c.shift_only()&&c.can_apply()&&c.shift_ppm()==0,
                            "Negative-sign partial correction was applied before operator review");
    require(c.apply()&&c.shift_ppm()<-.05&&c.shift_ppm()>-.08,
            "Negative-sign evidence did not produce a bounded correction");
}

void direct_wwv_scale() {
    using gui::legacy_ui::FrequencyChoices;
    using T=legacy::TimePreset;
    FrequencyChoices c;
    const auto t0=steady_clock::time_point{}+hours(1);
    auto scale=[&](unsigned rf,int ppm,unsigned uncertainty=3000) {
        legacy::TimeProgress s;s.live=true;s.seconds=45;s.sample_ppb=ppm*1000;
        s.sample_uncertainty_ppb=uncertainty;
        return c.observe({"Time","",rf,"AM",100,{},"",T::wwv},s,1307,rf,t0,"radio",&gui::ic7100);
    };
    auto beat=[&](unsigned rf,int offset,unsigned seconds=30,const gui::RadioClass* profile=&gui::ic7100) {
        legacy::TimeProgress s;s.live=true;s.seconds=seconds;
        s.carrier={offset,0,static_cast<std::uint16_t>(seconds)};
        return c.observe({"Time","",rf-1000,"USB",1000,{},"",T::wwv_usb},s,1307,rf,t0,"radio",profile);
    };
    auto tone=[&](unsigned rf,double sample,double shift) {
        return int(std::lround(((1000-(rf-1000)*shift*1e-6)/(1+sample*1e-6)-1000)*1e6));
    };
    // Parked readings are measured. The added scale is hypothetical:
    // the brief parked recording had no qualified modulation estimate.
    require(beat(10000000,-1320258,14)&&beat(15000000,-1809896,12)&&
            c.preview().find("+341.19")!=std::string::npos&&!c.can_apply(),
            "Parked carrier pair became an audio correction");
    require(beat(2500000,-223382,33)&&!c.checked()&&!c.agreed_since(0),
            "Inconsistent parked carriers ended acquisition");
    c.finish_scan();
    require(c.shift_only()&&c.checked()==3&&c.preview().find("+0.1251")!=std::string::npos&&
            !c.active()&&!c.agreed_since(0),"Parked readings lost conditional RF-only review");
    require(scale(2500000,-6)&&c.checked()==1&&c.audio_only()&&c.has_scale_since(0)&&
            !c.agreed_since(0)&&c.preview().find("single source")!=std::string::npos,
            "Conflicting carriers vetoed an independent scale or supplied an RF correction");
    require(!scale(2500000,35,45000)&&c.audio_only(),"A late poor fit replaced the good phase window");
    c.finish_scan();
    require(!c.active()&&c.apply()&&c.sample_ppm()==-6&&!c.shift_measured()&&
            c.applied("other").sample_ppm==0,"Audio-only review changed RF or crossed receivers");
    c.clear();c.reset();

    // A plausible intercept also need not describe the audio clock.
    for(auto rf:{10000000u,15000000u})require(beat(rf,tone(rf,40,.15)),"Failed to add HF beat");
    require(scale(2500000,-6)&&c.agreed_since(0)&&c.checked()==3&&
            beat(5000000,520000)&&c.checked()==3&&c.apply()&&c.sample_ppm()==-6&&
            std::abs(c.shift_ppm()-.15)<.005,"A biased intercept or RF outlier moved the direct audio scale");
    const auto prior_shift=c.shift_ppm();
    c.begin_scan();
    require(scale(2500000,17)&&c.audio_only()&&c.apply()&&c.shift_ppm()==prior_shift&&c.shift_measured()==t0,
            "An audio-only update refreshed or overwrote stored RF");
    c.clear();c.reset();
    require(scale(2500000,-6)&&scale(5000000,26)&&!c.checked()&&!c.has_scale_since(0)&&
            scale(10000000,-8)&&c.checked()==2&&c.audio_only()&&c.apply()&&c.sample_ppm()==-7,
            "Split scale vote was accepted or could not recover a majority");
    c.clear();c.reset();
    require(scale(2500000,29,45000)&&scale(5000000,33,40000)&&scale(10000000,-8)&&
            c.checked()==1&&c.apply()&&c.sample_ppm()==-8,
            "Several weakly constrained RF paths overruled the measured modulation scale");
    c.clear();c.reset();
    require(scale(2500000,-5,0)&&!c.can_apply()&&scale(5000000,34,50000)&&!c.can_apply(),
            "Uncertain or missing phase quality qualified on its own");
    c.clear();
    for(auto rf:{2500000u,5000000u,10000000u})
        require(beat(rf,tone(rf,150,.1)),"Missing biased carrier");
    require(!c.checked()&&!c.agreed_since(0)&&c.preview().find("outside receiver model")!=std::string::npos,
            "Perfectly collinear carriers inferred an implausible audio clock");
    c.finish_scan();
    require(!c.can_apply()||c.shift_only(),"A coarse result admitted an implausible sample rate");
    c.clear();
    for(auto rf:{2500000u,5000000u,10000000u})
        require(beat(rf,tone(rf,5,1.5)),"Missing shifted carrier");
    c.finish_scan();
    require(!c.can_apply()&&!c.checked(),"IC-7100 RF model exceeded by an automatic suggestion");
    c.clear();
    for(auto rf:{2500000u,5000000u,10000000u})
        require(beat(rf,tone(rf,5,1.5),30,nullptr),"Missing manual receiver carrier");
    require(c.agreed_since(0),"Manual receiver was constrained to the IC-7100 RF model");
}

void frequency_calibration_age() {
    using gui::legacy_ui::FrequencyChoices;
    using T=legacy::TimePreset;
    using Clock=std::chrono::steady_clock;
    FrequencyChoices c;
    const auto t0=Clock::time_point{}+std::chrono::hours(1);
    const auto t1=t0+std::chrono::minutes(10);
    const auto t2=t1+std::chrono::minutes(10);
    auto audio=[&](unsigned hz,unsigned second,int ppb,Clock::time_point at) {
        legacy::TimeProgress s;s.live=true;s.seconds=second;s.sample_ppb=ppb;
        return c.observe({"Time","",hz,"AM",100,{},"",T::wwv},s,0,1,at);
    };
    require(audio(2500000,60,0,t0)&&audio(5000000,60,0,t0)&&c.can_apply()&&c.apply()&&c.active(),
            "A valid zero correction was not recorded as an applied calibration");
    require(c.sample_measured()==t0&&!c.shift_measured(),
            "Audio-only calibration did not timestamp only the baseband correction");

    require(audio(2500000,120,0,t1)&&audio(5000000,120,0,t1)&&c.can_apply()&&c.apply()&&
            c.sample_measured()==t0,
            "Reapplying repeated retained evidence refreshed its original age");
    c.clear();
    require(c.active()&&c.sample_measured()==t0&&!c.shift_measured(),
            "Clearing observations erased applied calibration age");
    require(audio(2500000,60,1000,t1)&&audio(5000000,60,1000,t1)&&c.can_apply()&&c.apply()&&
            c.sample_measured()==t1,
            "Fresh calibration after clear did not receive its actual observation time");
    c.reset();
    require(!c.active()&&!c.sample_measured()&&!c.shift_measured()&&c.sample_ppm()==0&&c.shift_ppm()==0,
            "Reset retained calibration timestamps");
    c.clear();

    auto carrier=[&](unsigned dial,Clock::time_point at,unsigned second=60) {
        const double nominal=1000.;
        // The next pass through the corrected PCM sees zero residual.
        const double observed=c.active()?nominal:(nominal-dial*.25e-6)/(1+30e-6);
        legacy::TimeProgress s;s.live=true;s.seconds=second;
        s.carrier={int(std::lround((observed-1000)*1e6)),0,30};
        return c.observe({"Time","",dial,"USB",1000,{},"",T::wwv_usb},s,0,2,at);
    };
    require(carrier(2499000,t0)&&carrier(4999000,t0)&&carrier(9999000,t0)&&c.apply()&&
            c.sample_measured()==t0&&c.shift_measured()==t0,
            "Carrier fit did not timestamp both oscillator corrections");
    require(carrier(2499000,t1,120)&&carrier(4999000,t1,120)&&carrier(9999000,t1,120)&&c.apply()&&
            c.sample_measured()==t0&&c.shift_measured()==t0,
            "Reapplying repeated RF references refreshed the oldest inlier time");
    c.clear();
    require(audio(2500000,60,1000,t2)&&audio(5000000,60,1000,t2)&&c.can_apply()&&c.apply()&&
            c.shift_measured()==t0&&c.sample_measured()==t2,
            "Later audio-only calibration refreshed the RF correction age");
}

void calibration_limits() {
    using gui::OscillatorAccess;
    using gui::legacy_ui::FrequencyChoices;
    using T=legacy::TimePreset;
    const auto t0=steady_clock::time_point{}+hours(1);
    constexpr gui::RadioClass less_stable{"test","test","test","test","crystal","cb-ssb"};
    const auto station=[&](const FrequencyChoices& c,std::string_view serial,auto now) {
        OscillatorAccess access{less_stable};
        c.allow(access,serial,now);
        return access;
    };
    OscillatorAccess declared{less_stable};
    require(!declared.permits(false,"ic-7100"),"Test radio already had the better RF model");
    declared.declare("ic-7100");
    require(declared.permits(false,"ic-7100")&&declared.permits(true,"crystal")&&
            !declared.permits(true,"gpsdo-xo")&&!declared.permits(false,"gpsdo-tcxo"),
            "Prior did not match the IC-7100 radio defaults");
    gui::legacy_ui::FrequencyHistory history;
    unsigned minute=0;
    for(const auto value:{-.46,0.,0.,.46,.46})history.add(value,30,1,60*++minute,t0);
    require(std::abs(history.summarize(10).spread-.552)<1e-8,
            "Scatter failed to bound all retained measurements about the weighted mean");
    FrequencyChoices audio;
    legacy::TimeProgress s;s.live=true;s.seconds=60;s.sample_ppb=12000;s.sample_uncertainty_ppb=30;
    for(unsigned rf:{2500000,5000000})
        require(audio.observe({"Time","",rf,"AM",100,{},"",T::wwv},s,0,1,t0,"A"),"Missing scale");
    require(audio.apply()&&!station(audio,"A",t0).permits(false,"ic-7100")&&
            !station(audio,"A",t0).permits(true,"gpsdo-xo")&&audio.applied("B").sample_ppm==0&&
            audio.applied("A").sample_ppm==12,"Audio-only calibration crossed radios or unlocked RF");
    FrequencyChoices c;
    auto beat=[&](unsigned dial,std::string_view source,auto now) {
        legacy::TimeProgress s;s.live=true;s.seconds=60;
        s.carrier={int(std::lround(-double(dial)*.25)),0,60};
        return c.observe({"Time","",dial,"USB",1000,{},"",T::wwv_usb},s,0,1,now,source);
    };
    require(beat(2499000,"A",t0)&&beat(4999000,"A",t0)&&beat(9999000,"A",t0+minutes(2))&&
            !station(c,"A",t0+minutes(2)).permits(false,"ic-7100")&&c.apply(),
            "Well-separated corroborated carriers failed");
    const auto fit=station(c,"A",t0+minutes(3));
    require(fit.permits(false,"ic-7100")&&!fit.permits(false,"gpsdo-xo")&&
            !fit.permits(true,"gpsdo-xo")&&!station(c,"B",t0+minutes(3)).permits(false,"ic-7100")&&
            c.apply()&&
            !station(c,"A",t0+minutes(30)).permits(false,"ic-7100"),
            "RF grade did not follow fitted geometry and oldest measurement");
    require(beat(9999000,"B",t0+minutes(4))&&!c.can_apply()&&c.applied("A").shift_ppm>.24,
            "Mixed two different radios' evidence or discarded an applied fit during a new survey");
    OscillatorAccess precise{less_stable};
    precise.improve(false,.00005);
    require(precise.permits(false,"ic-7100")&&!precise.permits(false,"gpsdo-ocxo")&&
            !precise.permits(false,"baseband-clock"),"Measured precision exceeded supported radio classes");
}

void cross_checked_wwv_shift() {
    using namespace gui::legacy_ui;
    using T=legacy::TimePreset;
    using namespace std::chrono;
    const auto start=steady_clock::time_point{}+hours(1);
    FrequencyChoices c;
    auto beat=[&](unsigned rf,int offset,unsigned seconds,unsigned visit,int line=0,int error=0) {
        legacy::TimeProgress s;s.live=true;s.seconds=std::max(12u,seconds);
        s.carrier={offset,0,static_cast<std::uint16_t>(seconds)};
        if(error) {s.line_millihz=line;s.line_error_millihz=error;s.line_seconds=12;s.line_variable=true;}
        return c.observe({"Time","",rf-1000,"USB",1000,{},"",T::wwv_usb},s,1307,visit,
                         start+std::chrono::seconds(visit),"A",&gui::ic7100);
    };
    auto identify=[&](unsigned rf,int us,unsigned visit) {
        return c.identify(rf,visit,us,start+seconds(visit),"A");
    };
    auto varying=[&](unsigned rf,unsigned visit) {
        legacy::TimeProgress s;s.live=true;s.seconds=10;s.spacing_variable=true;
        return c.observe({"Time","",rf-1000,"USB",1000,{},"",T::wwv_usb},s,1307,visit,
                         start+seconds(visit),"A",&gui::ic7100);
    };
    c.begin_scan(true);
    // Two coherent beats with the same severe intercept problem seen in
    // the parked recordings. The broad spectral check is on a third RF.
    require(beat(2500000,-155100,15,1)&&beat(5000000,-500500,9,2)&&!c.checked(),
            "Two unverified carriers ended Quick");
    require(beat(5000000,0,0,2,-521,250)&&!c.checked(),
            "A second analysis of the same dial supplied a third vote");
    require(!beat(10000000,0,0,3,-989,501)&&!c.checked(),"Out-of-range line counted");
    require(beat(10000000,0,0,3,-989,382)&&c.checked()==2&&c.cross_checked()&&
            c.shift_only()&&c.agreed_since(0)&&!c.active()&&c.can_apply(),
            "Fading 10 MHz could not corroborate two coherent WWV carriers");
    require(c.apply()&&c.shift_ppm()>.05&&c.shift_ppm()<.11&&!c.sample_measured()&&
            !c.can_apply()&&c.applied("B").shift_ppm==0,"Coarse RF altered the wrong clock or device");
    c.reset();
    require(c.expire_scan(start+minutes(30)+seconds(2))&&!c.agreed_since(0),
            "Expired coherent support remained usable");
    c.clear();c.begin_scan(true);
    require(beat(2500000,-155100,15,1)&&beat(5000000,-500500,9,2)&&
            beat(10000000,0,0,3,989,250)&&!c.checked(),"Contradictory line confirmed RF");
    c.clear();c.begin_scan(true);
    require(beat(2500000,-92200,16,1,-97,150)&&beat(5000000,-142500,10,2,-243,153)&&
            identify(2500000,-36061,1)&&identify(5000000,210000,2)&&!c.checked(),
            "Disagreeing phase cues treated as matching");
    require(identify(5000000,-38760,3)&&!c.checked(),"Time cue crossed capture epochs");
    require(beat(5000000,0,0,2,-243,153)&&identify(5000000,-38760,2)&&
            c.checked()==2&&!c.agreed_since(0)&&c.rf_limited()&&!c.can_apply()&&!c.active(),
            "An unresolved RF bias produced a step or assumed baseband success");
    require(varying(2500000,1)&&!c.agreed_since(0)&&varying(5000000,2)&&c.agreed_since(0),
            "Both time-identified bands must independently show variable sideband spacing");
    c.finish_scan();
    require(!c.apply()&&!c.shift_measured()&&!c.sample_measured()&&
            c.preview().find("Reference limited")!=std::string::npos,
            "Reference-limited evidence created or refreshed a calibration");
    c.reset();
    const auto previous=c.generation();
    c.begin_scan(true);
    require(!c.agreed_since(previous)&&beat(2500000,-92200,16,4)&&beat(5000000,-142500,10,5)&&
            !c.agreed_since(previous),"An old identification completed the next sweep");

    // Multiple updates in one visit never substitute for independent
    // retunes. Later stationary visits can recover from one moving pass.
    c.clear();c.begin_scan(true);
    require(beat(2500000,-160000,10,1)&&beat(10000000,-1100000,10,2)&&
            beat(2500000,-160100,12,1)&&beat(10000000,-1100200,12,2)&&!c.checked(),
            "Overlapping estimates supplied repeat votes");
    require(beat(2500000,-161000,12,3)&&beat(10000000,100000,10,4)&&!c.checked(),
            "A moving high-band observation completed calibration");
    require(beat(10000000,-1120000,12,5)&&c.agreed_since(0)&&c.checked()==2,
            "Consistent later visits failed to reject a moving outlier");
    require(beat(10000000,200000,12,6)&&!c.agreed_since(0),"A newer shift was ignored");
    const auto before_clear=c.generation();
    c.begin_scan(true);c.clear();
    require(beat(2500000,-320000,16,1,-327,150)&&beat(5000000,-600000,10,2,-643,153)&&
            identify(2500000,-36061,1)&&identify(5000000,-38760,2)&&c.agreed_since(before_clear),
            "Clear during a later scan blocked fresh confirmed measurements");

    require(beat(10000000,1550000,12,3)&&c.agreed_since(before_clear)&&c.checked()==2,
            "A single high-band outlier displaced a verified majority");
    require(beat(15000000,2200000,12,4)&&!c.agreed_since(before_clear)&&!c.checked(),
            "An equally large contrary group failed to suspend the suggestion");
    c.clear();c.begin_scan(true);
    require(beat(2500000,-320000,16,1,-327,150)&&beat(5000000,-600000,10,2,-643,153)&&
            identify(2500000,-36061,1)&&identify(5000000,-38760,2)&&c.shift_only()&&
            c.apply()&&c.shift_ppm()>.08&&c.shift_ppm()<.13&&!c.sample_measured(),
            "A resolvable RF correction was lost");
    c.reset();
    c.clear();c.begin_scan(true);
    require(identify(2500000,-44444,1)&&beat(2500000,152500,10,1,157,150)&&
            varying(2500000,1)&&beat(5000000,66600,10,2,82,150)&&varying(5000000,2)&&
            identify(5000000,-53516,2)&&c.rf_limited()&&c.agreed_since(0)&&!c.can_apply(),
            "Low-band path spread was mistaken for a resolvable clock offset");
    require(c.expire_scan(start+minutes(31))&&!c.agreed_since(0)&&!c.rf_limited(),
            "Stale variability finished a scan");
    // A shorter lower-band lock can only corroborate no change.
    c.clear();c.begin_scan(true);
    require(beat(2500000,163000,7,1,178,160)&&identify(2500000,-8561,1)&&
            beat(5000000,167300,10,2,201,201)&&identify(5000000,-28131,2)&&
            varying(5000000,2)&&c.missing_spacing()==2500000&&!c.agreed_since(0)&&
            varying(2500000,1)&&c.agreed_since(0)&&!c.can_apply()&&c.checked()==1,
            "Short lock voted as a full fit or could not corroborate a hold");
    c.clear();c.begin_scan(true);
    require(beat(2500000,430000,7,1,420,160)&&identify(2500000,-8561,1)&&
            beat(5000000,790000,10,2,801,201)&&identify(5000000,-28131,2)&&
            varying(5000000,2)&&varying(2500000,1)&&!c.agreed_since(0)&&!c.can_apply(),
            "Short lock justified moving the RF correction");
    c.clear();c.begin_scan(true);
    require(beat(2500000,0,16,1,0,150)&&beat(5000000,0,16,2,0,150)&&
            identify(2500000,1000,1)&&identify(5000000,1000,2)&&
            beat(10000000,0,16,3)&&c.agreed_since(0)&&c.checked()==3,
            "Unresolved pair displaced an independent three-frequency agreement");

    // Rounded live observations, Cedar Park, Dec 23. Both accepted
    // sweeps required a third fading line, with no baseband inference.
    for(bool repeat:{false,true}) {
        c.clear();c.begin_scan(true);
        require(beat(2500000,repeat?-11300:-29500,10,1)&&
                beat(5000000,repeat?-267200:-326300,repeat?11:9,2)&&!c.checked()&&
                beat(10000000,0,0,3,repeat?-346:-431,repeat?207:328)&&
                c.cross_checked()&&c.apply()&&std::abs(c.shift_ppm()-(repeat?.0069:.0080))<.0001&&
                !c.sample_measured(),"Live fading-line cross-check did not reproduce");
        c.reset();
    }
    // The operator supplied only one 10 MHz number, marked unstable.
    // Add a hypothetical conflicting visit to reconstruct that flag.
    c.clear();
    require(beat(15000000,-2212100,9,1),"Earlier high band unavailable");
    c.begin_scan(true);
    legacy::TimeProgress lf;lf.live=true;lf.seconds=17;lf.carrier={8200,0,17};
    require(c.observe({"Time","",59000,"USB",1000,{},"",T::lf60},lf,1307,2,start+seconds(2),"A",&gui::ic7100)&&
            beat(10000000,-1139300,10,3)&&beat(10000000,750000,10,4)&&
            beat(2500000,-193300,26,5)&&!c.checked()&&!c.agreed_since(0),
            "Earlier or unstable RF supplied the missing corroboration");

    // A new direct scale can still be reviewed even if the radio LO is
    // already aligned. A failed oscillator separation can't erase it.
    c.clear();c.begin_scan(true);
    require(beat(2500000,45000,12,1,45,150)&&beat(5000000,0,12,2,0,150)&&
            identify(2500000,-28500,1)&&identify(5000000,-30200,2)&&c.cross_checked()&&
            !c.can_apply()&&c.preview().find("RF unchanged")!=std::string::npos,
            "A supported zero was presented as a change");
    legacy::TimeProgress scale;scale.seconds=45;scale.live=true;
    scale.sample_ppb=5000;scale.sample_uncertainty_ppb=4000;
    require(c.observe({"Time","",2500000,"AM",100,{},"",T::wwv},scale,1307,3,start+seconds(3),"A",&gui::ic7100)
            &&c.cross_checked()&&c.can_apply()&&c.apply()&&c.sample_ppm()==5&&c.shift_ppm()==0&&
            !c.can_apply()&&!c.shift_measured(),"Audio review manufactured a new RF calibration");
    const auto old=c.sample_measured();
    c.clear();c.begin_scan(true);
    require(beat(2500000,45000,12,4,45,150)&&beat(5000000,0,12,5,0,150)&&
            identify(2500000,-28500,4)&&identify(5000000,-30200,5),"Repeat RF evidence missing");
    scale.seconds=10;scale.tone_scale=true;scale.sample_ppb=700;scale.sample_uncertainty_ppb=2000;
    require(c.observe({"Time","",2499000,"USB",1000,{},"",T::wwv_usb},scale,1307,4,start+seconds(6),"A",&gui::ic7100)
            &&c.rf_limited()&&c.agreed_since(0)&&!c.can_apply()&&!c.apply()&&c.sample_measured()==old&&
            c.sample_ppm()==5&&!c.shift_measured(),"Audio within its error allowance renewed the calibration");

    FrequencyHistory h;
    for(unsigned i=1;i<=5;++i)h.add(999.+i%2,10,i,10,start+seconds(i));
    for(unsigned i=6;i<=8;++i)h.add(998.7+i*.001,10,i,10,start+seconds(i));
    auto now=h.summarize(.10,true);
    require(now.stable&&now.visits==3&&now.measured==start+seconds(6)&&std::abs(now.value-998.707)<.001,
            "A fresh stationary run could not supersede an older moving one");
}
