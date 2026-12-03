#include "datapump/fast/codec.hpp"
#include "datapump/fast/profile.hpp"
#include "datapump/fast/preset.hpp"
#include "../src/fast/line_code.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <random>

using namespace datapump;
using namespace datapump::fast;

namespace {
void check(bool condition,const char* message) {
    if(!condition)throw Error(message);
}
void test(Profile p,bool differential) {
    p.differential_encoding=differential?DifferentialEncoding::enabled:DifferentialEncoding::disabled;
    const auto width=modulation_bits_per_symbol(p);
    const auto block=detail::line_label_block_length(p);
    const auto count=detail::line_input_bits(p);
    Bytes bits(count),wire(physical_interval_bits);
    std::vector<float> evidence(wire.size()),decoded(count);
    std::mt19937 random(1193);
    for(unsigned pattern=0;pattern<24;++pattern) {
        for(auto& bit:bits)bit=pattern<2?pattern:(random()&1);
        detail::encode_line_interval(p,bits,wire);
        for(std::size_t first=0;first+3*width<=wire.size();first+=block*width) {
            check(std::equal(wire.begin()+first,wire.begin()+first+width,wire.begin()+first+width),
                "Fast DATA omitted its repeated label");
            check(!std::equal(wire.begin()+first,wire.begin()+first+width,wire.begin()+first+2*width),
                "Fast DATA omitted its anchor transition");
        }
        std::transform(wire.begin(),wire.end(),evidence.begin(),[](auto bit){return bit?13.F:-13.F;});
        detail::decode_line_interval(p,evidence,decoded);
        for(std::size_t i=0;i<bits.size();++i)
            check((decoded[i]>0)==(bits[i]!=0),"Fast line codec failed exact roundtrip");
    }
    std::fill(evidence.begin(),evidence.end(),0);
    detail::decode_line_interval(p,evidence,decoded);
    check(std::all_of(decoded.begin(),decoded.end(),[](auto v){return v==0;}),"Fast line code fabricated missing evidence");
}
void source_roundtrip(LineCode mode) {
    auto p=profile(Channel::ssb);
    p.line_code=mode;
    const Bytes source{'F','a','s','t',' ',0,0x80,0xff};
    StreamEncoder encoder(p,std::nullopt,byte_source(source));
    StreamDecoder decoder(p,std::nullopt);
    std::array<std::uint8_t,physical_interval_bits> wire{};
    std::array<float,physical_interval_bits> evidence{};
    while(encoder.next_interval(wire)) {
        std::transform(wire.begin(),wire.end(),evidence.begin(),[](auto bit){return bit?13.F:-13.F;});
        decoder.push_interval(evidence);
    }
    check(decoder.snapshot().intervals==estimate_transmission(p,false,source.size()).intervals,
        "Fast line code changed the actual source airtime without updating the estimate");
    check(!decoder.result(),"Fast line-coded source escaped before the physical endpoint");
    decoder.finish(true);
    check(decoder.result()&&std::ranges::equal(decoder.result()->bytes(),source),
        "Fast line code failed after configured FEC, interleaving and public whitening");
}
void reject_unsupported(LineCode mode) {
    auto p=profile(Channel::wire);
    p.line_code=mode;
    bool rejected=false;
    try { (void)profile_id(p); }
    catch(const Error& e) { rejected=std::string_view(e.what()).find("Arbitrary line coding")!=std::string_view::npos; }
    check(rejected,"Fast issued a wire identity for an unsupported line code");
    rejected=false;
    try { (void)detail::line_input_bits(p); }
    catch(const Error& e) { rejected=std::string_view(e.what()).find("Arbitrary line coding")!=std::string_view::npos; }
    check(rejected,"Fast calculated interval geometry for an unsupported line code");
}
}

int main() {
    try {
        for(auto order:{4U,16U,64U,256U,1024U,4096U,16384U,65536U,262144U,1048576U,4194304U}) {
            auto p=profile(Channel::wire);p.constellation=order;
            test(p,true);test(p,false);
        }
        for(const auto& mode:fsk_modes()) {
            auto p=profile(Channel::acoustic_short);apply_fsk_mode(p,mode.id);
            test(p,true);test(p,false);
        }
        auto p=profile(Channel::wire);
        const auto defaults=profile_id(p);
        p.line_code=LineCode::arbitrary;p.differential_encoding=DifferentialEncoding::enabled;
        check(profile_id(p)==defaults,"Equivalent Fast framing settings changed the wire identity");
        p.differential_encoding=DifferentialEncoding::disabled;
        check(profile_id(p)!=defaults,"Fast differential encoding must change the wire identity");
        test(p,true);test(p,false);
        source_roundtrip(LineCode::automatic);
        source_roundtrip(LineCode::arbitrary);
        for(const int retired:{2,3,4})reject_unsupported(static_cast<LineCode>(retired));
        reject_unsupported(LineCode::none);
        p=profile(Channel::wire);p.code_rate=CodeRate::half;
        validate_fast_expected_snr(p,65.);
        bool below_constellation_floor=false;
        try {validate_fast_expected_snr(p,45.);}
        catch(const Error& e) {below_constellation_floor=std::string_view(e.what()).find("50% correct")!=std::string_view::npos;}
        check(below_constellation_floor,"Fast admitted an order/baud below the optimistic coherent square-QAM floor");
    }catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
