#include "datapump/tunnel/tracking.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace datapump::tunnel {
namespace {
constexpr unsigned midpoint=127;
constexpr double tau=2.*std::numbers::pi;

std::array<double,255> hilbert_taps() {
    std::array<double,255> result{};
    for(std::size_t i=0;i<result.size();++i) {
        const auto lag=static_cast<int>(i)-static_cast<int>(midpoint);
        if(lag%2) {
            const double window=.54-.46*std::cos(tau*static_cast<double>(i)/(result.size()-1));
            result[i]=2./(std::numbers::pi*lag)*window;
        }
    }
    return result;
}
const auto& coefficients() {
    static const auto taps=hilbert_taps();
    return taps;
}
}

void SidebandTracker::reset() noexcept {
    delay_.fill(0);
    phase_delay_.fill(0);
    write_=0;
    phase_=0;
}

void SidebandTracker::correct(std::span<float> pcm,double start_hz,double end_hz) {
    if(!std::isfinite(start_hz)||!std::isfinite(end_hz)||
       std::abs(start_hz)>500||std::abs(end_hz)>500)
        throw std::invalid_argument("USB-D residual frequency is outside +/-500 Hz");
    if(pcm.empty())return;
    // Always keep the analytic path warm, even at zero offset. This gives
    // every block the same 127-sample group delay and avoids a discontinuity
    // when a later block needs a changing-frequency correction.
    const double count=static_cast<double>(pcm.size());
    const double change=end_hz-start_hz;
    const auto& h=coefficients();
    for(std::size_t n=0;n<pcm.size();++n) {
        delay_[write_]=pcm[n];
        double quadrature=0;
        // The Hilbert impulse response is odd-symmetric. Pairing its
        // coefficients cuts the quadrature work in half without changing
        // the fixed-delay response.
        for(unsigned k=0;k<midpoint;k+=2) {
            const auto near=(write_+taps-k)%taps;
            const auto far=(write_+taps-(taps-1-k))%taps;
            quadrature+=h[k]*(delay_[near]-delay_[far]);
        }
        const auto in_phase=delay_[(write_+taps-midpoint)%taps];
        const double instantaneous=start_hz+change*(static_cast<double>(n)+.5)/count;
        phase_=std::remainder(phase_+tau*instantaneous/sample_rate,tau);
        phase_delay_[write_]=phase_;
        const auto delayed=(write_+taps-midpoint)%taps;
        const double aligned_phase=phase_delay_[delayed];
        pcm[n]=static_cast<float>(in_phase*std::cos(aligned_phase)+quadrature*std::sin(aligned_phase));
        write_=(write_+1)%taps;
    }
}

double sideband_dial(double now_hz,double ahead_hz,double held_hz) {
    if(!std::isfinite(now_hz)||!std::isfinite(ahead_hz)||!std::isfinite(held_hz)||
       now_hz<=0||ahead_hz<=0||held_hz<0)
        throw std::invalid_argument("USB-D dial forecast is invalid");
    const double current_error=now_hz-held_hz-ssb_carrier_hz;
    if(held_hz>0&&std::abs(current_error)<=240)return held_hz;
    const double expected_slew=std::clamp(.5*(ahead_hz-now_hz),-200.,200.);
    return std::round(now_hz-ssb_carrier_hz+expected_slew);
}

} // namespace datapump::tunnel
