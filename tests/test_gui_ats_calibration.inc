void ats_calibration() {
    using gui::legacy_ui::FrequencyChoices;
    using T=legacy::TimePreset;
    constexpr std::string_view input="ats:left:line";
    const auto start=steady_clock::time_point{}+hours(1);
    FrequencyChoices c;
    unsigned segment=0;
    auto restart=[&] {
        c.clear();c.reset();c.begin_scan(true);segment=0;
    };
    // Generate the physical USB beat before either clock is corrected.
    // A coherent line, a seconds marker and a scale have separate gates.
    auto visit=[&](unsigned rf,double shift,bool scale=true,bool cue=true,
                   bool varying=false,int sample=-6,double path_hz=0.) {
        const auto now=start+seconds(12*++segment);
        const double offset=(1000.-(rf-1000.)*shift*1e-6+path_hz)/(1.+sample*1e-6)-1000.;
        legacy::TimeProgress s;
        s.live=true;s.seconds=12;
        s.coarse_hz=static_cast<std::int16_t>(std::lround(offset));
        s.carrier={int(std::lround((offset-s.coarse_hz)*1e6)),0,11};
        s.line_seconds=11;s.line_error_millihz=150;
        s.line_millihz=static_cast<std::int16_t>(std::lround((offset-s.coarse_hz)*1000));
        s.spacing_variable=varying;s.line_variable=varying;
        if(scale) {s.tone_scale=true;s.sample_ppb=sample*1000;s.sample_uncertainty_ppb=2000;}
        c.observe({"Time","",rf-1000,"USB",1000,{},"",T::wwv_usb},s,1307,segment,now,input,&gui::ats_mini);
        if(cue)require(c.identify(rf,segment,-27147,now,input),"ATS seconds cue was rejected");
    };
    auto permits=[&](unsigned dial,seconds elapsed,std::string_view source) {
        gui::OscillatorAccess a(gui::ats_mini);
        c.allow(a,source,start+elapsed,dial);
        require(a.baseband_ppm==50.,"ATS RF calibration upgraded the independent capture clock");
        return a.permits(false,"ic-7100");
    };
    for(double shift:{-20.,20.}) {
        restart();
        visit(5000000,shift);
        require(c.has_scale_since(0)&&!c.agreed_since(0)&&!c.ats_rf(),
                "ATS audio alone satisfied frequency calibration");
        visit(10000000,shift);
        require(c.ats_rf()&&!c.ats_checked()&&!c.agreed_since(0),
                "Two ATS dials qualified a narrower oscillator declaration on the first visit");
        visit(15000000,shift);
        c.finish_scan();
        require(c.agreed_since(0)&&c.can_apply()&&!c.active()&&!permits(14074000,seconds(37),input),
                "Three matching ATS bands did not produce a review-only proposal");
        require(c.apply()&&std::abs(c.shift_ppm()-shift)<.01&&std::abs(c.sample_ppm()+6.)<.01,
                "ATS coarse offset, RF sign or independent clock scale lost on Apply");
        legacy::Settings settings;
        c.configure(settings,"14074000","USB",input);
        require(std::abs(settings.rx_shift_hz-shift*14.074)<.15&&std::abs(settings.rx_sample_ppm+6.)<.01,
                "ATS receiver did not use both applied corrections");
        c.configure(settings,"14074000","LSB",input);
        require(settings.rx_shift_hz==0&&std::abs(settings.rx_sample_ppm+6.)<.01,
                "ATS USB calibration crossed modes or dropped the device's sample correction");
        c.configure(settings,"28074000","USB",input);
        require(settings.rx_shift_hz==0,"ATS extrapolated past the confirmed USB bracket");
        require(permits(14074000,seconds(37),input)&&!permits(0,seconds(37),input)&&
                !permits(4998999,seconds(37),input)&&!permits(15000000,seconds(37),input)&&
                !permits(14074000,seconds(37),"ats:right:line")&&
                !permits(14074000,minutes(5)+seconds(12),input),
                "ATS temporary class escaped its RF span, input or oldest observation lifetime");
        require(c.expire_scan(start+minutes(6))&&!c.agreed_since(0)&&!c.can_apply()&&c.active(),
                "Expired ATS evidence remained eligible or erased the stored correction");
        c.reset();
        require(!c.active()&&!permits(14074000,seconds(38),input),"Reset retained ATS calibration");
    }
    restart();
    visit(5000000,12.);visit(5000000,12.,true,true,false,-6,.001);
    visit(10000000,12.);visit(10000000,12.,true,true,false,-6,.001);
    require(!c.ats_checked(),"Restarting capture on a single dial manufactured independent retunes");
    visit(5000000,12.);visit(10000000,12.);
    require(c.agreed_since(0),"Two identified, independently revisited ATS dials did not qualify");

    restart();
    // The two HF offsets in the operator report cannot identify a
    // sample-clock error. Only the later visits below add synthetic WWV
    // timing and direct scale evidence. Don't use a 60 kHz LF anchor.
    auto weak_pair=[&](bool marked) {
        visit(2500000,0.,marked,marked,false,0,.2591);
        visit(5000000,0.,marked,marked,false,0,1.0543);
    };
    legacy::TimeProgress low{};
    low.live=true;low.seconds=17;low.carrier={14600,0,17};
    require(!c.observe({"Time","",59000,"USB",1000,{},"",T::lf60},low,1307,1,start,input,&gui::ats_mini),
            "ATS used an unavailable LF anchor");
    weak_pair(false);
    require(!c.ats_rf()&&!c.can_apply(),"Two unverified beats authorized a step");
    weak_pair(true);
    require(c.ats_rf()&&!c.ats_checked(),"A prior unmarked visit counted toward an RF declaration");
    weak_pair(true);
    require(c.agreed_since(0)&&c.apply()&&c.shift_ppm()==0&&permits(3500000,seconds(74),input),
            "A confirmed small residual did not qualify the measured interval without moving RF");
    visit(10000000,-7.);
    require(!permits(3500000,seconds(88),input),"Conflicting WWV evidence left the old declaration enabled");

    restart();
    for(unsigned rf:{5000000u,10000000u,15000000u})visit(rf,8.,false,false);
    require(!c.ats_rf()&&!c.can_apply(),"Unidentified ATS carriers supplied clock evidence");
    for(unsigned rf:{5000000u,10000000u,15000000u})visit(rf,8.,false);
    require(c.ats_checked()&&!c.agreed_since(0),"Missing WWV spacing was mistaken for a measured limit");
    visit(5000000,8.,false,true,true);
    require(!c.agreed_since(0),"One variable band established an ATS audio floor");
    visit(10000000,8.,false,true,true);
    require(c.agreed_since(0)&&c.apply()&&!c.sample_measured(),
            "Measured ATS path variability failed to retain the free-running baseband");

    restart();
    for(unsigned rf:{5000000u,10000000u,15000000u})visit(rf,12.);
    visit(20000000,-7.);
    require(!c.agreed_since(0)&&!c.ats_checked(),"A contradictory ATS band qualified IC-7100 class");
    visit(25000000,-7.);visit(2500000,-7.);
    require(!c.ats_rf(),"Tied ATS RF clusters produced a correction");

    restart();
    for(unsigned rf:{5000000u,10000000u,15000000u})visit(rf,0.,true,true,false,0);
    require(c.agreed_since(0)&&c.apply()&&c.shift_ppm()==0.&&c.sample_ppm()==0.&&
            permits(14074000,seconds(37),input),"A checked zero shift was confused with missing evidence");
    visit(20000000,0.,true,true,false,0);
    require(!permits(18000000,seconds(49),input)&&c.can_apply()&&c.apply()&&
            permits(18000000,seconds(49),input)&&!c.can_apply(),
            "Extending a zero-correction RF bracket bypassed review or could not be applied");

    gui::legacy_ui::AtsGuide guide;
    legacy::TimeProgress s{};
    s.seconds=2;s.live=true;s.activity=false;
    guide.confirm();guide.dwell.observe(s);
    require(guide.next_due(s,true,false),"Quiet ATS outlet did not advance quickly");
    guide.next();guide.round=1;guide.confirm();
    s.seconds=16;s.carrier.seconds=8;guide.dwell.observe(s);
    require(!guide.next_due(s,true,false),"ATS retry abandoned a carrier before slow WWV timing");
    s.seconds=65;
    require(guide.next_due(s,true,false),"ATS retry waited indefinitely on an unidentified carrier");
    guide.confirm();guide.dwell.observe_phase();s.seconds=19;
    require(!guide.next_due(s,true,true),"ATS skipped the useful spacing observation");
    s.seconds=50;
    require(guide.next_due(s,true,true),"ATS stayed on one audio reference past the revisit limit");
}
