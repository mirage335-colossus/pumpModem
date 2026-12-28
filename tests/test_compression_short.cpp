#include "datapump/compression.hpp"
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
using namespace datapump;
namespace {
void check(bool value,const char* message) { if(!value)throw std::runtime_error(message); }
template<class F> void rejects(F action,const char* message) { try{action();}catch(const Error&){return;}throw std::runtime_error(message); }
Bytes bits(std::string_view text) {
    Bytes result;for(char ch:text)result.push_back(static_cast<std::uint8_t>(ch-'0'));return result;
}
void tests() {
    check(compression::encode_short_bits({},0).empty(),"empty encoding fits zero limit");
    check(compression::decode_short_bits({},0).empty(),"empty decoding fits zero limit");

    // Frozen single-byte vectors for the shared callsign-priority prefix code.
    constexpr std::string_view four=" aknw301";
    constexpr std::array<std::string_view,8> four_codes{
        "0000","0001","0010","0011","0100","0101","0110","0111"};
    for(std::size_t i=0;i<four.size();++i) {
        const Bytes input{static_cast<std::uint8_t>(four[i])};
        const auto expected=bits(four_codes[i]);
        check(compression::encode_short_bits(input)==expected,"four-bit codeword changed");
        check(compression::decode_short_bits(expected)==input,"four-bit codeword did not decode");
    }
    constexpr std::string_view six="bcdefghijlmopqrstuvxyz2456789";
    static_assert(six.size()==29);
    for(std::size_t i=0;i<six.size();++i) {
        const Bytes input{static_cast<std::uint8_t>(six[i])};
        const auto value=static_cast<unsigned>(32+i);
        Bytes expected;
        for(int shift=5;shift>=0;--shift)expected.push_back((value>>shift)&1U);
        check(compression::encode_short_bits(input)==expected,"six-bit codeword changed");
        check(compression::decode_short_bits(expected)==input,"six-bit codeword did not decode");
    }
    check(compression::encode_short_bits(Bytes{'/'})==bits("1111010"),"slash codeword changed");
    check(compression::encode_short_bits(Bytes{'-'})==bits("1111011"),"hyphen codeword changed");
    constexpr std::string_view punctuation=".,:;?!";
    constexpr std::array<unsigned,6> punctuation_codes{0xf8,0xf9,0xfa,0xfc,0xfd,0xfe};
    for(std::size_t i=0;i<punctuation.size();++i) {
        Bytes expected;
        for(int shift=7;shift>=0;--shift)expected.push_back((punctuation_codes[i]>>shift)&1U);
        const Bytes input{static_cast<std::uint8_t>(punctuation[i])};
        check(compression::encode_short_bits(input)==expected,"punctuation codeword changed");
        check(compression::decode_short_bits(expected)==input,"punctuation codeword did not decode");
    }

    // Uppercase remains a literal byte, preserving exact message case.
    check(compression::encode_short_bits(Bytes{'A'})==bits("1111111101000001"),
          "uppercase literal does not use the 16-bit escape");
    check(compression::encode_short_bits(Bytes{0})==bits("1111111100000000"),
          "NUL literal escape preserves leading zeroes");
    check(compression::encode_short_bits(Bytes{255})==bits("1111111111111111"),
          "high literal escape preserves all ones");
    const Bytes call{'a','b','3','p','i'};
    const auto special=bits("1111101100");
    check(compression::short_bit_count(call,10)==10&&compression::encode_short_bits(call,10)==special,
          "lowercase callsign must occupy exactly one ten-bit word");
    check(compression::decode_short_bits(special,5)==call,"special word did not expand to its callsign");
    rejects([&]{compression::short_bit_count(call,9);},"special word count bypassed quota");
    rejects([&]{compression::encode_short_bits(call,9);},"special word encoding bypassed quota");
    rejects([&]{compression::decode_short_bits(special,4);},"special word expansion bypassed quota");
    for(std::size_t cut=1;cut<special.size();++cut) {
        const auto truncated=std::span(special).first(cut);
        rejects([&]{compression::decode_short_bits(truncated);},"truncated special word was accepted");
    }
    for(std::size_t pad=0;pad<=9;++pad) {
        auto padded=special;
        padded.insert(padded.end(),pad,1);
        const auto decoded=compression::decode_short_bits_with_ones_padding(padded,5,9);
        check(decoded.data==call&&decoded.consumed_bits==10,"callsign changed the ones padding rule");
    }
    const Bytes repeated{'/','a','b','3','p','i','a','b','3','p','i','-'};
    const auto joined=bits("1111010" "1111101100" "1111101100" "1111011");
    check(compression::encode_short_bits(repeated)==joined&&compression::short_bit_count(repeated)==34&&
          compression::decode_short_bits(joined,12)==repeated,"unaligned or adjacent callsign mismatch");
    rejects([&]{compression::decode_short_bits(joined,10);},"nested callsign expansion exceeded quota");
    for(const auto variant:{"ab3p","ab3pI","AB3PI","aB3pi","ab3pii"}) {
        const std::string_view text(variant);
        const Bytes input(text.begin(),text.end());
        const auto encoded=compression::encode_short_bits(input);
        check(compression::decode_short_bits(encoded)==input&&encoded.size()>10,
              "case was folded or callsign matched a partial input");
    }
    for(const auto suffix:{'0','1'}) {
        const std::string text=std::string("ab3pi ")+suffix;
        const Bytes input(text.begin(),text.end());
        check(compression::short_bit_count(input)==18,"callsign and command no longer use 18 bits");
        check((compression::short_bit_count(input)+9)/10==2,"callsign and command exceed two DATA words");
        check(compression::decode_short_bits(compression::encode_short_bits(input))==input,
              "callsign and command text changed in transit");
    }

    // Matrix handles the attachment collision itself. Neither unassigned
    // word nor the attachment escape can be used as ordinary text.
    static_assert(compression::short_attachment_escape==0b1111101101);
    for(const auto reserved:{"11111011","111110110","111110111","1111101101","1111101110","1111101111"}) {
        auto invalid=bits(reserved);
        rejects([&]{compression::decode_short_bits(invalid);},"reserved or incomplete word was accepted");
        invalid.insert(invalid.begin(),special.begin(),special.end());
        rejects([&]{compression::decode_short_bits_with_ones_padding(invalid,32,9);},
                "reserved or incomplete word hidden as padding");
    }

    Bytes alphabet;
    for(unsigned byte=0;byte<256;++byte) {
        const Bytes input{static_cast<std::uint8_t>(byte)};
        alphabet.push_back(input.front());
        const auto encoded=compression::encode_short_bits(input);
        check(compression::short_bit_count(input)==encoded.size(),"bit count disagrees with encoded extent");
        Bytes literal=bits("11111111");
        for(int shift=7;shift>=0;--shift)literal.push_back((byte>>shift)&1U);
        if(encoded.size()<16) {
            rejects([&]{compression::decode_short_bits(literal);},"noncanonical escaped dictionary byte accepted");
        } else check(encoded==literal,"literal byte changed");
        check(compression::decode_short_bits(encoded,1)==input,"all 256 bytes round trip individually");
        check(compression::encode_short_bits(input,encoded.size())==encoded,"exact encoder quota accepted");
        rejects([&]{compression::encode_short_bits(input,encoded.size()-1);},"encoder bit-storage quota enforced");
        rejects([&]{compression::decode_short_bits(encoded,0);},"decoder byte quota enforced");
        for(std::size_t cut=1;cut<encoded.size();++cut) {
            const auto truncated=std::span(encoded).first(cut);
            rejects([&]{compression::decode_short_bits(truncated);},"every incomplete token endpoint rejected");
            auto after_complete=bits("0000");after_complete.insert(after_complete.end(),truncated.begin(),truncated.end());
            rejects([&]{compression::decode_short_bits(after_complete);},"truncated token after complete prefix rejected");
        }
    }
    const auto encoded=compression::encode_short_bits(alphabet);
    check(compression::decode_short_bits(encoded,alphabet.size())==alphabet,"all byte tokens concatenate without framing");
    rejects([&]{compression::decode_short_bits(encoded,alphabet.size()-1);},"concatenated output quota enforced");
    check(compression::decode_short_bits(encoded,std::numeric_limits<std::size_t>::max())==alphabet,"maximum limit remains bounded by input");

    // Matrix private text accepts only the trailing one-padding that cannot
    // complete a token. Exercise every supported final pad length.
    const auto text=bits("0000"); // a complete space token
    for(std::size_t padding=0;padding<=9;++padding) {
        auto padded=text;
        padded.insert(padded.end(),padding,1);
        const auto decoded=compression::decode_short_bits_with_ones_padding(padded,4,9);
        check(decoded.data==Bytes{' '}&&decoded.consumed_bits==text.size(),
              "one padding length failed to preserve the shared endpoint");
        if(padding)rejects([&]{compression::decode_short_bits(padded);},
                           "strict exact-bit decoder accepted word padding");
    }
    rejects([]{compression::decode_short_bits_with_ones_padding(bits("00001"),4,0);},
            "zero padding allowance accepted padding");
    check(compression::decode_short_bits(bits("00010000"))==Bytes({'a',' '}),
          "trailing zero token is content, never discarded as padding");
    rejects([]{compression::decode_short_bits(bits("00000"));},
            "truncated all-zero dictionary token was accepted");
    for(auto invalid:{std::uint8_t{2},std::uint8_t{255}}) {
        for(std::size_t position=0;position<encoded.size();++position) {
            auto bad=encoded;bad[position]=invalid;
            rejects([&]{compression::decode_short_bits(bad);},"non-bit value in concatenated stream accepted");
        }
    }
    for(unsigned value=2;value<256;++value) {
        const auto invalid=static_cast<std::uint8_t>(value);
        rejects([&]{compression::decode_short_bits(Bytes{invalid});},"non-bit single prefix rejected");
        rejects([&]{compression::decode_short_bits(Bytes{0,0,invalid});},"non-bit dictionary selector rejected");
        auto literal=bits("1111111100000000");literal.back()=invalid;
        rejects([&]{compression::decode_short_bits(literal);},"non-bit literal must not be masked into acceptance");
    }
}
}
int main(){try{tests();std::cout<<"exact short dictionary tests passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
