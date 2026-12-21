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
    check(ic7100_receive_hz(30000)&&ic7100_receive_hz(199999999)&&
          ic7100_receive_hz(400000000)&&ic7100_receive_hz(470000000),
          "IC-7100 RX boundary");
    for(double hz:{29999.,200000000.,399999999.,470000001.,
                   std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()})
        check(!ic7100_receive_hz(hz),"IC-7100 RX gap");
    check(ic7100_extended_tx_hz(100000)&&ic7100_extended_tx_hz(12345000)&&
          ic7100_extended_tx_hz(199999999)&&ic7100_extended_tx_hz(400e6)&&ic7100_extended_tx_hz(470e6)&&
          !ic7100_extended_tx_hz(99999)&&!ic7100_extended_tx_hz(200e6)&&!ic7100_extended_tx_hz(399999999)&&
          !ic7100_extended_tx_hz(470000001)&&!ic7100_extended_tx_hz(2400e6),"extended tuning envelope");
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
        check(ic7100_rated_watts(band.low)==band.watts&&
              ic7100_rated_watts(band.high)==band.watts,"IC-7100 TX boundary");
        check(!ic7100_rated_watts(band.low-1)&&!ic7100_rated_watts(band.high+1),
              "IC-7100 TX band edge");
    }
    for(double hz:{30e6,100e6,200e6,400e6,420e6,425e6,739.6e6,2400.1e6})
        check(!ic7100_rated_watts(hz),"IC-7100 TX gap");
}
void power() {
    const auto& vhf=catalog()[0];
    const auto& uhf=catalog()[1];
    Position p{0,0,600,0,30,1000,0};
    check(uplink_watts(vhf,p,40,0)==1.5&&uplink_watts(vhf,p,1,0)==1,"power ceiling");
    check(uplink_watts(vhf,p,40,3)==.5&&uplink_watts(vhf,p,40,-6)==4,"antenna gain");
    check(uplink_watts(uhf,p,40,0)==3.85&&uplink_watts(uhf,p,.5,0)==.35,"UHF percentage steps");
    p.range_km=600;
    check(uplink_watts(vhf,p,40,0)==.5&&uplink_watts(uhf,p,40,0)==2.8,"near pass");
    check(uplink_watts(vhf,p,.1,0)==0&&uplink_watts(vhf,p,40,10)==0,"rounded below 1% upward");
    p.range_km=1450;
    check(uplink_watts(catalog()[3],p,40,0)==3.5&&uplink_watts(catalog()[4],p,40,0)==.35,
          "AO-7 channel-specific power targets");
    p.range_km=3000;
    check(uplink_watts(vhf,p,40,10)==1,"far pass EIRP limit");
    for(const auto& mode:{vhf,uhf})for(int i=1;i<=5000;++i) {
        const double requested=i/1000.;
        const double watts=uplink_watts(mode,p,requested,0);
        const auto percent=ic7100_power_percent(mode.uplink_hz,watts);
        check(watts<=requested&&watts<=4&&percent*ic7100_rated_watts(mode.uplink_hz)/100.==watts,
              "unstable power quantization");
    }
    check(ic7100_power_percent(2400e6,4)==0&&ic7100_power_percent(145e6,NAN)==0,"unknown dial or limit");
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
