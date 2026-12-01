#include "../src/fast/efm_plus.hpp"
#include "datapump/types.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {
void require(bool condition,const char* message) {
    if(!condition)throw datapump::Error(message);
}
}

int main() {
    using namespace datapump;
    using namespace datapump::fast::detail;
    try {
        std::vector<std::uint8_t> source;
        for(unsigned value=0;value<256;++value)
            for(int shift=7;shift>=0;--shift)
                source.push_back(static_cast<std::uint8_t>((value>>shift)&1U));
        std::vector<std::uint8_t> encoded(16*(source.size()/8+1));
        encode_efm_plus(source,encoded);
        std::vector<float> soft(encoded.size());
        for(std::size_t i=0;i<encoded.size();++i)soft[i]=encoded[i]?8.F:-8.F;
        std::vector<float> decoded(source.size());
        decode_efm_plus(soft,decoded);
        unsigned reliable=0,ambiguous=0;
        for(std::size_t i=0;i<source.size();++i) {
            if(decoded[i]==0.F) { ++ambiguous; continue; }
            ++reliable;
            require((decoded[i]>0)==(source[i]!=0),"EFMPlus confident inverse disagreed with source");
        }
        require(reliable==source.size(),"EFMPlus Annex G inverse erased an exact codeword");
        require(ambiguous==0,"EFMPlus exact stream unexpectedly produced erasures");

        // A fixed seeded stream checks state transitions across many adjacent
        // words and verifies the RLL(2,10) rule, including word boundaries.
        std::uint32_t state=0x8c3f17a5U;
        for(auto& bit:source) {
            state^=state<<13;state^=state>>17;state^=state<<5;
            bit=static_cast<std::uint8_t>(state&1U);
        }
        encode_efm_plus(source,encoded);
        unsigned zeros=0;bool saw_one=false;
        for(const auto bit:encoded) {
            if(bit) {
                if(saw_one)require(zeros>=2&&zeros<=10,"EFMPlus violated RLL(2,10)");
                saw_one=true;zeros=0;
            } else ++zeros;
        }
        for(std::size_t i=0;i<encoded.size();++i)soft[i]=encoded[i]?8.F:-8.F;
        decode_efm_plus(soft,decoded);
        for(std::size_t i=0;i<source.size();++i)
            require(decoded[i]!=0.F&&((decoded[i]>0)==(source[i]!=0)),
                    "EFMPlus randomized concatenation failed exact inverse");

        // A zero-confidence symbol stays an erasure and, because this decoder
        // has no carried state, does not poison the following source octet.
        const std::size_t erased_word=80;
        soft[erased_word*16+5]=0.F;
        decode_efm_plus(soft,decoded);
        for(unsigned bit=0;bit<8;++bit)
            require(decoded[erased_word*8+bit]==0.F,"EFMPlus did not preserve zero confidence");
        for(unsigned bit=0;bit<8;++bit)
            require(decoded[(erased_word+1)*8+bit]!=0.F,"EFMPlus erasure spread to next byte");

        std::vector<std::uint8_t> empty_encoded(16);
        encode_efm_plus({},empty_encoded);
        std::vector<float> empty_soft(16,-1.F),empty_decoded;
        decode_efm_plus(empty_soft,empty_decoded);
        require(empty_decoded.empty(),"EFMPlus empty source did not decode");

        std::cout<<"EFMPlus tests passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
