#pragma once

#include "datapump/tunnel/security.hpp"

#include "datapump/stream_codec.hpp"
#include <array>
#include <bitset>

namespace datapump::tunnel::page_code {

// Random initialization only. Two shortened (40,8) GF(256) lanes
// allow independent erasures of either byte. Any eight clean positions
// per lane suffice. No public equation includes message or body parity.
inline constexpr std::size_t per_sweep=page_initialization_bytes/2;
inline constexpr std::size_t rows=2*per_sweep,required=8,parity=rows-required;
static_assert(rows==40&&parity==32);

constexpr std::size_t offset(std::size_t i) {
    return i/per_sweep*page_record_bytes+2*(i%per_sweep);
}

constexpr std::size_t body_offset(std::size_t i) {
    return i+page_initialization_bytes*(1+i/(2*page_body_symbols));
}

// One initialization equation among each four 16-bit symbols. Dither
// its position to cover both single bursts and periodic interruptions.
// The 100x minimum train tolerates every phase of two lost in nine
// in addition to losing six replies on each horizon (erasures only).
constexpr std::size_t interleave(std::size_t byte,std::size_t stripe_width) {
    // One-symbol replies have a different outage geometry from pairs.
    // The 100x schedule retains ten opening rows through every phase
    // of one lost in six plus both 10% horizons at the shortest prefix.
    // See _ref/algorithms-matrixModem/tunnel-page-order.cpp.
    constexpr std::array<unsigned,20> slow{
        3,3,2,1,0,3,2,2,3,2,2,1,3,3,3,3,1,3,1,3
    };
    // With two symbols per reply, avoid losing too many opening
    // rows in the same periodic fade, including on a partial sweep.
    // See _ref/algorithms-matrixModem/tunnel-paired-order.cpp.
    constexpr std::array<unsigned,40> paired{
        1,3,0,1,0,0,2,2,2,3,2,2,2,2,1,1,1,1,1,1,
        3,1,0,0,1,3,2,0,3,2,0,1,0,2,1,3,1,0,3,2
    };
    constexpr std::array<unsigned,40> phase{
        3,1,0,1,2,0,0,2,2,1,2,0,2,0,3,3,1,3,1,3,
        3,1,0,2,1,3,2,0,3,2,0,1,0,2,1,3,1,0,3,2
    };
    const auto group=byte/8,position=byte%8/2;
    const auto row=stripe_width==2?slow[group]:stripe_width==4?paired[group]:phase[group];
    if(position==row)return offset(group)+byte%2;
    const auto body=3*group+position-(position>row);
    return body_offset(2*body+byte%2);
}

inline void encode(Record& record,const std::array<std::uint8_t,16>& nonce) {
    for(unsigned lane=0;lane<2;++lane) {
        Bytes data(required);
        for(unsigned j=0;j<required;++j)data[j]=nonce[2*j+lane];
        const auto code=fec::rs_encode(data,parity);
        for(unsigned i=0;i<rows;++i)record[offset(i)+lane]=code[i];
    }
}

inline bool decode(const Record& record,std::span<const std::size_t> erased,
                   std::array<std::uint8_t,16>& nonce) {
    std::bitset<page_coded_bytes> missing;
    for(auto i:erased) {
        if(i>=missing.size())return false;
        missing.set(i);
    }
    for(unsigned lane=0;lane<2;++lane) {
        Bytes code(rows);
        std::array<std::size_t,rows> positions{};
        std::size_t n=0;
        for(unsigned i=0;i<rows;++i) {
            const auto at=offset(i)+lane;
            if(missing[at])positions[n++]=i;
            else code[i]=record[at];
        }
        if(n>parity)return false;
        try {fec::rs_correct(code,parity,std::span(positions).first(n));}
        catch(const Error&) {return false;}
        for(unsigned j=0;j<required;++j)nonce[2*j+lane]=code[j];
    }
    return true;
}
} // namespace datapump::tunnel::page_code
