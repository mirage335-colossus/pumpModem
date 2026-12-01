#include "../src/fast/legacy_line_codes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
std::vector<std::uint8_t> octet_bits(std::span<const std::uint8_t> bytes) {
    std::vector<std::uint8_t> bits(bytes.size()*8);
    for(std::size_t i=0;i<bytes.size();++i)
        for(unsigned bit=0;bit<8;++bit)bits[i*8+bit]=static_cast<std::uint8_t>((bytes[i]>>(7-bit))&1U);
    return bits;
}
std::vector<float> soft_bits(std::span<const std::uint8_t> bits) {
    std::vector<float> soft(bits.size());
    std::transform(bits.begin(),bits.end(),soft.begin(),[](auto bit){return bit?1.F:-1.F;});
    return soft;
}
void roundtrip(datapump::fast::LineCode code,unsigned ratio) {
    std::vector<std::uint8_t> bytes(512);
    for(unsigned i=0;i<256;++i){bytes[i]=static_cast<std::uint8_t>(i);bytes[i+256]=static_cast<std::uint8_t>(255-i);}
    const auto input=octet_bits(bytes);
    std::vector<std::uint8_t> encoded(bytes.size()*ratio);
    datapump::fast::detail::encode_legacy_line_code(code,input,encoded);
    const auto soft=soft_bits(encoded);
    std::vector<float> decoded(input.size());
    datapump::fast::detail::decode_legacy_line_code(code,soft,decoded);
    for(std::size_t i=0;i<input.size();++i)
        check((decoded[i]>0)==(input[i]!=0),"line-code round trip changed a data bit");
    for(auto bit:encoded)check(bit<=1,"line-code encoder emitted a non-bit");
}
void check_8b10b_run_bound() {
    std::vector<std::uint8_t> bytes(768);
    for(std::size_t i=0;i<bytes.size();++i)bytes[i]=static_cast<std::uint8_t>((i*73U+19U)&255U);
    const auto input=octet_bits(bytes);
    std::vector<std::uint8_t> encoded(bytes.size()*10);
    datapump::fast::detail::encode_legacy_line_code(datapump::fast::LineCode::eight_b_ten_b,input,encoded);
    unsigned run=0;int previous=-1;
    for(auto bit:encoded) {
        if(bit==previous)++run;else{run=1;previous=bit;}
        check(run<=5,"8b/10b channel sequence exceeded its five-bit run bound");
    }
}
void check_8b10b_vectors_and_positive_disparity() {
    using datapump::fast::LineCode;
    std::array<std::uint8_t,8> input{};
    std::array<std::uint8_t,10> encoded{};
    datapump::fast::detail::encode_legacy_line_code(LineCode::eight_b_ten_b,input,encoded);
    constexpr std::array<std::uint8_t,10> negative_vector{1,0,0,1,1,1,0,1,0,0};
    check(std::equal(negative_vector.begin(),negative_vector.end(),encoded.begin()),
          "8b/10b negative-disparity D.0.0 vector changed");

    // D.3.0 leaves RD positive. Verify all 256 input symbols from that state.
    std::vector<std::uint8_t> bytes(257);
    bytes[0]=3;
    for(unsigned i=0;i<256;++i)bytes[i+1]=static_cast<std::uint8_t>(i);
    const auto bits=octet_bits(bytes);
    std::vector<std::uint8_t> positive(bits.size()/8*10);
    datapump::fast::detail::encode_legacy_line_code(LineCode::eight_b_ten_b,bits,positive);
    constexpr std::array<std::uint8_t,10> positive_vector{0,1,1,0,0,0,1,0,1,1};
    check(std::equal(positive_vector.begin(),positive_vector.end(),positive.begin()+10),
          "8b/10b positive-disparity D.0.0 vector changed");
    unsigned run=0;int previous=-1;
    for(auto bit:positive) {
        if(bit==previous)++run;else{run=1;previous=bit;}
        check(run<=5,"positive-disparity 8b/10b code exceeded its run bound");
    }
    const auto soft=soft_bits(positive);
    std::vector<float> decoded(bits.size());
    datapump::fast::detail::decode_legacy_line_code(LineCode::eight_b_ten_b,soft,decoded);
    for(std::size_t i=0;i<bits.size();++i)
        check((decoded[i]>0)==(bits[i]!=0),"8b/10b positive-disparity lookup is not unique");

    std::array<float,10> erased{};
    std::array<float,8> output{};
    datapump::fast::detail::decode_legacy_line_code(LineCode::eight_b_ten_b,erased,output);
    check(std::all_of(output.begin(),output.end(),[](float value){return value==0.F;}),
          "8b/10b fabricated confidence from an erased symbol");
}
void check_efm_rll_bound() {
    std::vector<std::uint8_t> bytes(1024);
    for(std::size_t i=0;i<bytes.size();++i)bytes[i]=static_cast<std::uint8_t>((i*137U+251U)&255U);
    const auto input=octet_bits(bytes);
    std::vector<std::uint8_t> encoded(bytes.size()*17);
    datapump::fast::detail::encode_legacy_line_code(datapump::fast::LineCode::efm,input,encoded);
    unsigned zeros=0;bool previous_one=false;
    for(auto bit:encoded) {
        if(bit) {
            if(previous_one)check(zeros>=2,"EFM sequence violated the minimum transition spacing");
            if(previous_one)check(zeros<=10,"EFM sequence violated the maximum transition spacing");
            previous_one=true;zeros=0;
        } else if(previous_one)++zeros;
    }
    constexpr std::array<std::uint8_t,17> first_word{
        0,0,0,0,1,0,0,1,0,0,0,1,0,0,0,0,0};
    std::array<std::uint8_t,8> zero_octet{};
    std::array<std::uint8_t,17> zero_encoded{};
    datapump::fast::detail::encode_legacy_line_code(datapump::fast::LineCode::efm,zero_octet,zero_encoded);
    check(zero_encoded==first_word,"ECMA-130 Annex D byte-zero codeword changed");
}
void check_efm_all_adjacent_pairs() {
    // Reset the DSV at each two-byte trial so all 65,536 ordered codeword
    // transitions are independently checked from the same documented state.
    for(unsigned left=0;left<256;++left)for(unsigned right=0;right<256;++right) {
        const std::array<std::uint8_t,2> bytes{static_cast<std::uint8_t>(left),static_cast<std::uint8_t>(right)};
        const auto input=octet_bits(bytes);
        std::array<std::uint8_t,34> wire{};
        datapump::fast::detail::encode_legacy_line_code(datapump::fast::LineCode::efm,input,wire);
        unsigned zeros=0;bool previous_one=false;
        for(const auto bit:wire) {
            if(!bit) {if(previous_one)++zeros;continue;}
            if(previous_one)check(zeros>=2&&zeros<=10,"EFM pair merger violated RLL (2,10)");
            previous_one=true;zeros=0;
        }
        std::uint32_t joined=0;
        for(std::size_t i=3;i<34;++i)joined=(joined<<1)|wire[i];
        constexpr std::uint32_t sync_header=0x801002U;
        for(unsigned offset=0;offset+24<=31;++offset)
            check(((joined>>(31-offset-24))&0xffffffU)!=sync_header,
                  "EFM merger produced an unframed Sync Header");
        const auto soft=soft_bits(wire);
        std::array<float,16> decoded{};
        datapump::fast::detail::decode_legacy_line_code(datapump::fast::LineCode::efm,soft,decoded);
        for(std::size_t i=0;i<input.size();++i)
            check((decoded[i]>0)==(input[i]!=0),"canonical EFM mapping failed an adjacent-pair round trip");
    }
}
void check_efm_merge_error_is_local() {
    const std::array<std::uint8_t,3> bytes{0,1,2};
    const auto input=octet_bits(bytes);
    std::array<std::uint8_t,51> wire{};
    datapump::fast::detail::encode_legacy_line_code(datapump::fast::LineCode::efm,input,wire);
    auto soft=soft_bits(wire);
    soft[17]=-soft[17];
    std::array<float,24> decoded{};
    datapump::fast::detail::decode_legacy_line_code(datapump::fast::LineCode::efm,soft,decoded);
    for(std::size_t bit=0;bit<8;++bit)
        check(decoded[bit]!=0.F,"valid EFM byte before a merger error was erased");
    for(std::size_t bit=8;bit<16;++bit)
        check(decoded[bit]==0.F,"EFM byte with a corrupted merger was accepted");
    for(std::size_t bit=16;bit<24;++bit)
        check(decoded[bit]!=0.F,"an EFM merger error erased a later valid codeword");
}
}

int main() {
    try {
        roundtrip(datapump::fast::LineCode::eight_b_ten_b,10);
        roundtrip(datapump::fast::LineCode::efm,17);
        check_8b10b_run_bound();
        check_8b10b_vectors_and_positive_disparity();
        check_efm_rll_bound();
        check_efm_all_adjacent_pairs();
        check_efm_merge_error_is_local();
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
    return 0;
}
