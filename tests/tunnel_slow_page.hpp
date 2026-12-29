#pragma once

#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/stream.hpp"
#include "datapump/tunnel/transmit.hpp"
#include "tunnel/repeated.hpp"
#include "search_fft.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <stdexcept>

// Offline, one locally scheduled reply window at a time. No received size
// or prefix selects a format, page coordinate, or allocation.
namespace slow_page {
using namespace datapump;
using namespace datapump::tunnel;
using C=std::complex<float>;
constexpr unsigned bank=25;
constexpr unsigned required_bits=8*page_minimum_observation_bytes;
constexpr unsigned sweep_bits=8*page_record_bytes;
constexpr unsigned width=samples_per_character;

struct Format {
    unsigned length,bits,label_base;
    unsigned header() const {return length-3*bits;}
    unsigned count() const {return sweep_bits/bits;}
    unsigned minimum() const {return (required_bits+bits-1)/bits;}
};
constexpr std::array<Format,7> formats{{
    {17,4,0},{32,8,10},{54,16,25},{64,16,15},{112,16,18},{128,32,21},{160,32,23}
}};

inline double exchange(unsigned length) {
    return exchange_seconds(bank,.35,true)-2.*(payload_bytes(bank,true)-length)/150.;
}

// Transmit the native pairs, starting with eight initialization rows and
// nineteen complete body symbols. Interleave 1:3 and advance the eighth
// opening by two symbols so the first 54 bytes suffice for a nano page.
// The remainder of the same sweep carries additional repair positions.
inline unsigned offset(unsigned byte) {
    unsigned pair=byte/2;
    if(pair==26||pair==28)pair=54-pair;
    const auto row=pair/4;
    return 2*(pair%4?20+pair-row-1:row)+byte%2;
}
inline unsigned fragment(const Record& record,unsigned slot,unsigned bits) {
    if(slot>=sweep_bits/bits)throw std::out_of_range("local page slot");
    unsigned result=0;
    for(unsigned i=0;i<bits;++i) {
        const auto bit=slot*bits+i;
        result|=unsigned((record[offset(bit/8)]>>(bit%8))&1u)<<i;
    }
    return result;
}

// A locally chosen slot never moves when a burst is missing. Only complete
// bytes enter the native joiner, with zero support for unobserved positions.
class Join {
    struct Cell {unsigned ordinal,byte;};
    std::array<Cell,page_record_bytes> where{};
    std::array<unsigned,page_record_bytes> mask{},value{};
    std::array<float,page_record_bytes> support{};
    Receiver rx;
public:
    explicit Join(std::string channel="0"):rx({},std::move(channel),bank,Search{.page=true}) {
        support.fill(1.f);
        for(unsigned i=0;i<20;++i)for(unsigned b=0;b<8;++b)
            where[record_byte_offset(bank,i,b,true)]={i,b};
    }
    std::optional<Message> add(unsigned slot,unsigned bits,unsigned data,float confidence=1) {
        if(!bits||bits>32||slot>=sweep_bits/bits||!(confidence>0&&confidence<=1))return {};
        rx.discontinuity();
        for(unsigned i=0;i<bits;++i) {
            const auto bit=slot*bits+i,at=offset(bit/8),k=bit%8;
            if(mask[at]&(1u<<k))continue;
            value[at]|=((data>>i)&1u)<<k;
            mask[at]|=1u<<k;
            support[at]=std::min(support[at],confidence);
            if(mask[at]!=255)continue;
            const auto cell=where[at];
            Stripe s;
            s.ordinal=cell.ordinal;s.data.resize(8);s.byte_confidence.resize(8);
            s.data[cell.byte]=std::uint8_t(value[at]);
            s.byte_confidence[cell.byte]=support[at];
            if(auto msg=rx.push_stripe(s))return msg;
        }
        return {};
    }
};

inline Bytes header(Format f,unsigned slot) {
    if(slot>=f.count())throw std::out_of_range("scheduled fragment");
    static const auto labels=[] {
        Bytes allowed;
        for(auto c:payload_alphabet()) {
            bool used=c==binary_alphabet()[0]||c==binary_alphabet()[1];
            for(auto d:rate_dividers)for(bool page:{false,true})used|=payload_sync(d,page)[3]==c;
            if(!used)allowed.push_back(c);
        }
        return allowed;
    }();
    Bytes out{'{','{','D',labels.at(f.label_base+slot/32),payload_alphabet()[slot%32]};
    const auto code=ordinal_symbols(slot,0,bank);
    out.insert(out.end(),code.begin(),code.begin()+f.header()-out.size());
    return out;
}

inline Bytes field(Format f,unsigned slot,unsigned value) {
    auto out=header(f,slot);
    // Slice three real 25x encoded rows. No rapid packed characters in DATA.
    std::array<std::uint8_t,8> bytes{};
    for(unsigned i=0;i<4;++i)bytes[i]=std::uint8_t(value>>(8*i));
    const auto native=encode_payload(bank,0,bytes,0,false,true);
    for(unsigned row=0;row<3;++row) {
        const auto first=native.begin()+payload_header_characters(bank,true)+64*row;
        out.insert(out.end(),first,first+f.bits);
    }
    return out;
}

// Locate a locally scheduled pilot and identity jointly. Correlation starts
// after the first bit of '{', which can be followed by a stuffed bit. No
// address, frame boundary, flags, payload value or checksum is supplied.
inline std::optional<Stripe> receive(Format f,unsigned slot,std::span<const float> pcm) {
    namespace fft=datapump::modem::detail::search_fft;
    constexpr auto skip=samples_per_bit;
    const auto extent=f.length*width-skip;
    if(pcm.size()<extent||pcm.size()>4*sample_rate||
       std::ranges::any_of(pcm,[](float x){return !std::isfinite(x)||std::abs(x)>1e6f;}))return {};
    const auto pilot=header(f,slot);
    const auto n=pilot.size()*width-skip,size=std::bit_ceil(pcm.size());
    const fft::FloatPlan plan(size);
    std::vector<C> x(size),kernel(size);
    std::vector<double> energy(pcm.size()+1);
    for(std::size_t i=0;i<pcm.size();++i) {
        x[i]=pcm[i];energy[i+1]=energy[i]+double(pcm[i])*pcm[i];
    }
    fft::fft(x,false,plan);
    double best=18.;
    bool polarity=false;
    std::size_t start=0;
    C phasor{};
    for(bool mark:{false,true}) {
        C phase{1,0};
        std::fill(kernel.begin(),kernel.end(),C{});
        std::size_t at=0;
        for(auto c:pilot) {
            const auto word=character_baseband(c,mark);
            for(auto sample:word) {
                if(at>=skip)kernel[at-skip]=phase*sample;
                ++at;
            }
            phase*=word.back()*word.back()*std::conj(word[width-2]);
        }
        fft::fft(kernel,false,plan);
        for(std::size_t i=0;i<size;++i)kernel[i]=x[i]*std::conj(kernel[i]);
        fft::fft(kernel,true,plan);
        for(std::size_t i=0;i+extent<=pcm.size();++i) {
            const auto e=energy[i+n]-energy[i];
            if(e<=1e-12)continue;
            const auto score=std::norm(kernel[i])/e;
            if(score>best) {
                best=score;polarity=mark;start=i;phasor=kernel[i]*phase;
            }
        }
    }
    const float mag=std::abs(phasor);
    if(!mag)return {};
    auto result=datapump::tunnel::detail::repeated_page_fragment(
        pcm.subspan(start+n,3*f.bits*width),f.bits,polarity,phasor/mag,2*mag/n);
    if(result) {
        result->start_sample=start;result->end_sample=start+extent;
        result->sync_score=float(best);
    }
    return result;
}
inline unsigned unpack(const Stripe& s) {
    unsigned value=0;
    for(unsigned i=0;i<s.data.size();++i)value|=unsigned(s.data[i])<<(8*i);
    return value;
}
} // namespace slow_page
