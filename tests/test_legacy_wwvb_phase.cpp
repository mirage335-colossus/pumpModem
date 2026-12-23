#include "datapump/legacy/wwvb_phase.hpp"
#include <array>
#include "legacy_time_check.hpp"
#include <cmath>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <random>
#include <string_view>
#include <vector>

using time_test::require;
using datapump::legacy::WwvbPhaseDecoder;
namespace {
// Time counter 8717610 is NIST section 4.3's 2016-07-28 21:30 UTC
// example. Frames below are independently expanded from the section 4.3
// parity equations and Table 1 placement, MSB first.
constexpr std::array<std::string_view,3> frames{
 "001110110100010100000100001010000001010001010100101100000000",
 "001110110100011101010100001010000001010001010110101100000000",
 "001110110100001011000100001010000001010001011000101100000000"
};
static_assert(frames[0].size()==60 && frames[1].size()==60 && frames[2].size()==60);
constexpr std::int64_t epoch=1469741400000LL;
// Counters 8942398 and 8942399 at the last two minutes of 2016.
// Use identical counters for the unannounced and warned boundary trials.
constexpr std::array<std::string_view,3> month_end{
 "001110110100011110000100010000011100110001111100101100000000",
 "001110110100010111010100010000011100110001111110101100000000",
 "001110110100011010000100010000011100110010000000101100000000"
};
void run(double detune,bool corrupt,bool noise_only,bool partial,bool agc=false,int dst=3,bool boundary=false) {
    const auto& words=boundary?month_end:frames;
    const auto start=boundary?1483228680000LL:epoch;
    std::vector<std::int64_t> times;
    std::vector<std::uint64_t> starts;
    WwvbPhaseDecoder decoder([&](double hz,datapump::legacy::TimeSource label,std::int64_t t,std::uint64_t s) {
        require(hz==1000); require(label==datapump::legacy::TimeSource::wwvb_pm);
        times.push_back(t); starts.push_back(s);
    });
    std::mt19937 random(71);
    std::normal_distribution<double> noise(0.,.10);
    // Start between symbol boundaries, or omit the start of the first frame.
    const int offset=partial?-12345:18960;
    constexpr double pi=std::numbers::pi;
    std::array<float,997> chunk{};
    unsigned used=0;
    const int length=120*8000+offset+1600+(partial?60*8000:0);
    for(int i=0;i<length;++i) {
        const int n=i-offset;
        double signal=0;
        if(n>=0&&!noise_only) {
            const int second=n/8000;
            const int f=second/60;
            if(f<3) {
                const int s=second%60, within=n%8000;
                const auto& word=words[f];
                int bit=word[s]-'0';
                if(corrupt&&s==15)bit^=1; // invalid parity in every frame
                // PM transitions 100 ms after the AM second; low amplitude
                // duration is 200, 500 or 800 ms depending on legacy data.
                int phase_second=second;
                if(within<800)phase_second--;
                if(phase_second>=0) {
                    const int pf=phase_second/60, ps=phase_second%60;
                    bit=words[pf][ps]-'0';
                    if(corrupt&&ps==15)bit^=1;
                    if(ps==39)bit=1; // Arbitrary reserved value in NIST's example.
                    if(ps==47||ps==48)bit=(dst>>(51-ps))&1;
                    if(ps>=50&&ps<=52)bit=(dst>>(52-ps))&1;
                }
                const int low_ms=(s==0||s%10==9)?800:((s%3)==0?500:200);
                const double amplitude=within<low_ms*8?(agc?.95:.143):1.;
                signal=amplitude*(bit?-1.:1.)*std::cos(2*pi*(1000+detune)*i/8000.+.63);
            }
        }
        chunk[used++]=float(signal+noise(random));
        if(used==chunk.size()) {decoder.push(chunk);used=0;}
    }
    decoder.push(std::span<const float>(chunk.data(),used));
    if(corrupt||noise_only||dst==7||(boundary&&dst!=8)) {require(times.empty());return;}
    require(!times.empty());
    require(times.front()==start+60000 || (partial&&times.front()==start+120000));
    const auto expected=std::int64_t(offset)+(times.front()-start)/60000*8000*60;
    require(std::abs(std::int64_t(starts.front())-expected)<500);
}
}
int main() {
    run(0,false,false,false);
    run(13.2,false,false,true);
    run(-7.4,false,false,false);
    run(4.2,false,false,false,true);
    run(0,false,false,false,false,8); // standard time
    run(0,false,false,false,false,7); // invalid status word
    run(0,false,false,false,false,8,true); // ordinary 60 s minute
    run(0,false,false,false,false,4,true); // warned leap
    run(0,false,false,false,false,25,true); // opposite direction
    run(3,true,false,false);
    run(0,false,true,false);
    std::cout<<"WWVB PM synthetic acquisition, detuning, partial capture and rejection passed\n";
}
