#include "datapump/legacy/ticks.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using namespace datapump::legacy;
namespace {
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
std::vector<float> waveform(double hz,int tick_ms,int marker_ms=0,double period_ms=1000.,
                            double noise=0.,double marker_hz=0.,bool omit=true) {
    std::vector<float> audio(72*8000+135);
    std::mt19937 random(1964);
    std::normal_distribution<float> gaussian(0.f,1.f);
    for(auto& x:audio)x=gaussian(random)*float(noise);
    for(int second=0;second<71;++second) {
        if(omit&&marker_ms==800&&(second%60==29||second%60==59))continue;
        const bool marker=second%60==0&&marker_ms;
        const int duration=marker?marker_ms:tick_ms;
        const double carrier=marker&&marker_hz?marker_hz:hz;
        const auto start=std::size_t(std::llround(second*period_ms*8))+135;
        for(int i=0;i<duration*8&&start+std::size_t(i)<audio.size();++i)
            audio[start+i]+=.2f*std::sin(2*std::numbers::pi*carrier*i/8000.);
    }
    return audio;
}
std::vector<float> tenths() {
    std::vector<float> audio(7*8000);
    for(int i=0;i<70;++i) {
        if(i>40&&i<46)continue;
        const int duration=i==40?500:i%10==0?40:20;
        for(int j=0;j<duration*8;++j)
            audio[800*i+j]+=.2f*std::sin(2*std::numbers::pi*1000*j/8000.);
    }
    return audio;
}
using Reports=std::vector<std::pair<double,std::string>>;
Reports decode(const std::vector<float>& audio) {
    Reports out;
    TickDecoder decoder([&](double hz,std::string_view text) {out.emplace_back(hz,text);});
    std::size_t pos=0;
    for(std::size_t size:{1u,17u,1023u,13u}) {
        decoder.push(std::span(audio).subspan(pos,size));pos+=size;
    }
    while(pos<audio.size()) {
        const auto n=std::min<std::size_t>(317,audio.size()-pos);
        decoder.push(std::span(audio).subspan(pos,n));pos+=n;
    }
    return out;
}
void positives() {
    for(double hz:{1000.,1200.,1800.})for(bool omit:{true,false}) {
        auto audio=waveform(hz,5,800,1000.,.0003,1500.,omit);
        const auto reports=decode(audio);
        auto hour=[&](const auto& r){return r.first==hz&&r.second.find("1500 Hz hour")!=std::string::npos;};
        check(std::count_if(reports.begin(),reports.end(),hour)==1,"hour marker missed");
        audio.resize(61*8000);
        const auto partial=decode(audio);
        check(std::none_of(partial.begin(),partial.end(),hour),"hour accepted before following tick");
    }
    const auto fast=decode(tenths());
    check(fast.size()==2&&fast[0].second.find("10 Hz ticks")!=std::string::npos&&
          fast[1].second.find("500 ms marker")!=std::string::npos,"RWM tenths or minute missed");
    check(!decode(waveform(1000,20,0,100.)).empty(),"20 ms ticks missed");
    for(const auto& [hz,width,marker]:std::vector<std::tuple<double,int,int>>{
        {1000,5,800},{1200,5,800},{1800,5,800},{1000,10,300},{1000,100,300},{1000,100,500}}) {
        const auto r=decode(waveform(hz,width,marker,1000.,.0003));
        check(!r.empty(),"valid ticks not found");
        check(r.front().first==hz,"wrong frequency");
        check(r.size()<=5,"reports too frequent");
        check(std::any_of(r.begin(),r.end(),[&](auto& v) {
            return v.second.find(std::to_string(marker)+" ms marker")!=std::string::npos;
        }),"minute-length marker missed");
    }
    check(!decode(waveform(1000,5,0,1020.)).empty(),"small clock error rejected");
    check(!decode(waveform(1020,5,800)).empty(),"small carrier error rejected");
    check(!decode(waveform(1180,5,800)).empty(),"small 1200 Hz error rejected");
    check(!decode(waveform(1820,5,800)).empty(),"small 1800 Hz error rejected");
    const auto long_ticks=decode(waveform(1000,100,800));
    check(std::none_of(long_ticks.begin(),long_ticks.end(),[](const auto& r) {
        return r.second.find("800 ms marker")!=std::string::npos;
    }),"missing second incorrectly accepted for long ticks");
}
void negatives() {
    check(decode(waveform(1000,5,0,100.)).empty(),"10 Hz pulses accepted as seconds");
    check(decode(waveform(1000,100,0,800.)).empty(),"irregular period accepted");
    check(decode(waveform(1500,5)).empty(),"wrong frequency accepted");
    check(decode(waveform(1500,5,800)).empty(),"isolated hour tone accepted");
    check(decode(waveform(1200,20,0,100.)).empty(),"wrong beat accepted for tenths");
    check(decode(waveform(1000,40,0,100.)).empty(),"train of all widened tenths accepted");
    check(decode(std::vector<float>(80000,0.f)).empty(),"silence accepted");
    std::vector<float> tone(12*8000),noise(tone.size());
    std::mt19937 rng(1);
    std::normal_distribution<float> normal(0.f,.1f);
    for(std::size_t i=0;i<tone.size();++i) {
        tone[i]=.2f*std::sin(2*std::numbers::pi*1000*i/8000.);
        noise[i]=normal(rng);
    }
    check(decode(tone).empty(),"continuous tone accepted");
    check(decode(noise).empty(),"noise accepted");
}
}
int main() {
    try {positives();negatives();std::cout<<"Legacy tick observations passed\n";}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
