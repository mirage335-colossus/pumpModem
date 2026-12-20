#pragma once
#include "datapump/legacy/modem.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace morse_fixture {
// Independent keying. This fixture supplies only PCM to the receiver and
// keeps marks, element gaps, character gaps and word gaps independently
// adjustable. The source alphabet is deliberately small.
struct Keying {
    double character_gap=3,word_gap=7;
    bool hand=false;
    double carrier=700;
    unsigned lead=4000;
    bool reset_phase=false;
    double inner_gap=1;
};
struct Recording {
    std::vector<float> pcm;
    std::vector<std::uint64_t> ends;
};
inline Recording key(std::string_view message,double speed,Keying options={}) {
    using datapump::legacy::sample_rate;
    constexpr double pi=std::numbers::pi;
    struct Symbol {char letter;std::string_view marks;};
    constexpr Symbol symbols[]={{'A',".-"},{'C',"-.-."},{'K',"-.-"},{'O',"---"},
        {'Q',"--.-"},{'S',"..."},{'T',"-"},{'E',"."},{'G',"--."},{'M',"--"},{'P',".--."},
        {'I',".."},{'N',"-."},{'H',"...."},{'B',"-..."},{'D',"-.."},{'1',".----"},
        {'#',"...---..."}}; // '#' represents the joined SOS prosign in fixtures.
    Recording result;
    auto& audio=result.pcm;
    audio.resize(options.lead);
    const double unit=1.2/speed;
    double phase=0;
    unsigned sequence=0;
    const auto append=[&](double seconds,bool keyed) {
        if(keyed&&options.reset_phase)phase=1.7;
        const auto count=static_cast<unsigned>(std::lround(seconds*sample_rate));
        for(unsigned i=0;i<count;++i) {
            const double envelope=keyed?std::min({1.,i/24.,(count-1-i)/24.}):0.;
            audio.push_back(static_cast<float>(.7*envelope*std::sin(phase)));
            phase+=2*pi*options.carrier/sample_rate;
            if(phase>=2*pi)phase-=2*pi;
        }
    };
    for(std::size_t i=0;i<message.size();++i) {
        if(message[i]==' ')continue;
        const auto symbol=std::find_if(std::begin(symbols),std::end(symbols),
            [&](const auto& s){return s.letter==message[i];});
        if(symbol==std::end(symbols))throw std::runtime_error("Unsupported cold-keying fixture letter");
        for(std::size_t j=0;j<symbol->marks.size();++j) {
            const double jitter=options.hand?1+.12*std::sin(1.7*++sequence):1.;
            append(unit*(symbol->marks[j]=='-'?3:1)*jitter,true);
            if(j+1<symbol->marks.size())
                append(unit*options.inner_gap*(options.hand?1+.15*std::cos(sequence):1.),false);
        }
        result.ends.push_back(audio.size());
        const bool word=i+1<message.size()&&message[i+1]==' ';
        if(i+1<message.size())append(unit*(word?options.word_gap:options.character_gap),false);
    }
    // Real silence is observed after the final mark. No end-of-stream flush.
    append(std::max(2.,14*unit),false);
    return result;
}
}
