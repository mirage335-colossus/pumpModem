#include "fast_test_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/ldpc.hpp"
#include "datapump/fast/outer_rs.hpp"
#include "../src/fast/line_code.hpp"
#include <openssl/evp.h>
#include <algorithm>
#include <array>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>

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
Bytes transmit_random(const Profile& p,const Crypto& key,const Bytes& source) {
    StreamEncoder encoder(p,key,byte_source(source),SourceEncoding::raw);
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
void feed_erased_cycle(StreamDecoder& decoder,const Profile& p) {
    const std::array<float,physical_interval_bits> erased{};
    for(std::size_t interval=0;interval<cycle_intervals(p);++interval)decoder.push_interval(erased);
}
Bytes systematic(const Profile& p,std::span<const std::uint8_t> wire,std::uint64_t ordinal,
                 const std::optional<Crypto>& key={},std::span<const std::uint8_t> salt={}) {
    const auto width=detail::line_input_bits(p);
    std::vector<float> logical(cycle_intervals(p)*width);
    check(wire.size()==cycle_intervals(p)*physical_interval_bits,"fixture coded cycle shape");
    const auto mask=fast::testing::capacity_whitening_mask(p,wire.size(),ordinal,key,salt);
    for(std::size_t interval=0;interval<cycle_intervals(p);++interval) {
        std::array<float,physical_interval_bits> physical{};
        for(std::size_t bit=0;bit<physical.size();++bit) {
            const auto i=interval*physical.size()+bit;
            physical[bit]=(wire[i]^mask[i])?12.F:-12.F;
        }
        detail::decode_line_interval(p,physical,std::span(logical).subspan(interval*width,width));
    }
    Bytes result;std::vector<float> soft(p.ldpc_frame_bits);
    for(unsigned block=0;block<p.interleave_depth;++block) {
        for(std::size_t column=0;column<soft.size();++column) {
            const auto i=column*p.interleave_depth+(block+fast::testing::capacity_interleave_rotation(p,column))%p.interleave_depth;
            soft[column]=logical[i];
        }
        const auto decoded=ldpc::decode(ldpc::deinterleave(soft,p.ldpc_frame_bits),p.code_rate,ldpc::default_iterations,p.ldpc_frame_bits);
        check(decoded.converged,"fixture LDPC decode");
        result.insert(result.end(),decoded.bytes.begin(),decoded.bytes.end());
    }
    result.resize((result.size()&~std::size_t{1})-2*capacity_parity_symbols(p));
    return result;
}
Bytes code_systematic(const Profile& p,const Bytes& source,std::uint64_t ordinal,
                      const std::optional<Crypto>& key={},std::span<const std::uint8_t> salt={}) {
    auto rs=outer_rs::encode(source,capacity_parity_symbols(p));
    const auto k=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8;
    rs.resize(k*p.interleave_depth);
    const auto width=detail::line_input_bits(p);
    Bytes logical(cycle_intervals(p)*width);
    for(unsigned block=0;block<p.interleave_depth;++block) {
        const auto bits=ldpc::interleave(ldpc::encode(std::span(rs).subspan(block*k,k),p.code_rate,p.ldpc_frame_bits),p.ldpc_frame_bits);
        for(std::size_t column=0;column<bits.size();++column)
            logical[column*p.interleave_depth+(block+fast::testing::capacity_interleave_rotation(p,column))%p.interleave_depth]=bits[column];
    }
    Bytes result(cycle_intervals(p)*physical_interval_bits);
    for(std::size_t interval=0;interval<cycle_intervals(p);++interval)
        detail::encode_line_interval(p,std::span(logical).subspan(interval*width,width),
            std::span(result).subspan(interval*physical_interval_bits,physical_interval_bits));
    const auto mask=fast::testing::capacity_whitening_mask(p,result.size(),ordinal,key,salt);
    for(std::size_t i=0;i<result.size();++i)result[i]^=mask[i];
    return result;
}
std::span<const std::uint8_t> shredding_key(std::span<const std::uint8_t> bootstrap) {
    check(bootstrap.size()>=48,"private bootstrap includes the fixed shredding-key field");
    return bootstrap.subspan(32,16);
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
            const auto source_cycles=1+(size+(encrypted?32:0))/capacity;
            const auto cycles=source_cycles+(encrypted?1:0);
            check(wire.size()==cycles*cycle_intervals(p)*physical_interval_bits,"first source cycle or final boundary count");
            check(estimate_transmission(p,encrypted,size).intervals==wire.size()/physical_interval_bits,"revised estimate differs from encoder");
            StreamDecoder decoder(p,key);feed(decoder,wire);decoder.finish(false);
            check(!decoder.result()&&!decoder.snapshot().source_bytes&&!decoder.snapshot().physical_end,"source exposed before physical absence");
            const auto width=source_bytes_per_group(p,encrypted);
            check(decoder.snapshot().spool_bytes==source_cycles*width&&decoder.snapshot().verified_bytes==source_cycles*width,
                  "first source area was not charged and verified at its fixed width");
            decoder.finish(true);
            check(decoder.result()&&std::ranges::equal(decoder.result()->bytes(),source),"revised source roundtrip");
        }
    }
}
void private_opening_key_contract() {
    const auto key=fast_test::sequence_key();
    auto minimum=short_profile();minimum.ldpc_frame_bits=648;minimum.code_rate=CodeRate::half;
    minimum.interleave_depth=2;validate(minimum);
    for(auto p:{capacity_profile(Channel::wire),short_profile(),minimum}) {
        const Bytes source(2*capacity_source_bytes_per_cycle(p,true)+9,0x5a);
        const auto first=transmit_random(p,key,source);
        const auto second=transmit_random(p,key,source);
        const auto cycle=cycle_intervals(p)*physical_interval_bits;
        check(first.size()>cycle&&second.size()>cycle,"private transfer contains a bootstrap and source cycles");
        const auto bootstrap=systematic(p,std::span(first).first(cycle),0,key);
        const auto second_bootstrap=systematic(p,std::span(second).first(cycle),0,key);
        const auto shred=shredding_key(bootstrap);
        const auto second_shred=shredding_key(second_bootstrap);
        check(!std::equal(shred.begin(),shred.end(),second_shred.begin()),
              "each production encoder generates a fresh opening shredding key");
        check(std::any_of(shred.begin(),shred.end(),[](auto byte){return byte!=0;}),
              "production opening shredding key is populated");

        const auto source_area=systematic(p,std::span(first).subspan(cycle,cycle),1,key,
                                          std::span(bootstrap).first(32));
        const auto opened=fast::testing::open_group(p,key,std::span(bootstrap).first(32),shred,0,source_area);
        check(opened.size()==source_bytes_per_group(p,true),
              "later private area decrypts with the opening key and original keyfile");
        auto wrong_shred=Bytes(shred.begin(),shred.end());wrong_shred[0]^=0x80;
        const auto wrong_open=fast::testing::open_group(p,key,std::span(bootstrap).first(32),wrong_shred,0,source_area);
        check(wrong_open!=opened,"later ciphertext must depend on the opening shredding key");

        auto altered=bootstrap;altered[32]^=1;
        StreamDecoder conflicting(p,key);feed(conflicting,code_systematic(p,altered,0,key));
        check(conflicting.snapshot().decoding_stopped&&!conflicting.result(),
              "a conflicting opening shredding key fails its keyed bootstrap credential");
        feed(conflicting,first);
        check(conflicting.snapshot().coding_cycles==1&&!conflicting.result(),
              "later valid cycles cannot restart a rejected shredding-key bootstrap");

        auto reauthenticated=bootstrap;
        auto replacement_key=Bytes(shred.begin(),shred.end());replacement_key[0]^=1;
        const auto tag_width=std::min<std::size_t>(32,reauthenticated.size()-48);
        const std::string tag_domain="DataPump/fast/capacity/v4/private/bootstrap-credential";
        Bytes canonical(tag_domain.begin(),tag_domain.end());
        const auto identity=profile_id(p);canonical.insert(canonical.end(),identity.begin(),identity.end());
        canonical.insert(canonical.end(),bootstrap.begin(),bootstrap.begin()+32);
        canonical.insert(canonical.end(),replacement_key.begin(),replacement_key.end());
        auto replacement_tag=key.confidentiality_mac(canonical);replacement_tag.resize(tag_width);
        std::copy(replacement_key.begin(),replacement_key.end(),reauthenticated.begin()+32);
        std::copy(replacement_tag.begin(),replacement_tag.end(),reauthenticated.begin()+48);
        const auto valid_alternate_opening=code_systematic(p,reauthenticated,0,key);
        StreamDecoder wrong_inner_key(p,key);feed(wrong_inner_key,valid_alternate_opening);
        check(wrong_inner_key.snapshot().coding_cycles==1&&!wrong_inner_key.snapshot().failed&&
              !wrong_inner_key.snapshot().decoding_stopped,
              "alternate opening credential is valid under the configured keyfile");
        feed(wrong_inner_key,std::span(first).subspan(cycle));wrong_inner_key.finish(true);
        check(wrong_inner_key.snapshot().failed&&!wrong_inner_key.result(),
              "a correctly authenticated alternate opening key cannot decrypt the original source cycles");

        StreamDecoder missing(p,key);feed_erased_cycle(missing,p);feed(missing,std::span(first).subspan(cycle));
        missing.finish(true);
        check(missing.snapshot().decoding_stopped&&!missing.result(),
              "removing the entire opening prevents payload recovery");

        StreamDecoder complete(p,key);feed(complete,first);complete.finish(true);
        check(complete.result()&&std::ranges::equal(complete.result()->bytes(),source),
              "opening key and private keyfile recover the complete authenticated source");
    }
}
void independent_first_layout() {
    const auto p=short_profile();Bytes source(60);std::iota(source.begin(),source.end(),0);
    const auto wire=transmit(p,std::nullopt,source);
    check(wire.size()==cycle_intervals(p)*physical_interval_bits,"60-byte source must fit first public cycle");
    StreamDecoder feedback(p,std::nullopt);
    std::array<float,physical_interval_bits> llrs{};
    std::optional<ValidatedCapacityCycle> receipt;
    for(std::size_t begin=0;begin<wire.size();begin+=llrs.size()) {
        for(std::size_t i=0;i<llrs.size();++i)llrs[i]=wire[begin+i]?12.F:-12.F;
        receipt=feedback.push_interval_with_feedback(llrs);
        if(begin+llrs.size()<wire.size())check(!receipt,"partial first cycle may not expose tracking feedback");
    }
    check(receipt&&receipt->wire_ordinal==0&&receipt->validation==CapacityCycleValidation::checksummed&&
          receipt->protected_bits==wire,"first source feedback did not regenerate the exact physical cycle zero");
    feedback.finish(false);
    check(!feedback.result()&&!feedback.snapshot().source_bytes,"first source feedback manufactured physical completion");
    const auto decoded=systematic(p,wire,0);
    const auto width=source_bytes_per_group(p,false);
    constexpr std::string_view source_domain="DataPump/fast/amateur-zero-stream/v1";
    Bytes context(source_domain.begin(),source_domain.end());
    context.insert(context.end(),decoded.begin(),decoded.begin()+32);
    const auto public_mask=Crypto::amateur().confidentiality_child(context).confidentiality_stream(0,0,source.size());
    Bytes area(width);area[0]=1;
    for(std::size_t i=0;i<source.size();++i)area[1+i]=source[i]^public_mask[i];
    area[1+source.size()]=0x80;
    check(std::ranges::equal(std::span(decoded).subspan(32,width),area),"independent first-cycle flag, zero-key ciphertext and delimiter layout");
    const std::string prefix="DataPump/fast/short-source/v1/public/group/source/raw/v1";
    Bytes canonical(prefix.begin(),prefix.end());
    const auto profile=profile_id(p);
    check(std::string(profile.begin(),profile.begin()+16)=="datapump/fast/v8","short single-carrier profile version");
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
    const auto bootstrap=systematic(p,std::span(wire).first(cycle),0,key);
    const auto salt=std::span(bootstrap).first(32);
    StreamDecoder quota(p,key,width-1);feed(quota,std::span(wire).first(cycle));
    const auto before_quota=quota.snapshot();feed(quota,std::span(wire).subspan(cycle,cycle));
    check(quota.snapshot().decoding_stopped&&quota.snapshot().ldpc_frames==before_quota.ldpc_frames&&
          !quota.snapshot().spool_bytes,"first source quota must reject before its FEC work");
    StreamDecoder encoding(p,key,1U<<20,SourceEncoding::xz);feed(encoding,std::span(wire).first(cycle));
    check(encoding.snapshot().decoding_stopped&&encoding.snapshot().failed_cycles==1,"first bootstrap credential did not bind source interpretation");
    StreamDecoder wrong_key(p,fast_test::sequence_key(1));feed(wrong_key,std::span(wire).first(cycle));
    check(wrong_key.snapshot().decoding_stopped,"wrong first-source key accepted");
    auto wrong_profile=p;wrong_profile.marker_spacing_intervals=2;
    StreamDecoder mismatch(wrong_profile,key);feed(mismatch,std::span(wire).first(cycle));
    check(mismatch.snapshot().decoding_stopped,"first bootstrap credential did not bind local profile");
    auto first=bootstrap;first[32]^=1;
    StreamDecoder damaged(p,key);feed(damaged,code_systematic(p,first,0,key));
    check(damaged.snapshot().decoding_stopped&&!damaged.snapshot().verified_bytes,
          "corrupt shredding-key opening did not leave a fatal first attempt");
    feed(damaged,wire);
    check(damaged.snapshot().coding_cycles==1,"failed first source restarted bootstrap");
    for(const auto index:{std::size_t{0},std::size_t{60}}) {
        auto later=systematic(p,std::span(wire).subspan(2*cycle,cycle),2,key,salt);later[index]^=1;
        auto corrupt=wire;const auto coded=code_systematic(p,later,2,key,salt);
        std::copy(coded.begin(),coded.end(),corrupt.begin()+static_cast<std::ptrdiff_t>(2*cycle));
        StreamDecoder holes(p,key);feed(holes,corrupt);holes.finish(true);
        check(!holes.result()&&!holes.snapshot().decoding_stopped&&holes.snapshot().failed_cycles==1,
              "later ciphertext checksum corruption did not preserve a recoverable fixed hole");
        check(holes.snapshot().spool_bytes==(wire.size()/cycle-1)*width&&!fast::testing::retained_source_area(holes,1)&&fast::testing::retained_source_area(holes,2),
              "later verified source ordinal moved across a corrupt cycle");
    }
    auto reordered=wire;
    // Keep FEC and physical whitening valid at each destination. Only the
    // integrity-bound source ordinals are wrong after these two moves.
    const auto from_one=systematic(p,std::span(wire).subspan(2*cycle,cycle),2,key,salt);
    const auto from_two=systematic(p,std::span(wire).subspan(3*cycle,cycle),3,key,salt);
    const auto to_one=code_systematic(p,from_two,2,key,salt),to_two=code_systematic(p,from_one,3,key,salt);
    std::copy(to_one.begin(),to_one.end(),reordered.begin()+static_cast<std::ptrdiff_t>(2*cycle));
    std::copy(to_two.begin(),to_two.end(),reordered.begin()+static_cast<std::ptrdiff_t>(3*cycle));
    StreamDecoder ordinal(p,key);feed(ordinal,reordered);ordinal.finish(true);
    check(!ordinal.result()&&ordinal.snapshot().failed_cycles==2&&fast::testing::retained_source_area(ordinal,3),
          "source-area checksum ordinal or continued physical cycle numbering changed");
}
}
int main() try {
    roundtrips();independent_first_layout();failures_and_quotas();private_opening_key_contract();
    std::cout<<"Fast first-source bootstrap contracts passed\n";
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
