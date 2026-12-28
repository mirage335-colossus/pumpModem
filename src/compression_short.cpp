#include "datapump/compression.hpp"
#include "datapump/speculation.h"
#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace datapump::compression {
namespace {
struct Code { unsigned value=0,length=0; };
constexpr std::string_view four_bit=" aknw301";
constexpr std::string_view six_bit="bcdefghijlmopqrstuvxyz2456789";
static_assert(four_bit.size()==8 && six_bit.size()==29);
constexpr std::uint8_t special_prefix=0xfb;
constexpr std::array<std::uint8_t,5> callsign{'a','b','3','p','i'};
constexpr Code callsign_code{0b1111101100,10};
static_assert(callsign_code.value==(special_prefix<<2)&&short_attachment_escape==callsign_code.value+1);

// One canonical table for counting, encoding and decoding. Keep the
// all-ones branch for literals so a partial word can still end in ones.
constexpr auto codes=[] {
    std::array<Code,256> result{};
    for(unsigned byte=0;byte<result.size();++byte)
        result[byte]={0xff00U|byte,short_max_bits_per_byte};
    const auto assign=[&](std::string_view bytes,unsigned first,unsigned length) {
        for(unsigned char byte:bytes)result[byte]={first++,length};
    };
    assign(four_bit,0,4);
    assign(six_bit,32,6);
    assign("/-",122,7);
    assign(".,:",0xf8,8);
    assign(";?!",0xfc,8);
    return result;
}();

// Counting and emitting must take exactly the same greedy matches.
Code next_code(std::span<const std::uint8_t>& input) {
    if(input.front()==callsign.front()&&input.size()>=callsign.size()&&
       std::equal(callsign.begin(),callsign.end(),input.begin())) {
        input=input.subspan(callsign.size());
        return callsign_code;
    }
    const auto result=codes[input.front()];
    input=input.subspan(1);
    return result;
}

// Direct lookup on a full-domain selector. A shorter final prefix is
// left-aligned for the lookup only. It still needs all of its own bits.
constexpr auto prefixes=[] {
    std::array<Code,256> table{};
    for(unsigned byte=0;byte<codes.size();++byte) {
        const auto [value,length]=codes[byte];
        if(length>8)continue;
        const auto suffix=8-length;
        for(unsigned i=0;i<(1U<<suffix);++i) {
            auto& entry=table[(value<<suffix)|i];
            if(entry.length)throw "overlapping short dictionary codes";
            entry={byte,length};
        }
    }
    return table;
}();
static_assert([] {
    for(unsigned first=0;first<prefixes.size();++first)
        if((prefixes[first].length==0)!=(first==special_prefix||first==0xff))return false;
    return true;
}());

class Reader {
    std::span<const std::uint8_t> input_;
    std::size_t position_=0;
    unsigned read(unsigned count) {
        if(input_.empty() || count>remaining())throw Error("truncated short prefix bit token");
        datapump_speculation_barrier();
        // The index helper preserves an address dependency through the load;
        // the bit mask also bounds dictionary selectors independently of the
        // earlier whole-input validation.
        unsigned value=0;
        for(unsigned bit=0;bit<count;++bit,++position_)
            value=(value<<1)|(input_[datapump_index_nospec(position_,input_.size())]&1U);
        return value;
    }
public:
    explicit Reader(std::span<const std::uint8_t> input):input_(input) {
        if(std::any_of(input.begin(),input.end(),[](auto bit){return bit>1;}))
            throw Error("short prefix input elements must be zero or one");
        datapump_speculation_barrier();
    }
    std::size_t remaining()const{return input_.size()-position_;}
    // Return either a byte or the distinct ten-bit callsign code.
    std::optional<unsigned> next() {
        const auto start=position_;
        if(remaining()<4)return {};
        const auto width=static_cast<unsigned>(std::min<std::size_t>(remaining(),8));
        const auto first=static_cast<std::uint8_t>(read(width)<<(8-width));
        const auto entry=prefixes[first];
        if(entry.length) {
            if(entry.length>width){position_=start;return {};}
            position_=start+entry.length;
            return static_cast<std::uint8_t>(entry.value);
        }
        if(first==special_prefix) {
            if(read(2)!=0)throw Error("reserved short dictionary token");
            return callsign_code.value;
        }
        if(remaining()<8){position_=start;return {};}
        const auto literal=static_cast<std::uint8_t>(read(8));
        if(codes[literal].length!=short_max_bits_per_byte)
            throw Error("noncanonical escaped short prefix byte");
        return literal;
    }
};
}

std::size_t short_bit_count(std::span<const std::uint8_t> input,std::size_t output_limit) {
    output_limit=std::min(output_limit,Bytes{}.max_size());
    std::size_t bit_count=0;
    while(!input.empty()) {
        const auto code=next_code(input);
        if(code.length>output_limit-bit_count)
            throw Error("short prefix bit output exceeds limit");
        bit_count+=code.length;
    }
    return bit_count;
}

Bytes encode_short_bits(std::span<const std::uint8_t> input,std::size_t output_limit) {
    Bytes result(short_bit_count(input,output_limit));std::size_t position=0;
    while(!input.empty()) {
        const auto code=next_code(input);
        for(unsigned bit=0;bit<code.length;++bit)
            result[position++]=static_cast<std::uint8_t>((code.value>>(code.length-bit-1))&1U);
    }
    return result;
}

ShortBitsDecoded decode_short_bits_with_ones_padding(std::span<const std::uint8_t> bits,
                                                     std::size_t output_limit,
                                                     std::size_t max_padding_bits) {
    Reader reader(bits);
    output_limit=std::min(output_limit,Bytes{}.max_size());
    ShortBitsDecoded result;
    result.data.reserve(std::min(output_limit,bits.size()/2));
    while(reader.remaining()) {
        const auto token=reader.next();
        if(!token) {
            const auto padding=reader.remaining();
            if(padding>max_padding_bits||
               !std::ranges::all_of(bits.last(padding),[](auto bit){return bit==1;}))
                throw Error("truncated short prefix bit token");
            break;
        }
        const bool expand=*token==callsign_code.value;
        if((expand?callsign.size():1)>output_limit-result.data.size())
            throw Error("short prefix decoded output exceeds limit");
        if(expand)result.data.insert(result.data.end(),callsign.begin(),callsign.end());
        else result.data.push_back(static_cast<std::uint8_t>(*token));
    }
    result.consumed_bits=bits.size()-reader.remaining();
    return result;
}

Bytes decode_short_bits(std::span<const std::uint8_t> bits,std::size_t output_limit) {
    return decode_short_bits_with_ones_padding(bits,output_limit,0).data;
}
}
