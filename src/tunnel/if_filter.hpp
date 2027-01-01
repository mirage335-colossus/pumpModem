#pragma once
#include "datapump/tunnel/symbols.hpp"
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace datapump::tunnel::rf_filter {
using Complex=std::complex<float>;
inline double sinc(double x) {
    return std::abs(x)<1e-12?1:std::sin(std::numbers::pi*x)/(std::numbers::pi*x);
}
inline std::vector<Complex> lowpass_taps(std::size_t count,double cutoff_hz) {
    std::vector<Complex> result(count);
    const auto half=static_cast<double>(count-1)/2;
    double total=0;
    for(std::size_t i=0;i<count;++i) {
        const auto lag=static_cast<double>(i)-half;
        const auto window=.42-.5*std::cos(2*std::numbers::pi*i/(count-1))+
                          .08*std::cos(4*std::numbers::pi*i/(count-1));
        const auto value=2*cutoff_hz/sample_rate*sinc(2*cutoff_hz*lag/sample_rate)*window;
        result[i]=static_cast<float>(value);total+=value;
    }
    for(auto& tap:result)tap/=static_cast<float>(total);
    return result;
}
inline std::vector<Complex> if12_taps() {return lowpass_taps(255,6000);}
} // namespace datapump::tunnel::rf_filter
