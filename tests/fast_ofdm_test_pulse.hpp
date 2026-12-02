#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <span>

namespace fast_test {

inline constexpr std::ptrdiff_t ofdm_reference_radius=96;

// Independent scalar reference for the fixed emitted OFDM pulse. The raw
// source is synthesized from the test's expected labels and inactive zeros.
inline auto ofdm_reference_pulse(double sample_rate,double low,double high) {
    constexpr auto radius=ofdm_reference_radius;
    constexpr auto pi=std::numbers::pi;
    const auto lower=(low-100.)/sample_rate,upper=(high+100.)/sample_rate;
    std::array<double,2*radius+1> coefficients{};
    const auto sinc=[](double x){return x==0.?1.:std::sin(pi*x)/(pi*x);};
    for(std::size_t k=0;k<coefficients.size();++k) {
        const auto distance=static_cast<double>(k)-radius;
        const auto angle=2*pi*k/(coefficients.size()-1);
        coefficients[k]=(.42-.5*std::cos(angle)+.08*std::cos(2*angle))*
            (2*upper*sinc(2*upper*distance)-2*lower*sinc(2*lower*distance));
    }
    return coefficients;
}

template<class Sample>
std::complex<double> ofdm_reference_sample(std::span<const Sample> raw,std::ptrdiff_t at,
                                           std::span<const double> pulse) {
    const auto radius=static_cast<std::ptrdiff_t>(pulse.size()/2);
    const auto first=std::max<std::ptrdiff_t>(0,at-radius);
    const auto past=std::min<std::ptrdiff_t>(raw.size(),at+radius+1);
    std::complex<double> value{};
    for(auto i=first;i<past;++i)value+=static_cast<std::complex<double>>(raw[i])*pulse[i-at+radius];
    return value;
}

}
