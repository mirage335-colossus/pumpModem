#include "datapump/legacy/frequency_fit.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

using datapump::legacy::detail::Beat;
using datapump::legacy::detail::AudioScale;
using datapump::legacy::detail::fit_frequencies;
namespace {
void require(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
Beat beat(double dial,double sample,double shift,double nominal=1000.) {
    return {dial,nominal,(nominal-dial*shift*1e-6)/(1.+sample*1e-6)};
}
AudioScale scale(double sample,double weight=1.) {return {sample,weight};}

// Independent closed-form weighted least-squares oracle for
// y = intercept*nominal + slope*dial. It intentionally does not call the
// production fitting helper or derive an answer from pairwise slopes.
std::pair<double,double> oracle(std::span<const Beat> beats,
                                std::span<const AudioScale> scales={}) {
    double a=0.,b=0.,c=0.,d=0.,e=0.;
    const auto add=[&](double x,double z,double y,double w) {
        a+=w*x*x;b+=w*x*z;c+=w*z*z;d+=w*x*y;e+=w*z*y;
    };
    for(const auto& q:beats)add(q.nominal_hz,q.dial_hz,q.observed_hz-q.nominal_hz,q.weight);
    for(const auto& q:scales) {
        const double expected=1000./(1.+q.sample_ppm*1e-6);
        add(1000.,0.,expected-1000.,q.weight);
    }
    const double determinant=a*c-b*b;
    require(determinant>0.,"Oracle needs independent geometry");
    const double intercept=(d*c-b*e)/determinant;
    const double slope=(a*e-b*d)/determinant;
    const double sample=-1e6*intercept/(1.+intercept);
    const double shift=-1e6*slope/(1.+intercept);
    return {sample,shift};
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
    std::array<Beat,33> oversized{};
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
void combined_evidence_checks() {
    // Scales and carrier beats constrain the same two oscillator errors.
    // Every distinct geometric pair is counted once, but pair combinations
    // are not themselves treated as independent observations.
    std::array<Beat,4> beats{
        beat(2499000,30.,.25),beat(4999000,30.,.25),
        beat(9999000,30.,.25),beat(14999000,30.,.25)};
    std::array<AudioScale,3> scales{scale(30.),scale(30.2),scale(29.9)};
    const auto fit=fit_frequencies(beats,scales);
    const auto expected=oracle(beats,scales);
    require(fit&&std::abs(fit->sample_ppm-expected.first)<1e-7&&
            std::abs(fit->shift_ppm-expected.second)<1e-9&&fit->pairs==18,
            "Joint all-evidence fit differs from independent WLS oracle");
    std::reverse(beats.begin(),beats.end());
    std::reverse(scales.begin(),scales.end());
    const auto reversed=fit_frequencies(beats,scales);
    require(reversed&&std::abs(fit->sample_ppm-reversed->sample_ppm)<1e-8&&
            std::abs(fit->shift_ppm-reversed->shift_ppm)<1e-10,
            "Joint fit depends on observation ordering");

    // Unequal quality weights must change the result according to the
    // weighted normal equations, not an unweighted mean of pair estimates.
    std::array<Beat,4> weighted{
        beat(2499000,30.,.25),beat(4999000,30.,.25),
        beat(9999000,30.,.25),beat(14999000,30.,.25)};
    weighted[0].observed_hz+=.004;weighted[1].observed_hz-=.003;
    weighted[2].observed_hz+=.002;weighted[3].observed_hz-=.004;
    weighted[0].weight=.25;weighted[1].weight=.5;
    std::array<AudioScale,2> weighted_scales{scale(29.5,.4),scale(30.4,.8)};
    const auto weighted_fit=fit_frequencies(weighted,weighted_scales);
    const auto weighted_expected=oracle(weighted,weighted_scales);
    require(weighted_fit&&std::abs(weighted_fit->sample_ppm-weighted_expected.first)<1e-7&&
            std::abs(weighted_fit->shift_ppm-weighted_expected.second)<1e-9,
            "Unequal observation weights did not match weighted WLS");

    // A WWV scale provides the baseband constraint when two carrier dials
    // are too close to estimate it robustly by themselves.
    std::array<Beat,2> close{beat(4999000,42.,-.4),beat(5001000,42.,-.4)};
    require(!fit_frequencies(close),"Close carriers unexpectedly identify both oscillators");
    std::array<AudioScale,1> one_scale{scale(42.)};
    const auto complemented=fit_frequencies(close,one_scale);
    const auto complement_expected=oracle(close,one_scale);
    require(complemented&&complemented->pairs==3&&
            std::abs(complemented->sample_ppm-complement_expected.first)<1e-7&&
            std::abs(complemented->shift_ppm-complement_expected.second)<1e-8,
            "Independent WWV scale did not resolve close carrier geometry");

    std::array<AudioScale,2> conflict{scale(-100.),scale(100.)};
    require(!fit_frequencies(beats,conflict),"Conflicting scale references were averaged away");
    std::array<AudioScale,1> invalid_scale{scale(0.,0.)};
    require(!fit_frequencies(beats,invalid_scale),"Zero-weight scale was accepted");
    invalid_scale={scale(0.,1.1)};
    require(!fit_frequencies(beats,invalid_scale),"Out-of-range scale weight was accepted");
    invalid_scale={scale(std::numeric_limits<double>::quiet_NaN())};
    require(!fit_frequencies(beats,invalid_scale),"Nonfinite scale was accepted");
    std::array<Beat,1> invalid_beat{beat(4999000,0.,0.)};
    invalid_beat[0].weight=std::numeric_limits<double>::infinity();
    require(!fit_frequencies(invalid_beat,one_scale),"Nonfinite carrier weight was accepted");
}
}
int main() {
    try {pair_checks();many_checks();rejection_checks();combined_evidence_checks();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
