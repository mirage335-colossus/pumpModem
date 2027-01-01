#pragma once

#include "datapump/tunnel/symbols.hpp"
#include <cmath>
#include <complex>
#include <numbers>

namespace datapump::tunnel::detail {
// Sample the current RF phasor before integrating this audio sample. Keep
// the phase continuous across Bell bits, stuffed bits and lane boundaries.
inline std::complex<float> fm_sample(double& phase,float sample,double deviation,
                                     double offset=0.,double drift=0.) {
    constexpr double tau=2*std::numbers::pi;
    const auto value=std::polar(1.f,static_cast<float>(phase));
    const double inst=deviation*sample/.7+offset+drift;
    phase=std::remainder(phase+tau*inst/sample_rate,tau);
    return value;
}
} // namespace datapump::tunnel::detail
