#pragma once
#include "datapump/legacy/modem.hpp"
#include "datapump/legacy/practice.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace morse_fixture {
struct PracticeTiming {
    unsigned wpm=0; // Auto
    double first=5,second=5; // Pauses between groups, in dots
    bool straight=false;
    double inner=1;
};
struct PracticeCall {
    std::vector<float> pcm;
    std::uint64_t begin=0,end=0;
};

// Drive the local practice controls on a sample clock. The receiver gets
// only the rendered sidetone. No device, transmitter or text encoder.
inline PracticeCall practice_sos(double hz,PracticeTiming timing) {
    using namespace datapump::legacy;
    using namespace std::chrono_literals;
    PracticeCall call;
    MorsePractice practice;
    if(timing.wpm)practice.configure(timing.wpm,hz);
    else practice.configure_auto(hz);
    const auto origin=MorsePractice::Clock::time_point{1s};
    practice.observe([&](auto block,auto,auto) {
        call.pcm.insert(call.pcm.end(),block.begin(),block.end());
    },origin);
    const double dot=1.2*sample_rate/(timing.wpm?timing.wpm:15);
    const auto at=[&](std::uint64_t n){return origin+std::chrono::nanoseconds(n*125000);};
    // Vary the duration and gap independently for hand-keyed practice.
    constexpr std::array<double,9> hand{.90,1.20,.85,2.70,3.35,2.55,1.25,.95,1.10};
    constexpr std::array<double,8> gaps{1.25,.85,0,1.15,.80,0,.95,1.30};
    call.begin=sample_rate/2;
    auto cursor=call.begin;
    for(unsigned i=0;i<9;++i) {
        const bool dash=i>=3&&i<6;
        if(timing.straight)practice.key(true,at(cursor));
        else practice.element(dash,at(cursor));
        cursor+=std::llround(dot*(timing.straight?hand[i]:dash?3.:1.));
        if(timing.straight)practice.key(false,at(cursor));
        if(i==8)break;
        const auto gap=i==2?timing.first:i==5?timing.second:timing.inner*(timing.straight?gaps[i]:1.);
        cursor+=std::llround(dot*gap);
    }
    call.end=cursor;
    practice.tick(at(cursor+sample_rate));
    practice.observe({},at(cursor+sample_rate));
    if(call.pcm.size()!=cursor+sample_rate)throw std::runtime_error("Practice sidetone lost samples");
    return call;
}
}
