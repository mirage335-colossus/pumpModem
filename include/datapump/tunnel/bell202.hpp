#pragma once

#include <cmath>
#include <numbers>
#include <span>

namespace datapump::tunnel {
// A continuous-phase tone at 48 kHz for one 1200 baud interval.
struct Bell202 {
    static constexpr float amplitude=.7f;
    double phase=0;
    void render(bool high,std::span<float,40> out) {
        constexpr double tau=2*std::numbers::pi;
        const double increment=tau*(high?2200.:1200.)/48000.;
        for(auto& sample:out) {
            sample=amplitude*static_cast<float>(std::sin(phase));
            phase+=increment;
            if(phase>=tau)phase-=tau;
        }
    }
};
}
