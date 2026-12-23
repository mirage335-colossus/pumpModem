#pragma once

#include "datapump/matrix/session.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::matrix::detail {

// Integrate a local oscillator translation once along the actual playback
// timeline. Prefix integrals let split buffers, quiet slots and fresh UTC
// preparation attempts use exactly the same phase at a given timestamp.
class PlaybackTuning {
    const TransmitWindow& window_;
    double step_;
    std::vector<double> cycles_;
public:
    explicit PlaybackTuning(const TransmitWindow& window):window_(window) {
        const auto& hz=window.audio_offsets_hz;
        if(window.earliest<UtcTime{}||window.latest_end<=window.earliest||
           hz.size()<2||hz.size()>6001||
           !std::ranges::all_of(hz,[](double v){return std::isfinite(v)&&std::abs(v)<=1500.;}))
            throw Error("Invalid Matrix TX tuning path.");
        step_=std::chrono::duration<double>(window.latest_end-window.earliest).count()/(hz.size()-1);
        cycles_.resize(hz.size());
        for(std::size_t i=1;i<hz.size();++i)
            cycles_[i]=cycles_[i-1]+.5*(hz[i-1]+hz[i])*step_;
    }
    double phase(double seconds) const {
        const auto& hz=window_.audio_offsets_hz;
        if(!(seconds>=0&&seconds<=step_*(hz.size()-1)+1.e-8))
            throw Error("Matrix audio is beyond the TX tuning path.");
        const auto i=std::min(hz.size()-2,static_cast<std::size_t>(seconds/step_));
        const double dt=seconds-i*step_;
        return 2*std::numbers::pi*(cycles_[i]+dt*(hz[i]+.5*(hz[i+1]-hz[i])*dt/step_));
    }
};
}
