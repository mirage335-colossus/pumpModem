#include "datapump/legacy/wwvb_extended.hpp"
#include "datapump/legacy/wwvb_phase.hpp"
#include <array>
#include "legacy_time_check.hpp"
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <random>
#include <string>
#include <string_view>
#include <type_traits>

using time_test::require;
using datapump::legacy::WwvbExtendedDecoder;
using datapump::legacy::WwvbExtendedObservation;
using datapump::legacy::wwvb_extended_description;
static_assert(std::is_trivially_copyable_v<WwvbExtendedObservation> && sizeof(WwvbExtendedObservation)<=24);
namespace {
// NIST rev 1.01 Figure 8 and Table 12. Check the generated sequence against
// the published first 42 bits of both example symbols before using it.
std::string prbs() {
    std::string s="1111111";
    for(unsigned i=0;i<127;++i)
        s+=char('0'+((s[i]-'0')^(s[i+1]-'0')^(s[i+2]-'0')^(s[i+5]-'0')));
    return s.substr(1,127);
}
constexpr std::string_view timing=
    "1101000111" "0101100101" "1001101110" "0011000010"
    "1101001110" "1001010100" "0010111000" "1011010110"
    "1101111111" "1000000100" "100100";
void run(unsigned index,std::string_view expected,bool bad_middle=false,bool bad_mirror=false,bool noise=false) {
    auto base=prbs();
    require(base.substr(0,42)=="111111001101101010100010010011001111000111");
    require((base.substr(1)+base.substr(0,1)).substr(0,42)=="111110011011010101000100100110011110001110");
    std::string sequence=base.substr(index-1)+base.substr(0,index-1);
    std::string frame=sequence+std::string(timing)+std::string(sequence.rbegin(),sequence.rend());
    require(frame.size()==360);
    if(bad_middle)for(unsigned i=127;i<233;++i)frame[i]=frame[i]=='0'?'1':'0'; // invert timing only
    if(bad_mirror)for(unsigned i=233;i<360;++i)frame[i]=frame[i]=='0'?'1':'0';
    unsigned reports=0;
    WwvbExtendedDecoder decoder([&](double hz,WwvbExtendedObservation observation) {
        require(hz==1000);
        require(wwvb_extended_description(observation)==expected);
        ++reports;
    });
    std::mt19937 rng(17);
    std::normal_distribution<double> random(0,.08);
    // Start 370 ms before the first PM symbol; samples arrive at 100 Hz.
    for(unsigned i=0;i<36420;++i) {
        double value=0;
        if(i>=37&&i<36037&&!noise) {
            unsigned j=i-37;
            value=frame[j/100]=='1'?-1.:1.;
            // Simulate AM overlay outside the high-power sample interval.
            if(j%100<20)value*=.143;
        }
        decoder.push(std::polar(1.,.71)*value+std::complex<double>(random(rng),random(rng)));
    }
    require(reports==((bad_middle||bad_mirror||noise)?0u:1u));
    if(index==46) {
        // Exercise the actual phase tracker and separate no-date callback,
        // including an arbitrary capture boundary and 3 Hz tuning error.
        unsigned partial=0;
        datapump::legacy::WwvbPhaseDecoder receiver(
            [](auto...){require(false);},1000.,[&](double,WwvbExtendedObservation observation) {
                require(wwvb_extended_description(observation)==expected);++partial;
            });
        std::array<float,80> pcm{};
        for(int block=0;block<36420;++block) {
            const int j=block-37;
            const double bit=j<0||j>=36000?0.:(frame[j/100]=='1'?-1.:1.);
            for(int i=0;i<80;++i) {
                const double phase=2*std::numbers::pi*1003*(block*80+i)/8000.;
                pcm[i]=float(bit*std::cos(phase)+random(rng));
            }
            receiver.push(pcm);
        }
        require(partial==1);
    }
}
}
int main() {
    run(1,"WWVB PM extended candidate 00:10 UTC, DST off");
    run(46,"WWVB PM extended candidate 11:10 UTC, DST on");
    run(97,"WWVB PM extended candidate 04:10 UTC, DST starts today");
    run(124,"WWVB PM extended candidate 10:40 UTC, DST ends today");
    run(1,"",true);
    run(1,"",false,true);
    run(1,"",false,false,true);
    std::cout<<"WWVB extended synthetic candidates and rejection passed\n";
}
