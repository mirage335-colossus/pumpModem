// Theoretical downlink consistency check. See ../spot-power-check.md.
// Each additional report must be a distinct carrier simultaneous at one RX.
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <string_view>

int main(int argc, char** argv) {
    if(argc<11) {
        std::cerr<<"usage: spot-power-check MHz km total_W sat_dBi rx_dBi K loss_dB Hz pad_dB snr_dB [snr_dB ...]\n"
                   "Use ? for missing bounds. Group only distinct simultaneous carriers.\n";
        return 2;
    }
    double x[9]{};
    double sum=0;
    bool unknown=false;
    for(int i=1;i<argc;++i) {
        std::string_view s=argv[i];
        if(s=="?") {unknown=true;continue;}
        if(s.starts_with('+')&&!s.starts_with("+-"))s.remove_prefix(1);
        double value=0;
        const auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),value);
        const bool positive=i==1||i==2||i==3||i==6||i==8;
        const bool nonnegative=i==7||i==9;
        if(ec!=std::errc{}||end!=s.data()+s.size()||!std::isfinite(value)||
           (positive&&value<=0)||(nonnegative&&value<0)) {
            std::cerr<<"Invalid numerical argument "<<i<<"\n";
            return 2;
        }
        if(i<=9)x[i-1]=value;
        else sum+=std::pow(10.,value/10.);
    }
    if(unknown) {
        std::cout<<"unknown | missing bounds or report\n";
        return 0;
    }
    const auto [mhz,km,watts,sat,rx,temp,loss,width,pad]=x;
    constexpr double k=1.380649e-23;
    const auto fspl=20*std::log10(4*std::numbers::pi*mhz*km/0.299792458);
    const auto noise=10*std::log10(k*temp*width);
    const auto limit=10*std::log10(watts)+sat+rx-fspl-loss-noise;
    const auto required=10*std::log10(sum)+noise+fspl+loss-sat-rx-pad;
    const auto minimum_w=std::pow(10.,required/10.);
    const auto excess=required-10*std::log10(watts);
    if(!std::isfinite(limit)||!std::isfinite(excess)||!std::isfinite(minimum_w)||minimum_w<=0) {
        std::cerr<<"Inputs exceed numerical range\n";
        return 2;
    }
    std::cout<<(excess>1e-9?"review":"within")<<" | n="<<argc-10
             <<" | unpadded total SNR ceiling "<<std::fixed<<std::setprecision(2)<<limit<<" dB"
             <<" | required at least "<<std::scientific<<std::setprecision(4)<<minimum_w<<" W"
             <<" | excess "<<std::fixed<<std::setprecision(2)<<excess<<" dB\n";
}
