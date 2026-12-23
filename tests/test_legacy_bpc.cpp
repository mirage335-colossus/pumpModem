#include "datapump/legacy/bpc.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump::legacy;
namespace {
constexpr std::int64_t rate=8000;
using Digits=std::array<unsigned,19>;
struct Event {double frequency;TimeSource source;std::int64_t utc;std::uint64_t sample;};
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
Digits encode(std::chrono::sys_seconds local) {
    const auto days=std::chrono::floor<std::chrono::days>(local);
    const std::chrono::year_month_day date{days};
    const auto clock=std::chrono::hh_mm_ss{local-days};
    const unsigned hour=clock.hours().count(),minute=clock.minutes().count();
    const unsigned day=unsigned(date.day()),month=unsigned(date.month());
    const unsigned year=int(date.year())-2000,week=std::chrono::weekday{days}.iso_encoding();
    Digits d{};
    d[0]=clock.seconds().count()/20;
    d[2]=(hour%12)>>2;d[3]=hour%4;
    d[4]=minute>>4;d[5]=(minute>>2)&3;d[6]=minute&3;
    d[7]=week>>2;d[8]=week&3;d[9]=hour>=12?2:0;
    d[10]=day>>4;d[11]=(day>>2)&3;d[12]=day&3;
    d[13]=month>>2;d[14]=month&3;
    d[15]=(year>>4)&3;d[16]=(year>>2)&3;d[17]=year&3;
    d[18]=(year>>6)*2;
    unsigned p=0;
    for(unsigned i=0;i<9;++i)p+=std::popcount(d[i]);
    d[9]|=p&1;p=0;
    for(unsigned i=10;i<18;++i)p+=std::popcount(d[i]);
    d[18]|=p&1;
    return d;
}
std::vector<float> waveform(const std::vector<Digits>& frames,double carrier,
                            unsigned leading,bool noisy) {
    // Allow the decoder to select the best alignment after the final frame.
    std::vector<float> pcm(leading+frames.size()*20*rate+rate);
    double phase=.38;
    std::mt19937 rng(9042);
    std::normal_distribution<double> noise(0.,.015);
    for(std::size_t f=0;f<frames.size();++f) {
        for(unsigned s=0;s<20;++s) {
            const double reduced=s? .1*(1+frames[f][s-1]):0.;
            for(unsigned i=0;i<rate;++i) {
                const double amp=i<reduced*rate?.316227766:.9;
                phase+=2*std::numbers::pi*carrier/rate;
                pcm[leading+(f*20+s)*rate+i]=static_cast<float>(
                    amp*std::sin(phase)+(noisy?noise(rng):0.));
            }
        }
    }
    return pcm;
}
std::vector<Event> decode(const std::vector<float>& pcm,double carrier=1000.) {
    std::vector<Event> events;
    BpcDecoder decoder([&](double f,datapump::legacy::TimeSource name,std::int64_t utc,std::uint64_t n) {
        events.push_back({f,name,utc,n});
    },carrier);
    std::mt19937 rng(13);
    for(std::size_t i=0;i<pcm.size();) {
        const auto n=std::min<std::size_t>(1+rng()%509,pcm.size()-i);
        decoder.push(std::span(pcm).subspan(i,n));i+=n;
    }
    return events;
}
}
int main() {
    try {
        using namespace std::chrono;
        const auto published=std::chrono::sys_days{year{2004}/3/9}+hours{9}+minutes{15};
        // The example in the CN1667528A discussion, for 2004-03-09 09:15 CST.
        const std::string literal="0021033021021030101";
        Digits reference{};
        for(unsigned i=0;i<reference.size();++i)reference[i]=literal[i]-'0';
        check(encode(sys_seconds{published})==reference,"BPC published vector differs");
        const auto start=sys_seconds{sys_days{year{2026}/12/31}+hours{23}+minutes{59}+seconds{40}};
        std::vector<Digits> frames;
        for(int i=0;i<4;++i)frames.push_back(encode(start+seconds{20*i}));
        for(double hz:{350.,1000.,1234.5,2800.})for(bool noisy:{false,true}) {
            constexpr unsigned leading=1743;
            auto events=decode(waveform(frames,hz,leading,noisy),hz);
            check(events.size()==3,"BPC failed to decode three confirmed frames");
            for(unsigned i=0;i<events.size();++i) {
                const auto utc=duration_cast<milliseconds>((start+seconds{20*(i+1)}-hours{8}).time_since_epoch()).count();
                check(events[i].source==datapump::legacy::TimeSource::bpc&&events[i].utc==utc,"BPC UTC differs");
                const auto expected=static_cast<std::int64_t>(leading)+(i+1)*20*rate;
                check(std::abs(static_cast<std::int64_t>(events[i].sample)-expected)<80,
                    "BPC frame-edge timestamp differs");
            }
        }
        // Search around the configured beat rather than losing the
        // coherent-bin gain when the receiver is tuned a little off.
        for(double actual:{954.,1046.}) {
            const auto events=decode(waveform(frames,actual,1743,true),1000.);
            check(events.size()==3,"BPC off-tune beat failed acquisition");
            check(events.back().utc==duration_cast<milliseconds>((start+seconds{60}-hours{8}).time_since_epoch()).count(),
                "BPC off-tune calendar differs");
        }
        auto bad=frames;
        for(auto& f:bad)f[9]^=1;
        check(decode(waveform(bad,1000,0,false)).empty(),"BPC accepted bad parity");
        bad=frames;
        for(auto& f:bad)f[18]^=1;
        check(decode(waveform(bad,1000,0,false)).empty(),"BPC accepted bad date parity");
        bad=frames;
        for(auto& f:bad)f[8]^=2; // Even parity, wrong weekday.
        check(decode(waveform(bad,1000,0,false)).empty(),"BPC accepted wrong weekday");
        check(decode(waveform(frames,1300,0,false),1000).empty(),"BPC accepted off-frequency tone");
        check(decode(std::vector<float>(8000*80,0.f)).empty(),"BPC accepted silence");
        check(decode(waveform({frames[0]},1000,0,false)).empty(),"BPC accepted single frame");
        std::cout<<"BPC envelope, published vector, date rollover, timing and rejection passed\n";
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
