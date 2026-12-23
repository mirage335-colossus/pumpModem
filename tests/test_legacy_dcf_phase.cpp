#include "datapump/legacy/dcf_phase.hpp"
#include <array>
#include "legacy_time_check.hpp"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <string_view>
#include <vector>

using time_test::require;
using namespace std::chrono;
namespace {
constexpr int fs=8000;
// Independently specified first 64 chips from the published Galois example
// at https://en.wikipedia.org/wiki/DCF77#Phase_modulation .
constexpr std::string_view first="0000010001100001001110010101011000011011110100110111001000101000";
std::array<int,512> reference() {
    std::array<int,512> c{};
    for(unsigned i=0;i<first.size();++i)c[i]=first[i]-'0';
    // x^9 + x^5 + 1, expressed as a Fibonacci recurrence.
    for(unsigned i=first.size();i<c.size();++i)c[i]=c[i-5]^c[i-9];
    return c;
}
void bcd(std::array<int,60>& b,int start,int digits,int value) {
    for(int i=0;i<digits;++i) {
        int digit=value%10;value/=10;
        for(int j=0;j<4;++j)b[start+i*4+j]=(digit>>j)&1;
    }
}
std::array<int,60> frame(int minute,bool corrupt) {
    std::array<int,60> b{};
    for(int i=0;i<10;++i)b[i]=1;
    b[18]=1;b[20]=1; // CET, time code starts
    bcd(b,21,2,minute);
    bcd(b,29,2,12);
    bcd(b,36,1,23%10);
    b[41]=1; // day 23
    b[42]=1;b[43]=1;b[44]=0;
    bcd(b,45,1,2);b[49]=1; // December = 12
    bcd(b,50,2,26);
    for(auto [lo,hi]:std::array<std::pair<int,int>,3>{{{21,28},{29,35},{36,58}}})
        for(int i=lo;i<hi;++i)b[hi]^=b[i];
    if(corrupt)b[28]^=1;
    return b;
}
std::vector<float> signal(double hz,bool inverted,bool corrupt,bool tone_only=false,double noise=0) {
    auto code=reference();
    constexpr int lead=137,frames=3;
    std::vector<float> x(lead,0);
    std::uint32_t random=0x12345678;
    for(int m=0;m<frames;++m) {
        auto b=frame(34+m,corrupt);
        for(int s=0;s<60;++s)for(int n=0;n<fs;++n) {
            double t=double(n)/fs, phase=0;
            int chip=int((n-fs/5)/(double(fs)*120/77500));
            if(n>=fs/5&&chip>=0&&chip<512&&!tone_only) {
                bool neg=code[chip]^b[s]^int(inverted);
                phase=(neg?-1:1)*14.3*std::numbers::pi/180;
            }
            double amp=(s!=59&&t<(b[s]?0.2:0.1))?.15:1;
            double angle=2*std::numbers::pi*hz*(double(x.size())/fs)+.43+phase;
            random^=random<<13;random^=random>>17;random^=random<<5;
            const double disturbance=noise*(double(random)/4294967296.0*2-1);
            x.push_back(float(amp*std::cos(angle)+disturbance));
        }
    }
    return x;
}
void check(double hz,bool inverted,bool corrupt,bool tone_only,double noise=0) {
    auto x=signal(hz,inverted,corrupt,tone_only,noise);
    int count=0;
    datapump::legacy::DcfPhaseDecoder decoder([&](double carrier,datapump::legacy::TimeSource name,std::int64_t utc,std::uint64_t sample) {
        require(carrier==1000&&name==datapump::legacy::TimeSource::dcf_pm);
        auto first_expected=sys_days{year{2026}/December/23}+hours{11}+minutes{35};
        auto expected=duration_cast<milliseconds>(first_expected.time_since_epoch()).count()+count*60000;
        require(utc==expected);
        auto expected_sample=137ULL+120ULL*fs+count*60ULL*fs;
        require(std::abs(double(sample)-double(expected_sample))<=12);
        ++count;
    });
    for(std::size_t i=0;i<x.size();) {
        auto n=std::min<std::size_t>(7331,x.size()-i);
        decoder.push(std::span<const float>(x).subspan(i,n));i+=n;
    }
    require((corrupt||tone_only)?count==0:count>=1);
}
}
int main() {
    check(1000,false,false,false);
    check(1007.3,true,false,false);
    check(997.4,false,false,false,0.7);
    check(1000,false,true,false);
    check(1000,false,false,true);
    check(1000,false,false,true,1.5);
}
