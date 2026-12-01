#include "legacy_line_codes.hpp"
#include "datapump/types.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <vector>

namespace datapump::fast::detail {
namespace {
constexpr std::array<std::uint8_t,32> six_negative{
    0b100111,0b011101,0b101101,0b110001,0b110101,0b101001,0b011001,0b111000,
    0b111001,0b100101,0b010101,0b110100,0b001101,0b101100,0b011100,0b010111,
    0b011011,0b100011,0b010011,0b110010,0b001011,0b101010,0b011010,0b111010,
    0b110011,0b100110,0b010110,0b110110,0b001110,0b101110,0b011110,0b101011};
constexpr std::array<std::uint8_t,32> six_positive{
    0b011000,0b100010,0b010010,0b110001,0b001010,0b101001,0b011001,0b000111,
    0b000110,0b100101,0b010101,0b110100,0b001101,0b101100,0b011100,0b101000,
    0b100100,0b100011,0b010011,0b110010,0b001011,0b101010,0b011010,0b000101,
    0b001100,0b100110,0b010110,0b001001,0b001110,0b010001,0b100001,0b010100};
constexpr std::array<std::uint8_t,8> four_negative{
    0b1011,0b1001,0b0101,0b1100,0b1101,0b1010,0b0110,0b1110};
constexpr std::array<std::uint8_t,8> four_positive{
    0b0100,0b0110,0b1010,0b0011,0b0010,0b0101,0b1001,0b0001};
struct Encoded10 {std::uint16_t bits; int disparity;};
int disparity(std::uint32_t bits,unsigned width) {
    return 2*std::popcount(bits)-static_cast<int>(width);
}
Encoded10 encode_8b10b(unsigned value,int rd) {
    const unsigned x=value&31U,y=value>>5;
    const auto six=rd<0?six_negative[x]:six_positive[x];
    const int after_six=rd+disparity(six,6);
    auto four=after_six<0?four_negative[y]:four_positive[y];
    if(y==7 && ((after_six<0&&(x==17||x==18||x==20))||
                (after_six>0&&(x==11||x==13||x==14))))
        four=after_six<0?0b0111:0b1000;
    const auto bits=static_cast<std::uint16_t>((six<<4)|four);
    return {bits,after_six+disparity(four,4)};
}
struct EightTenDecodeTable {
    // Direct hard-symbol lookup for each entering running-disparity state.
    std::array<std::array<std::int16_t,1024>,2> values{};
    std::array<std::array<std::int8_t,1024>,2> next_disparity{};
    EightTenDecodeTable() {
        for(auto& row:values)row.fill(-1);
        for(unsigned state=0;state<2;++state)for(unsigned value=0;value<256;++value) {
            const auto encoded=encode_8b10b(value,state?1:-1);
            auto& slot=values[state][encoded.bits];
            if(slot>=0&&slot!=static_cast<std::int16_t>(value))slot=-2;
            else slot=static_cast<std::int16_t>(value);
            next_disparity[state][encoded.bits]=static_cast<std::int8_t>(encoded.disparity);
        }
    }
};
const EightTenDecodeTable& eight_ten_table() {static const EightTenDecodeTable table;return table;}

bool valid_rll(std::uint32_t bits,unsigned width) {
    int last=-1;
    for(unsigned i=0;i<width;++i)if((bits>>(width-1-i))&1U) {
        if(last>=0) {const auto zeros=static_cast<int>(i)-last-1;if(zeros<2||zeros>10)return false;}
        last=static_cast<int>(i);
    }
    return true;
}
constexpr std::array<std::uint8_t,4> efm_merge_candidates{0b000,0b001,0b010,0b100};
int dsv_delta(std::uint32_t bits,unsigned width) {
    return 2*std::popcount(bits)-static_cast<int>(width);
}
bool contains_sync_header(std::uint32_t bits,unsigned width) {
    constexpr std::uint32_t sync_header=0x801002U;
    for(unsigned offset=0;offset+24<=width;++offset)
        if(((bits>>(width-offset-24))&0xffffffU)==sync_header)return true;
    return false;
}
std::uint8_t efm_merge(std::uint16_t left,std::uint16_t right,int dsv) {
    int best_absolute_dsv=std::numeric_limits<int>::max();
    bool best_has_transition=false;
    std::uint8_t best=0;
    bool found=false;
    for(const auto merge:efm_merge_candidates) {
        const auto candidate=(std::uint32_t(left)<<17)|(std::uint32_t(merge)<<14)|right;
        if(!valid_rll(candidate,31)||contains_sync_header(candidate,31))continue;
        const auto resulting_dsv=dsv+dsv_delta(merge,3)+dsv_delta(right,14);
        const auto absolute_dsv=std::abs(resulting_dsv);
        const bool has_transition=merge!=0;
        if(!found||absolute_dsv<best_absolute_dsv||
           (absolute_dsv==best_absolute_dsv&&has_transition&&!best_has_transition)) {
            found=true;best_absolute_dsv=absolute_dsv;best_has_transition=has_transition;best=merge;
        }
    }
    if(!found)throw Error("ECMA-130 EFM merge state has no legal 3-bit selection");
    return best;
}
// ECMA-130:1996 Annex D, Table D.1, transcribed from the locally rendered
// normative table. The standard sends the most significant channel bit first.
struct EfmTable {
    std::array<std::uint16_t,256> words{{
        0x1220, 0x2100, 0x2420, 0x2220, 0x1100, 0x0110, 0x0420, 0x0900,
        0x1240, 0x2040, 0x2440, 0x2240, 0x1040, 0x0040, 0x0440, 0x0840,
        0x2020, 0x2080, 0x2480, 0x0820, 0x1080, 0x0080, 0x0480, 0x0880,
        0x1210, 0x2010, 0x2410, 0x2210, 0x1010, 0x0210, 0x0410, 0x0810,
        0x0020, 0x2108, 0x0220, 0x0920, 0x1108, 0x0108, 0x1020, 0x0908,
        0x1248, 0x2048, 0x2448, 0x2248, 0x1048, 0x0048, 0x0448, 0x0848,
        0x0100, 0x2088, 0x2488, 0x2110, 0x1088, 0x0088, 0x0488, 0x0888,
        0x1208, 0x2008, 0x2408, 0x2208, 0x1008, 0x0208, 0x0408, 0x0808,
        0x1224, 0x2124, 0x2424, 0x2224, 0x1124, 0x0024, 0x0424, 0x0924,
        0x1244, 0x2044, 0x2444, 0x2244, 0x1044, 0x0044, 0x0444, 0x0844,
        0x2024, 0x2084, 0x2484, 0x0824, 0x1084, 0x0084, 0x0484, 0x0884,
        0x1204, 0x2004, 0x2404, 0x2204, 0x1004, 0x0204, 0x0404, 0x0804,
        0x1222, 0x2122, 0x2422, 0x2222, 0x1122, 0x0022, 0x1024, 0x0922,
        0x1242, 0x2042, 0x2442, 0x2242, 0x1042, 0x0042, 0x0442, 0x0842,
        0x2022, 0x2082, 0x2482, 0x0822, 0x1082, 0x0082, 0x0482, 0x0882,
        0x1202, 0x0248, 0x2402, 0x2202, 0x1002, 0x0202, 0x0402, 0x0802,
        0x1221, 0x2121, 0x2421, 0x2221, 0x1121, 0x0021, 0x0421, 0x0921,
        0x1241, 0x2041, 0x2441, 0x2241, 0x1041, 0x0041, 0x0441, 0x0841,
        0x2021, 0x2081, 0x2481, 0x0821, 0x1081, 0x0081, 0x0481, 0x0881,
        0x1201, 0x2090, 0x2401, 0x2201, 0x1090, 0x0201, 0x0401, 0x0890,
        0x0221, 0x2109, 0x1110, 0x0121, 0x1109, 0x0109, 0x1021, 0x0909,
        0x1249, 0x2049, 0x2449, 0x2249, 0x1049, 0x0049, 0x0449, 0x0849,
        0x0120, 0x2089, 0x2489, 0x0910, 0x1089, 0x0089, 0x0489, 0x0889,
        0x1209, 0x2009, 0x2409, 0x2209, 0x1009, 0x0209, 0x0409, 0x0809,
        0x1120, 0x2111, 0x2490, 0x0224, 0x1111, 0x0111, 0x0490, 0x0911,
        0x0241, 0x2101, 0x0244, 0x0240, 0x1101, 0x0101, 0x0090, 0x0901,
        0x0124, 0x2091, 0x2491, 0x2120, 0x1091, 0x0091, 0x0491, 0x0891,
        0x1211, 0x2011, 0x2411, 0x2211, 0x1011, 0x0211, 0x0411, 0x0811,
        0x1102, 0x0102, 0x2112, 0x0902, 0x1112, 0x0112, 0x1022, 0x0912,
        0x2102, 0x2104, 0x0249, 0x0242, 0x1104, 0x0104, 0x0422, 0x0904,
        0x0122, 0x2092, 0x2492, 0x0222, 0x1092, 0x0092, 0x0492, 0x0892,
        0x1212, 0x2012, 0x2412, 0x2212, 0x1012, 0x0212, 0x0412, 0x0812,
    }};
    std::array<std::int16_t,1U<<14> inverse{};
    EfmTable() {
        inverse.fill(-1);
        for(unsigned value=0;value<words.size();++value) {
            if(inverse[words[value]]!=-1)throw Error("ECMA-130 EFM codeword table is not unique");
            inverse[words[value]]=static_cast<std::int16_t>(value);
        }
    }
};
const EfmTable& efm_table() {static const EfmTable table;return table;}
std::size_t bytes_in(std::size_t bits) {
    if(bits%8)throw Error("Fast line-code input must contain whole octets");
    return bits/8;
}
std::uint8_t collect_byte(std::span<const std::uint8_t> input,std::size_t offset) {
    unsigned value=0;
    for(unsigned i=0;i<8;++i) {
        if(input[offset+i]>1)throw Error("Fast line-code input is not binary");
        value=(value<<1)|input[offset+i];
    }
    return static_cast<std::uint8_t>(value);
}
std::uint16_t soft_word(std::span<const float> input,std::size_t offset,unsigned width) {
    std::uint16_t bits=0;
    for(unsigned i=0;i<width;++i)if(input[offset+i]>0)bits|=static_cast<std::uint16_t>(1U<<(width-1-i));
    return bits;
}
}

void encode_legacy_line_code(LineCode code,std::span<const std::uint8_t> input,
                             std::span<std::uint8_t> output) {
    const auto count=bytes_in(input.size());
    const unsigned width=code==LineCode::eight_b_ten_b?10:code==LineCode::efm?17:0;
    if(!width||output.size()!=count*width)throw Error("Invalid Fast line-code output geometry");
    if(code==LineCode::eight_b_ten_b) {
        int rd=-1;
        for(std::size_t i=0;i<count;++i) {
            const auto encoded=encode_8b10b(collect_byte(input,i*8),rd);rd=encoded.disparity;
            for(unsigned bit=0;bit<10;++bit)output[i*10+bit]=static_cast<std::uint8_t>((encoded.bits>>(9-bit))&1U);
        }
        return;
    }
    const auto& table=efm_table();
    int dsv=0;
    std::uint16_t previous=0;
    for(std::size_t i=0;i<count;++i) {
        const auto value=collect_byte(input,i*8);
        const auto word=table.words[value];
        const auto merge=i==0?std::uint8_t{0}:efm_merge(previous,word,dsv);
        for(unsigned bit=0;bit<3;++bit)output[i*17+bit]=static_cast<std::uint8_t>((merge>>(2-bit))&1U);
        for(unsigned bit=0;bit<14;++bit)output[i*17+3+bit]=static_cast<std::uint8_t>((word>>(13-bit))&1U);
        dsv+=dsv_delta(merge,3)+dsv_delta(word,14);
        previous=word;
    }
}

void decode_legacy_line_code(LineCode code,std::span<const float> input,
                             std::span<float> output) {
    const unsigned width=code==LineCode::eight_b_ten_b?10:code==LineCode::efm?17:0;
    if(!width||input.size()%width||output.size()!=input.size()/width*8)
        throw Error("Invalid Fast line-code decoder geometry");
    const auto count=input.size()/width;
    std::fill(output.begin(),output.end(),0.F);
    if(code==LineCode::eight_b_ten_b) {
        const auto& table=eight_ten_table();
        int rd=-1;bool disparity_known=true;
        for(std::size_t i=0;i<count;++i) {
            auto begin=input.begin()+static_cast<std::ptrdiff_t>(i*10);
            auto end=begin+10;
            const auto finite=std::all_of(begin,end,[](float value){return std::isfinite(value);});
            const auto reliability=std::min_element(begin,end,[](float a,float b){return std::abs(a)<std::abs(b);});
            if(!finite||*reliability==0.F) {
                disparity_known=false;
                continue;
            }
            const auto received=soft_word(input,i*10,10);
            int state=rd<0?0:1;
            int value=disparity_known?table.values[state][received]:-1;
            int next=value>=0?table.next_disparity[state][received]:0;
            if(!disparity_known) {
                const auto negative=table.values[0][received],positive=table.values[1][received];
                if(negative>=0&&positive<0) {value=negative;next=table.next_disparity[0][received];}
                else if(positive>=0&&negative<0) {value=positive;next=table.next_disparity[1][received];}
                else if(negative>=0&&negative==positive&&table.next_disparity[0][received]==table.next_disparity[1][received]) {
                    value=negative;next=table.next_disparity[0][received];
                }
            }
            if(value<0) {disparity_known=false;continue;}
            disparity_known=true;rd=next;
            const auto confidence=std::abs(*reliability);
            for(unsigned bit=0;bit<8;++bit)output[i*8+bit]=((static_cast<unsigned>(value)>>(7-bit))&1U)?confidence:-confidence;
        }
        return;
    }
    const auto& table=efm_table();
    int dsv=0;bool dsv_known=true;
    std::uint16_t previous=0;
    for(std::size_t i=0;i<count;++i) {
        const auto received_merge=soft_word(input,i*17,3);
        const auto received=soft_word(input,i*17+3,14);
        const auto value=table.inverse[received];
        if(value<0){dsv_known=false;continue;}
        const auto begin=input.begin()+static_cast<std::ptrdiff_t>(i*17);
        const auto reliability=std::min_element(begin,begin+17,[](float a,float b){return std::abs(a)<std::abs(b);});
        auto confidence=std::isfinite(*reliability)&&std::abs(*reliability)>0.F?std::abs(*reliability):0.F;
        for(auto bit=begin;bit<begin+17;++bit)if(!std::isfinite(*bit))confidence=0.F;
        const auto expected=i==0?std::uint8_t{0}:
            dsv_known?efm_merge(previous,static_cast<std::uint16_t>(received),dsv):received_merge;
        if(dsv_known&&received_merge!=expected)confidence=0.F;
        if(confidence==0.F)dsv_known=false;
        for(unsigned bit=0;bit<8;++bit)output[i*8+bit]=((static_cast<unsigned>(value)>>(7-bit))&1U)?confidence:-confidence;
        dsv+=dsv_delta(received_merge,3)+dsv_delta(received,14);
        previous=static_cast<std::uint16_t>(received);
    }
}
}
