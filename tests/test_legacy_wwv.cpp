#include "legacy_wwv_fixture.hpp"
#include "datapump/legacy/wwv.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump::legacy;
constexpr unsigned rate=8000;
struct Seen {std::int64_t utc;std::uint64_t sample;};
void check(bool condition,const char* reason) {if(!condition)throw std::runtime_error(reason);}
using namespace wwv_fixture;
std::vector<Seen> decode(std::span<const float> pcm,std::size_t block=137) {
    std::vector<Seen> seen;
    WwvDecoder decoder([&](double hz,std::string_view source,std::int64_t utc,std::uint64_t sample) {
        check(hz==100&&source=="WWV/WWVH","WWV station or waterfall frequency changed");
        check(sample<=pcm.size(),"WWV observation points beyond input");
        seen.push_back({utc,sample});
    });
    for(std::size_t i=0;i<pcm.size();i+=block)
        decoder.push(pcm.subspan(i,std::min(block,pcm.size()-i)));
    return seen;
}
std::vector<Bits> ordinary() {
    return {frame(26,352,6,30),frame(26,352,6,31),frame(26,352,6,32),frame(26,352,6,33)};
}
void acquisition() {
    for(const double skip:{0.,.037,17.219,58.413}) {
        Sound sound;sound.skip=skip;sound.other_tones=true;sound.noise=.015;
        const auto seen=decode(audio(ordinary(),sound),static_cast<unsigned>(1+skip*791)%811+1);
        check(seen.size()==2,"WWV did not acquire consecutive complete frames");
        for(const auto event:seen) {
            const auto seconds=(event.utc-1797575400000)/1000;
            const auto expected=static_cast<std::int64_t>(std::llround((seconds-skip)*rate));
            check(std::abs(static_cast<std::int64_t>(event.sample)-expected)<=120,"WWV second boundary exceeds 15 ms fixture tolerance");
            check(seconds==119||seconds==179||seconds==239,"WWV UTC calendar or minute semantics differ");
        }
    }
}
void gain_and_frequency() {
    for(const double frequency:{98.,100.7,102.}) {
        Sound sound;sound.frequency=frequency;sound.gain=.15;sound.noise=.0015;sound.ppm=100;
        const auto seen=decode(audio(ordinary(),sound),619);
        check(seen.size()==2,"WWV failed modest gain/frequency/sample-clock changes");
        for(const auto event:seen) {
            const double seconds=(event.utc-1797575400000)/1000.;
            const auto expected=static_cast<std::int64_t>(std::llround(seconds*rate/1.0001));
            check(std::abs(static_cast<std::int64_t>(event.sample)-expected)<=120,"WWV sample clock movement corrupted its timestamp");
        }
    }
}
void invalid_fields() {
    for(unsigned kind=0;kind<8;++kind) {
        auto frames=ordinary();
        for(auto& f:frames) {
            if(kind==0)f[14]=1;
            if(kind==1)f[9]=0;
            if(kind==2)f[10]=f[11]=f[12]=f[13]=1;
            if(kind==3)f[35]=f[38]=1; // invalid BCD day tens
        }
        if(kind==4) {
            // Individually valid timestamps advancing by two minutes must
            // never satisfy consecutive-frame corroboration.
            for(unsigned j=0;j<frames.size();++j)frames[j]=frame(26,352,6,30+2*j);
        }
        if(kind==5)for(auto& f:frames)f=frame(26,352,24,30);
        if(kind==6)for(auto& f:frames)f=frame(26,352,6,60);
        if(kind==7)for(auto& f:frames)f=frame(26,0,6,30);
        check(decode(audio(frames)).empty(),"WWV accepted malformed or inconsistent calendar frames");
    }
}
void rollovers() {
    const std::array<Bits,4> frames{frame(24,366,23,57),frame(24,366,23,58),frame(24,366,23,59),frame(25,1,0,0)};
    const auto seen=decode(audio(frames));
    check(seen.size()==2&&seen[0].utc==1735689599000&&seen[1].utc==1735689659000,
        "WWV failed a leap-year and century-day rollover");
    auto warned=frames;warned[2][2]=1;
    check(decode(audio(warned)).empty(),"WWV accepted the warned leap-second minute");
    const std::array<Bits,2> nonleap{frame(25,366,23,58),frame(25,366,23,59)};
    check(decode(audio(nonleap)).empty(),"WWV accepted day 366 in a non-leap year");
    auto control=ordinary();
    for(auto& f:control)f[1]=f[2]=f[3]=f[55]=1;
    check(decode(audio(control)).size()==2,"WWV control flags changed the ordinary UTC calendar");
}
void interruptions_and_noise() {
    auto pcm=audio(ordinary());
    std::fill(pcm.begin()+85*rate,pcm.begin()+95*rate,0.f);
    const auto recovered=decode(pcm);
    check(recovered.size()==1&&recovered.back().utc==1797575639000,"WWV failed reacquisition after lost symbols");
    std::vector<float> noise(190*rate);
    std::mt19937 random(615812);std::normal_distribution<float> gaussian(0,.12);
    for(auto& sample:noise)sample=gaussian(random);
    check(decode(noise).empty(),"WWV accepted noise");
    for(unsigned i=0;i<noise.size();++i)noise[i]=.3f*std::sin(2*std::numbers::pi*100*i/rate);
    check(decode(noise).empty(),"WWV accepted a continuous 100 Hz tone");
    std::fill(noise.begin(),noise.end(),0.f);
    check(decode(noise).empty(),"WWV accepted silence");
    for(const double frequency:{90.,110.,150.,200.}) {
        Sound wrong;wrong.frequency=frequency;
        check(decode(audio(ordinary(),wrong)).empty(),"WWV accepted time-like keying on an unrelated subcarrier");
    }
}
}
int main() {
    try {
        acquisition();gain_and_frequency();invalid_fields();rollovers();interruptions_and_noise();
        std::cout<<"WWV/WWVH calendar, sample epochs, acquisition and rejection checks passed\n";
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
    return 0;
}
