#include "datapump/legacy/time_geography.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using P=datapump::legacy::TimePreset;
using S=datapump::legacy::TimeSource;
using datapump::legacy::detail::time_distance_km;
namespace {
void check(bool ok,const char* msg) {if(!ok)throw std::runtime_error(msg);}
void coverage() {
    unsigned rows=0;
    for(const auto& f:datapump::legacy::frequencies())if(f.group=="Time") {
        ++rows;
        const auto rf=f.dial_hz+(f.radio_mode=="USB"?f.audio_hz:0);
        const auto d=time_distance_km(f.time_preset,S::unknown,30.5,-97.8,rf);
        check(d&&*d>=0&&*d<20016,"Time preset missing a geographic prior");
    }
    check(rows>0,"No time presets tested");
    const auto tx=time_distance_km(P::wwv_usb,S::wwv,30.5,-97.8);
    check(tx&&*tx>1250&&*tx<1400,"Cedar Park to Colorado distance");
    check(!time_distance_km(P::automatic,S::wwv,10,0)&&
          !time_distance_km(P::ambiguous_dcf,S::unknown,10,0)&&
          !time_distance_km(P::dcf,S::msf,10,0)&&
          !time_distance_km(P::lf60,S::unknown,91,0)&&
          !time_distance_km(P::wwv,S::unknown,1,-181)&&
          !time_distance_km(P::lf60,S::msf,0,std::numeric_limits<double>::quiet_NaN()),
          "Invalid position or incompatible station accepted");
    const auto east=time_distance_km(P::wwv,S::unknown,20,180);
    const auto west=time_distance_km(P::wwv,S::unknown,20,-180);
    check(east&&west&&std::abs(*east-*west)<1e-6,"Dateline discontinuity");
}
void shared_sites() {
    const auto uk=[](S s) {return time_distance_km(P::lf60,s,54.9,-3.27).value();};
    check(uk(S::unknown)<1&&uk(S::msf)<1&&uk(S::wwvb_am)>6000&&
          uk(S::wwvb_pm)==uk(S::wwvb_am)&&uk(S::jjy)>8000,
          "60 kHz assumed nearest station after an identified decode");
    check(time_distance_km(P::lf60,S::jjy,33.47,130.18).value()<1&&
          time_distance_km(P::jjy,S::jjy,33.47,130.18).value()>900,
          "JJY sites conflated");
    check(time_distance_km(P::wwv,S::wwv,22,-159.77,15000000).value()<5&&
          time_distance_km(P::wwv_usb,S::unknown,22,-159.77,20000000).value()>5000&&
          time_distance_km(P::wwv,S::wwv,22,-159.77,25000000).value()>5000,
          "Assigned WWV-only frequencies to Kauai");
    check(time_distance_km(P::rbu,S::rbu,52.43,103.68,50000).value()<1&&
          time_distance_km(P::rbu,S::rbu,52.43,103.68,66667).value()>3000,
          "RTZ and RBU sites conflated");
}
}
int main() {
    try {
        coverage();shared_sites();
        std::cout<<"Legacy time preset geography passed\n";
    }catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
