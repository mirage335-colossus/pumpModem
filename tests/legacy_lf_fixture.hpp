#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace legacy_lf_fixture {
using namespace std::chrono;
enum class Station {wwvb,dcf,msf,jjy,mikes};
using Frame=std::array<std::array<int,2>,60>;
inline std::int64_t epoch(int year,int month,int day,int hour,int minute) {
    return duration_cast<milliseconds>((sys_days{std::chrono::year{year}/std::chrono::month{static_cast<unsigned>(month)}/
        std::chrono::day{static_cast<unsigned>(day)}}+hours{hour}+minutes{minute}).time_since_epoch()).count();
}
inline void msb(Frame& frame,int pos,int count,int value) {
    for(int i=0;i<count;++i)frame[static_cast<std::size_t>(pos+i)][0]=(value>>(count-i-1))&1;
}
inline void lsb(Frame& frame,int pos,int count,int value) {
    for(int i=0;i<count;++i)frame[static_cast<std::size_t>(pos+i)][0]=(value>>i)&1;
}
inline int parity(const Frame& frame,int first,int last) {
    int result=0;
    for(int i=first;i<=last;++i)result^=frame[static_cast<std::size_t>(i)][0];
    return result;
}
// These generators encode fields from the published NIST, PTB, NPL and NICT
// specifications. They share no parsing or pulse-classification production code.
inline Frame encode(Station station,std::int64_t start,int zone) {
    auto civil_time=sys_time<milliseconds>{milliseconds{start}};
    if(station==Station::dcf||station==Station::msf||station==Station::mikes)civil_time+=minutes{1};
    civil_time+=hours{zone};
    const auto date_floor=floor<days>(civil_time);
    const year_month_day date{date_floor};
    const hh_mm_ss tod{civil_time-date_floor};
    const int y=int(date.year())%100,m=static_cast<int>(unsigned(date.month())),d=static_cast<int>(unsigned(date.day()));
    const auto doy=static_cast<int>((date_floor-sys_days{date.year()/January/1}).count()+1);
    const int h=static_cast<int>(tod.hours().count()),n=static_cast<int>(tod.minutes().count());
    const int w=static_cast<int>(weekday{date_floor}.c_encoding());
    Frame f{};
    if(station==Station::wwvb||station==Station::jjy) {
        for(int i:{0,9,19,29,39,49,59})f[static_cast<std::size_t>(i)][0]=2;
        msb(f,1,3,n/10);msb(f,5,4,n%10);
        msb(f,12,2,h/10);msb(f,15,4,h%10);
        msb(f,22,2,doy/100);msb(f,25,4,(doy/10)%10);msb(f,30,4,doy%10);
        if(station==Station::wwvb) {
            msb(f,45,4,y/10);msb(f,50,4,y%10);f[36][0]=f[38][0]=1;
            f[55][0]=date.year().is_leap();
        } else {
            msb(f,41,4,y/10);msb(f,45,4,y%10);msb(f,50,3,w);
            f[36][0]=parity(f,12,18);f[37][0]=parity(f,1,8);
        }
    } else if(station==Station::dcf||station==Station::mikes) {
        f[17][0]=zone==2;f[18][0]=zone==1;f[20][0]=1;
        lsb(f,21,4,n%10);lsb(f,25,3,n/10);f[28][0]=parity(f,21,27);
        lsb(f,29,4,h%10);lsb(f,33,2,h/10);f[35][0]=parity(f,29,34);
        lsb(f,36,4,d%10);lsb(f,40,2,d/10);lsb(f,42,3,w?w:7);
        lsb(f,45,4,m%10);f[49][0]=m/10;lsb(f,50,4,y%10);lsb(f,54,4,y/10);
        f[58][0]=parity(f,36,57);f[59][0]=-1;
    } else {
        f[0][0]=2;
        msb(f,17,4,y/10);msb(f,21,4,y%10);
        f[25][0]=m/10;msb(f,26,4,m%10);msb(f,30,2,d/10);msb(f,32,4,d%10);
        msb(f,36,3,w);msb(f,39,2,h/10);msb(f,41,4,h%10);msb(f,45,3,n/10);msb(f,48,4,n%10);
        for(int i=53;i<=58;++i)f[static_cast<std::size_t>(i)][0]=1;
        f[54][1]=1^parity(f,17,24);f[55][1]=1^parity(f,25,35);
        f[56][1]=1^parity(f,36,38);f[57][1]=1^parity(f,39,51);
        f[58][1]=zone;
    }
    return f;
}
struct Options {
    double hz=1000.0,noise=0;int zone=0;int cut=0;
    bool corrupt=false,phase_code=false;int corrupt_frame=-1;
    bool positive=false,extra_am=false;int zone_bits=-1;
    double residual=0;
};
inline std::vector<float> audio(Station station,std::int64_t utc,int frames,Options options={}) {
    std::vector<float> pcm;
    pcm.reserve(static_cast<std::size_t>(frames)*60*8000);
    std::mt19937 random(379162);std::normal_distribution<float> noise(0,1);
    for(int k=0;k<frames;++k) {
        auto code=encode(station,utc+60000*k,options.zone);
        if(station==Station::mikes&&options.zone_bits>=0) {
            code[17][0]=options.zone_bits&1;code[18][0]=(options.zone_bits>>1)&1;
        }
        if(options.corrupt||options.corrupt_frame==k) {
            // Damage one checked field, without changing its redundancy.
            if(station==Station::dcf||station==Station::mikes)code[28][0]^=1;
            else if(station==Station::msf)code[55][1]^=1;
            else if(station==Station::jjy)code[37][0]^=1;
            else code[24][0]=1;
        }
        for(unsigned sec=0;sec<60;++sec)for(unsigned i=0;i<8000;++i) {
            const auto bit=code[sec][0];
            double amplitude=1;
            const double seconds=i/8000.;
            if(station==Station::wwvb) {
                const double width=bit==2?.8:bit==1?.5:.2;
                if(seconds<width)amplitude=.14;
            } else if(station==Station::jjy) {
                const double width=bit==2?.2:bit==1?.5:.8;
                if(seconds>=width)amplitude=.1;
            } else if(station==Station::dcf||station==Station::mikes) {
                const bool mark=bit>=0&&seconds<(bit?.2:.1);
                amplitude=station==Station::mikes&&options.positive?(mark?1:0):(mark?.15:1);
            } else {
                if(sec==0) {if(seconds<.5)amplitude=0;}
                else if(seconds<.1||(seconds<.2&&code[sec][0])||(seconds>=.2&&seconds<.3&&code[sec][1]))amplitude=0;
            }
            const auto index=pcm.size();
            amplitude=options.residual+(1-options.residual)*amplitude;
            // WWVB phase symbols begin 100 ms after each second boundary and
            // persist into the next second, even when capture starts mid-bit.
            const auto symbol=(index+7200)/8000;
            const double phase=options.phase_code&&((symbol*7+symbol/3)%5<2)?std::numbers::pi:0.;
            const double modulation=options.extra_am?1+.5*std::cos(2*std::numbers::pi*1000*static_cast<double>(index)/8000.):1;
            const double sample=.5*amplitude*modulation*std::cos(2*std::numbers::pi*options.hz*static_cast<double>(index)/8000.+.371+phase);
            pcm.push_back(static_cast<float>(sample)+static_cast<float>(options.noise)*noise(random));
        }
    }
    if(options.cut>0)pcm.erase(pcm.begin(),pcm.begin()+options.cut);
    return pcm;
}
} // namespace legacy_lf_fixture
