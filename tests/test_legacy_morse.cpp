#include "datapump/legacy/modem.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump::legacy;
void check(bool ok,const char* reason) {if(!ok)throw std::runtime_error(reason);}
constexpr double pi=std::numbers::pi;

// Independent ITU timing fixture. Each pair is keyed duration followed by
// silence, in units of one dot. SOS TEST 73, including final word gap.
struct Run {unsigned on,off;};
constexpr Run fixture[]={
    {1,1},{1,1},{1,3},{3,1},{3,1},{3,3},{1,1},{1,1},{1,7},
    {3,3},{1,3},{1,1},{1,1},{1,3},{3,7},
    {3,1},{3,1},{1,1},{1,1},{1,3},
    {1,1},{1,1},{1,1},{3,1},{3,7}
};
// This fixture deliberately describes each actual mark separately, allowing
// the receiver test to avoid relying on its own transmitter.
std::vector<float> reference(double wpm,double frequency,bool noise,std::span<const Run> runs=fixture) {
    std::vector<float> out;
    const auto unit=static_cast<unsigned>(std::lround(sample_rate*1.2/wpm));
    std::mt19937 rng(20261218);
    std::normal_distribution<float> gaussian(0,.015f);
    double phase=0;
    auto append=[&](unsigned n,bool on) {
        for(unsigned i=0;i<n;++i) {
            const double env=on?std::min({1.,i/40.,(n-1-i)/40.}):0.;
            out.push_back(static_cast<float>(.7*env*std::sin(phase))+(noise?gaussian(rng):0.f));
            phase+=2*pi*frequency/sample_rate;
            if(phase>=2*pi)phase-=2*pi;
        }
    };
    append(4*unit,false);
    for(auto run:runs) {append(run.on*unit,true);append(run.off*unit,false);}
    return out;
}
std::string decode(const std::vector<float>& audio,double frequency=1500) {
    Config config;config.mode=Mode::morse;config.carrier_hz=frequency;
    std::string text;
    Receiver rx(config,[&](std::string_view s){text+=s;});
    for(std::size_t i=0;i<audio.size();) {
        const auto n=std::min<std::size_t>(137,audio.size()-i);
        rx.push(std::span(audio).subspan(i,n));i+=n;
    }
    return text;
}
void transmitter_timing() {
    Config config;config.mode=Mode::morse;config.carrier_hz=1500;
    std::string sent;
    Transmitter tx(config,"A E",[&](std::string_view s){sent+=s;});
    std::vector<float> audio;
    std::array<float,137> block{};
    for(;;) {
        const auto n=tx.read(block);
        if(!n)break;
        audio.insert(audio.end(),block.begin(),block.begin()+n);
    }
    check(sent=="A E","Morse TX callbacks lost original text");
    constexpr unsigned u=480;
    // A is dot, one unit gap, dash, seven units gap, E, seven units gap.
    check(audio.size()==20*u,"Morse TX ITU duration mismatch");
    const auto energy=[&](unsigned begin,unsigned end) {
        double e=0;
        for(unsigned i=begin;i<end;++i)e+=audio[i]*audio[i];
        return e/(end-begin);
    };
    check(energy(50,u-50)>.2&&energy(u,2*u)<1e-10&&
          energy(2*u+50,5*u-50)>.2&&energy(5*u,12*u)<1e-10&&
          energy(12*u+50,13*u-50)>.2&&energy(13*u,20*u)<1e-10,
          "Morse TX mark and space durations mismatch");
    check(decode(audio)=="A E","Morse TX/RX round trip mismatch");
    bool rejected=false;
    try {Transmitter bad(config,"bad~");}catch(const std::invalid_argument&) {rejected=true;}
    check(rejected,"Morse TX accepted an unsupported character");
}
void receiver_reference() {
    for(double speed:{8.,10.,12.,15.,20.,25.,30.,35.,40.,50.}) {
        auto audio=reference(speed,1512,true);
        const auto text=decode(audio);
        if(text!="SOS TEST 73")throw std::runtime_error("Morse independent timing fixture at "+std::to_string(speed)+" WPM: "+text);
    }
    constexpr Run dash_first[]={{3,3},{3,1},{3,1},{3,3},{3,1},{3,7},{1,7}};
    for(double speed:{8.,20.,40.}) {
        const auto text=decode(reference(speed,1512,true,dash_first));
        if(text!="TOM E")throw std::runtime_error("Morse dash-first fixture at "+std::to_string(speed)+" WPM: "+text);
    }
    std::mt19937 rng(105);
    std::normal_distribution<float> noise(0,.05f);
    std::vector<float> audio(sample_rate*12);
    for(auto& s:audio)s=noise(rng);
    check(decode(audio).empty(),"Morse RX emitted text from noise alone");
}
}
int main() {
    try {transmitter_timing();receiver_reference();std::cout<<"Morse timing and receive checks passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
