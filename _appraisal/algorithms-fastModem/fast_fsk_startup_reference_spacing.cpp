// Theoretical reference, independent of receiver implementation.
// Build: c++ -std=c++20 -O2 fast_fsk_startup_reference_spacing.cpp -o spacing
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <numeric>

namespace {

using Lines=std::array<int,4>;

struct Witness {
    long double power=std::numeric_limits<long double>::infinity();
    long double delay_ms=0.L;
    std::array<int,3> weak_lines{};
};

long double wrapped(long double cycles) {
    return cycles-std::floor(cycles);
}

Witness weakest_pair(const Lines& lines,long double minimum_ms,long double maximum_ms) {
    constexpr auto symbol_ms=32.L;
    const auto minimum=minimum_ms/symbol_ms;
    const auto maximum=maximum_ms/symbol_ms;
    Witness worst;
    for(unsigned omitted=0;omitted<lines.size();++omitted) {
        std::array<int,3> triple{};
        for(unsigned index=0,kept=0;index<lines.size();++index)
            if(index!=omitted)triple[kept++]=lines[index];
        const auto assess=[&](long double delay) {
            std::array phase{wrapped(triple[0]*delay),wrapped(triple[1]*delay),wrapped(triple[2]*delay)};
            std::ranges::sort(phase);
            const auto arc=1.L-std::max({phase[1]-phase[0],phase[2]-phase[1],1.L+phase[0]-phase[2]});
            const auto power=1.L-std::cos(std::numbers::pi_v<long double>*arc);
            if(power<worst.power)worst={power,delay*symbol_ms,triple};
        };
        assess(minimum);
        assess(maximum);
        // Between phase-order crossings the gaps are affine in delay.
        // One minus their maximum is concave, so its minimum is an endpoint.
        for(unsigned left=0;left<triple.size();++left)
            for(unsigned right=left+1;right<triple.size();++right) {
                const auto difference=triple[right]-triple[left];
                for(int turns=static_cast<int>(std::ceil(minimum*difference));turns<=maximum*difference;++turns)
                    assess(static_cast<long double>(turns)/difference);
            }
    }
    return worst;
}

bool avoids_interior_triple_nulls(const Lines& lines) {
    for(unsigned i=0;i<lines.size();++i)
        for(unsigned j=i+1;j<lines.size();++j)
            for(unsigned k=j+1;k<lines.size();++k)
                if(std::gcd(lines[j]-lines[i],lines[k]-lines[i])!=1)return false;
    return true;
}

void show(const Lines& lines,const Witness& witness) {
    std::cout<<"frequency_offsets_in_31.25_Hz_steps=";
    for(auto line:lines)std::cout<<' '<<line;
    std::cout<<"\nmin_second_largest_power_over_ray_power="<<witness.power
             <<" delay_ms="<<witness.delay_ms<<" three_weak_lines=";
    for(auto line:witness.weak_lines)std::cout<<' '<<line;
    std::cout<<'\n';
}

unsigned known_word_distance(unsigned tones) {
    constexpr std::array<unsigned,28> public_word{
        3,2,0,0,0,2,0,1,1,1,2,1,0,3,3,3,1,3,0,2,2,2,3,2,0,3,0,1};
    constexpr unsigned group=public_word.size()+16;
    unsigned minimum=2*public_word.size();
    const auto map=[&](unsigned tone) {return tones==2?tone/2:tone;};
    for(unsigned shift=0;shift<group;++shift) {
        unsigned distance=0;
        for(unsigned index=0;index<public_word.size();++index) {
            const auto ordinary=(index+shift)%group;
            if(ordinary>=public_word.size())continue;  // DATA can match either word.
            const auto wanted=map(public_word[index]);
            const auto received=map(public_word[ordinary]);
            distance+=(wanted!=received)+(tones-1-wanted!=received);
        }
        minimum=std::min(minimum,distance);
    }
    return minimum;
}

}

int main() {
    std::cout<<std::setprecision(12);
    const Lines original{0,8,112,120};
    show(original,weakest_pair(original,4.L,4.L));
    Lines best{};
    Witness best_witness{0.L,0.L,{}};
    for(int low=8;low<=13;++low)
        for(int high=108;high<=118;++high)
            for(int spaced=8;spaced<=13;++spaced) {
                const Lines candidate{0,low,high,high+spaced};
                if(!avoids_interior_triple_nulls(candidate))continue;
                const auto witness=weakest_pair(candidate,.25L,31.75L);
                if(witness.power>best_witness.power) {best=candidate;best_witness=witness;}
            }
    show(best,best_witness);
    std::cout<<"min_power_at_1_ms="<<weakest_pair(best,1.L,1.L).power
             <<" min_power_at_4_ms="<<weakest_pair(best,4.L,4.L).power<<'\n';
    // For the winning grid and its {0,8,117} triple the worst witness has
    // delay/32=44/117 and a weak-arc center of 1/234 cycles. Refer the four
    // legal frequencies 3953.125 through 4046.875 Hz to 2015.625 Hz.
    if(best==Lines{0,8,109,117}) {
        std::cout<<"same_channel_legal_tone_power=";
        for(int tone=62;tone<=65;++tone)
            std::cout<<' '<<1.L-std::cos(2.L*std::numbers::pi_v<long double>*(tone*44.L/117.L-1.L/234.L));
        std::cout<<'\n';
    }
    for(const auto tones:{2U,4U})
        std::cout<<"ordinary_calendar_minimum_known_violations tones="<<tones
                 <<" violations="<<known_word_distance(tones)<<'\n';
}
