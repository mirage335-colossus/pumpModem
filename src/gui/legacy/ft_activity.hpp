#pragma once

#include "datapump/legacy/time_spectrum.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <numbers>
#include <span>

namespace datapump::gui::legacy_ui {

// A scheduling hint from a short, fresh audio tail. This recognizes persistent
// narrowband energy in the usual FT audio window; it never declares a decode.
// Four 128 ms Hann windows allow a missed window. A transient lasting
// up to 128 ms can straddle two windows without earning a revisit.
inline bool ft_activity(std::span<const float> pcm) noexcept {
    constexpr unsigned rate=8000,frame=1024,windows=4;
    constexpr double low_hz=300.,high_hz=2900.;
    if(pcm.size()<std::size_t(frame)*windows)return false;
    pcm=pcm.last(frame*windows);
    std::array<double,frame/2> powers{};
    constexpr unsigned first=static_cast<unsigned>(low_hz*frame/rate)+1;
    constexpr unsigned last=static_cast<unsigned>(high_hz*frame/rate);
    std::array<unsigned,frame/2> persistent{};
    std::array<unsigned,frame/2> highest{},lowest{};
    lowest.fill(frame);
    for(unsigned part=0;part<windows;++part) {
        std::array<std::complex<double>,frame> spectrum{};
        double mean=0;
        for(unsigned i=0;i<frame;++i) {
            const auto x=pcm[part*frame+i];
            if(!std::isfinite(x))return false;
            mean+=x;
        }
        mean/=frame;
        for(unsigned i=0;i<frame;++i) {
            const double x=pcm[part*frame+i]-mean;
            const double window=.5-.5*std::cos(2*std::numbers::pi*i/(frame-1));
            spectrum[i]=x*window;
        }
        legacy::detail::time_spectrum(spectrum);
        for(unsigned bin=first-1;bin<=last+1;++bin)powers[bin]=std::norm(spectrum[bin]);
        // The radio filter can color the noise substantially. Estimate
        // its floor locally, keeping the reference inside the passband.
        for(unsigned lo=first;lo<=last;lo+=32) {
            std::array<double,65> ordered;
            std::copy_n(powers.begin()+std::clamp(lo-16,first,last-64),65,ordered.begin());
            std::nth_element(ordered.begin(),ordered.begin()+32,ordered.end());
            const double floor=std::max(ordered[32],1e-18);
            for(unsigned bin=lo;bin<=last&&bin<lo+32;++bin) {
                if(powers[bin]<powers[bin-1]||powers[bin]<=powers[bin+1])continue;
                const double sum=powers[bin-1]+powers[bin]+powers[bin+1];
                if(sum<30*floor)continue;
                // Ten bins span 78 Hz, allowing the FT4 tones to move.
                for(unsigned k=bin-5;k<=bin+5;++k) {
                    persistent[k]|=1u<<part;
                    lowest[k]=std::min(lowest[k],bin);
                    highest[k]=std::max(highest[k],bin);
                }
            }
        }
    }
    // Avoid revisiting a steady birdie on every sweep. Repeated FT
    // symbols that miss this screen still get normal full-slot visits.
    for(unsigned k=first;k<=last;++k)
        if(std::popcount(persistent[k])>=3&&highest[k]>=lowest[k]+2)return true;
    return false;
}

} // namespace datapump::gui::legacy_ui
