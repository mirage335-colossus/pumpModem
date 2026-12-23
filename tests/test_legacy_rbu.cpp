#include "datapump/legacy/rbu.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump::legacy;
namespace {
using namespace std::chrono;
using Code=std::array<std::array<int,10>,60>;
struct Fix {std::int64_t utc;std::uint64_t sample;};
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
std::int64_t epoch(year_month_day date,unsigned h,unsigned m) {
    return duration_cast<milliseconds>((sys_days(date)+hours(h)+minutes(m)).time_since_epoch()).count();
}
// Specification-derived encoder, separate from the production decoder. Each
// decimal digit is emitted most-significant bit first into the chosen lane.
void number(Code& code,unsigned second,unsigned lane,unsigned value,unsigned digits,unsigned top_bits=4) {
    unsigned divisor=1;for(unsigned i=1;i<digits;++i)divisor*=10;
    for(unsigned i=0;i<digits;++i,divisor/=10) {
        const auto digit=value/divisor%10;
        const unsigned count=i==0?top_bits:4;
        for(unsigned bit=count;bit--;)code[second++][lane]=(digit>>bit)&1;
    }
}
void parity(Code& code,unsigned lane,unsigned first,unsigned end,unsigned check) {
    int bit=0;for(unsigned i=first;i<=end;++i)bit^=code[i][lane];code[check][1]=bit;
}
Code frame(std::int64_t next_utc,int offset=3,int fault=0) {
    const sys_time<milliseconds> local{milliseconds(next_utc)+hours(offset)};
    const auto day=floor<days>(local);
    const year_month_day date{day};const hh_mm_ss clock{local-day};
    Code code{};
    for(unsigned i=0;i<60;++i) {code[i][9]=1;if(i==59)code[i][7]=code[i][8]=1;}
    code[0][0]=code[0][1]=1;
    code[18][0]=offset<0;
    number(code,19,0,static_cast<unsigned>(std::abs(offset)),2,1);
    number(code,25,0,static_cast<int>(date.year())%100,2);
    number(code,33,0,static_cast<unsigned>(date.month()),2,1);
    number(code,38,0,weekday(day).iso_encoding(),1,3);
    number(code,41,0,static_cast<unsigned>(date.day()),2,2);
    number(code,47,0,clock.hours().count(),2,2);
    number(code,53,0,clock.minutes().count(),2,3);
    const auto tjd=(day.time_since_epoch().count()+40587)%10000;
    number(code,18,1,static_cast<unsigned>(tjd),4);
    if(fault==2)code[40][0]^=1; // Incorrect weekday with its parity updated.
    if(fault==3)code[33][1]^=1; // Incorrect TJD with its parity updated.
    parity(code,1,18,25,49);parity(code,1,26,33,50);
    parity(code,0,18,24,53);parity(code,0,25,32,54);parity(code,0,33,40,55);
    parity(code,0,41,46,56);parity(code,0,47,52,57);parity(code,0,53,59,58);
    if(fault==1)code[55][0]^=1; // A calendar bit changed after parity.
    if(fault==4)code[27][5]=1; // Invalid second structure.
    return code;
}
std::vector<float> waveform(std::int64_t first,unsigned count,double carrier=1000,int offset=3,
                            int fault=0,bool inverted=false) {
    std::vector<float> audio;audio.reserve(static_cast<std::size_t>(count)*60*8000);
    double phase=.427;
    for(unsigned minute=0;minute<count;++minute) {
        const auto data=frame(first+60000*(minute+1),offset,fault);
        for(const auto& second:data)for(int bit:second)for(unsigned n=0;n<800;++n) {
            double pm=0;
            if(n>=80&&n<720)pm=.698*std::sin(2*std::numbers::pi*(bit?312.5:100.)*(n-80)/8000);
            const double x=n>=760?0.:.5*std::cos(phase+(inverted?-pm:pm));
            audio.push_back(static_cast<float>(x));
            phase+=2*std::numbers::pi*carrier/8000;
            if(phase>2*std::numbers::pi)phase-=2*std::numbers::pi;
        }
    }
    // Let the detector observe the end of the last 5ms carrier notch.
    for(unsigned n=0;n<80;++n)audio.push_back(static_cast<float>(.5*std::cos(phase+2*std::numbers::pi*carrier*n/8000)));
    return audio;
}
std::vector<Fix> decode(std::span<const float> audio,double frequency=1000) {
    std::vector<Fix> found;
    RbuDecoder rx([&](double f,datapump::legacy::TimeSource source,std::int64_t utc,std::uint64_t sample) {
        require(f==frequency&&source==datapump::legacy::TimeSource::rbu,"Incorrect RBU source identity");
        found.push_back({utc,sample});
    },frequency);
    std::size_t at=0;
    for(unsigned chunk=17;at<audio.size();chunk=chunk*13%1013+1) {
        const auto n=std::min<std::size_t>(chunk,audio.size()-at);rx.push(audio.subspan(at,n));at+=n;
    }
    return found;
}
void positive() {
    const auto first=epoch(2026y/December/17,20,58); // Cross Moscow midnight.
    auto audio=waveform(first,4);
    // Join 23.417 seconds into the waveform. Two complete following frames
    // are required, with no dependency on the host calendar.
    constexpr std::size_t crop=23*8000+3336;
    const auto result=decode(std::span(audio).subspan(crop));
    require(result.size()==2,"RBU did not require then recover consecutive frames");
    for(unsigned i=0;i<result.size();++i) {
        require(result[i].utc==first+60000*(i+3),"RBU calendar/UTC conversion changed");
        const auto expected=static_cast<std::uint64_t>(i+3)*60*8000-crop;
        const auto error=static_cast<std::int64_t>(result[i].sample)-static_cast<std::int64_t>(expected);
        require(std::abs(error)<=8,"RBU boundary timing exceeds one millisecond");
    }
    // Different beat, subcarrier polarity, tuning error, year and offset.
    auto alternate=waveform(epoch(2032y/February/28,23,58),4,1512.7,-4,0,true);
    std::mt19937 random(175501);std::normal_distribution<float> noise(0,.004);
    for(auto& x:alternate)x+=noise(random);
    const auto other=decode(alternate,1510.);
    require(other.size()==2,"RBU alternate carrier/noisy waveform was not recovered");
    require(other.back().utc==epoch(2032y/February/29,0,2),"RBU leap calendar or negative offset failed");
    // An 80 ms coherent sideband detector without frequency acquisition
    // loses these at or near its integration nulls. Exercise both signs.
    for(double beat:{1475.,1559.}) {
        const auto off_tune=decode(alternate,beat);
        require(off_tune.size()==other.size()&&off_tune.back().utc==other.back().utc,
                "RBU off-tune beat prevented calendar acquisition");
    }
}
std::vector<float> stretched(std::span<const float> pcm,double ppm) {
    const double scale=1.+ppm*1e-6;
    std::vector<float> result;
    result.reserve(static_cast<std::size_t>(pcm.size()*scale));
    for(std::size_t i=0;;++i) {
        const double position=i/scale;
        const auto integer=static_cast<std::size_t>(position);
        if(integer+1>=pcm.size())break;
        result.push_back(std::lerp(pcm[integer],pcm[integer+1],static_cast<float>(position-integer)));
    }
    return result;
}
void clock_drift() {
    const auto first=epoch(2026y/December/18,12,0);
    const auto original=waveform(first,4);
    for(double ppm:{60.,85.,100.,-90.,200.,-200.}) {
        const auto fixes=decode(stretched(original,ppm));
        require(fixes.size()==2,"RBU capture clock drift prevented consecutive confirmation");
        for(unsigned i=0;i<fixes.size();++i) {
            require(fixes[i].utc==first+60000*(i+3),"RBU drift changed decoded UTC");
            const double physical_ms=fixes[i].sample/(8.*(1.+ppm*1e-6));
            require(std::abs(physical_ms-(fixes[i].utc-first))<=1.1,
                    "RBU drift anchor extrapolated from nominal frame length");
        }
    }
    for(double ppm:{400.,-400.})
        require(decode(stretched(original,ppm)).empty(),"RBU accepted a clock beyond its frame timing bound");
}
void negative() {
    const auto first=epoch(2026y/December/18,12,0);
    for(int fault:{1,2,3,4})require(decode(waveform(first,3,1000,3,fault)).empty(),"Invalid RBU frame was accepted");
    require(decode(waveform(first,2)).empty(),"RBU accepted only one complete frame");
    std::vector<float> noise(185*8000);
    std::mt19937 random(1238);std::normal_distribution<float> gaussian(0,.08);
    for(auto& x:noise)x=gaussian(random);
    require(decode(noise).empty(),"Noise became an RBU clock observation");
    for(std::size_t i=0;i<noise.size();++i)noise[i]=.5f*std::sin(2*std::numbers::pi*1000*i/8000);
    require(decode(noise).empty(),"Steady carrier became RBU");
    auto interrupted=waveform(first,4);interrupted[90*8000]=std::numeric_limits<float>::quiet_NaN();
    const auto resumed=decode(interrupted);
    require(resumed.size()==1&&resumed.front().utc==first+240000,
            "RBU joined a validated clock across invalid PCM or failed fresh reacquisition");
    bool rejected=false;try {RbuDecoder bad({},200);}catch(const std::invalid_argument&) {rejected=true;}
    require(rejected,"Invalid RBU beat frequency accepted");
}
}
int main() {
    try {positive();clock_drift();negative();std::cout<<"RBU/RTZ phase-code calendar, timing and negative controls passed\n";}
    catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
    return 0;
}
