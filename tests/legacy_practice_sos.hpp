#pragma once
#include "datapump/legacy/modem.hpp"
#include "datapump/legacy/practice.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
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
// only the rendered sidetone. Gaps and holds are in milliseconds. Omit
// the holds to press the dot/dash buttons instead of the straight key.
using Holds=std::array<double,9>;
inline PracticeCall practice_taps(double hz,unsigned wpm,const std::array<double,8>& gaps,
                                  std::optional<Holds> holds={}) {
    using namespace datapump::legacy;
    using namespace std::chrono_literals;
    PracticeCall call;
    MorsePractice practice;
    if(wpm)practice.configure(wpm,hz);
    else practice.configure_auto(hz);
    const auto origin=MorsePractice::Clock::time_point{1s};
    practice.observe([&](auto block,auto,auto) {
        call.pcm.insert(call.pcm.end(),block.begin(),block.end());
    },origin);
    const double dot=1200./(wpm?wpm:15);
    const auto at=[&](std::uint64_t n){return origin+std::chrono::nanoseconds(n*125000);};
    call.begin=sample_rate/2;
    auto cursor=call.begin;
    for(unsigned i=0;i<9;++i) {
        const bool dash=i>=3&&i<6;
        if(holds)practice.key(true,at(cursor));
        else practice.element(dash,at(cursor));
        cursor+=std::llround((holds?(*holds)[i]:dot*(dash?3.:1.))*sample_rate/1000.);
        if(holds)practice.key(false,at(cursor));
        if(i==8)break;
        cursor+=std::llround(gaps[i]*sample_rate/1000.);
    }
    call.end=cursor;
    practice.tick(at(cursor+sample_rate));
    practice.observe({},at(cursor+sample_rate));
    if(call.pcm.size()!=cursor+sample_rate)throw std::runtime_error("Practice sidetone lost samples");
    return call;
}

inline PracticeCall practice_sos(double hz,PracticeTiming timing) {
    const double dot=1200./(timing.wpm?timing.wpm:15);
    std::array<double,8> gaps{1.25,.85,0,1.15,.80,0,.95,1.30};
    for(auto& gap:gaps)gap=dot*timing.inner*(timing.straight?gap:1.);
    gaps[2]=dot*timing.first;
    gaps[5]=dot*timing.second;
    if(!timing.straight)return practice_taps(hz,timing.wpm,gaps);
    Holds hand{.90,1.20,.85,2.70,3.35,2.55,1.25,.95,1.10};
    for(auto& hold:hand)hold*=dot;
    return practice_taps(hz,timing.wpm,gaps,hand);
}

// A hesitant first dash, unequal pauses, and two slightly different
// dot rhythms. These are approximate timings, not a recorded waveform.
inline PracticeCall held_dash(double hz) {
    return practice_taps(hz,0,{80,60,276,145,85,622,62,66},
                         Holds{59,65,76,380,172,199,61,62,83});
}
}
