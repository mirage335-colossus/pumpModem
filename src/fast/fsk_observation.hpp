#pragma once

#include "datapump/fast/modem.hpp"

#include <algorithm>
#include <numeric>
#include <span>

namespace datapump::fast::fsk {

// The constellation coordinates are measurements before decisions or masks.
// Binary x is the signed power balance and y is power outside one tone.
// Four-tone positions follow ascending frequencies around a square.
inline void observe_tone_scatter(const SymbolObserver& observer,std::span<const double> tones,double power) {
    if(!observer||!(power>0.))return;
    const auto sum=std::accumulate(tones.begin(),tones.end(),0.);
    if(tones.size()==2) {
        const auto balance=sum>0.?(tones[1]-tones[0])/sum:0.;
        const auto residual=std::clamp(1.-std::max(tones[0],tones[1])/power,0.,1.);
        try {observer({static_cast<float>(balance),static_cast<float>(residual)});} catch(...) {}
        return;
    }
    if(tones.size()==4) {
        const auto scale=std::max(sum,power);
        const auto across=(tones[1]+tones[2]-tones[0]-tones[3])/scale;
        const auto up=(tones[2]+tones[3]-tones[0]-tones[1])/scale;
        try {observer({static_cast<float>(across),static_cast<float>(up)});} catch(...) {}
    }
}

}
