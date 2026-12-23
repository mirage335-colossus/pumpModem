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
std::vector<float> rwm_minute(int dut,int fine,bool damage=false) {
    std::vector<float> audio(61*8000);
    auto pulse=[&](int ms,int length) {
        const auto start=std::size_t(ms)*8+135;
        for(int j=0;j<length*8&&start+std::size_t(j)<audio.size();++j)
            audio[start+j]+=.2f*std::sin(2*std::numbers::pi*1000*j/8000.);
    };
    for(int second=0;second<=60;++second) {
        if(damage&&second==12)continue;
        pulse(second*1000,second%60==0?500:100);
        const bool marked=(dut>0&&second>=1&&second<=dut)||
            (dut<0&&second>=9&&second<9-dut)||
            (fine>0&&second>=21&&second<21+fine)||
            (fine<0&&second>=31&&second<31-fine);
        if(marked)pulse(second*1000+200,100);
    }
    return audio;
}
std::vector<float> fortieths(bool broken=false) {
    std::vector<float> audio(3*8000);
    for(int pulse=0;pulse<100;++pulse) {
        if(broken&&pulse%20==0)continue;
        const auto start=std::size_t(pulse*200+135);
        for(int i=0;i<100;++i)
            audio[start+i]+=.2f*std::sin(2*std::numbers::pi*1000*i/8000.);
    }
    return audio;
}
void add_tone(std::vector<float>& audio,int ms,int duration,double hz) {
    const auto start=std::size_t(ms)*8+135;
    for(int i=0;i<duration*8&&start+std::size_t(i)<audio.size();++i)
        audio[start+i]+=.2f*std::sin(2*std::numbers::pi*hz*i/8000.);
}
std::vector<float> hla_dut(int dut,bool missing=false) {
    std::vector<float> audio(61*8000);
    add_tone(audio,0,800,1800);
    add_tone(audio,60000,800,1800);
    for(int s=1;s<=58;++s) {
        if(s==29||(missing&&s==12))continue;
        add_tone(audio,s*1000,5,1800);
        if((dut>0&&s<=dut)||(dut<0&&s>=9&&s<9-dut))
            add_tone(audio,s*1000+100,5,1800);
    }
    return audio;
}
std::vector<float> lol_dut(int dut,bool missing=false) {
    std::vector<float> audio(67*8000);
    for(int s=0;s<5;++s)add_tone(audio,s*1000,5,1000);
    // The absent second 59 is represented by the gap before the next 00.
    for(int s=0;s<=60;++s) {
        if(s==59||(missing&&s==12))continue;
        const bool marked=(dut>0&&s>=1&&s<=dut)||(dut<0&&s>=9&&s<9-dut);
        add_tone(audio,6000+s*1000,marked?45:5,1000);
    }
    return audio;
}
using Reports=std::vector<std::pair<double,std::string>>;
Reports decode(const std::vector<float>& audio) {
    Reports out;
    TickDecoder decoder([&](double hz,TickObservation tick) {
        check(hz==tick.hz,"inconsistent numeric frequency");
        check(tick_description(tick)!="Invalid tick observation","decoder emitted invalid fields");
        out.emplace_back(hz,tick_description(tick));
    });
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
    for(const auto& [dut,fine,expected]:std::vector<std::tuple<int,int,std::string>>{
        {5,-3,"UT1-UTC +0.44 s"},{-8,4,"UT1-UTC -0.72 s"},
        {0,2,"UT1-UTC +0.04 s"},{0,0,"UT1-UTC +0.00 s"}}) {
        const auto r=decode(rwm_minute(dut,fine));
        check(std::any_of(r.begin(),r.end(),[&](const auto& v) {
            return v.second.find("RWM-like")!=std::string::npos&&
                   v.second.find(expected)!=std::string::npos;
        }),"RWM DUT1/dUT1 missed");
    }
    const auto damaged=decode(rwm_minute(5,-3,true));
    check(std::none_of(damaged.begin(),damaged.end(),[](const auto& v) {
        return v.second.find("RWM-like")!=std::string::npos;
    }),"incomplete RWM minute accepted");
    auto rab=decode(fortieths());
    check(std::any_of(rab.begin(),rab.end(),[](const auto& r) {
        return r.second.find("RAB/RJH-like")!=std::string::npos;
    }),"RAB/RJH acquisition burst missed");
    rab=decode(fortieths(true));
    check(std::none_of(rab.begin(),rab.end(),[](const auto& r) {
        return r.second.find("RAB/RJH-like")!=std::string::npos;
    }),"broken RAB/RJH burst accepted");
    for(int dut:{5,-2,0}) {
        const auto hla=decode(hla_dut(dut));
        const auto lol=decode(lol_dut(dut));
        auto suffix=dut>0?"+0.50 s":dut<0?"-0.20 s":"+0.00 s";
        check(std::any_of(hla.begin(),hla.end(),[&](const auto& r) {
            return r.second.find("HLA-like")!=std::string::npos&&r.second.find(suffix)!=std::string::npos;
        }),"HLA doubled DUT1 missed");
        check(std::any_of(lol.begin(),lol.end(),[&](const auto& r) {
            return r.second.find("LOL-like")!=std::string::npos&&r.second.find(suffix)!=std::string::npos;
        }),"LOL lengthened DUT1 missed");
    }
    const auto bad_hla=decode(hla_dut(-2,true)),bad_lol=decode(lol_dut(-2,true));
    for(const auto& r:bad_hla)check(r.second.find("HLA-like")==std::string::npos,"incomplete HLA accepted");
    for(const auto& r:bad_lol)check(r.second.find("LOL-like")==std::string::npos,"incomplete LOL accepted");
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
    TickObservation bad{.kind=static_cast<TickObservation::Kind>(255),.hz=65535};
    check(tick_description(bad)=="Invalid tick observation"&&!bad.correction(),"unknown kind accepted");
    bad={.kind=TickObservation::Kind::rwm,.hz=1000,.dut_ms=32767,.fine_ms=-32768};
    check(tick_description(bad)=="Invalid tick observation","out-of-range correction accepted");
    bad={.kind=TickObservation::Kind::seconds_short,.hz=1000,.marker_ms=42,.hour=1};
    check(tick_description(bad)=="Invalid tick observation","invalid marker accepted");
    check(TickObservation{.kind=TickObservation::Kind::hla}.correction()&&
          TickObservation{.kind=TickObservation::Kind::lol}.correction()&&
          TickObservation{.kind=TickObservation::Kind::rwm}.correction()&&
          !TickObservation{.kind=TickObservation::Kind::seconds_short}.correction(),
          "correction classification incorrect");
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
