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
    require(carrier(14999000,0,8000)&&carrier(19999000,.4,400)&&checked()==3&&
            c.preview().find("Suggested")!=std::string::npos,
            "Distance preference or carrier outlier rejection failed");
    require(carrier(2499000,.001,800,60)&&checked()==3,"Automatic readings could not improve");
    const auto id=rows.records.back().id;
    require(c.toggle(id)&&checked()==2&&carrier(224000)&&checked()==2,
            "New evidence overrode manual choices");
    require(!carrier(4999000,.2,1300,60)&&checked()==2,"Manual checked reading changed");
    c.clear();
    require(audio(2500000,29000,700)&&checked()==0&&audio(5000000,31000,800)&&
            audio(10000000,32000,6000)&&audio(15000000,-120000,100)&&checked()==2,
            "Independent scale agreement or proximity failed");
    require(carrier(2499000)&&carrier(9999000)&&carrier(4999000,.3)&&checked()==4&&
            c.can_apply()&&!c.active()&&c.apply(),"Agreeing audio and RF estimates were not combined");
    c.configure(settings,"10000000","USB");
    require(std::abs(settings.rx_sample_ppm-30.)<.002&&std::abs(settings.rx_shift_hz-2.5)<.00001,
            "Outlier or distant scale skewed suggested correction");
    c.clear();c.reset();
    require(audio(2500000,1000)&&audio(5000000,2000)&&audio(10000000,90000)&&
            audio(15000000,91000)&&checked()==0&&!c.can_apply(),"A tied scale cluster was suggested");
    c.clear();
    require(carrier(2499000)&&carrier(4999000)&&carrier(9999000)&&audio(5000000,-150000)&&
            checked()==0&&!c.can_apply(),"Conflicting independent evidence ignored");
    c.clear();
    require(carrier(4999000)&&carrier(4995000)&&carrier(4993000)&&checked()==0,
            "Poor carrier geometry accepted");
    c.clear();
    require(carrier(65667)&&carrier(39000)&&carrier(59000)&&checked()==3&&c.apply(),
            "RBU fractional nominal beat not preserved");
    c.configure(settings,"10000000","USB");
    require(std::abs(settings.rx_sample_ppm-30.)<.01&&std::abs(settings.rx_shift_hz-2.5)<.001,
            "RBU and LF combination introduced calibration bias");
}
