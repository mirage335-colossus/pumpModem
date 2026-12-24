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
