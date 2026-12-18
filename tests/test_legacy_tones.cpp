#include "datapump/legacy/tones.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using datapump::legacy::ToneDecoder;
namespace {
constexpr double rate=8000,pi=std::numbers::pi;
void require(bool ok,const std::string& message) {if(!ok)throw std::runtime_error(message);}
std::vector<std::string> observe(const std::vector<float>& audio) {
    std::vector<std::string> out;
    ToneDecoder decoder([&](double hz,std::string_view text) {
        require(hz>=0&&hz<=4000,"invalid annotation position");
        out.emplace_back(text);
    });
    for(std::size_t i=0;i<audio.size();) {
        const auto n=std::min<std::size_t>(audio.size()-i,1+(i*37+41)%631);
        decoder.push(std::span(audio).subspan(i,n));i+=n;
    }
    return out;
}
std::vector<float> sine(double hz,double seconds,double phase=.31) {
    std::vector<float> v(static_cast<std::size_t>(rate*seconds));
    for(std::size_t i=0;i<v.size();++i)v[i]=.18f*std::sin(phase+2*pi*hz*i/rate);
    return v;
}
std::vector<float> dcs(std::uint32_t word,bool inverse,double baud=134.4) {
    // An independent on-air word from the ETSI table and published 023
    // recording, sent LSB first with arbitrary phase and smooth transitions.
    std::vector<float> out(12000);
    double y=0;
    for(std::size_t i=0;i<out.size();++i) {
        const auto bit=static_cast<unsigned>(std::floor(i*baud/rate+7.3))%23;
        const double target=(((word>>bit)&1u)!=inverse)? .18:-.18;
        y+=.45*(target-y);out[i]=static_cast<float>(y);
    }
    return out;
}
std::uint32_t reference_word(unsigned code) {
    // Independent polynomial orientation. Encode MSB first with 0xAE3,
    // then reverse the 23-bit word for LSB-first transmission.
    auto reverse=[](std::uint32_t x,unsigned n) {
        std::uint32_t r=0;
        for(unsigned i=0;i<n;++i)r=(r<<1)|((x>>i)&1u);
        return r;
    };
    const auto data=reverse(0x800u|code,12)<<11;
    auto rem=data;
    for(int bit=22;bit>=11;--bit)
        if(rem&(1u<<bit))rem^=0xae3u<<(bit-11);
    return reverse(data|rem,23);
}
void all_codes() {
    constexpr unsigned codes[]{
        023,054,0125,0165,0245,0274,0356,0445,0506,0627,0732,
        025,065,0131,0172,0246,0306,0364,0446,0516,0631,0734,
        026,071,0132,0174,0251,0311,0365,0452,0523,0632,0743,
        031,072,0134,0205,0252,0315,0371,0454,0526,0654,0754,
        032,073,0143,0212,0255,0325,0411,0455,0532,0662,
        036,074,0145,0223,0261,0331,0412,0462,0546,0664,
        043,0114,0152,0225,0263,0332,0413,0464,0565,0703,
        047,0115,0155,0226,0265,0343,0423,0465,0606,0712,
        051,0116,0156,0243,0266,0346,0431,0466,0612,0723,
        053,0122,0162,0244,0271,0351,0432,0503,0624,0731
    };
    require(reference_word(023)==0x763813,"reference vector 023");
    for(auto code:codes)for(bool inverse:{false,true}) {
        const auto result=observe(dcs(reference_word(code),inverse));
        char expected[8];std::snprintf(expected,sizeof(expected),"%03o%c",code,inverse?'I':'N');
        require(!result.empty(),"missing DCS "+std::string(expected));
        for(const auto& line:result)
            require(line.find(expected)!=line.npos,"incorrect DCS "+line+" expected "+expected);
    }
}
void all_tones() {
    constexpr double frequencies[]{
        67.,69.3,71.9,74.4,77.,79.7,82.5,85.4,88.5,91.5,94.8,97.4,100.,
        103.5,107.2,110.9,114.8,118.8,123.,127.3,131.8,136.5,141.3,146.2,
        151.4,156.7,159.8,162.2,165.5,167.9,171.3,173.8,177.3,179.9,183.5,
        186.2,189.9,192.8,196.6,199.5,203.5,206.5,210.7,218.1,225.7,229.1,
        233.6,241.8,250.3,254.1
    };
    for(double f:frequencies)for(double error:{-.005,0.,.005}) {
        const auto result=observe(sine(f*(1+error),1.6));
        char expected[40];std::snprintf(expected,sizeof(expected),"CTCSS %.1f Hz",f);
        require(!result.empty(),"missing "+std::string(expected)+" at "+std::to_string(error));
        for(const auto& line:result)require(line==expected,"incorrect "+line+" expected "+expected);
    }
}
void keyed_subcarrier() {
    // WWV's 100 Hz subcarrier changes level by 3.3:1 each second.
    // A short view of a long marker pulse resembles a CTCSS tone.
    std::vector<float> pcm(12*8000);
    std::mt19937 generator(20360120);
    std::normal_distribution<float> noise(0,.015f);
    for(std::size_t i=0;i<pcm.size();++i) {
        const double t=i/rate,part=t-std::floor(t);
        const unsigned second=static_cast<unsigned>(t);
        const double end=second%10==9?.8:second%3==0?.5:.2;
        double amplitude=part<.03||part>=.99?0.:part<end?.20:.20/3.3;
        amplitude*=.9+.1*std::sin(t*.17);
        double v=amplitude*std::sin(2*pi*100*t+.712);
        if(part>=.03&&part<.99)v+=.13*std::sin(2*pi*500*t);
        if(part<.005)v+=.6*std::sin(2*pi*1000*t);
        pcm[i]=static_cast<float>(v)+noise(generator);
    }
    require(observe(pcm).empty(),"keyed WWV-like subcarrier mistaken for CTCSS");
}
void check_tone(double hz,std::string_view expected) {
    auto v=sine(hz,1.8);
    const auto result=observe(v);
    require(!result.empty(),"tone missing "+std::to_string(hz));
    for(const auto& x:result)require(x==expected,"wrong tone "+x);
}
}
int main() {
    try {
        check_tone(67.,"CTCSS 67.0 Hz");check_tone(69.3,"CTCSS 69.3 Hz");
        check_tone(100.,"CTCSS 100.0 Hz");check_tone(123.,"CTCSS 123.0 Hz");
        check_tone(136.5,"CTCSS 136.5 Hz");check_tone(250.3,"CTCSS 250.3 Hz");
        check_tone(254.1,"CTCSS 254.1 Hz");check_tone(1750.,"1750 Hz tone burst");
        for(bool invert:{false,true})for(double baud:{131.8,133.7,134.4,135.1,137.0}) {
            auto result=observe(dcs(0x763813,invert,baud));
            const std::string expected=invert?"DCS 047N / 023I":"DCS 023N / 047I";
            require(!result.empty(),"DCS missing "+expected);
            for(const auto& x:result)require(x==expected,"wrong DCS "+x+" expected "+expected);
        }
        all_codes();all_tones();keyed_subcarrier();
        const auto sustained=observe(sine(100.,12.));
        require(sustained.size()==3,"Sustained CTCSS flooded the waterfall or stopped refreshing");
        require(observe(std::vector<float>(16000)).empty(),"silence false positive");
        require(observe(sine(104.8,1.8)).empty(),"off-frequency tone false positive");
        require(observe(sine(1740.,1.8)).empty(),"off-frequency burst false positive");
        std::mt19937 gen(772);std::normal_distribution<float> noise(0,.07f);
        std::vector<float> random(48000);
        for(auto& x:random)x=noise(gen);
        require(observe(random).empty(),"noise false positive");
        auto voice=sine(440.,2.);
        for(std::size_t i=0;i<voice.size();++i)
            voice[i]=.13f*std::sin(2*pi*440*i/rate)+.07f*std::sin(2*pi*880*i/rate)+.05f*std::sin(2*pi*1200*i/rate);
        require(observe(voice).empty(),"voice-like tones false positive");
        std::cout<<"Legacy squelch tone checks passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
