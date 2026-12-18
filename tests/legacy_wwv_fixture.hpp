#pragma once
#include <array>
#include <cmath>
#include <numbers>
#include <random>
#include <span>
#include <vector>

namespace wwv_fixture {
using Bits=std::array<int,60>;
// NIST modified IRIG-H fields, independently constructed for the audio
// source. Pulse lengths include the initial 30 ms suppression separately.
inline Bits frame(unsigned year,unsigned day,unsigned hour,unsigned minute) {
    Bits b{};b[0]=-1;
    for(unsigned i=9;i<60;i+=10)b[i]=2;
    const auto put=[&](unsigned at,unsigned number,unsigned count) {
        for(unsigned k=0;k<count;++k)b[at+k]=(number>>k)&1;
    };
    put(4,year%10,4);put(51,year/10%10,4);
    put(10,minute%10,4);put(15,minute/10,3);
    put(20,hour%10,4);put(25,hour/10,2);
    put(30,day%10,4);put(35,day/10%10,4);put(40,day/100,2);
    return b;
}
struct Sound {
    double skip=0,frequency=100,gain=1,noise=0,ppm=0;
    bool other_tones=false;
    unsigned seed=20360120;
};
inline std::vector<float> audio(std::span<const Bits> frames,Sound settings={},unsigned rate=8000) {
    const double scale=1+settings.ppm*1e-6;
    const std::size_t count=static_cast<std::size_t>((frames.size()*60.-settings.skip)*rate/scale);
    std::vector<float> pcm(count);
    std::mt19937 random(settings.seed);
    std::normal_distribution<float> noise(0,settings.noise?static_cast<float>(settings.noise):1.f);
    for(std::size_t i=0;i<count;++i) {
        const double t=settings.skip+i*scale/rate;
        const auto second=static_cast<unsigned>(t);
        const unsigned field=second%60;
        const double part=t-second;
        const int symbol=frames[second/60][field];
        const double end=symbol==0?.200:symbol==1?.500:symbol==2?.800:0.;
        double amplitude=part<.030||part>=.990||symbol<0?0.:part<end?.20:.20/3.3;
        amplitude*=settings.gain*(.9+.1*std::sin(t*.17));
        double value=amplitude*std::sin(2*std::numbers::pi*settings.frequency*t+.712);
        if(settings.other_tones) {
            if(part>=.030&&part<.990)value+=.13*std::sin(2*std::numbers::pi*500*t);
            if((field==0&&part<.8)||(field!=29&&field!=59&&part<.005))
                value+=.6*std::sin(2*std::numbers::pi*1000*t);
        }
        pcm[i]=static_cast<float>(value)+(settings.noise?noise(random):0.f);
    }
    return pcm;
}
}
