#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>

namespace datapump::legacy::detail::olivia {
// Independently implemented Walsh equations. Each symbol carries one bit
// from every character, diagonally interleaved and then Gray mapped.
inline constexpr std::uint64_t scrambler=0xE257E6D0291574ECULL;
inline constexpr std::uint64_t contestia_scrambler=0xEDB88320ULL;
using Tones=std::array<unsigned char,64>;
using SoftBlock=std::array<std::array<double,6>,64>;
inline Tones encode(std::span<const unsigned char> codes,bool contestia=false) {
    Tones tones{};
    const unsigned count=contestia?32:64,shift=contestia?5:13;
    const auto scramble=contestia?contestia_scrambler:scrambler;
    for(unsigned t=0;t<count;++t) {
        unsigned symbol=0;
        for(unsigned lane=0;lane<codes.size();++lane) {
            const unsigned c=codes[lane];
            const unsigned negative=(std::popcount((c&(count-1))&((count-1)^t))&1U)
                ^unsigned(c>=count)^unsigned((scramble>>((t+shift*lane)&(count-1)))&1U);
            symbol|=negative<<((lane+t)%codes.size());
        }
        tones[t]=static_cast<unsigned char>(symbol^(symbol>>1U));
    }
    return tones;
}
struct DecodedBlock {
    std::array<unsigned char,6> characters{};
    double confidence=1,separation=1,mean_magnitude=0,support=1;
};
inline DecodedBlock decode(const SoftBlock& bits,unsigned lanes,bool contestia=false) {
    DecodedBlock result;
    const unsigned count=contestia?32:64,shift=contestia?5:13;
    const auto scramble=contestia?contestia_scrambler:scrambler;
    for(unsigned lane=0;lane<lanes;++lane) {
        std::array<double,64> coefficients{};
        double magnitude=0,squared=0;
        for(unsigned t=0;t<count;++t) {
            const double bit=bits[t][(lane+t)%lanes];
            magnitude+=std::abs(bit);
            squared+=bit*bit;
            coefficients[t]=((scramble>>((t+shift*lane)&(count-1)))&1U)?-bit:bit;
        }
        result.mean_magnitude+=magnitude;
        // Fraction of equally weighted observations with the same effective
        // sample count. Near-zero weights must not confer full support.
        result.support=std::min(result.support,magnitude*magnitude/(count*squared+1e-30));
        // The row-parity adjustment expresses the protocol's reversed Walsh
        // time convention using an ordinary Sylvester butterfly transform.
        for(unsigned width=1;width<count;width*=2)
            for(unsigned base=0;base<count;base+=2*width)
                for(unsigned i=0;i<width;++i) {
                    const double a=coefficients[base+i],b=coefficients[base+i+width];
                    coefficients[base+i]=a+b;coefficients[base+i+width]=a-b;
                }
        unsigned strongest=0;
        for(unsigned i=1;i<count;++i)
            if(std::abs(coefficients[i])>std::abs(coefficients[strongest]))strongest=i;
        double runner_up=0;
        for(unsigned i=0;i<count;++i)if(i!=strongest)runner_up=std::max(runner_up,std::abs(coefficients[i]));
        const double signed_peak=(std::popcount(strongest)&1)?-coefficients[strongest]:coefficients[strongest];
        result.characters[lane]=static_cast<unsigned char>(strongest+(signed_peak<0?count:0));
        result.confidence=std::min(result.confidence,std::abs(signed_peak)/(magnitude+1e-30));
        result.separation=std::min(result.separation,(std::abs(signed_peak)-runner_up)/(magnitude+1e-30));
    }
    result.mean_magnitude/=count*lanes;
    return result;
}
}
