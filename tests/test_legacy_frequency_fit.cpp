#include "datapump/legacy/frequency_fit.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

using datapump::legacy::detail::Beat;
using datapump::legacy::detail::fit_frequencies;
namespace {
void require(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
Beat beat(double dial,double sample,double shift,double nominal=1000.) {
    return {dial,nominal,(nominal-dial*shift*1e-6)/(1.+sample*1e-6)};
}
void pair_checks() {
    for(auto sample:{-181.,0.,134.})for(auto shift:{-.47,0.,.61}) {
        const auto fit=fit_frequencies(std::array{beat(2499000,sample,shift),beat(9999000,sample,shift)});
        require(fit&&std::abs(fit->sample_ppm-sample)<1e-6&&std::abs(fit->shift_ppm-shift)<1e-8&&
                fit->rms_hz<1e-9,"HF oscillator separation or sign");
    }
    const auto low=fit_frequencies(std::array{beat(39000,90.,-13.),beat(59000,90.,-13.)});
    require(low&&std::abs(low->sample_ppm-90.)<1e-6&&std::abs(low->shift_ppm+13.)<1e-6,
            "LF oscillator separation");
    const auto mixed=fit_frequencies(std::array{beat(39000,-150.,.2,1100.),beat(14999000,-150.,.2,800.)});
    require(mixed&&std::abs(mixed->sample_ppm+150.)<1e-6&&std::abs(mixed->shift_ppm-.2)<1e-8,
            "Unequal USB beat frequencies");
}
void many_checks() {
    std::array<Beat,16> series{};
    for(unsigned i=0;i<series.size();++i) {
        series[i]=beat(2499000+2500000*(i%4),-6.1,.32);
        series[i].observed_hz+=i%3?.003:-.005;
    }
    const auto a=fit_frequencies(series);
    std::reverse(series.begin(),series.end());
    const auto b=fit_frequencies(series);
    require(a&&b&&std::abs(a->sample_ppm+6.1)<3.&&std::abs(a->shift_ppm-.32)<.001&&
            a->rms_hz>.002&&a->rms_hz<.005&&std::abs(a->sample_ppm-b->sample_ppm)<1e-6&&
            std::abs(a->shift_ppm-b->shift_ppm)<1e-6,"Noisy many-frequency fit or order dependence");
    series[2].observed_hz+=.16;
    require(!fit_frequencies(series),"One inconsistent selection was silently ignored");
    // Symmetric residuals at each dial leave the fitted line unchanged.
    for(unsigned i=0;i<series.size();++i) {
        series[i]=beat(2499000+2500000*(i%4),-6.1,.32);
        series[i].observed_hz+=i%8<4?.06:-.06;
    }
    require(!fit_frequencies(series),"Excess RMS scatter accepted");
}
void rejection_checks() {
    constexpr auto inf=std::numeric_limits<double>::infinity(),nan=std::numeric_limits<double>::quiet_NaN();
    const auto base=beat(4999000,0.,0.);
    require(!fit_frequencies({})&&!fit_frequencies(std::array{base}),"Insufficient measurements");
    std::array<Beat,17> oversized{};
    oversized.fill(base);oversized.back()=beat(9999000,0.,0.);
    require(!fit_frequencies(oversized),"Oversized input");
    for(auto other:{base,beat(4995000,0.,0.),beat(9998000,0.,0.,2000.),
                    Beat{inf,1000.,1000.},Beat{10000000.,nan,1000.},Beat{10000000.,1000.,nan},
                    Beat{9000.,1000.,1000.},Beat{1e12,1000.,1000.},Beat{10000000.,0.,0.},
                    Beat{9999000.,1000.,1026.}}) {
        require(!fit_frequencies(std::array{base,other}),"Invalid or ill-conditioned pair");
    }
    for(double sign:{-1.,1.}) {
        require(!fit_frequencies(std::array{beat(39000,0.,21.*sign),beat(59000,0.,21.*sign)}),
                "RF error limit");
        require(!fit_frequencies(std::array{beat(39000,201.*sign,0.),beat(59000,201.*sign,0.)}),
                "ADC error limit");
    }
}
}
int main() {
    try {pair_checks();many_checks();rejection_checks();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
