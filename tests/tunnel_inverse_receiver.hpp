#pragma once

// Experimental fixed-tone receiver for inverse Bell 202 payload codewords.
// It receives a pilot-aligned interval, never a transmitted byte or true start.
#include "tunnel/sonate_history.hpp"

#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numbers>
#include <span>
#include <stdexcept>

namespace datapump::tunnel::inverse_test {

namespace sonate = datapump::tunnel::sonate;
using Complex = std::complex<float>;

inline constexpr std::array<unsigned,8> lengths{11,11,10,11,11,11,10,11};
inline constexpr std::array residuals{-8.f,-4.f,0.f,4.f,8.f};
inline constexpr unsigned rate=sonate::sample_rate;
inline constexpr unsigned character_width=sonate::width;
inline constexpr unsigned training=sonate::training;

struct Grid {
    double center=1200.;
    double spacing=1.;
};

// Reversing the entering NRZI state complements every Bell tone. Its
// first harmonic reflects through 1700 Hz. Independent audio polarity
// reversal conjugates RF and swaps the two signs of this frequency.
inline double frequency(Grid g,unsigned length,unsigned nibble,bool mark) {
    if((length!=10&&length!=11)||nibble>=16||!std::isfinite(g.center)||
       !std::isfinite(g.spacing)||g.spacing<=0||g.center<=0)
        throw std::invalid_argument("Invalid inverse Bell symbol frequency");
    const double upper=g.center+(double(nibble)-7.5)*g.spacing*(150./length);
    return mark?upper:3400.-upper;
}

struct Lines {
    std::array<float,16> upper{};
    std::array<float,16> lower{};
};

// A rectangular coherent sum at one predeclared RF line. The mark selects
// the candidate's Bell orientation; both complex IF sidebands are measured.
// The pilot measures a Bell offset. Apply it to the magnitude of the
// modulation frequency, so the two RF sides move in opposite directions.
// A separate outer RF residual translates both signed frequencies together.
inline Lines lines(std::span<const Complex> symbol,unsigned sample_rate,float tone_hz,
                   bool mark,Grid grid,float residual=0) {
    if((sample_rate!=12000&&sample_rate!=48000)||
       (symbol.size()!=800&&symbol.size()!=880&&symbol.size()!=3200&&symbol.size()!=3520)||
       !std::isfinite(tone_hz)||std::abs(tone_hz)>100.||
       !std::isfinite(residual)||std::abs(residual)>100.)
        throw std::invalid_argument("Invalid inverse Bell symbol samples");
    const unsigned length=unsigned(symbol.size()*150/sample_rate);
    if(length!=10&&length!=11)throw std::invalid_argument("Invalid inverse symbol duration");
    const auto valid=[&](double f) {
        return f>=sonate::lower_sideband_hz&&f<=sonate::upper_sideband_hz&&
               std::abs(double(tone_hz)+f)+std::abs(residual)<double(sample_rate)*.5;
    };
    Lines out;

    std::array<std::complex<float>,16> upper_step{},lower_step{},upper_phase{},lower_phase{};
    for(unsigned n=0;n<16;++n) {
        const double f=frequency(grid,length,n,mark);
        if(!valid(f))
            throw std::invalid_argument("Inverse FSK line is outside the receiver passband");
        const float turn=2*std::numbers::pi_v<float>/float(sample_rate);
        const float offset=float(f)+tone_hz;
        upper_step[n]=std::polar(1.f,-turn*(residual+offset));
        lower_step[n]=std::polar(1.f,-turn*(residual-offset));
        upper_phase[n]=lower_phase[n]={1.f,0.f};
    }
    std::array<std::complex<float>,16> u{},l{};
    for(std::size_t i=0;i<symbol.size();++i) {
        if(!std::isfinite(symbol[i].real())||!std::isfinite(symbol[i].imag()))
            throw std::invalid_argument("Inverse FSK symbol contains a nonfinite sample");
        for(unsigned n=0;n<16;++n) {
            u[n]+=symbol[i]*upper_phase[n];
            l[n]+=symbol[i]*lower_phase[n];
            upper_phase[n]*=upper_step[n];
            lower_phase[n]*=lower_step[n];
        }
    }
    const float scale=1.f/float(symbol.size());
    for(unsigned n=0;n<16;++n) {
        out.upper[n]=std::norm(u[n])*scale*scale;
        out.lower[n]=std::norm(l[n])*scale*scale;
    }
    return out;
}

// Score each byte against two successive FSK nibbles. The fixed field has
// 86 coded characters after its common ten-character pilot. Two symbols of
// 11,11 / 10,11 / 11,11 / 10,11 characters fill the four Rapid lanes.
inline sonate::MatchedRanks detect(std::span<const Complex> baseband,float tone_hz,
                                   bool pilot_mark,Grid grid,bool sweep=false) {
    if(baseband.size()!=sonate::extent||!std::isfinite(tone_hz)||std::abs(tone_hz)>100.)
        throw std::invalid_argument("Invalid inverse FSK Rapid field interval");
    constexpr std::array<unsigned,5> lane_begin{0,22,43,65,86};
    sonate::MatchedRanks result;
    for(float rf:residuals) {
        if(!sweep&&rf!=0)continue;
        std::array<Lines,8> measures{};
        unsigned offset=0;
        for(unsigned symbol=0;symbol<lengths.size();++symbol) {
            const auto count=lengths[symbol]*character_width;
            const auto at=training+offset*character_width;
            measures[symbol]=lines(baseband.subspan(at,count),rate,tone_hz,pilot_mark,grid,rf);
            offset+=lengths[symbol];
        }
        if(offset!=lane_begin.back())throw std::logic_error("Inverse Rapid symbol geometry changed");

        // Choose the offset after combining both nibbles and, for the
        // paired ranking, both RF sides. Separate maxima would give each
        // byte several mutually incompatible carrier frequencies.
        for(unsigned lane=0;lane<4;++lane) {
            const auto& a=measures[2*lane];
            const auto& b=measures[2*lane+1];
            const unsigned start=training+lane_begin[lane]*character_width;
            for(unsigned value=0;value<256;++value) {
                const auto hi=value>>4,lo=value&15u;
                const float upper=a.upper[hi]+b.upper[lo];
                const float lower=a.lower[hi]+b.lower[lo];
                const auto keep=[&](sonate::Ranked& rank,float power) {
                    auto& h=rank.hits[value];
                    if(power>h.vote)h={power,start,unsigned(pilot_mark),rf};
                };
                keep(result.character[lane],upper);
                keep(result.half[lane],lower);
                keep(result.lane[lane],upper+lower);
            }
        }
    }
    return result;
}

} // namespace datapump::tunnel::inverse_test
