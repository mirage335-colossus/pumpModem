#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/uplink.hpp"
#include "../src/gui/satellite_power.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>

using namespace datapump::satellite;
namespace {
void check(bool ok,const char* why) {
    if(!ok)throw std::runtime_error(why);
}
void radio_coverage() {
    for(double hz:{1.,29999.,199999999.,200000000.,399999999.,470000001.,739600000.,9999999999.})
        check(civ_dial_hz(hz),"representable dial was rejected");
    for(double hz:{-1.,0.,.49,9999999999.5,1e10,1e300,std::numeric_limits<double>::quiet_NaN(),
                   std::numeric_limits<double>::infinity()})
        check(!civ_dial_hz(hz)&&!ic7100_power_percent(hz,4),"invalid dial");
    struct Band {double low,high,watts;};
    constexpr std::array bands{
        Band{1800000,1999999,100},Band{3500000,3999999,100},
        Band{5255000,5405000,100},Band{7000000,7300000,100},
        Band{10100000,10150000,100},Band{14000000,14350000,100},
        Band{18068000,18168000,100},Band{21000000,21450000,100},
        Band{24890000,24990000,100},Band{28000000,29700000,100},
        Band{50000000,54000000,100},Band{144000000,148000000,50},
        Band{430000000,450000000,35}};
    for(const auto& band:bands) {
        check(amateur_rf_hz(band.low)&&amateur_rf_hz(band.high)&&
              !amateur_rf_hz(band.low-1)&&!amateur_rf_hz(band.high+1),"nominal amateur filter");
        for(double hz:{band.low-1,band.low,band.high,band.high+1})
            check(ic7100_power_scale_watts(hz)==band.watts,"power scale changed at an amateur edge");
    }
    for(double hz:{30e6,100e6,200e6,400e6,420e6,425e6,739.6e6,2400.1e6})
        check(!amateur_rf_hz(hz)&&ic7100_power_percent(hz,4)>0,"extended TX lost power control");
}
void power() {
    // Retain the old reference-plane diagnostic independently of the new
    // elevation schedule. It is useful for comparing measured demand without
    // making it an Auto power limiter.
    constexpr double nan=std::numeric_limits<double>::quiet_NaN();
    constexpr double inf=std::numeric_limits<double>::infinity();
    const auto& vhf=catalog()[0];
    Position p{0,0,600,0,30,1000,0};
    const double target=std::pow(10.,target_eirp_dbw(vhf,p.range_km)/10.);
    check(std::abs(nominal_demand_fraction(vhf,p.range_km,0,target)-.20)<1e-12&&
          std::abs(nominal_demand_fraction(vhf,p.range_km,10,target/10)-.20)<1e-12&&
          nominal_demand_fraction(vhf,p.range_km,0,37.5)<.20&&
          nominal_demand_fraction(vhf,p.range_km,0,38)>.20,"mean demand reference plane diagnostic");

    using namespace datapump::gui::ui;
    const std::array<std::string_view,29> labels{
        "Auto","Auto 400%","Auto 200%","Auto 150%","Auto 125%","Auto 75%","Auto 50%",
        "1.5kW","150W","50W","40W","35W","30W","25W","20W","15W","10W","4W",
        "1W","500mW","350mW","100mW","50mW","10mW","4mW","2mW","1mW","30uW","1uW"};
    const auto options=satellite_power_options(false);
    check(options.size()==labels.size(),"satellite power option count");
    for(std::size_t i=0;i<labels.size();++i)
        check(options[i].label==labels[i]&&options[i].enabled,"satellite power option order/label");
    const auto geo_options=satellite_power_options(true);
    check(geo_options.size()==options.size()-7,"GEO power options exclude Auto variants");
    for(std::size_t i=0;i<geo_options.size();++i)
        check(geo_options[i].id==options[i+7].id&&geo_options[i].label==options[i+7].label,
              "GEO power option order");
    const auto auto_power=satellite_power_selection(satellite_auto_power_id);
    check(auto_power&&auto_power->automatic(),"Auto selection ID");
    const std::array<std::pair<std::string_view,double>,6> auto_ids{{
        {"auto400",4.},{"auto200",2.},{"auto150",1.5},{"auto125",1.25},{"auto75",.75},{"auto50",.5}}};
    for(const auto& [id,scale]:auto_ids) {
        const auto selection=satellite_power_selection(id);
        check(selection&&selection->automatic()&&std::abs(selection->scale-scale)<1e-12,
              "scaled Auto selection");
    }
    const std::array<double,22> explicit_watts{1500,150,50,40,35,30,25,20,15,10,4,1,
        .5,.35,.1,.05,.01,.004,.002,.001,.00003,.000001};
    for(std::size_t i=0;i<explicit_watts.size();++i) {
        const auto selection=satellite_power_selection(options[i+7].id);
        check(selection&&!selection->automatic()&&selection->watts==explicit_watts[i],
              "explicit satellite power selection");
    }
    for(std::string_view id:{"", "not-a-power", "auto0", "auto401"})
        check(!satellite_power_selection(id),"invalid satellite power selection");

    const auto get=[](double hz,double el,PowerRamp ramp=PowerRamp::matrix,double scale=1.) {
        return power_watts(TxPower{0,scale},hz,el,ramp);
    };
    const std::array<double,9> matrix_uhf{35,35,25,20,20,25,25,35,35};
    const std::array<double,9> matrix_vhf{50,50,35,30,30,35,35,50,50};
    const std::array<double,9> elevations{-5,5,10,15,30,35,60,65,90};
    for(std::size_t i=0;i<elevations.size();++i) {
        check(std::abs(get(435e6,elevations[i])-matrix_uhf[i])<1e-9&&
              std::abs(get(145e6,elevations[i])-matrix_vhf[i])<1e-9,
              "Matrix UHF/VHF schedule endpoint");
    }
    const std::array<double,8> matrix_transition_edges{5,10,10,15,30,35,60,65};
    for(const double edge:matrix_transition_edges) {
        const double before=get(435e6,std::nextafter(edge,-INFINITY));
        const double at=get(435e6,edge);
        const double after=get(435e6,std::nextafter(edge,INFINITY));
        check(std::abs(before-at)<1e-8&&std::abs(after-at)<1e-8,
              "Matrix ramp discontinuity at transition edge");
    }
    const std::array<std::pair<double,double>,9> legacy_expected{{
        {-5,35},{10,35},{15,25},{20,20},{25,20},{30,25},{55,25},{60,35},{90,35}}};
    for(const auto& [el,watts]:legacy_expected)
        check(std::abs(get(435e6,el,PowerRamp::legacy)-watts)<1e-9,
              "Legacy UHF schedule endpoint");
    const std::array<double,8> legacy_transition_edges{10,15,15,20,25,30,55,60};
    for(const double edge:legacy_transition_edges) {
        const double before=get(145e6,std::nextafter(edge,-INFINITY),PowerRamp::legacy);
        const double at=get(145e6,edge,PowerRamp::legacy);
        const double after=get(145e6,std::nextafter(edge,INFINITY),PowerRamp::legacy);
        check(std::abs(before-at)<1e-8&&std::abs(after-at)<1e-8,
              "Legacy ramp discontinuity at transition edge");
    }
    for(double scale:{.5,.75,1.25,1.5,2.,4.})
        check(std::abs(get(435e6,12,PowerRamp::matrix,scale)-23.0*scale)<1e-9,
              "Auto multiplier did not scale the PEP schedule");
    for(double hz:{145e6,435e6})
        check(power_watts(TxPower{12.5,1},hz,-100,PowerRamp::matrix)==12.5&&
              power_watts(TxPower{12.5,1},hz,100,PowerRamp::legacy)==12.5,
              "explicit power depends on elevation");
    for(double el:{-100.,-5.,0.,45.,90.,100.})
        check(power_watts(TxPower{},145e6,el,PowerRamp::flat50)==50,
              "flat FM/tunnel Auto power");
    for(double el:{-5.,90.})
        check(get(435e6,el)==35,"linear schedule includes its supported endpoints");
    for(double el:{std::nextafter(-5.,-INFINITY),std::nextafter(90.,INFINITY)})
        check(get(435e6,el)==0,"linear Auto power outside supported elevations");
    for(double hz:{0.,-1.,nan,inf})
        check(get(hz,30)==0&&power_watts(TxPower{10,1},hz,30,PowerRamp::matrix)==0,
              "invalid uplink frequency");
    for(double el:{nan,inf})
        check(get(145e6,el)==0,"invalid elevation");
    for(double scale:{0.,-1.,nan,inf})
        check(get(435e6,30,PowerRamp::matrix,scale)==0,"invalid Auto multiplier");
    check(power_watts(TxPower{},435e6,30,PowerRamp::matrix)==20&&
          power_watts(TxPower{},145e6,30,PowerRamp::matrix)==30,
          "UHF/VHF middle elevation limits");

    // IC-7100 USB drive follows the requested output with the radio's
    // frequency-group full-scale ceiling and one-percent hardware steps.
    check(ic7100_planned_watts(435e6,20,{})==20.30&&
          ic7100_planned_watts(435e6,25,{})==25.20&&
          ic7100_planned_watts(435e6,20,{20})==19.95&&
          ic7100_planned_watts(435e6,25,{25})==24.85,
          "Auto undercut its elevation target or fixed PEP exceeded its ceiling");
    for(const auto& option:datapump::gui::ui::satellite_power_menu) {
        if(!option.power.automatic())continue;
        for(double hz:{28.e6,145.e6,435.e6})for(auto ramp:{PowerRamp::matrix,PowerRamp::legacy,PowerRamp::flat50})
            for(int tenths=-50;tenths<=900;++tenths) {
                const double rated=ic7100_power_scale_watts(hz);
                const double wanted=power_watts(option.power,hz,tenths/10.,ramp);
                const double planned=ic7100_planned_watts(hz,wanted,option.power);
                check(planned>=std::min(rated,wanted)&&planned<=rated&&planned<wanted+rated/100.+1e-12&&
                      ic7100_drive_watts(hz,planned)==planned,
                      "Auto RF POWER undercut, overshoot, band cap or repeat conversion");
            }
    }
    check(!ic7100_planned_watts(0.,20,{})&&!ic7100_planned_watts(435e6,nan,{})&&
          !ic7100_planned_watts(435e6,20,{0,0}),"invalid Auto drive accepted");
    check(ic7100_drive_watts(435e6,20)==19.95&&ic7100_drive_watts(145e6,30)==30&&
          ic7100_drive_watts(435e6,35)==35&&ic7100_drive_watts(145e6,50)==50,
          "IC-7100 PEP cap or step quantization");
    check(ic7100_drive_watts(435e6,1500)==35&&ic7100_drive_watts(145e6,1500)==50&&
          ic7100_drive_watts(435e6,.002)==.002,"IC-7100 cap / subminimum declared setting");
    for(double hz:{0.,-1.,nan,inf})
        check(ic7100_drive_watts(hz,20)==0,"invalid IC-7100 dial");
    for(double watts:{-1.,0.,nan,inf})
        check(ic7100_drive_watts(435e6,watts)==0,"invalid IC-7100 requested power");
}
void doppler() {
    const auto& mode=catalog().front();
    const auto el=builtin_elements().at(mode.norad);
    Orbit orbit(el.line1,el.line2);
    const double t=orbit.epoch_utc()+86400;
    const auto sub=orbit.at(t,{});
    Site site{sub->latitude_deg,sub->longitude_deg};
    const auto sample=orbit_error(orbit,site,t,mode.downlink_hz);
    const auto half=orbit_error(orbit,site,t,mode.downlink_hz/2);
    check(sample&&!sample->from_fit&&sample->hz>1&&half&&half->hz*2==sample->hz,"orbit scenario scale");
    const Adjustment phase{1.,0.,t};
    const auto fit=orbit_error(orbit,site,t,mode.downlink_hz,phase);
    const auto raw=orbit.at(t,site),shifted=adjusted_position(orbit,t,site,phase);
    check(fit&&fit->from_fit&&std::abs(fit->hz-mode.downlink_hz/299792.458*
          std::abs(raw->range_rate_km_s-shifted->range_rate_km_s))<1e-8,"wrong pre-correction shift");
    const auto expired=orbit_error(orbit,site,t,mode.downlink_hz,{1.,0.,t-Adjustment::lifetime});
    check(expired&&!expired->from_fit&&sample->hz==expired->hz,"expired fit changed scenario");
    check(!orbit_error(orbit,site,t,0)&&!orbit_error(orbit,site,NAN,1),"invalid comparison");
}
}
int main() try {
    radio_coverage();power();doppler();
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';return 1;
}
