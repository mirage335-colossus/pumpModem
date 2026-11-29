#include "../../tests/fast_test_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/ldpc.hpp"
#include "datapump/fast/outer_rs.hpp"
#include <openssl/evp.h>
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <stdexcept>

using namespace datapump;
using namespace datapump::fast;
namespace {
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
Profile short_profile() {
    auto p=capacity_profile(Channel::acoustic_short);
    p.acoustic_ofdm=false;p.ofdm_training_blocks=16;p.ldpc_frame_bits=1944;
    p.constellation=4;p.code_rate=CodeRate::two_thirds;p.interleave_depth=1;
    p.symbol_rate=920.14688491821289;p.carrier_hz=1800.;p.rolloff=.20;
    p.marker_spacing_intervals=1;p.pilot_spacing_symbols=32;
    validate(p);return p;
}
Bytes transmit(const Profile& p,const std::optional<Crypto>& key,const Bytes& source,std::uint64_t seed=417) {
    auto encoder=fast::testing::deterministic_encoder(p,key,byte_source(source),seed,SourceEncoding::raw);
    Bytes wire;std::array<std::uint8_t,physical_interval_bits> bits{};
    while(encoder.next_interval(bits))wire.insert(wire.end(),bits.begin(),bits.end());
    return wire;
}
void feed(StreamDecoder& decoder,std::span<const std::uint8_t> wire) {
    check(wire.size()%physical_interval_bits==0,"fixture interval shape");
    std::array<float,physical_interval_bits> soft{};
    for(std::size_t at=0;at<wire.size();at+=soft.size()) {
        for(std::size_t i=0;i<soft.size();++i)soft[i]=wire[at+i]?12.F:-12.F;
        decoder.push_interval(soft);
    }
}
Bytes systematic(const Profile& p,std::span<const std::uint8_t> wire,std::uint64_t ordinal) {
    const auto mask=fast::testing::capacity_whitening_mask(wire.size(),ordinal);
    Bytes result;std::vector<float> soft(p.ldpc_frame_bits);
    for(unsigned block=0;block<p.interleave_depth;++block) {
        for(std::size_t column=0;column<soft.size();++column) {
            const auto i=column*p.interleave_depth+(block+fast::testing::capacity_interleave_rotation(p,column))%p.interleave_depth;
            soft[column]=(wire[i]^mask[i])?12.F:-12.F;
        }
        const auto decoded=ldpc::decode(ldpc::deinterleave(soft,p.ldpc_frame_bits),p.code_rate,ldpc::default_iterations,p.ldpc_frame_bits);
        check(decoded.converged,"fixture LDPC decode");
        result.insert(result.end(),decoded.bytes.begin(),decoded.bytes.end());
    }
    result.resize((result.size()&~std::size_t{1})-2*capacity_parity_symbols(p));
    return result;
}
Bytes code_systematic(const Profile& p,const Bytes& source,std::uint64_t ordinal) {
    auto rs=outer_rs::encode(source,capacity_parity_symbols(p));
    const auto k=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8;
    rs.resize(k*p.interleave_depth);
    Bytes result(cycle_intervals(p)*physical_interval_bits);
    for(unsigned block=0;block<p.interleave_depth;++block) {
        const auto bits=ldpc::interleave(ldpc::encode(std::span(rs).subspan(block*k,k),p.code_rate,p.ldpc_frame_bits),p.ldpc_frame_bits);
        for(std::size_t column=0;column<bits.size();++column)
            result[column*p.interleave_depth+(block+fast::testing::capacity_interleave_rotation(p,column))%p.interleave_depth]=bits[column];
    }
    const auto mask=fast::testing::capacity_whitening_mask(result.size(),ordinal);
    for(std::size_t i=0;i<result.size();++i)result[i]^=mask[i];
    return result;
}
void roundtrips() {
    for(auto rate:{CodeRate::half,CodeRate::two_thirds,CodeRate::three_quarters})
    for(unsigned depth:{1U,2U})for(bool encrypted:{false,true}) {
        auto p=short_profile();p.code_rate=rate;p.interleave_depth=depth;
        const auto key=encrypted?std::optional<Crypto>(fast_test::sequence_key()):std::nullopt;
        const auto capacity=capacity_source_bytes_per_cycle(p,encrypted);
        for(const auto size:{std::size_t{0},std::size_t{60},capacity-1,capacity,capacity+1}) {
            Bytes source(size);for(std::size_t i=0;i<size;++i)source[i]=static_cast<std::uint8_t>(i*71+3);
            if(size)source.back()=0;
            const auto wire=transmit(p,key,source);
            const auto cycles=1+size/capacity;
            check(wire.size()==cycles*cycle_intervals(p)*physical_interval_bits,"first source cycle or final boundary count");
            check(estimate_transmission(p,encrypted,size).intervals==wire.size()/physical_interval_bits,"revised estimate differs from encoder");
            StreamDecoder decoder(p,key);feed(decoder,wire);decoder.finish(false);
            check(!decoder.result()&&!decoder.snapshot().source_bytes&&!decoder.snapshot().physical_end,"source exposed before physical absence");
            const auto width=source_bytes_per_group(p,encrypted);
            check(decoder.snapshot().spool_bytes==cycles*width&&decoder.snapshot().verified_bytes==cycles*width,
                  "first source area was not charged and verified at its fixed width");
            decoder.finish(true);
            check(decoder.result()&&std::ranges::equal(decoder.result()->bytes(),source),"revised source roundtrip");
        }
    }
}
void independent_first_layout() {
    const auto p=short_profile();Bytes source(60);std::iota(source.begin(),source.end(),0);
    const auto wire=transmit(p,std::nullopt,source);
    check(wire.size()==physical_interval_bits,"60-byte source must fit first public cycle");
    StreamDecoder feedback(p,std::nullopt);
    std::array<float,physical_interval_bits> llrs{};
    for(std::size_t i=0;i<llrs.size();++i)llrs[i]=wire[i]?12.F:-12.F;
    const auto receipt=feedback.push_interval_with_feedback(llrs);
    check(receipt&&receipt->wire_ordinal==0&&receipt->validation==CapacityCycleValidation::checksummed&&
          receipt->protected_bits.size()==capacity_coded_bits(p),"first source feedback lost physical cycle zero");
    feedback.finish(false);
    check(!feedback.result()&&!feedback.snapshot().source_bytes,"first source feedback manufactured physical completion");
    const auto decoded=systematic(p,wire,0);
    const auto width=source_bytes_per_group(p,false);
    Bytes area(width);area[0]=1;
    std::copy(source.begin(),source.end(),area.begin()+1);area[61]=0x80;
    check(std::ranges::equal(std::span(decoded).subspan(32,width),area),"independent first-cycle flag, source and delimiter layout");
    const std::string prefix="DataPump/fast/short-source/v1/public/group/source/raw/v1";
    Bytes canonical(prefix.begin(),prefix.end());
    const auto profile=profile_id(p);
    check(std::string(profile.begin(),profile.begin()+16)=="datapump/fast/v5","short profile version");
    canonical.insert(canonical.end(),profile.begin(),profile.end());
    canonical.insert(canonical.end(),decoded.begin(),decoded.begin()+32);
    canonical.resize(canonical.size()+8,0); // Locally counted first source ordinal.
    canonical.insert(canonical.end(),area.begin(),area.end());
    Bytes digest(32);unsigned count=0;
    check(EVP_Digest(canonical.data(),canonical.size(),digest.data(),&count,EVP_sha256(),nullptr)==1&&count==32,"independent SHA-256");
    check(std::ranges::equal(std::span(decoded).last(32),digest),"first source digest does not bind the specified context and salt");
}
void failures_and_quotas() {
    const auto p=short_profile();const auto key=fast_test::sequence_key();
    const auto width=source_bytes_per_group(p,true);
    const auto wire=transmit(p,key,Bytes(3*capacity_source_bytes_per_cycle(p,true)+7,0x5a));
    const auto cycle=cycle_intervals(p)*physical_interval_bits;
    StreamDecoder quota(p,key,width-1);feed(quota,std::span(wire).first(cycle));
    check(quota.snapshot().decoding_stopped&&!quota.snapshot().ldpc_frames&&!quota.snapshot().spool_bytes,
          "first fixed source quota must reject before FEC");
    StreamDecoder encoding(p,key,1U<<20,SourceEncoding::xz);feed(encoding,std::span(wire).first(cycle));
    check(encoding.snapshot().decoding_stopped&&encoding.snapshot().failed_cycles==1,"source interpretation is not bound to first HMAC");
    StreamDecoder wrong_key(p,fast_test::sequence_key(1));feed(wrong_key,std::span(wire).first(cycle));
    check(wrong_key.snapshot().decoding_stopped,"wrong first-source key accepted");
    auto wrong_profile=p;wrong_profile.marker_spacing_intervals=2;
    StreamDecoder mismatch(wrong_profile,key);feed(mismatch,std::span(wire).first(cycle));
    check(mismatch.snapshot().decoding_stopped,"first source HMAC did not bind local profile");
    auto first=systematic(p,std::span(wire).first(cycle),0);first[0]^=1;
    StreamDecoder damaged(p,key);feed(damaged,code_systematic(p,first,0));
    check(damaged.snapshot().decoding_stopped&&damaged.snapshot().spool_bytes==width&&!damaged.snapshot().verified_bytes,
          "corrupt first salt did not leave a charged fatal first attempt");
    feed(damaged,wire);
    check(damaged.snapshot().coding_cycles==1,"failed first source restarted bootstrap");
    for(const auto index:{std::size_t{0},std::size_t{60}}) {
        auto later=systematic(p,std::span(wire).subspan(cycle,cycle),1);later[index]^=1;
        auto corrupt=wire;const auto coded=code_systematic(p,later,1);
        std::copy(coded.begin(),coded.end(),corrupt.begin()+static_cast<std::ptrdiff_t>(cycle));
        StreamDecoder holes(p,key);feed(holes,corrupt);holes.finish(true);
        check(!holes.result()&&!holes.snapshot().decoding_stopped&&holes.snapshot().failed_cycles==1,
              "later header or HMAC corruption did not preserve a recoverable fixed hole");
        check(holes.snapshot().spool_bytes==4*width&&!fast::testing::retained_source_area(holes,1)&&fast::testing::retained_source_area(holes,2),
              "later verified source ordinal moved across a corrupt cycle");
    }
    auto reordered=wire;
    // Keep FEC and physical whitening valid at each destination. Only the
    // integrity-bound source ordinals are wrong after these two moves.
    const auto from_one=systematic(p,std::span(wire).subspan(cycle,cycle),1);
    const auto from_two=systematic(p,std::span(wire).subspan(2*cycle,cycle),2);
    const auto to_one=code_systematic(p,from_two,1),to_two=code_systematic(p,from_one,2);
    std::copy(to_one.begin(),to_one.end(),reordered.begin()+static_cast<std::ptrdiff_t>(cycle));
    std::copy(to_two.begin(),to_two.end(),reordered.begin()+static_cast<std::ptrdiff_t>(2*cycle));
    StreamDecoder ordinal(p,key);feed(ordinal,reordered);ordinal.finish(true);
    check(!ordinal.result()&&ordinal.snapshot().failed_cycles==2&&fast::testing::retained_source_area(ordinal,3),
          "source HMAC ordinal or continued physical cycle numbering changed");
}
}
int main() try {
    roundtrips();independent_first_layout();failures_and_quotas();
    std::cout<<"Fast first-source bootstrap contracts passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
