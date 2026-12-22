#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/uplink.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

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
    const auto& vhf=catalog()[0];
    const auto& uhf=catalog()[1];
    Position p{0,0,600,0,30,1000,0};
    const double target=target_drive_watts(vhf,p.range_km,0);
    check(std::abs(target-37.5237)<.0001&&uplink_watts(vhf,p,40,0)==37.5&&
          uplink_watts(vhf,p,1,0)==1,"nominal output target or station ceiling");
    check(std::abs(nominal_demand_fraction(vhf,p.range_km,0,target)-.20)<1e-12&&
          std::abs(nominal_demand_fraction(vhf,p.range_km,10,target/10)-.20)<1e-12&&
          nominal_demand_fraction(vhf,p.range_km,0,37.5)<.2&&
          nominal_demand_fraction(vhf,p.range_km,0,38)>.2,"mean demand reference plane");
    const double boosted=uplink_watts(vhf,p,5,-6);
    check(uplink_watts(vhf,p,40,3)==18.5&&boosted==50&&boosted==uplink_watts(vhf,p,40,-6)&&
          boosted<target_drive_watts(vhf,p.range_km,-6),
          "automatic antenna loss compensation or illumination limit");
    check(uplink_watts(uhf,p,40,0)==35&&uplink_watts(uhf,p,4,0)==3.85&&
          uplink_watts(uhf,p,.5,0)==.35,"UHF percentage steps");
    check(uplink_watts(vhf,p,2,13)==1.5&&uplink_watts(vhf,p,3,-6)==3&&
          uplink_watts(vhf,p,4,-6)==4&&uplink_watts(vhf,p,std::nextafter(4.,5.),-6)==boosted,
          "the controller must reduce a low ceiling and honor the exact 4 W boundary");
    p.range_km=600;
    check(uplink_watts(vhf,p,40,0)==13.5&&uplink_watts(uhf,p,40,0)==35,"near pass");
    const auto& funcube=catalog()[5];
    check(uplink_watts(funcube,p,40,0)==24.85&&
          uplink_watts(funcube,p,40,0,funcube.uplink_hz,.2,.204)==35&&
          uplink_watts(funcube,p,40,7,funcube.uplink_hz,.2,.204)==24.5,
          "AO-73 peak limit must account for the power envelope and antenna");
    p.range_km=100;
    check(uplink_watts(vhf,p,40,0)==2&&uplink_watts(uhf,p,40,0)==1.75&&
          uplink_watts(catalog()[4],p,40,0)==.35&&uplink_watts(vhf,p,40,3)==1&&
          uplink_watts(vhf,p,1,0)==0,"Auto floors, explicit maximum or gain discount");
    check(target_drive_watts(vhf,p.range_km,10)<.1&&uplink_watts(vhf,p,40,10)==0&&
          uplink_watts(vhf,p,.1,0)==.1&&uplink_watts(vhf,p,.1,10)==.1&&
          ic7100_power_percent(vhf.uplink_hz,.1)==1&&uplink_watts(vhf,p,.002,10)==.002,
          "minimum setting lost the declared drive or assumed undeclared attenuation");
    p.range_km=1450;
    check(uplink_watts(catalog()[3],p,40,0)==4.5&&uplink_watts(catalog()[4],p,40,0)==1.05&&
          uplink_watts(catalog()[3],p,40,0,vhf.uplink_hz,.2,.204)==23.5&&
          uplink_watts(catalog()[4],p,40,0,uhf.uplink_hz,.2,.204)==5.25,
          "AO-7 channel-specific power targets");
    p.range_km=3000;
    check(uplink_watts(vhf,p,40,10)==33.5&&uplink_watts(vhf,p,40,0)==50,"far pass gain or radio limit");
    check(!uplink_watts(vhf,p,40,0,145e6,.2,.1)&&!uplink_watts(vhf,p,40,0,145e6,0,.1)&&
          !uplink_watts(vhf,p,40,0,145e6,1,1.01),"invalid courtesy envelope");
    for(double dial:{28e6,144e6,170e6,430e6}) {
        const double scale=ic7100_power_scale_watts(dial);
        for(double selected:{5.,10.,40.,100.})
            check(uplink_watts(vhf,p,selected,-12,dial)==scale&&
                  ic7100_power_percent(dial,scale)==100,"auto did not reach the actual exciter scale");
        for(int n=1;n<=100;++n) {
            const double w=n*scale/100.;
            check(ic7100_power_percent(dial,w)==n&&
                  ic7100_power_percent(dial,std::nextafter(w,0.))==std::max(n-1,1),
                  "percentage boundary rounded an actual drive incorrectly");
        }
        check(ic7100_power_percent(dial,1.e250)==100,"a radio setting exceeded 100%");
    }
    for(const auto& mode:{vhf,uhf})for(int i=1;i<=4000;++i) {
        const double requested=i/1000.;
        const double watts=uplink_watts(mode,p,requested,0);
        const auto percent=ic7100_power_percent(mode.uplink_hz,watts);
        const double step=ic7100_power_scale_watts(mode.uplink_hz)/100.;
        check(watts<=requested&&watts<=4&&percent>=1&&
              (requested<step?(percent==1&&watts==requested):
                  percent*ic7100_power_scale_watts(mode.uplink_hz)/100.==watts),
              "unstable power quantization");
    }
    for(double invalid:{-1.,0.,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()})
        check(!ic7100_power_percent(145e6,invalid)&&!uplink_watts(vhf,p,invalid,0),
              "invalid power limit acquired a minimum radio setting");
    for(double dial:{12345000.,143998450.,170e6,220e6,399999980.,429998450.,470001550.,739600000.}) {
        const double step=ic7100_power_scale_watts(dial)/100.;
        for(double limit:{.002,.35,.5,1.,1.1,2.,4.,40.}) {
            const double output=uplink_watts(vhf,p,limit,0,dial);
            const auto percent=ic7100_power_percent(dial,output);
            check(output<=(limit<=4?limit:ic7100_power_scale_watts(dial))&&percent>=1&&
                  (limit<step?(output==limit&&percent==1):
                      output==percent*ic7100_power_scale_watts(dial)/100.),
                  "extended dial power ceiling or quantization");
        }
        check(uplink_watts(vhf,p,40,10,dial)<uplink_watts(vhf,p,40,0,dial),
              "extended dial bypassed satellite illumination protection");
    }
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
