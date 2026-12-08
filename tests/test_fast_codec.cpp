#include "fast_test_key.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/attachment.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/ldpc.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/outer_rs.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/stream_codec.hpp"
#include "../src/fast/burst_erasure.hpp"
#include "../src/fast/line_code.hpp"
#include <openssl/evp.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <string>

using namespace datapump;
using namespace datapump::fast;
namespace {
constexpr std::size_t private_mac_bytes=32;
void check(bool condition,const char* why) {if(!condition)throw std::runtime_error(why);}
template<class F>void rejects(F&& action,const char* why) {
    try {action();}catch(const Error&) {return;}
    throw std::runtime_error(why);
}
Bytes unhex(std::string_view hex) {
    Bytes bytes;for(std::size_t i=0;i<hex.size();i+=2)bytes.push_back(static_cast<std::uint8_t>(std::stoul(std::string(hex.substr(i,2)),nullptr,16)));
    return bytes;
}
Crypto key(unsigned seed=0) {return fast_test::sequence_key(seed);}
SourceReader memory_source(Bytes data) {
    return [data=std::move(data),position=std::size_t{0}](std::span<std::uint8_t> out)mutable {
        const auto count=std::min(out.size(),data.size()-position);
        std::copy_n(data.begin()+static_cast<std::ptrdiff_t>(position),count,out.begin());position+=count;return count;
    };
}
Bytes transmit(const Profile& p,const std::optional<Crypto>& crypto,const Bytes& bytes,SourceEncoding encoding=SourceEncoding::raw,
               std::optional<WaveformTimeAnchor> anchor={}) {
    StreamEncoder encoder(p,crypto,bytes,{static_cast<std::uint64_t>(bytes.size()),false},encoding,{},false,anchor);
    Bytes wire;std::array<std::uint8_t,physical_interval_bits> interval{};
    while(encoder.next_interval(interval))wire.insert(wire.end(),interval.begin(),interval.end());
    check(encoder.source_bytes()==bytes.size(),"TX byte counter");
    check(encoder.intervals_emitted()*physical_interval_bits==wire.size(),"TX physical cadence counter");return wire;
}
void feed(StreamDecoder& rx,std::span<const std::uint8_t> wire) {
    std::array<float,physical_interval_bits> soft{};
    check(wire.size()%physical_interval_bits==0,"fixture fixed cadence");
    for(std::size_t at=0;at<wire.size();at+=physical_interval_bits) {
        for(std::size_t b=0;b<soft.size();++b)soft[b]=wire[at+b]?12.F:-12.F;
        rx.push_interval(soft);
    }
}
std::vector<float> unframe_cycle(const Profile& p,std::span<const std::uint8_t> cycle,std::uint64_t ordinal,
                                const std::optional<Crypto>& crypto,std::span<const std::uint8_t> salt) {
    const auto interval_width=detail::line_input_bits(p);
    check(cycle.size()==cycle_intervals(p)*physical_interval_bits,"fixture cycle has fixed physical framing");
    const auto mask=fast::testing::capacity_whitening_mask(p,cycle.size(),ordinal,crypto,salt);
    std::vector<float> logical(cycle_intervals(p)*interval_width);
    for(std::size_t interval=0;interval<cycle_intervals(p);++interval) {
        std::array<float,physical_interval_bits> physical{};
        for(std::size_t bit=0;bit<physical.size();++bit) {
            const auto position=interval*physical.size()+bit;
            physical[bit]=(cycle[position]^mask[position])?12.F:-12.F;
        }
        detail::decode_line_interval(p,physical,std::span(logical).subspan(interval*interval_width,interval_width));
    }
    return logical;
}
void frame_cycle(const Profile& p,std::span<const std::uint8_t> logical,std::span<std::uint8_t> wire,
                 std::uint64_t ordinal,const std::optional<Crypto>& crypto,std::span<const std::uint8_t> salt) {
    const auto interval_width=detail::line_input_bits(p);
    check(logical.size()==cycle_intervals(p)*interval_width&&wire.size()==cycle_intervals(p)*physical_interval_bits,
          "fixture coding and framing cycle widths match");
    for(std::size_t interval=0;interval<cycle_intervals(p);++interval)
        detail::encode_line_interval(p,logical.subspan(interval*interval_width,interval_width),
            wire.subspan(interval*physical_interval_bits,physical_interval_bits));
    const auto mask=fast::testing::capacity_whitening_mask(p,wire.size(),ordinal,crypto,salt);
    for(std::size_t i=0;i<wire.size();++i)wire[i]^=mask[i];
}
Bytes systematic(const Profile& p,std::span<const std::uint8_t> cycle,std::uint64_t cycle_ordinal=0,
                 const std::optional<Crypto>& crypto={},std::span<const std::uint8_t> salt={}) {
    const auto logical=unframe_cycle(p,cycle,cycle_ordinal,crypto,salt);
    Bytes out;std::vector<float> soft(p.ldpc_frame_bits);
    for(std::size_t block=0;block<p.interleave_depth;++block) {
        for(std::size_t col=0;col<soft.size();++col) {
            const auto at=col*p.interleave_depth+(block+fast::testing::capacity_interleave_rotation(p,col))%p.interleave_depth;
            soft[col]=logical[at];
        }
        auto decoded=ldpc::decode(ldpc::deinterleave(soft,p.ldpc_frame_bits),p.code_rate,ldpc::default_iterations,p.ldpc_frame_bits);
        check(decoded.converged,"fixture capacity codeword converges");out.insert(out.end(),decoded.bytes.begin(),decoded.bytes.end());
    }
    out.resize((out.size()&~std::size_t{1})-2*capacity_parity_symbols(p));return out;
}
Bytes code_systematic(const Profile& p,std::span<const std::uint8_t> systematic,std::uint64_t cycle_ordinal=1,
                      std::uint8_t alignment_fill=0,const std::optional<Crypto>& crypto={},
                      std::span<const std::uint8_t> salt={}) {
    auto rs=outer_rs::encode(systematic,capacity_parity_symbols(p));
    const auto k=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8;rs.resize(k*p.interleave_depth);
    if(rs.size()&1U)rs.back()=alignment_fill;
    const auto interval_width=detail::line_input_bits(p);
    Bytes logical(cycle_intervals(p)*interval_width);
    for(std::size_t block=0;block<p.interleave_depth;++block) {
        const auto bits=ldpc::interleave(ldpc::encode(std::span(rs).subspan(block*k,k),p.code_rate,p.ldpc_frame_bits),p.ldpc_frame_bits);
        for(std::size_t col=0;col<bits.size();++col)
            logical[col*p.interleave_depth+(block+fast::testing::capacity_interleave_rotation(p,col))%p.interleave_depth]=bits[col];
    }
    Bytes wire(cycle_intervals(p)*physical_interval_bits);
    frame_cycle(p,logical,wire,cycle_ordinal,crypto,salt);
    return wire;
}
std::span<const std::uint8_t> shredding_key(std::span<const std::uint8_t> bootstrap) {
    check(bootstrap.size()>=48,"private bootstrap includes the fixed shredding-key field");
    return bootstrap.subspan(32,16);
}
std::size_t physical_bit_for_logical(const Profile& p,std::size_t logical_bit,std::size_t physical_cycle) {
    check(detail::resolved_line_code(p)==LineCode::arbitrary,
          "logical test-bit mapping requires the default arbitrary line code");
    const auto width=modulation_bits_per_symbol(p);
    const auto interval_width=detail::line_input_bits(p);
    const auto logical_interval=logical_bit/interval_width;
    logical_bit%=interval_width;
    const auto labels=physical_interval_bits/width;
    const auto block=detail::line_label_block_length(p);
    for(std::size_t first=0;first<labels;first+=block) {
        const auto count=std::min<std::size_t>(block,labels-first);
        if(count<3)break;
        const auto block_bits=(count-2)*width;
        if(logical_bit<block_bits) {
            std::size_t symbol=first,bit=0;
            if(logical_bit>=width) {
                const auto payload=logical_bit-width;
                symbol=first+3+payload/width;bit=payload%width;
            } else bit=logical_bit;
            return (physical_cycle*cycle_intervals(p)+logical_interval)*physical_interval_bits+
                   symbol*width+bit;
        }
        logical_bit-=block_bits;
    }
    throw std::runtime_error("logical test bit outside arbitrary line-code interval");
}
Bytes sha256(const Bytes& bytes) {
    Bytes digest(32);unsigned count=0;
    check(EVP_Digest(bytes.data(),bytes.size(),digest.data(),&count,EVP_sha256(),nullptr)==1 && count==32,"SHA-256 fixture");
    return digest;
}
Bytes public_group(const Profile& p,std::span<const std::uint8_t> salt,std::uint64_t ordinal,const Bytes& plain) {
    const std::string domain="DataPump/fast/capacity/v2/public/group";Bytes canonical(domain.begin(),domain.end());
    const auto context=profile_id(p);canonical.insert(canonical.end(),context.begin(),context.end());canonical.insert(canonical.end(),salt.begin(),salt.end());
    for(unsigned i=0;i<8;++i)canonical.push_back(static_cast<std::uint8_t>(ordinal>>(56-i*8)));
    canonical.insert(canonical.end(),plain.begin(),plain.end());const auto digest=sha256(canonical);
    auto group=plain;group.insert(group.end(),digest.begin(),digest.end());return group;
}
void apply_public_source_cipher(std::span<const std::uint8_t> salt,std::span<std::uint8_t> source) {
    constexpr std::string_view domain="DataPump/fast/amateur-zero-stream/v1";
    Bytes context(domain.begin(),domain.end());context.insert(context.end(),salt.begin(),salt.end());
    const auto mask=Crypto::amateur().confidentiality_child(context).confidentiality_stream(0,0,source.size());
    for(std::size_t i=0;i<source.size();++i)source[i]^=mask[i];
}
Bytes first_outer_mask_block(const Profile& p,std::uint64_t ordinal,std::span<const std::uint8_t> salt) {
    const std::string_view domain=ordinal?"DataPump/fast/outer-ctr/v1/transfer":"DataPump/fast/outer-ctr/v1/bootstrap";
    Bytes context(domain.begin(),domain.end());
    if(ordinal) {
        const auto identity=profile_id(p);context.insert(context.end(),identity.begin(),identity.end());
        context.push_back(0);
        context.insert(context.end(),salt.begin(),salt.end());
    }
    const auto seed=Crypto::amateur().mac(context);
    std::array<std::uint8_t,16> counter{};
    for(unsigned i=0;i<8;++i)counter[i]=static_cast<std::uint8_t>(ordinal>>(56-8*i));
    std::array<std::uint8_t,16> encrypted{};
    const std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)> ctx(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
    int count=0;
    check(ctx&&EVP_EncryptInit_ex(ctx.get(),EVP_aes_256_ecb(),nullptr,seed.data(),nullptr)==1&&
          EVP_CIPHER_CTX_set_padding(ctx.get(),0)==1&&
          EVP_EncryptUpdate(ctx.get(),encrypted.data(),&count,counter.data(),counter.size())==1&&count==16,
          "independent AES counter block");
    Bytes bits;
    for(auto byte:encrypted)for(unsigned bit=0;bit<8;++bit)
        bits.push_back(static_cast<std::uint8_t>((byte>>(7-bit))&1U));
    return bits;
}
void capacity_rs() {
    // Verify the chosen polynomial's full primitive period independently of
    // the production logarithm tables, including every nonzero field element.
    std::array<bool,65536> seen{};unsigned field_value=1;
    for(unsigned i=0;i<65535;++i) {
        check(field_value && !seen[field_value],"GF65536 polynomial has no short multiplicative cycle");
        seen[field_value]=true;field_value<<=1;if(field_value&65536)field_value^=0x1100b;
    }
    check(field_value==1,"GF65536 primitive cycle closes after65535 elements");
    const auto whitening_profile=capacity_profile();
    const auto bootstrap_mask=fast::testing::capacity_whitening_mask(whitening_profile,128,0);
    const Bytes transfer_salt(32,0x5a);
    const auto transfer_mask=fast::testing::capacity_whitening_mask(whitening_profile,128,1,std::nullopt,transfer_salt);
    auto other_salt=transfer_salt;other_salt[0]^=1;
    const auto other_transfer_mask=fast::testing::capacity_whitening_mask(whitening_profile,128,1,std::nullopt,other_salt);
    check(bootstrap_mask.size()==128&&transfer_mask.size()==128&&
          std::ranges::all_of(bootstrap_mask,[](auto bit){return bit<=1;})&&
          std::ranges::all_of(transfer_mask,[](auto bit){return bit<=1;}),
          "outer AES-CTR masks use bounded binary geometry");
    check(bootstrap_mask!=transfer_mask&&transfer_mask!=other_transfer_mask,
          "outer AES-CTR keystream binds stage and transfer salt");
    check(bootstrap_mask==first_outer_mask_block(whitening_profile,0,{})&&
          transfer_mask==first_outer_mask_block(whitening_profile,1,transfer_salt),
          "outer AES-CTR masks agree with independently assembled counter blocks");
    const auto other_profile=capacity_profile(Channel::acoustic);
    check(bootstrap_mask==fast::testing::capacity_whitening_mask(other_profile,128,0,key()),
          "physical bootstrap mask permits key and profile rejection after exact FEC");
    // Independent polynomial long division in GF(2^16), generated with direct
    // shift/XOR multiplication (not the production logarithm tables).
    const auto data=unhex("01023456789abcde");
    const auto expected=unhex("01023456789abcde1f7774cfd835429d");
    check(outer_rs::encode(data,4)==expected,"independent GF65536 shortened RS vector");
    auto pristine=expected;check(!outer_rs::correct(pristine,4),"valid RS vector has zero changes");
    auto damaged=expected;damaged[0]^=3;damaged[13]^=55;
    check(outer_rs::correct(damaged,4)==2 && damaged==expected,"GF65536 RS corrects two unknown symbols");
    damaged=expected;damaged[0]^=3;damaged[5]^=55;damaged[15]^=88;
    check(outer_rs::correct(damaged,4,std::array<std::size_t,2>{0,2})==3 && damaged==expected,"GF65536 mixed errors and erasures obey 2e+v budget");
    rejects([&]{outer_rs::correct(damaged,4,std::array<std::size_t,2>{0,0});},"duplicate RS erasures rejected");
    rejects([&]{outer_rs::correct(damaged,4,std::array<std::size_t,1>{8});},"out of range RS erasures rejected");
    for(const auto invalid:{expected.size()/2,expected.size()/2+1,
                           std::numeric_limits<std::size_t>::max()/2,std::numeric_limits<std::size_t>::max()}) {
        auto unchanged=expected;
        rejects([&]{outer_rs::correct(unchanged,4,std::array<std::size_t,2>{0,invalid});},
            "speculation-bounded RS address must not accept an invalid erasure as position zero");
        check(unchanged==expected,"invalid RS erasure mutated caller bytes");
    }
    std::array<std::size_t,4> edge_erasures{0,1,6,7};
    do {
        damaged=expected;
        for(const auto position:edge_erasures)damaged[2*position]^=0x80;
        check(outer_rs::correct(damaged,4,edge_erasures)==4&&damaged==expected,
            "bounded RS pivots preserve every ordering of full-budget edge erasures");
    }while(std::next_permutation(edge_erasures.begin(),edge_erasures.end()));
    rejects([&]{outer_rs::encode(Bytes(3),4);},"odd RS source bytes rejected");
    Bytes oversized(65536*2);
    rejects([&]{outer_rs::encode(oversized,4);},"oversized RS source rejected before unpacking");
    rejects([&]{outer_rs::correct(oversized,4);},"oversized RS word rejected before unpacking");
    rejects([&]{outer_rs::encode(data,256);},"RS parity beyond fixed scratch rejected");
    rejects([&]{outer_rs::correct(damaged,256);},"RS decoder parity beyond fixed scratch rejected");
    rejects([&]{outer_rs::encode(Bytes(65534*2),4);},"source and parity combined field bound checked");
    Bytes bulk(25124);std::mt19937 rng(81);for(auto& b:bulk)b=static_cast<std::uint8_t>(rng());
    const auto word=outer_rs::encode(bulk,38);damaged=word;
    for(std::size_t i=0;i<19;++i)damaged[i*1301]^=static_cast<std::uint8_t>(i+1);
    check(outer_rs::correct(damaged,38)==19 && damaged==word,"full capacity RS corrects nineteen symbol errors");
    damaged=word;
    for(std::size_t i=0;i<20;++i)damaged[i*1201]^=static_cast<std::uint8_t>(i+1);
    rejects([&]{outer_rs::correct(damaged,38);},"over-budget fixed RS fixture rejects");
    Bytes maximum_data((58320-176)*2);
    for(auto& b:maximum_data)b=static_cast<std::uint8_t>(rng());
    const auto maximum_word=outer_rs::encode(maximum_data,176);damaged=maximum_word;
    for(std::size_t i=0;i<88;++i)damaged[i*1301]^=static_cast<std::uint8_t>(i+1);
    check(outer_rs::correct(damaged,176)==88 && damaged==maximum_word,"maximum capacity RS geometry corrects88 symbol errors");
    const auto full_scratch=outer_rs::encode(Bytes{0xa5,0x5a},255);damaged=full_scratch;
    std::array<std::size_t,255> full_erasures{};
    for(std::size_t i=0;i<full_erasures.size();++i) {
        full_erasures[i]=255-i;damaged[2*full_erasures[i]]^=0x80;
    }
    check(outer_rs::correct(damaged,255,full_erasures)==255&&damaged==full_scratch,
        "bounded RS root slots and matrix preserve the largest legal correction count");
}
void capacity_interleaver_balance() {
    // The logical interval contains whole QAM labels. Framing repeats and
    // reflects complete labels, preserving the reliability planes.
    for(unsigned depth=1;depth<=16;++depth)for(unsigned bps=2;bps<=22;bps+=2) {
        auto p=capacity_profile();p.interleave_depth=depth;p.constellation=1U<<bps;
        std::array<std::array<unsigned,22>,16> counts{};std::array<unsigned,22> totals{};
        std::string_view fingerprint;
        if(depth==4&&bps==16)fingerprint="6f00534dca6961f8c7fee653d14b8fa1d0cfbf569efb722849ab609bf0bb91c6";
        if(depth==4&&bps==20)fingerprint="4c5a1c5050b03d0e295c4c2e21798e6162c4a27d0430b5de2704431411f92d9e";
        if(depth==3&&bps==14)fingerprint="d58c673e450f542cf022d4f277557ba0ff390afd3af73dabd88b5eab3011f320";
        const auto interval_width=detail::line_input_bits(p);
        check(interval_width%bps==0,"arbitrary line-code intervals carry whole logical QAM labels");
        Bytes frozen;if(!fingerprint.empty())frozen.reserve(ldpc::coded_bits);
        for(std::size_t column=0;column<ldpc::coded_bits;++column) {
            const auto rotation=fast::testing::capacity_interleave_rotation(p,column);
            check(rotation<depth,"capacity column rotation bounded by local depth");
            if(!fingerprint.empty())frozen.push_back(static_cast<std::uint8_t>(rotation));
            std::array<bool,16> occupied{};
            for(unsigned frame=0;frame<depth;++frame) {
                const auto slot=(frame+rotation)%depth;
                check(!occupied[slot],"capacity rotated column is a bijection");occupied[slot]=true;
                const auto plane=((column*depth+slot)%interval_width)%bps;
                ++counts[frame][plane];++totals[plane];
            }
        }
        if(!fingerprint.empty())check(sha256(frozen)==unhex(fingerprint),"independent Python balanced-interleave schedule fingerprint");
        for(unsigned plane=0;plane<bps;++plane) {
            auto low=std::numeric_limits<unsigned>::max();unsigned high=0;
            for(unsigned frame=0;frame<depth;++frame) {
                low=std::min(low,counts[frame][plane]);high=std::max(high,counts[frame][plane]);
                const auto expected=double(totals[plane])/depth;
                check(std::abs(double(counts[frame][plane])-expected)<=expected*.002,"every LDPC frame spans every QAM plane within0.2 percent");
            }
            check(high-low<=5,"frozen balanced interleaver plane counts differ by at most five");
        }
        // Every D-bit column contains one bit per frame. Check partial-edge
        // bursts, including a modem interval boundary and a full interval loss.
        for(auto start:{std::size_t{0},std::size_t{1},interval_width-1,std::size_t{70001}})
            for(auto length:{std::size_t{1},std::size_t{17},interval_width}) {
                if(start+length>depth*ldpc::coded_bits)continue;
                std::array<unsigned,16> losses{};
                for(auto i=start;i<start+length;++i) {
                    const auto column=i/depth,slot=i%depth;
                    const auto rotation=fast::testing::capacity_interleave_rotation(p,column);
                    ++losses[(slot+depth-rotation)%depth];
                }
                for(unsigned frame=0;frame<depth;++frame)
                    check(losses[frame]<=(length+depth-1)/depth+1,"balanced frame interleaver preserves bounded burst spread");
            }
    }
}
void capacity_roundtrips() {
    const auto crypto=key();
    for(auto channel:{Channel::wire,Channel::acoustic_short})
    for(auto rate:{CodeRate::half,CodeRate::two_thirds,CodeRate::three_quarters,CodeRate::seven_ninths,
                   CodeRate::five_sixths,CodeRate::eight_ninths,CodeRate::nine_tenths})
    for(unsigned depth:{1U,4U})for(bool encrypted:{false,true}) {
        if(channel==Channel::wire&&depth!=1)continue;
        if(channel==Channel::acoustic_short&&rate!=CodeRate::half&&rate!=CodeRate::two_thirds&&rate!=CodeRate::three_quarters)continue;
        auto p=capacity_profile(channel);p.code_rate=rate;p.interleave_depth=depth;
        const auto c=capacity_source_bytes_per_cycle(p,encrypted);const auto width=cycle_intervals(p)*physical_interval_bits;
        for(auto size:{std::size_t{0},std::size_t{1},c-1,c,c+1}) {
            Bytes source(size);for(std::size_t i=0;i<size;++i)source[i]=static_cast<std::uint8_t>(i*17);
            if(size)source.back()=0;
            const auto keying=encrypted?std::optional<Crypto>(crypto):std::nullopt;
            const auto wire=transmit(p,keying,source);StreamDecoder rx(p,keying);feed(rx,wire);
            check(!rx.result() && !rx.snapshot().source_bytes && !rx.snapshot().physical_end,"capacity source stays opaque before physical absence");
            rx.finish(false);check(!rx.result() && !rx.snapshot().physical_end,"capacity EOF cannot complete");
            rx.finish(true);check(rx.snapshot().complete,"capacity boundary roundtrip complete");
            check(Bytes(rx.result()->bytes().begin(),rx.result()->bytes().end())==source,"capacity source preserves every byte and trailing zeros");
            check(rx.snapshot().authenticated==encrypted,"capacity public/keyed integrity claims distinct");
            const auto protected_size=size+(encrypted?private_mac_bytes:0);
            check(wire.size()==(2+protected_size/c)*width,"capacity exact-boundary mandatory final empty cycle");
            check(estimate_transmission(p,encrypted,size).intervals==wire.size()/physical_interval_bits,"capacity estimate equals actual fixed geometry");
        }
    }
    auto vector_profile=capacity_profile();vector_profile.interleave_depth=1;
    const auto vector_wire=transmit(vector_profile,std::nullopt,Bytes{0,0x80,0xff,0});
    const auto vector_width=cycle_intervals(vector_profile)*physical_interval_bits;
    const auto vector_boot=systematic(vector_profile,std::span(vector_wire).first(vector_width),0);
    const auto vector_salt=std::span(vector_boot).first(32);
    const auto vector_area=systematic(vector_profile,std::span(vector_wire).subspan(vector_width,vector_width),1,std::nullopt,vector_salt);
    Bytes source_vector{1,0,0x80,0xff,0,0x80};
    apply_public_source_cipher(vector_salt,std::span(source_vector).subspan(1,4));
    check(std::equal(source_vector.begin(),source_vector.end(),vector_area.begin()),"independent capacity flag/eight-bit source/padding vector");
    check(std::all_of(vector_area.begin()+6,vector_area.end()-32,[](auto b){return !b;}),"capacity final source fill is canonical zeros");
    auto maximum=capacity_profile();maximum.code_rate=CodeRate::nine_tenths;maximum.interleave_depth=16;
    const auto max_wire=transmit(maximum,std::nullopt,{});StreamDecoder max_rx(maximum,std::nullopt);feed(max_rx,max_wire);max_rx.finish(true);
    check(max_rx.result() && !max_rx.result()->size() && capacity_parity_symbols(maximum)==176,"maximum bounded capacity geometry roundtrip");
    auto p=capacity_profile();p.code_rate=CodeRate::seven_ninths;
    const auto c=capacity_source_bytes_per_cycle(p,false);
    check(capacity_parity_symbols(p)==38 && c==25091,"four-frame7/9 RS/source geometry");
    const auto wire=transmit(p,std::nullopt,Bytes(c+3,0x80));StreamDecoder rx(p,std::nullopt);feed(rx,wire);rx.finish(true);
    check(rx.result() && rx.result()->size()==c+3,"four LDPC frames interleave and reassemble");
    check(rx.snapshot().ldpc_frames==12 && !rx.snapshot().ldpc_failed_frames && !rx.snapshot().ldpc_changed_bits,"clean capacity LDPC diagnostics counted independently of digest groups");
    const auto zero_wire=transmit(p,std::nullopt,Bytes(100000));
    const auto ones=std::count(zero_wire.begin(),zero_wire.end(),1);
    check(ones>static_cast<long>(zero_wire.size()*45/100) && ones<static_cast<long>(zero_wire.size()*55/100),"public all-zero source is whitened including bootstrap and final fill");
    StreamDecoder quota(p,std::nullopt,source_bytes_per_group(p,false)-1);feed(quota,wire);quota.finish(true);
    check(quota.snapshot().failed && !quota.result(),"capacity complete corrected source area obeys local memory quota");
    StreamDecoder wrong(p,key(1));feed(wrong,wire);wrong.finish(true);check(!wrong.result(),"capacity public and keyed bootstrap never autodetect");
}
void capacity_malformed(Channel channel=Channel::wire) {
    auto p=capacity_profile(channel);p.interleave_depth=1;
    const auto width=cycle_intervals(p)*physical_interval_bits;
    const auto pristine=transmit(p,std::nullopt,{});const auto boot=systematic(p,std::span(pristine).first(width));
    const auto salt=std::span(boot).first(32);const auto size=source_bytes_per_group(p,false);
    const auto invalid=[&](const Bytes& wire,const char* why) {
        StreamDecoder rx(p,std::nullopt);feed(rx,wire);rx.finish(true);check(rx.snapshot().failed && !rx.result(),why);
    };
    for(unsigned bad=0;bad<4;++bad) {
        Bytes area(size);area[0]=1;area[1]=0x80;
        if(bad==0)area[0]=2;
        if(bad==1)area[0]=0;
        if(bad==2)area[1]=0;
        if(bad==3)area.back()=7;
        auto wire=pristine;auto replacement=code_systematic(p,public_group(p,salt,0,area),1,0,std::nullopt,salt);
        std::copy(replacement.begin(),replacement.end(),wire.begin()+static_cast<std::ptrdiff_t>(width));
        invalid(wire,"capacity checksummed bad final flag/padding rejected after physical end");
    }
    auto area=Bytes(size);area[0]=1;area[1]=0x80;
    auto group=public_group(p,salt,0,area);group.back()^=1;
    auto wire=pristine;auto replacement=code_systematic(p,group,1,0,std::nullopt,salt);
    std::copy(replacement.begin(),replacement.end(),wire.begin()+static_cast<std::ptrdiff_t>(width));
    invalid(wire,"capacity digest remains mandatory after LDPC and RS success");
    const auto longwire=transmit(p,std::nullopt,Bytes(capacity_source_bytes_per_cycle(p,false)*2+7,0x80));
    wire=longwire;wire.resize(wire.size()-width);invalid(wire,"capacity missing whole final cycle cannot accept prefix");
    wire=longwire;wire.resize(wire.size()-physical_interval_bits);invalid(wire,"capacity partial final cycle cannot complete");
    wire=longwire;wire.erase(wire.begin()+static_cast<std::ptrdiff_t>(width),wire.begin()+static_cast<std::ptrdiff_t>(2*width));
    invalid(wire,"capacity missing interior cycle cannot join neighboring source");
    wire=longwire;std::swap_ranges(wire.begin()+static_cast<std::ptrdiff_t>(width),wire.begin()+static_cast<std::ptrdiff_t>(2*width),wire.begin()+static_cast<std::ptrdiff_t>(2*width));
    invalid(wire,"capacity ordinal detects reordered cycles");
    const auto other=transmit(p,std::nullopt,{});wire=pristine;
    std::copy(other.begin()+static_cast<std::ptrdiff_t>(width),other.end(),wire.begin()+static_cast<std::ptrdiff_t>(width));
    invalid(wire,"capacity salt detects splicing from another transfer");
    wire=pristine;replacement=code_systematic(p,public_group(p,salt,1,area),2,0,std::nullopt,salt);wire.insert(wire.end(),replacement.begin(),replacement.end());
    invalid(wire,"capacity final flag cannot appear before last fixed cycle");
    const auto crypto=key();const auto keyed=transmit(p,crypto,{});StreamDecoder wrong(p,key(3));feed(wrong,keyed);wrong.finish(true);
    check(!wrong.result() && wrong.snapshot().failed,"capacity wrong key rejected");
    check(wrong.snapshot().coding_cycles==1&&wrong.snapshot().ldpc_frames==p.interleave_depth&&
          !wrong.snapshot().ldpc_iterations&&!wrong.snapshot().ldpc_failed_frames,
          "clean wrong-key bootstrap rejects without entering LDPC recovery or reading another cycle");
    const auto keyedboot=systematic(p,std::span(keyed).first(width),0,crypto);const auto keyedsalt=std::span(keyedboot).first(32);
    const auto keyedshed=shredding_key(keyedboot);
    Bytes keyedarea(ciphertext_bytes(p));keyedarea[0]=1;keyedarea[1]=0x80;keyedarea.back()=3;
    group=fast::testing::seal_group(p,crypto,keyedsalt,keyedshed,0,Bytes(16),keyedarea);replacement=code_systematic(p,group,1,0,crypto,keyedsalt);wire=keyed;
    std::copy(replacement.begin(),replacement.end(),wire.begin()+static_cast<std::ptrdiff_t>(width));StreamDecoder malformed(p,crypto);feed(malformed,wire);
    check(!malformed.snapshot().failed,"capacity authenticated source syntax waits for physical end");
    malformed.finish(true);check(malformed.snapshot().failed && !malformed.result(),"capacity keyed malformed padding rejected after physical end");
    // A lost physical interval remains at its timed position; LDPC repairs the
    // erased evidence rather than removing it or shifting the source stream.
    auto four=capacity_profile();const Bytes source(1000,0x5a);const auto good=transmit(four,std::nullopt,source);
    StreamDecoder recovered(four,std::nullopt);std::array<float,physical_interval_bits> soft{};
    const auto erased=cycle_intervals(four)+3;
    for(std::size_t interval=0;interval<good.size()/physical_interval_bits;++interval) {
        for(std::size_t bit=0;bit<soft.size();++bit)soft[bit]=interval==erased?0.F:(good[interval*physical_interval_bits+bit]?12.F:-12.F);
        recovered.push_interval(soft);
    }
    recovered.finish(true);check(recovered.result() && Bytes(recovered.result()->bytes().begin(),recovered.result()->bytes().end())==source,"capacity LDPC/frame interleaver repairs a timed interval erasure");
}
void continue_after_damaged_cycle() {
    // A timed damaged cycle must occupy its original logical position. The
    // following groups keep their original integrity ordinals and whitening;
    // no retransmission, ordinal search, or source interpretation is involved.
    for(auto channel:{Channel::wire,Channel::acoustic,Channel::acoustic_short})
    for(bool encrypted:{false,true})for(unsigned missing:{1U,2U}) {
        auto p=capacity_profile(channel);
        p.interleave_depth=1;p.code_rate=CodeRate::three_quarters;
        const auto crypto=encrypted?std::optional<Crypto>(key()):std::nullopt;
        const auto width=cycle_intervals(p)*physical_interval_bits;
        const auto area_size=source_bytes_per_group(p,encrypted);
        const auto payload=capacity_source_bytes_per_cycle(p,encrypted);
        Bytes source((missing+2)*payload+7);
        for(std::size_t i=0;i<source.size();++i)source[i]=static_cast<std::uint8_t>(i*73+(i/payload)*19+11);
        source.back()=0;
        const auto wire=transmit(p,crypto,source);
        const auto source_cycles=missing+3U;
        check(wire.size()==(source_cycles+1)*width,"gap fixture includes bootstrap, good prefix, holes, later good area, and final");
        const auto boot=systematic(p,std::span(wire).first(width),0,crypto);const auto salt=std::span(boot).first(32);
        const auto shred=crypto?shredding_key(boot):std::span<const std::uint8_t>{};
        std::vector<Bytes> areas;Bytes damaged=wire;
        for(unsigned ordinal=0;ordinal<source_cycles;++ordinal) {
            auto group=systematic(p,std::span(wire).subspan((ordinal+1)*width,width),ordinal+1,crypto,salt);
            areas.push_back(crypto?fast::testing::open_group(p,*crypto,salt,shred,ordinal,group):Bytes(group.begin(),group.end()-32));
            if(ordinal>=1 && ordinal<=missing) {
                // Regenerate valid FEC around an invalid full digest/HMAC so
                // this regression cannot pass merely because FEC repaired it.
                group.back()^=1;
                const auto replacement=code_systematic(p,group,ordinal+1,0,crypto,salt);
                std::copy(replacement.begin(),replacement.end(),damaged.begin()+static_cast<std::ptrdiff_t>((ordinal+1)*width));
            }
        }
        StreamDecoder rx(p,crypto);feed(rx,std::span(damaged).first(2*width));
        check(!rx.snapshot().failed && rx.snapshot().coding_cycles==2 && rx.snapshot().verified_bytes==area_size,
            "good source prefix is verified before the disturbance");
        for(unsigned ordinal=1;ordinal<source_cycles;++ordinal) {
            feed(rx,std::span(damaged).subspan((ordinal+1)*width,width));
            const auto snapshot=rx.snapshot();const auto gaps=std::min(ordinal,missing);
            const auto good=ordinal+1-gaps;
            check(snapshot.failed && !snapshot.decoding_stopped && snapshot.failed_cycles==gaps && snapshot.coding_cycles==ordinal+2,
                "integrity gap marks incomplete data while later fixed cycles remain decodable");
            check(snapshot.spool_bytes==(ordinal+1)*area_size && snapshot.verified_bytes==good*area_size,
                "verified areas and missing areas retain bounded distinct byte accounting");
            check(snapshot.checksum_groups==good&&!snapshot.authenticated_groups,
                "later groups continue independent error checks without authenticating incomplete source");
            check(!snapshot.physical_end && !snapshot.complete && !snapshot.authenticated && !snapshot.source_bytes && !rx.result(),
                "neither verified later cycles nor a protected final flag expose incomplete source");
            check(!fast::testing::retained_source_area(rx,ordinal),"verified raw areas remain opaque before physical absence");
            rx.finish(false);
            check(!rx.snapshot().physical_end && !rx.snapshot().decoding_stopped && !rx.result(),
                "EOF after a gap cannot stop subsequent decoding or manufacture physical end");
        }
        check(rx.snapshot().ldpc_frames==source_cycles+1 && !rx.snapshot().ldpc_failed_frames,
            "every capacity frame after an integrity failure was decoded with clean FEC");
        rx.finish(true);
        check(rx.snapshot().physical_end && rx.snapshot().failed && !rx.snapshot().complete && !rx.snapshot().authenticated &&
              !rx.snapshot().source_bytes && !rx.result(),"missing source remains incomplete at actual physical end");
        for(unsigned ordinal=0;ordinal<source_cycles;++ordinal) {
            const auto retained=fast::testing::retained_source_area(rx,ordinal);
            if(ordinal>=1 && ordinal<=missing)check(!retained,"damaged logical source area is an explicit hole");
            else check(retained && *retained==areas[ordinal],"later verified source area remains exact at its original ordinal");
        }
        check(!fast::testing::retained_source_area(rx,source_cycles),"retention hook rejects an unreceived logical position");
    }

    auto p=capacity_profile(Channel::acoustic);p.interleave_depth=1;p.code_rate=CodeRate::three_quarters;
    const auto width=cycle_intervals(p)*physical_interval_bits;
    const auto area_size=source_bytes_per_group(p,false),payload=capacity_source_bytes_per_cycle(p,false);
    const auto wire=transmit(p,std::nullopt,Bytes(payload*3+7,0x5a));
    const auto push_erased_cycle=[&](StreamDecoder& rx) {
        const std::array<float,physical_interval_bits> erased{};
        for(std::size_t i=0;i<cycle_intervals(p);++i)rx.push_interval(erased);
    };
    StreamDecoder erased(p,std::nullopt);feed(erased,std::span(wire).first(2*width));push_erased_cycle(erased);
    check(erased.snapshot().failed && !erased.snapshot().decoding_stopped && erased.snapshot().failed_cycles==1,
        "a wholly erased timed cycle leaves a recoverable decoder state");
    feed(erased,std::span(wire).subspan(3*width));
    check(erased.snapshot().ldpc_frames==5 && erased.snapshot().checksum_groups==3 && erased.snapshot().verified_bytes==3*area_size,
        "actual missing likelihoods do not suppress decoding and checksums after the disturbance");
    erased.finish(true);
    const auto boot=systematic(p,std::span(wire).first(width),0);const auto salt=std::span(boot).first(32);
    auto final=systematic(p,std::span(wire).last(width),4,std::nullopt,salt);final.resize(area_size);
    check(!erased.result() && !fast::testing::retained_source_area(erased,1) &&
          fast::testing::retained_source_area(erased,3)==std::optional<Bytes>(final),
        "erased cycle cannot shift the independently verified final area's logical address");

    // Missing areas consume local logical-space quota just as good areas do;
    // otherwise an all-bad stream could grow its hole bookkeeping forever.
    StreamDecoder bounded(p,std::nullopt,2*area_size);feed(bounded,std::span(wire).first(width));
    push_erased_cycle(bounded);push_erased_cycle(bounded);
    check(!bounded.snapshot().decoding_stopped && bounded.snapshot().failed_cycles==2 &&
          bounded.snapshot().spool_bytes==2*area_size && !bounded.snapshot().verified_bytes,
        "consecutive wholly missing cycles consume the exact configured source quota");
    push_erased_cycle(bounded);
    check(bounded.snapshot().failed && bounded.snapshot().decoding_stopped && bounded.snapshot().spool_bytes<=2*area_size,
        "next missing cycle cannot overrun the bounded logical source quota");
    const auto stopped=bounded.snapshot();for(unsigned i=0;i<4;++i)push_erased_cycle(bounded);
    check(bounded.snapshot().coding_cycles==stopped.coding_cycles && bounded.snapshot().ldpc_frames==stopped.ldpc_frames &&
          bounded.snapshot().intervals==stopped.intervals+4*cycle_intervals(p),
        "fatal local quota stops decoder work while physical interval accounting continues");
    bounded.finish(false);check(!bounded.snapshot().physical_end,"quota failure is not physical completion");
    bounded.finish(true);check(!bounded.result(),"all missing source cannot produce a completed result");

    // Bootstrap damage cannot be treated as a later data hole: no established
    // salt or key context exists, and later bytes must never trigger re-keying.
    auto damaged_boot=boot;damaged_boot[32]^=1;
    const auto invalid_boot=code_systematic(p,damaged_boot,0);
    StreamDecoder bootstrap(p,std::nullopt);feed(bootstrap,invalid_boot);
    check(bootstrap.snapshot().failed && bootstrap.snapshot().decoding_stopped &&
          bootstrap.snapshot().failed_cycles==1 && bootstrap.snapshot().coding_cycles==1,
        "invalid bootstrap remains a fatal integrity-context failure");
    feed(bootstrap,wire);
    check(bootstrap.snapshot().coding_cycles==1 && bootstrap.snapshot().ldpc_frames==1 &&
          !bootstrap.snapshot().checksum_groups && !bootstrap.snapshot().verified_bytes,
        "later valid bootstrap cannot restart a failed reception under a fresh context");
    bootstrap.finish(true);check(!bootstrap.result() && !fast::testing::retained_source_area(bootstrap,0),
        "fatal bootstrap leaves no eligible retained source");

    StreamDecoder nonfinite(p,std::nullopt);feed(nonfinite,std::span(wire).first(2*width));
    std::array<float,physical_interval_bits> nan{};nan.fill(std::numeric_limits<float>::quiet_NaN());
    for(std::size_t i=0;i<cycle_intervals(p);++i)nonfinite.push_interval(nan);
    check(nonfinite.snapshot().failed && nonfinite.snapshot().decoding_stopped && !nonfinite.snapshot().physical_end,
        "nonfinite data evidence remains a fatal input fault after a valid bootstrap");
    const auto before=nonfinite.snapshot();feed(nonfinite,std::span(wire).subspan(3*width));
    check(nonfinite.snapshot().coding_cycles==before.coding_cycles && nonfinite.snapshot().ldpc_frames==before.ldpc_frames,
        "invalid numeric evidence cannot enable further decoder work");
    nonfinite.finish(true);check(!nonfinite.result(),"fatal numeric input cannot yield a completed file");
}
void capacity_acoustic_contracts() {
    // The codec sees fixed 2048-bit intervals behind either SC or OFDM. Use
    // identical local SC geometry for both channel identities to isolate the
    // integrity domain from any future acoustic waveform/default selection.
    for(auto rate:{CodeRate::half,CodeRate::two_thirds,CodeRate::three_quarters})for(unsigned depth:{1U,4U})for(bool encrypted:{false,true}) {
        auto p=capacity_profile();p.channel=Channel::acoustic;p.constellation=16;
        p.code_rate=rate;p.interleave_depth=depth;
        const auto crypto=encrypted?std::optional<Crypto>(key()):std::nullopt;
        const auto width=cycle_intervals(p)*physical_interval_bits;
        const auto slots=capacity_source_bytes_per_cycle(p,encrypted);
        Bytes source(slots-(encrypted?private_mac_bytes:0));
        for(std::size_t i=0;i<source.size();++i)source[i]=static_cast<std::uint8_t>(73*i+11);
        source[source.size()-2]=0x80;source.back()=0;
        const auto wire=transmit(p,crypto,source);
        check(wire.size()==3*width,"acoustic exact source boundary requires bootstrap, continuation and final cycles");
        const auto boot=systematic(p,std::span(wire).first(width),0,crypto);
        const auto salt=std::span(boot).first(32);
        const auto shred=crypto?shredding_key(boot):std::span<const std::uint8_t>{};
        const auto body=[&](std::size_t cycle) {
            const auto group=systematic(p,std::span(wire).subspan(cycle*width,width),cycle,crypto,salt);
            if(crypto)return fast::testing::open_group(p,*crypto,salt,shred,cycle-1,group);
            return Bytes(group.begin(),group.end()-32);
        };
        const auto continuation=body(1),final=body(2);
        auto protected_source=source;
        if(!crypto)apply_public_source_cipher(salt,protected_source);
        check(continuation[0]==0 && std::equal(protected_source.begin(),protected_source.end(),continuation.begin()+1),
            "acoustic continuation flag protects the configured source transform");
        check(final[0]==1 && final[1]==0x80 && std::all_of(final.begin()+2,final.end(),[](auto b){return !b;}),
            "acoustic final empty cycle has independent flag/delimiter/zero-fill layout");
        StreamDecoder received(p,crypto);feed(received,wire);
        check(!received.snapshot().failed && !received.snapshot().physical_end &&
              !received.snapshot().complete && !received.snapshot().source_bytes && !received.result(),
            "acoustic valid protected final cycle cannot expose source or physical completion");
        received.finish(false);
        check(!received.snapshot().failed && !received.snapshot().physical_end && !received.result(),
            "acoustic codec EOF cannot substitute for scored physical absence");
        received.finish(true);
        check(received.snapshot().complete && received.snapshot().authenticated==encrypted &&
              Bytes(received.result()->bytes().begin(),received.result()->bytes().end())==source,
            "acoustic source becomes available only after explicit physical completion");
        check(received.snapshot().ldpc_frames==3*depth && !received.snapshot().ldpc_failed_frames,
            "acoustic half and three-quarter LDPC depth geometry");
        const auto seal_final=[&](const Bytes& area) {
            return crypto?fast::testing::seal_group(p,*crypto,salt,shred,1,Bytes(16),area):public_group(p,salt,1,area);
        };
        for(unsigned defect=0;defect<4;++defect) {
            auto area=final;
            if(defect==0)area[0]=2;
            if(defect==1)area[0]=0;
            if(defect==2)area[1]=0;
            if(defect==3)area.back()=7;
            const auto replacement=code_systematic(p,seal_final(area),2,0,crypto,salt);
            StreamDecoder malformed(p,crypto);feed(malformed,std::span(wire).first(2*width));feed(malformed,replacement);
            check(!malformed.snapshot().failed && !malformed.result(),
                "acoustic integrity-valid source syntax remains deferred");
            malformed.finish(false);
            check(!malformed.snapshot().failed && !malformed.result(),"acoustic malformed padding is not interpreted at EOF");
            malformed.finish(true);
            check(malformed.snapshot().failed && !malformed.snapshot().complete && !malformed.result(),
                "acoustic malformed final flag or padding rejected at physical end");
        }
        auto corrupted_group=seal_final(final);corrupted_group.back()^=1;
        const auto corrupted=code_systematic(p,corrupted_group,2,0,crypto,salt);
        StreamDecoder bad_integrity(p,crypto);feed(bad_integrity,std::span(wire).first(2*width));feed(bad_integrity,corrupted);
        check(bad_integrity.snapshot().failed && !bad_integrity.snapshot().physical_end && !bad_integrity.result(),
            "acoustic LDPC/RS success cannot bypass corrupted full integrity check");
        feed(bad_integrity,std::span(wire).last(width));bad_integrity.finish(true);
        check(bad_integrity.snapshot().failed && !bad_integrity.result(),"acoustic integrity failure keeps whole-file completion unavailable");
        StreamDecoder truncated(p,crypto);feed(truncated,std::span(wire).first(2*width));truncated.finish(true);
        check(truncated.snapshot().failed && !truncated.result(),"acoustic lost final cycle cannot complete a protected prefix");
        auto wrong_channel=p;wrong_channel.channel=Channel::wire;
        check(profile_id(wrong_channel)!=profile_id(p),"acoustic and cable channel domains differ at identical geometry");
        StreamDecoder mismatch(wrong_channel,crypto);feed(mismatch,std::span(wire).first(width));
        check(mismatch.snapshot().failed && !mismatch.result(),"acoustic bootstrap cannot be accepted under cable identity");
    }
}
void capacity_ofdm_context() {
    auto cable=capacity_profile(),unused=cable;
    unused.ofdm_fft_size=4096;unused.ofdm_receiver_memory_samples=2048;
    unused.ofdm_pilot_stride=16;
    unused.ofdm_low_hz=1000;unused.ofdm_high_hz=12000;
    check(profile_id(cable)==profile_id(unused),"unused OFDM settings cannot alter cable wire identity");
    for(bool encrypted:{false,true}) {
        const auto p=capacity_profile(Channel::acoustic);
        check(p.acoustic_ofdm,"explicit acoustic capacity selects OFDM");
        const auto crypto=encrypted?std::optional<Crypto>(key()):std::nullopt;
        const Bytes source{0,0x80,0xff,0};const auto wire=transmit(p,crypto,source);
        const auto width=cycle_intervals(p)*physical_interval_bits;
        StreamDecoder good(p,crypto);feed(good,wire);good.finish(false);
        check(!good.result() && !good.snapshot().physical_end,"OFDM codec context does not complete at source EOF");
        good.finish(true);
        check(good.snapshot().complete && Bytes(good.result()->bytes().begin(),good.result()->bytes().end())==source,
            "OFDM profile retains source and physical-end contract");
        auto local_memory=p;
        local_memory.ofdm_receiver_memory_samples=p.ofdm_receiver_memory_samples/2;
        check(profile_id(local_memory)==profile_id(p),"OFDM receiver memory changed the sender identity");
        StreamDecoder local(local_memory,crypto);feed(local,wire);local.finish(true);
        check(local.result()&&local.snapshot().complete,"local equalizer memory changed OFDM source verification");
        std::array<Profile,6> mismatch{p,p,p,p,p,p};
        mismatch[0].acoustic_ofdm=false;
        mismatch[1].extended_training=true;
        mismatch[2].ofdm_fft_size=p.ofdm_fft_size==32768?16384:2*p.ofdm_fft_size;
        mismatch[3].ofdm_low_hz+=125;
        mismatch[4].ofdm_high_hz-=125;
        mismatch[5].ofdm_pilot_stride=p.ofdm_pilot_stride==8?16:8;
        for(const auto& changed:mismatch) {
            check(profile_id(changed)!=profile_id(p),"OFDM waveform geometry is integrity-bound");
            StreamDecoder wrong(changed,crypto);feed(wrong,std::span(wire).first(width));
            check(wrong.snapshot().failed && !wrong.result(),"OFDM bootstrap rejects mismatched local waveform geometry");
        }
    }
}
void capacity_parallel_decode() {
    // Independent serial orchestration of the same public FEC primitives. The
    // receiver must retain this ordering even when later workers finish first.
    const auto serial=[](const Profile& p,std::span<const std::uint8_t> rotations,
                         std::span<const float> wire,std::uint64_t ordinal,
                         const std::optional<Crypto>& crypto,std::span<const std::uint8_t> salt,
                         DecodeSnapshot& stats) {
        if(std::ranges::any_of(wire,[](float metric){return !std::isfinite(metric);}))
            throw Error("Non-finite fast soft evidence");
        const auto interval_width=detail::line_input_bits(p);
        std::vector<float> logical(cycle_intervals(p)*interval_width);
        const auto mask=fast::testing::capacity_whitening_mask(p,wire.size(),ordinal,crypto,salt);
        std::vector<float> physical(wire.begin(),wire.end());
        for(std::size_t i=0;i<wire.size();++i)if(mask[i])physical[i]=-physical[i];
        for(std::size_t interval=0;interval<cycle_intervals(p);++interval)
            detail::decode_line_interval(p,std::span(physical).subspan(interval*physical_interval_bits,physical_interval_bits),
                std::span(logical).subspan(interval*interval_width,interval_width));
        Bytes decoded;std::vector<float> soft(ldpc::coded_bits);
        for(unsigned frame=0;frame<p.interleave_depth;++frame) {
            for(std::size_t column=0;column<soft.size();++column) {
                const auto position=column*p.interleave_depth+
                    (frame+rotations[column])%p.interleave_depth;
                soft[column]=logical[position];
            }
            const auto input=ldpc::deinterleave(soft);
            const auto result=ldpc::decode(input,p.code_rate);
            ++stats.ldpc_frames;stats.ldpc_iterations+=result.iterations;
            if(!result.converged)++stats.ldpc_failed_frames;
            for(std::size_t bit=0;bit<result.bytes.size()*8;++bit)
                if(input[bit]!=0 && ((input[bit]>0)!=bool((result.bytes[bit/8]>>(7-bit%8))&1U)))++stats.ldpc_changed_bits;
            decoded.insert(decoded.end(),result.bytes.begin(),result.bytes.end());
        }
        if(decoded.size()%2) {
            if(decoded.back())throw Error("Noncanonical capacity LDPC alignment fill");
            decoded.pop_back();
        }
        const auto before=decoded;
        (void)outer_rs::correct(decoded,capacity_parity_symbols(p));
        for(std::size_t i=0;i<decoded.size();++i)if(decoded[i]!=before[i])++stats.corrected_bytes;
        decoded.resize(decoded.size()-2*capacity_parity_symbols(p));return decoded;
    };
    for(unsigned scenario=0;scenario<5;++scenario) {
        auto p=capacity_profile(Channel::acoustic);p.constellation=64;
        p.code_rate=CodeRate::three_quarters;p.interleave_depth=scenario==4?16:4;
        const Bytes source{0,0x80,0xff,9,0};const auto crypto=key();
        auto encoder=fast::testing::deterministic_encoder(p,crypto,byte_source(source),0x706172616c6c656cULL);
        Bytes wire;std::array<std::uint8_t,physical_interval_bits> interval{};
        while(encoder.next_interval(interval))wire.insert(wire.end(),interval.begin(),interval.end());
        Bytes rotations(ldpc::coded_bits);
        for(std::size_t i=0;i<rotations.size();++i)rotations[i]=static_cast<std::uint8_t>(fast::testing::capacity_interleave_rotation(p,i));
        const auto width=cycle_intervals(p)*physical_interval_bits;
        std::vector<float> soft(wire.size());std::mt19937 rng(0x6c647063U+scenario);
        std::normal_distribution<float> noise(0.F,1.F);
        for(std::size_t i=0;i<soft.size();++i) {
            const auto sign=wire[i]?1.F:-1.F;
            soft[i]=scenario==1?2.F*(sign+.45F*noise(rng))/(.45F*.45F):12.F*sign;
            if(scenario==2 && i<width)soft[i]=noise(rng)*.25F;
        }
        if(scenario==3) {
            // The physical line decoder must reject non-finite input after
            // the clean bootstrap and before scheduling any new LDPC work.
            const auto at=[&](unsigned frame,std::size_t column) {
                return column*p.interleave_depth+(frame+fast::testing::capacity_interleave_rotation(p,column))%p.interleave_depth;
            };
            const auto nan_at=physical_bit_for_logical(p,at(2,10),1);
            const auto inf_at=physical_bit_for_logical(p,at(3,0),1);
            soft[nan_at]=std::numeric_limits<float>::quiet_NaN();
            soft[inf_at]=std::numeric_limits<float>::infinity();
        }
        DecodeSnapshot expected;std::string error;double serial_ms=0,scheduled_ms=0;
        StreamDecoder rx(p,crypto);
        const auto bootstrap=systematic(p,std::span(wire).first(width),0,crypto);
        const auto salt=std::span(bootstrap).first(32);
        for(std::size_t cycle=0;cycle<wire.size()/width;++cycle) {
            const auto clean_systematic=systematic(p,std::span(wire).subspan(cycle*width,width),cycle,crypto,salt);
            auto start=std::chrono::steady_clock::now();
            try {
                const auto decoded=serial(p,rotations,std::span(soft).subspan(cycle*width,width),cycle,crypto,salt,expected);
                check(decoded==clean_systematic,
                    "serial acoustic FEC recovers exact clean/noisy coding area");
            }catch(const Error& e) {error=e.what();}
            serial_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            start=std::chrono::steady_clock::now();
            for(std::size_t i=cycle*width;i<(cycle+1)*width;i+=physical_interval_bits)
                rx.push_interval(std::span(soft).subspan(i,physical_interval_bits));
            scheduled_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            const auto actual=rx.snapshot();
            check(actual.ldpc_frames==expected.ldpc_frames && actual.ldpc_failed_frames==expected.ldpc_failed_frames &&
                actual.ldpc_iterations==expected.ldpc_iterations && actual.ldpc_changed_bits==expected.ldpc_changed_bits &&
                actual.corrected_bytes==expected.corrected_bytes,"parallel acoustic FEC diagnostics equal serial frame order");
            if(!error.empty()) {
                check(actual.failed && actual.status==error && !rx.result(),"parallel acoustic worker/RS exception propagates and fails closed");
                break;
            }
            check(!actual.failed && !rx.result(),"parallel acoustic coding success still awaits physical completion");
        }
        if(scenario==2)check(!error.empty() && expected.ldpc_failed_frames==4 && expected.ldpc_iterations==4*ldpc::default_iterations,
            "fully corrupt acoustic cycle exercises four bounded maximum-iteration workers");
        if(scenario==3)check(error=="Non-finite fast soft evidence" && expected.ldpc_frames==p.interleave_depth,
            "non-finite physical evidence preserves preceding bootstrap statistics and schedules no new frames");
        rx.finish(true);
        if(scenario<2 || scenario==4)check(error.empty() && rx.result() &&
            Bytes(rx.result()->bytes().begin(),rx.result()->bytes().end())==source,"parallel acoustic output is exact at physical end");
        else check(rx.snapshot().failed && !rx.result(),"parallel acoustic decode failure remains terminal at physical end");
        std::cout<<"acoustic LDPC scheduling scenario="<<scenario<<" depth="<<p.interleave_depth
            <<" serial_ms="<<serial_ms<<" scheduled_ms="<<scheduled_ms<<" frames="<<expected.ldpc_frames
            <<" iterations="<<expected.ldpc_iterations<<" failed_frames="<<expected.ldpc_failed_frames<<'\n';
    }
}
void small_ldpc_contracts() {
    for(unsigned n:{648U,1296U,1944U})
    for(auto rate:{CodeRate::half,CodeRate::two_thirds,CodeRate::three_quarters})
    for(unsigned depth:{2U,3U})for(bool encrypted:{false,true}) {
        auto p=capacity_profile(Channel::acoustic_short);p.ldpc_frame_bits=n;p.code_rate=rate;p.interleave_depth=depth;
        const auto crypto=encrypted?std::optional<Crypto>(key()):std::nullopt;
        const auto capacity=capacity_source_bytes_per_cycle(p,encrypted);
        check(capacity_information_bytes(p)==depth*(ldpc::data_bits(rate,n)/8),"small byte-shortened fixed geometry");
        for(auto size:{std::size_t{0},capacity-1,capacity,capacity+1}) {
            Bytes source(size);for(std::size_t i=0;i<size;++i)source[i]=static_cast<std::uint8_t>(71*i+3);
            if(size)source.back()=0;
            const auto wire=transmit(p,crypto,source);
            const auto protected_size=size+(encrypted?private_mac_bytes:0);
            check(wire.size()==(2+protected_size/capacity)*cycle_intervals(p)*physical_interval_bits,
                "small LDPC exact boundary retains final cycle");
            StreamDecoder rx(p,crypto);feed(rx,wire);rx.finish(false);
            check(!rx.result()&&!rx.snapshot().source_bytes&&!rx.snapshot().physical_end,
                "small LDPC source stays hidden at codec end and EOF");
            rx.finish(true);
            check(rx.result()&&Bytes(rx.result()->bytes().begin(),rx.result()->bytes().end())==source,
                "small LDPC exact source/trailing zero recovery");
            check(rx.snapshot().authenticated==encrypted&&!rx.snapshot().failed_cycles,
                "small LDPC integrity mode retained");
            check(estimate_transmission(p,encrypted,size).intervals==wire.size()/physical_interval_bits,
                "small LDPC estimate follows actual frame padding");
        }
        const auto wire=transmit(p,crypto,Bytes(capacity*3+7,0x5a));
        StreamDecoder erased(p,crypto);std::array<float,physical_interval_bits> soft{};
        const auto width=cycle_intervals(p)*physical_interval_bits;
        for(std::size_t at=0;at<wire.size();at+=physical_interval_bits) {
            for(std::size_t i=0;i<soft.size();++i)soft[i]=at>=width&&at<2*width?0.F:(wire[at+i]?12.F:-12.F);
            erased.push_interval(soft);
        }
        erased.finish(true);
        check(!erased.result()&&erased.snapshot().failed&&erased.snapshot().failed_cycles==1,
            "small LDPC absent cycle preserves its hole while later cycles retain position");
        StreamDecoder wrong(p,encrypted?std::optional<Crypto>(key(1)):std::optional<Crypto>(key()));
        feed(wrong,wire);wrong.finish(true);check(!wrong.result(),"small LDPC wrong key or mode fails closed");
    }
}
void capacity_alignment_fill_recovery() {
    // The 1,296-bit, 3/4 code has an odd information-byte count per frame.
    // Three frames therefore leave a fixed zero byte outside the RS word.
    // Send a deliberately wrong decoded value there in a middle coding cycle;
    // the receiver knows the fill value and must still verify this and later
    // cycles without relaxing source integrity or physical completion.
    auto p=capacity_profile(Channel::acoustic_short);p.constellation=4;
    p.ldpc_frame_bits=1296;p.code_rate=CodeRate::three_quarters;p.interleave_depth=3;
    const auto capacity=capacity_source_bytes_per_cycle(p,false);
    Bytes source(capacity*2+7);
    for(std::size_t i=0;i<source.size();++i)source[i]=static_cast<std::uint8_t>(i*73U+11U);
    source.back()=0;
    const auto canonical=transmit(p,std::nullopt,source);
    const auto width=cycle_intervals(p)*physical_interval_bits;
    auto wire=canonical;
    const auto first_codeword=systematic(p,std::span(canonical).first(width));
    const auto middle_salt=std::span(first_codeword).first(32);
    const auto evidence_middle=unframe_cycle(p,std::span(canonical).subspan(width,width),1,{},middle_salt);
    Bytes logical_middle(evidence_middle.size());
    std::ranges::transform(evidence_middle,logical_middle.begin(),[](float llr){return llr>0?1:0;});
    const auto frame_bytes=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8;
    std::size_t first_fill_position=0;
    for(std::size_t bit=(frame_bytes-1)*8;bit<frame_bytes*8;++bit) {
        std::size_t column=0;
        while(column<p.ldpc_frame_bits && ldpc::interleave_index(column,p.ldpc_frame_bits)!=bit)++column;
        check(column<p.ldpc_frame_bits,"alignment fill maps to transmitted LDPC position");
        const auto logical=column*p.interleave_depth+
            (p.interleave_depth-1+fast::testing::capacity_interleave_rotation(p,column))%p.interleave_depth;
        const auto at=physical_bit_for_logical(p,logical,1);
        if(!first_fill_position)first_fill_position=at;
        logical_middle[logical]^=1U;
    }
    frame_cycle(p,logical_middle,std::span(wire).subspan(width,width),1,{},middle_salt);

    StreamDecoder rx(p,std::nullopt);feed(rx,wire);
    check(rx.snapshot().coding_cycles==wire.size()/width && !rx.snapshot().failed_cycles,
        "fixed LDPC alignment fill is recovered as known zero and later cycles decode");
    rx.finish(true);
    check(rx.snapshot().complete && rx.result() &&
          Bytes(rx.result()->bytes().begin(),rx.result()->bytes().end())==source,
        "alignment fill recovery preserves checksum and physical-end requirements");

    StreamDecoder nonfinite(p,std::nullopt);
    std::array<float,physical_interval_bits> evidence{};
    for(std::size_t at=0;at<canonical.size();at+=physical_interval_bits) {
        for(std::size_t i=0;i<evidence.size();++i)evidence[i]=canonical[at+i]?12.F:-12.F;
        if(first_fill_position>=at && first_fill_position<at+evidence.size())
            evidence[first_fill_position-at]=std::numeric_limits<float>::quiet_NaN();
        nonfinite.push_interval(evidence);
    }
    check(nonfinite.snapshot().failed && nonfinite.snapshot().decoding_stopped &&
          nonfinite.snapshot().status=="Non-finite fast soft evidence",
        "known-zero alignment evidence cannot mask non-finite received LLRs");

    // A parity-consistent alternate LDPC word carrying nonzero alignment must
    // either be rejected, or reconstruct the exact canonical source under the
    // fixed-zero prior and pass the independent full-source checksum.
    auto malformed=canonical;
    const auto boot=systematic(p,std::span(canonical).first(width),0);
    const auto salt=std::span(boot).first(32);
    const auto middle=systematic(p,std::span(canonical).subspan(width,width),1,std::nullopt,salt);
    const auto alternate=code_systematic(p,middle,1,0x80,std::nullopt,salt);
    std::copy(alternate.begin(),alternate.end(),malformed.begin()+static_cast<std::ptrdiff_t>(width));
    StreamDecoder alternate_rx(p,std::nullopt);feed(alternate_rx,malformed);alternate_rx.finish(true);
    const auto alternate_result=alternate_rx.result();
    const bool reconstructed=alternate_rx.snapshot().complete && !alternate_rx.snapshot().failed_cycles &&
        alternate_result && Bytes(alternate_result->bytes().begin(),alternate_result->bytes().end())==source;
    const bool rejected=alternate_rx.snapshot().physical_end && alternate_rx.snapshot().failed_cycles==1 &&
        !alternate_rx.snapshot().decoding_stopped && alternate_rx.snapshot().checksum_groups>=2 &&
        fast::testing::retained_source_area(alternate_rx,2).has_value() && !alternate_result;
    check(reconstructed||rejected,
        "alternate alignment either reconstructs exact checksummed source under fixed zero or is rejected while later cycles decode");
}
Profile short_fill_profile(bool long_delay) {
    ChannelAssumptions spread;
    if(long_delay) {
        spread.delay_ms=35.;
        spread.doppler_hz=.5;
    }
    auto profile=resolve_snr_preset(Channel::acoustic_short,22.,spread).profile;
    check(profile.ofdm_interleaved&&profile.ofdm_long_delay==long_delay&&
          profile.interleave_depth==2&&profile.ldpc_frame_bits==1944,
          "known-fill fixture uses a supported interleaved Short profile");
    return profile;
}
void signature_airtime() {
    constexpr std::size_t footer=12,mandatory=footer+200,through_sqisign_v=620;
    constexpr std::size_t through_falcon=2084,through_ml_dsa=4504,through_rsa=5016;
    const auto profile=short_fill_profile(false);
    const auto width=capacity_source_bytes_per_cycle(profile,false);
    const auto plain_samples=[](const Profile& selected,std::size_t size) {
        return estimate_transmission(selected,false,size).samples;
    };
    const auto fits=[&](const Profile& selected,std::size_t encoded,std::size_t trailer) {
        const auto original=plain_samples(selected,encoded);
        const auto active=original-end_silence_samples(selected);
        return plain_samples(selected,encoded+trailer)<=original+active/10;
    };
    const auto check_trailer=[&](const Profile& selected,std::size_t encoded,std::size_t trailer,const char* message) {
        const auto signed_estimate=estimate_transmission(selected,false,encoded,true,false,SourceDescription{encoded});
        const auto reference=estimate_transmission(selected,false,encoded+trailer);
        check(signed_estimate.samples==reference.samples&&signed_estimate.intervals==reference.intervals,message);
    };

    const auto mandatory_only=width-1;
    check(!fits(profile,mandatory_only,mandatory),"mandatory SQIsign-I fixture exceeds the optional budget");
    check_trailer(profile,mandatory_only,mandatory,"mandatory SQIsign-I stays even when its airtime exceeds 10 percent");

    const auto no_falcon=84*width;
    constexpr std::size_t falcon_without_sqisign_v=1676,rsa_without_later_pq=1132;
    const auto baseline=plain_samples(profile,no_falcon);
    check(fits(profile,no_falcon,falcon_without_sqisign_v)&&!fits(profile,no_falcon,through_falcon)&&
          plain_samples(profile,no_falcon+through_falcon)<=baseline+baseline/10&&
          fits(profile,no_falcon,rsa_without_later_pq)&&
          plain_samples(profile,no_falcon+rsa_without_later_pq)>plain_samples(profile,no_falcon+through_sqisign_v),
          "the active-waveform boundary distinguishes independent budgets, counted drain and premature RSA");
    check_trailer(profile,no_falcon,through_sqisign_v,"optional signatures use the cumulative budget and RSA requires all PQ signatures");

    const auto no_rsa=204*width;
    check(fits(profile,no_rsa,through_ml_dsa)&&!fits(profile,no_rsa,through_rsa),
          "all PQ signatures fit at this boundary while RSA exceeds the cumulative budget");
    check_trailer(profile,no_rsa,through_ml_dsa,"all eligible PQ signatures fit while RSA crosses the threshold");

    auto wire=capacity_profile(Channel::wire);
    wire.interleave_depth=1;
    wire.burst_data_cycles=3;
    wire.burst_parity_cycles=2;
    const auto rsa=capacity_source_bytes_per_cycle(wire,false)-4800;
    check(fits(wire,rsa,through_rsa)&&plain_samples(wire,rsa+through_rsa)>plain_samples(wire,rsa+through_ml_dsa),
          "fast wire fixture distinguishes RSA by airtime and all five signatures fit the 10 percent limit");
    check_trailer(wire,rsa,through_rsa,"RSA is included when all PQ signatures and the full suite fit");
}
void short_bootstrap_fill_recovery(bool long_delay) {
    const auto profile=short_fill_profile(long_delay);
    const Bytes source{'f','o','x'};
    const auto make_wire=[&](const Profile& p) {
        auto encoder=fast::testing::deterministic_encoder(p,std::nullopt,byte_source(source),
            1781,SourceEncoding::raw);
        Bytes wire;
        std::array<std::uint8_t,physical_interval_bits> interval{};
        while(encoder.next_interval(interval))wire.insert(wire.end(),interval.begin(),interval.end());
        return wire;
    };
    const auto corrupt_fill=[&](const Profile& p,Bytes wire) {
        const auto width=cycle_intervals(p)*physical_interval_bits;
        auto bootstrap=std::span(wire).first(width);
        const auto systematic_bytes=systematic(p,bootstrap).size();
        const auto frame_bytes=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8;
        const auto evidence=unframe_cycle(p,bootstrap,0,{},{});
        Bytes logical(evidence.size());
        std::ranges::transform(evidence,logical.begin(),[](float value){return value>0.F;});
        for(unsigned block=0;block<p.interleave_depth;++block) {
            for(std::size_t column=0;column<p.ldpc_frame_bits;++column) {
                const auto bit=ldpc::interleave_index(column,p.ldpc_frame_bits);
                const auto byte=block*frame_bytes+bit/8;
                if(bit>=frame_bytes*8||byte<64||byte>=systematic_bytes)continue;
                const auto slot=(block+fast::testing::capacity_interleave_rotation(p,column))%p.interleave_depth;
                logical[column*p.interleave_depth+slot]^=1U;
            }
        }
        frame_cycle(p,logical,bootstrap,0,{},{});
        return wire;
    };

    auto without_retry=profile;
    without_retry.ofdm_long_delay=false;
    without_retry.ofdm_interleaved=false;
    StreamDecoder control(without_retry,std::nullopt);
    feed(control,corrupt_fill(without_retry,make_wire(without_retry)));
    check(control.snapshot().decoding_stopped && !control.result(),
        "unconditioned decoder rejects the corrupted bootstrap");

    const auto canonical=make_wire(profile);
    StreamDecoder recovered(profile,std::nullopt);
    feed(recovered,corrupt_fill(profile,canonical));
    check(!recovered.snapshot().failed && recovered.snapshot().checksum_groups==1 && !recovered.result(),
        "known bootstrap fill restores the correct protected source without completing early");
    recovered.finish(true);
    check(recovered.result() && std::ranges::equal(recovered.result()->bytes(),source) &&
          recovered.snapshot().ldpc_frames==2*profile.interleave_depth && recovered.snapshot().ldpc_changed_bits>1000,
        "bootstrap retry preserves exact source, unique frame counts and changes measured against received signs");

    const auto width=cycle_intervals(profile)*physical_interval_bits;
    auto malformed=systematic(profile,std::span(canonical).first(width));
    malformed[64]=0x80;
    StreamDecoder invalid(profile,std::nullopt);
    feed(invalid,code_systematic(profile,malformed,0));
    invalid.finish(true);
    check(invalid.snapshot().decoding_stopped && invalid.snapshot().status=="Fast public bootstrap checksum failed" &&
          !invalid.snapshot().ldpc_iterations && !invalid.result(),
        "a clean FEC word with noncanonical bootstrap fill is rejected without a recovery retry");
}
void short_public_final_padding_recovery(Profile profile) {
    // Make each injected metric address an independent systematic bit.
    profile.differential_encoding=DifferentialEncoding::disabled;
    const auto cycle_bits=cycle_intervals(profile)*physical_interval_bits;
    const auto width=source_bytes_per_group(profile,false);
    // Compact Short places its fixed zero header before later source areas.
    const bool combined=source_bootstrap_framing(profile);
    const std::size_t body_offset=combined?32:0;
    const auto info_bits=ldpc::data_bits(profile.code_rate,profile.ldpc_frame_bits);
    const auto label_width=modulation_bits_per_symbol(profile);
    const auto exercise=[&](const Bytes& source,const std::optional<AmateurKey>& credential,
                            std::size_t signature_trailer_bytes,std::size_t source_areas) {
        auto prepared=prepare_xz_source(byte_source(source));
        const auto encoded_size=prepared.encoded.size();
        const auto description=prepared.source_description();
        const auto packed_bytes=encoded_size+signature_trailer_bytes;
        const auto delimiter=packed_bytes%(width-1)+1;
        check(estimate_transmission(profile,false,encoded_size,credential.has_value(),false,description).samples==
              estimate_transmission(profile,false,packed_bytes).samples,
              "final-padding fixture uses the expected authentication trailer cadence");
        auto encoder=credential?StreamEncoder(profile,std::nullopt,std::move(prepared.encoded),description,
                                               SourceEncoding::xz,credential):
            fast::testing::deterministic_encoder(profile,std::nullopt,byte_source(std::move(prepared.encoded)),1781,
                                                  SourceEncoding::xz);
        Bytes wire;
        std::array<std::uint8_t,physical_interval_bits> interval{};
        while(encoder.next_interval(interval))wire.insert(wire.end(),interval.begin(),interval.end());
        const auto final_cycle=source_areas-static_cast<std::size_t>(combined);
        check(wire.size()==(final_cycle+1)*cycle_bits&&delimiter+32<width,
              "final-padding fixture fills the expected source cycles and leaves a known tail");
        if(source_areas>1)check((delimiter-1)%4!=0,
              "multi-area final padding is aligned only after accounting for preceding encoded bytes");

        // Erase inner LDPC parity and introduce weak errors in more outer
        // Reed–Solomon symbols than the deployed outer word can correct.
        std::vector<float> weight(wire.size(),1.F);
        for(unsigned block=0;block<profile.interleave_depth;++block) {
            for(std::size_t column=0;column<profile.ldpc_frame_bits;++column) {
                const auto bit=ldpc::interleave_index(column,profile.ldpc_frame_bits);
                const auto byte=block*(info_bits/8)+bit/8;
                const bool weak_header=byte<body_offset;
                const bool weak_tail=byte>body_offset+delimiter&&byte<body_offset+width;
                const bool weak_fill=bit%8==0&&(weak_header||weak_tail)&&byte%7==0;
                if(bit<info_bits&&!weak_fill)continue;
                const auto slot=(block+fast::testing::capacity_interleave_rotation(profile,column))%profile.interleave_depth;
                const auto position=physical_bit_for_logical(profile,column*profile.interleave_depth+slot,final_cycle);
                const auto scale=bit>=info_bits?0.F:-.07F;
                weight[position]=scale;
                if((position%physical_interval_bits)/label_width%detail::line_label_block_length(profile)==0) {
                    weight[position+label_width]=scale;
                    weight[position+2*label_width]=scale;
                }
            }
        }
        const auto feed_damage=[&](StreamDecoder& rx) {
            std::array<float,physical_interval_bits> evidence{};
            for(std::size_t at=0;at<wire.size();at+=evidence.size()) {
                for(std::size_t i=0;i<evidence.size();++i)
                    evidence[i]=(wire[at+i]?12.F:-12.F)*weight[at+i];
                rx.push_interval(evidence);
            }
            check(rx.snapshot().failed_cycles==1&&!rx.snapshot().decoding_stopped&&
                  rx.snapshot().status=="Uncorrectable capacity Reed-Solomon cycle"&&!rx.result()&&
                  rx.snapshot().checksum_groups==source_areas-1,
                  "damaged final padding fails ordinary FEC before physical completion");
        };

        constexpr std::uint64_t quota=1U<<20;
        StreamDecoder recovered(profile,std::nullopt,quota,SourceEncoding::xz,credential);
        feed_damage(recovered);
        recovered.finish(false);
        check(!recovered.snapshot().physical_end&&!recovered.result()&&recovered.snapshot().failed_cycles==1,
              "transport EOF cannot trigger final-padding recovery or publish content");
        recovered.finish(true);
        check(recovered.result()&&std::ranges::equal(recovered.result()->bytes(),source)&&
              recovered.result()->authenticated()==credential.has_value()&&recovered.snapshot().failed_cycles==0&&
              recovered.snapshot().ldpc_frames==(final_cycle+1)*profile.interleave_depth&&
              recovered.snapshot().checksum_groups==source_areas,
              "physical completion recovers the exact checksummed source and preserves signature and counters");

        if(credential&&(combined||source_areas==1)) {
            StreamDecoder wrong(profile,std::nullopt,quota,SourceEncoding::xz,AmateurKey::generate());
            feed_damage(wrong);wrong.finish(true);
            check(!wrong.result()&&wrong.snapshot().status=="Fast AMATEUR signature verification failed",
                  "a recovered checksummed area still requires the selected authentication credential");
        }else if(!credential) {
            StreamDecoder interior(profile,std::nullopt,quota,SourceEncoding::xz);
            feed_damage(interior);feed(interior,std::span(wire).first(physical_interval_bits));interior.finish(true);
            const auto later=interior.snapshot();
            const bool retained_failure=combined?later.coding_cycles==source_areas+1&&later.failed_cycles>=1:
                later.failed_cycles==1;
            check(!interior.result()&&retained_failure,
                  "later observed DATA prevents recovery of the earlier area as final");

            StreamDecoder erased(profile,std::nullopt,quota,SourceEncoding::xz);
            feed(erased,std::span(wire).first(cycle_bits));
            const std::array<float,physical_interval_bits> no_evidence{};
            for(std::size_t i=0;i<cycle_intervals(profile);++i)erased.push_interval(no_evidence);
            erased.finish(true);
            check(erased.snapshot().physical_end&&erased.snapshot().coding_cycles==2&&
                  erased.snapshot().failed_cycles==1&&erased.snapshot().checksum_groups==static_cast<unsigned>(combined)&&
                  !erased.result(),
                  "a valid bootstrap and physical end cannot recover a completely erased source cycle");

            if(combined) {
                const auto opening=systematic(profile,std::span(wire).first(cycle_bits));
                const auto salt=std::span(opening).first(body_offset);
                auto bad_final=systematic(profile,std::span(wire).last(cycle_bits),final_cycle,{},salt);
                bad_final[0]=1;
                const auto recoded=code_systematic(profile,bad_final,final_cycle,0,{},salt);
                StreamDecoder bad_header(profile,std::nullopt,quota,SourceEncoding::xz);
                feed(bad_header,std::span(wire).first(final_cycle*cycle_bits));
                feed(bad_header,recoded);bad_header.finish(true);
                check(!bad_header.result()&&bad_header.snapshot().status=="Noncanonical Fast source header fill",
                    "later Short reserved zeros remain canonical even when the FEC and source tag agree");

                StreamDecoder missing_opening(profile,std::nullopt,quota,SourceEncoding::xz);
                for(std::size_t i=0;i<cycle_intervals(profile);++i)missing_opening.push_interval(no_evidence);
                missing_opening.finish(true);
                check(!missing_opening.result()&&missing_opening.snapshot().decoding_stopped,
                    "the initial compact Short area still needs its original salt and checksum");
            }
        }
    };

    const std::optional<AmateurKey> signer=AmateurKey::generate();
    const Bytes short_text{'f','o','x'};
    // Compact Short needs a slightly longer compressed body for the MAC to
    // cross into a third source area and leave enough known fill to corrupt.
    const Bytes compact_signed_text{'f','o','x','e','s'};
    exercise(short_text,{},0,combined?2:1);
    exercise(combined?compact_signed_text:short_text,signer,44,combined?3:1);
    if(!combined) {
        Bytes multi_area(180);
        std::mt19937 random(179);
        std::ranges::generate(multi_area,[&] {return static_cast<std::uint8_t>(random());});
        exercise(multi_area,signer,212,3);
    }
}
void compact_short_final_padding_recovery() {
    const ChannelAssumptions assumptions{.baseband_ppm=100.,.delay_ms=2.,.doppler_hz=1.};
    const auto tested=resolve_snr_preset(Channel::acoustic_short,22.,assumptions);
    const auto profile=resolve_generous_snr_preset(tested,10.,20,assumptions).profile;
    check(source_bootstrap_framing(profile)&&profile.modulation==ModulationFamily::qam&&
          profile.symbol_rate==125.&&profile.constellation==4&&source_bytes_per_group(profile,false)==52,
        "final-padding fixture uses the compact Short QAM preset");
    short_public_final_padding_recovery(profile);
}
void live_xz_filler() {
    const auto signer=std::optional{AmateurKey::generate()};
    const std::optional<Crypto> private_key=key();
    auto profile=capacity_profile(Channel::wire);
    profile.interleave_depth=1;
    const auto exercise=[&](const std::optional<Crypto>& crypto,const std::optional<AmateurKey>& credential,
                            std::size_t size,bool attachment_mode,bool complete,bool shellcode=false) {
        constexpr std::string_view filename="message.bin";
        const auto chunk=std::min(std::size_t{16384},capacity_source_bytes_per_cycle(profile,crypto.has_value()));
        Bytes source(size);
        std::mt19937 random(96);
        std::ranges::generate(source,[&]{return static_cast<std::uint8_t>(random());});
        std::size_t generated=0;
        bool ended=false;
        SourceReader reader=[&](std::span<std::uint8_t> out) {
            check(out.size()<=chunk,"Live XZ source read beyond its bounded chunk");
            const auto count=std::min(out.size(),source.size()-generated);
            std::copy_n(source.begin()+static_cast<std::ptrdiff_t>(generated),count,out.begin());
            generated+=count;
            ended=count==0;
            return count;
        };
        if(attachment_mode)reader=attachment::source(std::move(reader),filename,source.size());
        unsigned descriptions=0;
        auto tx=StreamEncoder::stream_xz(profile,crypto,live_xz_source(std::move(reader),chunk),[&] {
            check(ended,"Live XZ encoder asked for a final source description before EOF");
            ++descriptions;
            return SourceDescription{generated,attachment_mode};
        },credential);
        check(!generated&&!ended,"Live XZ encoder staged the source before playback");

        StreamDecoder rx(profile,crypto,1U<<20,SourceEncoding::xz,credential,shellcode);
        std::array<std::uint8_t,physical_interval_bits> interval{};
        check(tx.next_interval(interval)&&!ended,"Live XZ encoder waited for source EOF before transmitting");
        feed(rx,interval);
        while(tx.next_interval(interval))feed(rx,interval);
        check(ended&&generated==size&&descriptions==(credential?1U:0U),
              "Live XZ encoder did not stream to the final source description");
        rx.finish(false);
        const auto pending=rx.snapshot();
        check(!pending.physical_end&&!pending.complete&&!pending.authenticated&&!rx.result(),
              "Live XZ source was published before physical completion");
        rx.finish(true);
        const auto result=rx.snapshot();
        if(!complete) {
            check(result.physical_end&&result.failed&&!result.complete&&!rx.result(),
                  "Streamed public data bypassed the ordinary Fast receive limit");
            return;
        }
        if(!result.complete)throw Error("Ordinary Fast XZ decoder rejected streamed source: "+result.status);
        const auto file=rx.result();
        check(result.physical_end&&result.source_bytes==size&&
              result.authenticated==(crypto.has_value()||credential.has_value())&&file&&
              file->is_attachment()==attachment_mode&&(!attachment_mode||file->filename()==filename)&&
              std::ranges::equal(file->bytes(),source),
              "Normal Fast receiver did not expose the exact streamed random bytes");
    };
    exercise({},{},0,false,true);
    exercise({},{},511,false,true);
    exercise({},{},text_byte_limit+4096,false,false);
    exercise({},{},text_byte_limit+4096,true,true,true);
    exercise(private_key,{},text_byte_limit+4096,true,true);
    exercise({},signer,text_byte_limit+4096,true,true);
}
void streamed(std::size_t total,bool encrypted=true) {
    auto p=capacity_profile();p.interleave_depth=4;const auto crypto=encrypted?std::optional<Crypto>(key()):std::nullopt;std::size_t generated=0,max_request=0;
    StreamEncoder tx(p,crypto,[&](std::span<std::uint8_t> output) {
        max_request=std::max(max_request,output.size());const auto n=std::min(output.size(),total-generated);
        for(std::size_t i=0;i<n;++i)output[i]=static_cast<std::uint8_t>((generated+i)*71+3);
        generated+=n;return n;
    });
    StreamDecoder rx(p,crypto,total*3+32768);std::array<std::uint8_t,physical_interval_bits> bits{};
    while(tx.next_interval(bits))feed(rx,bits);
    rx.finish(true);
    check(rx.snapshot().complete && rx.result()->size()==total,"large lazy file stream exact byte count");
    check(max_request<=16384,"source scratch is independent of file size");
    check(rx.snapshot().spool_bytes<total*3+32768,"in-place memory usage bounded by local quota");
    const auto path=std::filesystem::temp_directory_path()/std::filesystem::path("datapump-fast-test-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!encrypted) {
        rejects([&]{rx.result()->save(path);},"large public source cannot be saved without authentication");
        return;
    }
    rx.result()->save(path);rejects([&]{rx.result()->save(path);},"save never overwrites destination");
    std::ifstream input(path,std::ios::binary);std::array<char,16384> buffer{};std::size_t offset=0;
    while(input) {
        input.read(buffer.data(),buffer.size());const auto count=static_cast<std::size_t>(input.gcount());
        for(std::size_t i=0;i<count;++i)check(static_cast<std::uint8_t>(buffer[i])==static_cast<std::uint8_t>((offset+i)*71+3),"saved streamed file exact comparison");
        offset+=count;
    }
    check(offset==total,"save exact size");input.close();std::filesystem::remove(path);
}
void private_source_authentication(SourceEncoding encoding) {
    auto p=capacity_profile();p.interleave_depth=1;
    const auto crypto=key();
    const Bytes source{0x00,0x80,0x12,0xfe,0x00,0x81,0x17};
    const auto protected_source=encoding==SourceEncoding::xz?prepare_xz_source(byte_source(source)).encoded:source;
    const auto wire=transmit(p,crypto,protected_source,encoding);
    const auto cycle=cycle_intervals(p)*physical_interval_bits;
    check(wire.size()==2*cycle,"private MAC fixture has one data cycle");
    const auto bootstrap=systematic(p,std::span(wire).first(cycle),0,crypto);
    const auto salt=std::span(bootstrap).first(32);
    const auto shred=shredding_key(bootstrap);
    const auto protected_area=systematic(p,std::span(wire).last(cycle),1,crypto,salt);
    const auto area=fast::testing::open_group(p,crypto,salt,shred,0,protected_area);
    check(area[0]==1&&std::ranges::equal(std::span(area).subspan(1,protected_source.size()),protected_source)&&
          area[1+protected_source.size()+private_mac_bytes]==0x80,"private final area contains the encoded source and its fixed MAC trailer");
    StreamDecoder valid(p,crypto,1U<<20,encoding);feed(valid,wire);valid.finish(false);
    check(!valid.result()&&!valid.snapshot().authenticated_groups&&valid.snapshot().checksum_groups==1&&
          !valid.snapshot().source_bytes,"valid private areas cannot authenticate or expose a prefix before physical absence");
    valid.finish(true);
    check(valid.result()&&valid.result()->authenticated()&&valid.snapshot().authenticated_groups==1&&
          !valid.snapshot().checksum_groups&&valid.snapshot().source_bytes==source.size()&&
          std::ranges::equal(valid.result()->bytes(),source),"whole-source MAC promotes private areas once and strips its trailer");
    // For XZ this also tests that a changed header fails verification before
    // decompression rather than reaching the XZ parser.
    for(auto changed:{std::size_t{1},1+protected_source.size()}) {
        auto altered=area;altered[changed]^=0x01;
        const auto rebuilt=fast::testing::seal_group(p,crypto,salt,shred,0,Bytes(16),altered);
        const auto replacement=code_systematic(p,rebuilt,1,0,crypto,salt);
        StreamDecoder invalid(p,crypto,1U<<20,encoding);feed(invalid,std::span(wire).first(cycle));feed(invalid,replacement);
        check(!invalid.snapshot().failed&&invalid.snapshot().checksum_groups==1&&
              !invalid.snapshot().authenticated_groups,"altered private source has coherent FEC, framing and error checksum");
        invalid.finish(true);
        check(invalid.snapshot().physical_end&&invalid.snapshot().failed&&
              invalid.snapshot().status=="Fast private source verification failed"&&!invalid.result()&&
              !invalid.snapshot().authenticated_groups&&!invalid.snapshot().source_bytes,
              "whole-source MAC catches altered payload or tag before publishing any received source");
    }
}
void authenticated_waveform_time_binding() {
    auto p=capacity_profile();p.interleave_depth=1;
    const auto crypto=key();
    const Bytes source{0x00,0x80,0x12,0xfe,0x00,0x81,0x17};
    WaveformTimeAnchor anchor{1'800'000'000,{0x19,0x28,0x37,0x46,0x55,0x64,0x73,0x82,
        0x91,0xa0,0xb9,0xc8,0xd7,0xe6,0xf5,0x04},375};
    const auto wire=transmit(p,crypto,source,SourceEncoding::raw,anchor);
    const auto receive=[&](std::span<const std::uint8_t> data) {
        StreamDecoder decoder(p,crypto,1U<<20,SourceEncoding::raw,{},true);
        feed(decoder,data);decoder.finish(true);
        check(!decoder.public_waveform_start_microseconds(anchor.epoch,anchor.nonce),
              "private mode acquired a public waveform time receipt");
        return decoder.result();
    };
    const auto bound=receive(wire);
    check(bound&&bound->authenticated()&&std::ranges::equal(bound->bytes(),source),
          "private waveform-time fixture did not complete as authenticated source");
    const auto start=bound->waveform_start_microseconds(anchor.epoch,anchor.nonce);
    check(start&&*start==static_cast<std::int64_t>(anchor.epoch)*1'000'000+anchor.milliseconds*1'000,
          "authenticated private transfer did not release its exact matching waveform start");
    check(!bound->waveform_start_microseconds(anchor.epoch+1,anchor.nonce),
          "authenticated waveform time accepted a mismatched epoch");
    auto wrong_nonce=anchor.nonce;wrong_nonce[0]^=0x80;
    check(!bound->waveform_start_microseconds(anchor.epoch,wrong_nonce),
          "authenticated waveform time accepted a mismatched nonce");

    const auto ordinary_wire=transmit(p,crypto,source);
    const auto ordinary=receive(ordinary_wire);
    check(ordinary&&ordinary->authenticated()&&std::ranges::equal(ordinary->bytes(),source)&&
          !ordinary->waveform_start_microseconds(anchor.epoch,anchor.nonce),
          "ordinary private receiver changed bytes or inferred an unbound waveform time");
}
void public_waveform_time_binding() {
    auto profile=capacity_profile();profile.interleave_depth=1;
    constexpr std::uint64_t quota=1U<<20;
    const Bytes source{0x40,0x80,0x12,0x00};
    const WaveformTimeAnchor anchor{1'800'000'000,{0x19,0x28,0x37,0x46,0x55,0x64,0x73,0x82,
        0x91,0xa0,0xb9,0xc8,0xd7,0xe6,0xf5,0x04},375};
    const auto expected=static_cast<std::int64_t>(anchor.epoch)*1'000'000+anchor.milliseconds*1'000;
    const auto wire=transmit(profile,{},source,SourceEncoding::raw,anchor);
    const auto time=[&](const StreamDecoder& rx) {
        return rx.public_waveform_start_microseconds(anchor.epoch,anchor.nonce);
    };
    StreamDecoder allowed(profile,{},quota,SourceEncoding::raw,{},true);
    feed(allowed,wire);allowed.finish(false);
    check(!time(allowed),"public waveform time was available without physical completion");
    allowed.finish(true);
    check(time(allowed)==expected&&allowed.result()&&!allowed.result()->authenticated()&&
          !allowed.result()->waveform_start_microseconds(anchor.epoch,anchor.nonce)&&
          std::ranges::equal(allowed.result()->bytes(),source),
          "public waveform time changed the transfer bytes or authentication state");
    auto wrong_nonce=anchor.nonce;wrong_nonce[0]^=0x80;
    check(!allowed.public_waveform_start_microseconds(anchor.epoch,wrong_nonce)&&
          !allowed.public_waveform_start_microseconds(anchor.epoch+1,anchor.nonce),
          "public waveform time receipt accepted a different waveform identity");

    StreamDecoder disabled(profile,{},quota);
    feed(disabled,wire);disabled.finish(true);
    check(disabled.result()&&!time(disabled),"Shellcode-off AMATEUR zeros released public waveform time");

    StreamDecoder unbound(profile,{},quota,SourceEncoding::raw,{},true);
    feed(unbound,transmit(profile,{},source));unbound.finish(true);
    check(unbound.result()&&!time(unbound),"ordinary public waveform was read as a dated transfer");

    StreamDecoder partial(profile,{},quota,SourceEncoding::raw,{},true);
    feed(partial,std::span(wire).first(wire.size()-physical_interval_bits));partial.finish(true);
    check(!partial.result()&&!time(partial),"incomplete public wire geometry released waveform time");

    const auto cycle=cycle_intervals(profile)*physical_interval_bits;
    check(wire.size()==2*cycle,"public time fixture has a bootstrap and one source cycle");
    const auto bootstrap=std::span(wire).first(cycle);
    const auto header=systematic(profile,bootstrap);
    const auto salt=std::span(header).first(32);
    for(bool bad_checksum:{false,true}) {
        Bytes area(source_bytes_per_group(profile,false));
        area[0]=bad_checksum?1:0;
        area[1]=0x80;
        auto group=public_group(profile,salt,0,area);
        if(bad_checksum)group.back()^=1;
        StreamDecoder corrupt(profile,{},quota,SourceEncoding::raw,{},true);
        feed(corrupt,bootstrap);feed(corrupt,code_systematic(profile,group,1,0,{},salt));corrupt.finish(true);
        check(!corrupt.result()&&!time(corrupt),"bad checksum or final flag released public waveform time");
    }

    const auto short_profile=capacity_profile(Channel::acoustic_short);
    auto attachment=prepare_xz_attachment(byte_source(source),"time.bin");
    auto attachment_description=attachment.source_description();
    StreamEncoder attachment_tx(short_profile,{},std::move(attachment.encoded),attachment_description,
        SourceEncoding::xz,{},false,anchor);
    StreamDecoder short_rx(short_profile,{},quota,SourceEncoding::xz,{},true);
    std::array<std::uint8_t,physical_interval_bits> interval{};
    while(attachment_tx.next_interval(interval))feed(short_rx,interval);
    short_rx.finish(true);
    check(!short_rx.result()&&short_rx.snapshot().status=="Fast refuses unauthenticated file transfers on this profile"&&
          time(short_rx)==expected,"Short attachment policy either admitted the file or discarded the public waveform time");

    const auto signer=AmateurKey::generate();
    const auto unrelated_signer=AmateurKey::generate();
    StreamEncoder signed_tx(profile,{},source,{source.size(),false},SourceEncoding::raw,signer,false,anchor);
    StreamDecoder wrong_key(profile,{},quota,SourceEncoding::raw,unrelated_signer,true);
    StreamDecoder wrong_mode(profile,{},quota,SourceEncoding::raw,{},true);
    while(signed_tx.next_interval(interval)) {
        feed(wrong_key,interval);
        feed(wrong_mode,interval);
    }
    wrong_key.finish(true);wrong_mode.finish(true);
    check(!wrong_key.result()&&!time(wrong_key)&&!wrong_mode.result()&&!time(wrong_mode),
          "signed waveform with mismatched receiver credentials downgraded to public time");
}
void wire_burst_repair(bool signing=false) {
    auto p=capacity_profile(Channel::wire);
    p.interleave_depth=1;
    p.burst_data_cycles=3;
    p.burst_parity_cycles=2;
    const auto crypto=signing?std::nullopt:std::optional<Crypto>(key());
    const auto signer=signing?std::optional{AmateurKey::generate()}:std::nullopt;
    const auto area=capacity_source_bytes_per_cycle(p,crypto.has_value());
    Bytes source(2*area+19);
    std::mt19937 random(6124);
    std::ranges::generate(source,[&] {return static_cast<std::uint8_t>(random());});
    auto encoder=signing?StreamEncoder(p,crypto,byte_source(source),SourceEncoding::raw,signer):
        fast::testing::deterministic_encoder(p,crypto,byte_source(source),6124,SourceEncoding::raw);
    std::array<std::uint8_t,physical_interval_bits> bits{};
    Bytes wire;
    while(encoder.next_interval(bits))wire.insert(wire.end(),bits.begin(),bits.end());

    const auto intervals=cycle_intervals(p);
    const auto width=intervals*physical_interval_bits;
    // Three data rows including the bootstrap fill the first generation.
    // The final source row forms a shortened generation with two parity rows.
    check(wire.size()==8*width&&encoder.source_bytes()==source.size()&&
          estimate_transmission(p,crypto.has_value(),source.size(),signing).intervals==8*intervals,
        "wire repair estimate and shortened generation agree with the emitted cadence");
    const auto feed_cycles=[&](StreamDecoder& decoder,std::span<const std::size_t> absent,std::size_t rows=8) {
        const std::array<float,physical_interval_bits> erased{};
        for(std::size_t row=0;row<rows;++row) {
            if(std::ranges::find(absent,row)!=absent.end()) {
                for(std::size_t step=0;step<intervals;++step)decoder.push_interval(erased);
            } else {
                feed(decoder,std::span(wire).subspan(row*width,width));
            }
        }
        check(decoder.snapshot().intervals==rows*intervals,"wire repair retains all timed erasure positions");
    };

    constexpr auto quota=256ULL*1024*1024;
    StreamDecoder repaired(p,crypto,quota,SourceEncoding::raw,signer);
    feed_cycles(repaired,std::array<std::size_t,4>{0,2,5,6});
    repaired.finish(false);
    const auto pending=repaired.snapshot();
    check(!pending.physical_end&&!pending.complete&&!pending.authenticated&&!repaired.result(),
        "wire repair cannot publish a source at transport EOF");
    repaired.finish(true);
    const auto complete=repaired.snapshot();
    const auto recovered=repaired.result();
    check(complete.physical_end&&complete.complete&&recovered&&recovered->authenticated()&&
          std::ranges::equal(recovered->bytes(),source),
        "wire repair reconstructs the erased bootstrap and source including a shortened final generation");
    check(complete.repaired_burst_cycles==3,"wire repair counts recovered source rows only");

    StreamDecoder trailing_loss(p,crypto,quota,SourceEncoding::raw,signer);
    feed_cycles(trailing_loss,std::array<std::size_t,1>{5},7);
    trailing_loss.finish(false);
    check(!trailing_loss.result(),"wire repair waits for observed physical end after a lost trailing row");
    trailing_loss.finish(true);
    check(trailing_loss.result()&&trailing_loss.result()->authenticated()&&
          std::ranges::equal(trailing_loss.result()->bytes(),source)&&
          trailing_loss.snapshot().repaired_burst_cycles==1,
        "a checked repair role can recover a final data row with an unobserved suffix");

    StreamDecoder unrecoverable(p,crypto,quota,SourceEncoding::raw,signer);
    feed_cycles(unrecoverable,std::array<std::size_t,3>{5,6,7});
    unrecoverable.finish(true);
    const auto failed=unrecoverable.snapshot();
    check(failed.physical_end&&!failed.complete&&!failed.authenticated&&!unrecoverable.result(),
        "wire repair withholds the source when the final generation exceeds its erasure budget");

    if(signing) {
        StreamDecoder wrong_key(p,std::nullopt,quota,SourceEncoding::raw,AmateurKey::generate());
        feed_cycles(wrong_key,std::array<std::size_t,2>{0,2});
        wrong_key.finish(true);
        check(wrong_key.snapshot().physical_end&&!wrong_key.result(),
            "wire repair cannot bypass AMATEUR source signature verification");
    }
}

void wire_burst_public_text() {
    auto p=capacity_profile(Channel::wire);
    p.interleave_depth=1;
    p.burst_data_cycles=3;
    p.burst_parity_cycles=2;
    const Bytes text(192,'x');
    StreamEncoder encoder(p,std::nullopt,byte_source(text));
    StreamDecoder receiver(p,std::nullopt);
    const std::array<float,physical_interval_bits> erased{};
    std::array<std::uint8_t,physical_interval_bits> bits{};
    const auto absent=2*cycle_intervals(p);
    std::size_t interval=0;
    while(encoder.next_interval(bits)) {
        if(interval++<absent)receiver.push_interval(erased);
        else feed(receiver,bits);
    }
    receiver.finish(true);
    const auto result=receiver.result();
    check(result&&std::ranges::equal(result->bytes(),text)&&!result->authenticated()&&
          !result->clipboard_allowed()&&!result->save_allowed()&&receiver.snapshot().repaired_burst_cycles==2,
        "wire repair keeps public AMATEUR text unauthenticated and preserves its export limit");
}

void dense_cable_bootstrap_fill() {
    const auto p=cable_tested_qam_profile();
    const auto crypto=key();
    const Bytes source{'k','n','o','w','n',' ','f','i','l','l'};
    auto wire=transmit(p,crypto,source);
    auto opening=std::span(wire).first(cycle_intervals(p)*physical_interval_bits);
    const auto soft=unframe_cycle(p,opening,0,crypto,{});
    Bytes logical(soft.size());
    std::ranges::transform(soft,logical.begin(),[](float evidence){return evidence>0.F;});
    const auto order=ldpc::transmission_order(p.code_rate,p.ldpc_frame_bits);
    const auto information_bits=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits);
    // The middle LDPC frame's information is canonical opening fill.
    // Corrupt that evidence while keeping the digest and credential on air.
    const auto block=p.interleave_depth/2;
    for(std::size_t column=0;column<order.size();++column)if(order[column]<information_bits) {
        const auto frame=(block+fast::testing::capacity_interleave_rotation(p,column))%p.interleave_depth;
        logical[column*p.interleave_depth+frame]^=1U;
    }
    frame_cycle(p,logical,opening,0,crypto,{});

    StreamDecoder rx(p,crypto);
    feed(rx,wire);
    rx.finish(false);
    check(!rx.result(),"known opening bypassed physical completion");
    rx.finish(true);
    check(rx.result()&&rx.result()->authenticated()&&std::ranges::equal(rx.result()->bytes(),source)&&
          !rx.snapshot().repaired_burst_cycles,"dense cable could not recover authenticated opening fill");

    StreamDecoder early_loss(p,crypto);
    const auto row_width=opening.size();
    const auto clean=transmit(p,crypto,source);
    check(clean.size()==3*row_width,"dense cable short transfer lost its opening repair row");
    feed(early_loss,std::span(clean).first(row_width));
    const std::array<float,physical_interval_bits> erased{};
    for(std::size_t i=0;i<cycle_intervals(p);++i)early_loss.push_interval(erased);
    feed(early_loss,std::span(clean).subspan(2*row_width));
    early_loss.finish(true);
    check(early_loss.result()&&early_loss.result()->authenticated()&&
          std::ranges::equal(early_loss.result()->bytes(),source)&&early_loss.snapshot().repaired_burst_cycles==1,
          "dense cable short transfer did not repair an erased first DATA row");

    StreamDecoder wrong(p,key(77));
    feed(wrong,wire);
    wrong.finish(true);
    check(!wrong.result(),"known opening bypassed the selected credential");
}

void long_cable_burst() {
    constexpr auto data_rows=detail::max_burst_data_cycles;
    constexpr auto repair_rows=detail::dense_apsk_burst_parity_cycles;
    constexpr std::size_t row_bytes=64;
    std::vector<std::optional<Bytes>> rows(data_rows+repair_rows);
    std::vector<Bytes> parity;
    std::mt19937 random(7913);
    for(unsigned row=0;row<data_rows;++row) {
        Bytes source(row_bytes);
        std::ranges::generate(source,[&]{return static_cast<std::uint8_t>(random());});
        detail::accumulate_burst_parity(parity,repair_rows,source,row);
        rows[row]=std::move(source);
    }
    std::ranges::move(parity,rows.begin()+data_rows);
    const auto complete=rows;
    for(const auto row:{0U,31U,32U,35U,36U,128U,253U,254U})rows[row].reset();
    check(detail::repair_burst(rows,data_rows,row_bytes)&&rows==complete,
        "eight-repair cable geometry must preserve the old Cauchy coordinates and repair eight timed erasures");

    auto p=capacity_profile(Channel::wire);
    p.interleave_depth=1;
    p.burst_data_cycles=35;
    p.burst_parity_cycles=2;
    const auto crypto=key();
    const auto area=capacity_source_bytes_per_cycle(p,true);
    const auto intervals=cycle_intervals(p);
    const auto width=intervals*physical_interval_bits;
    const auto transfer=[&](const Profile& profile,const Bytes& source) {
        auto encoder=fast::testing::deterministic_encoder(profile,crypto,byte_source(source),7913,SourceEncoding::raw);
        Bytes wire;
        std::array<std::uint8_t,physical_interval_bits> bits{};
        while(encoder.next_interval(bits))wire.insert(wire.end(),bits.begin(),bits.end());
        check(wire.size()/physical_interval_bits==estimate_transmission(profile,true,source.size()).intervals,
            "long cable estimate differs from physical row schedule");
        return wire;
    };
    const auto feed_rows=[&](StreamDecoder& decoder,const Bytes& wire,std::span<const std::size_t> absent) {
        const std::array<float,physical_interval_bits> erased{};
        for(std::size_t row=0;row<wire.size()/width;++row) {
            if(std::ranges::find(absent,row)!=absent.end()) {
                for(std::size_t step=0;step<intervals;++step)decoder.push_interval(erased);
            } else feed(decoder,std::span(wire).subspan(row*width,width));
        }
    };

    // The completed first group must preserve a separate bootstrap and
    // repair a data coordinate beyond the 32 legacy data points.
    Bytes long_source(34*area+93,0x56);
    const auto protected_wire=transfer(p,long_source);
    check(protected_wire.size()==40*width,"wide cable full and final groups lost their repair rows");
    StreamDecoder protected_rx(p,crypto);
    feed_rows(protected_rx,protected_wire,std::array<std::size_t,2>{0,33});
    protected_rx.finish(false);
    check(!protected_rx.result(),"wide cable published a repaired source without physical completion");
    protected_rx.finish(true);
    check(protected_rx.result()&&protected_rx.result()->authenticated()&&
          std::ranges::equal(protected_rx.result()->bytes(),long_source)&&
          protected_rx.snapshot().repaired_burst_cycles==2,
        "wide cable failed to reconstruct its opening and a nonlegacy data coordinate");

    p.burst_data_cycles=255;
    Bytes short_source(29*area+93,0xa6);
    const auto unprotected_wire=transfer(p,short_source);
    check(unprotected_wire.size()==31*width,"wide cable sent a repair row beyond its airtime reserve");
    StreamDecoder good(p,crypto);
    feed_rows(good,unprotected_wire,{});
    good.finish(false);
    check(!good.result(),"wide cable published an unprotected source at transport EOF");
    good.finish(true);
    check(good.result()&&good.result()->authenticated()&&
          std::ranges::equal(good.result()->bytes(),short_source)&&!good.snapshot().repaired_burst_cycles,
        "wide cable failed to accept exact authenticated data after a first group without repairs");

    StreamDecoder lost_tail(p,crypto);
    feed_rows(lost_tail,unprotected_wire,std::array<std::size_t,1>{30});
    lost_tail.finish(true);
    check(!lost_tail.result(),"wide cable accepted a truncated unprotected source after physical completion");

    StreamDecoder limited(p,crypto,4*area);
    feed_rows(limited,unprotected_wire,{});
    check(limited.snapshot().decoding_stopped&&limited.snapshot().status=="Fast receive memory quota exceeded",
        "wide cable retained an unbounded number of staged source rows before group completion");

    Bytes medium_source(30*area+93,0xa7);
    const auto medium_wire=transfer(p,medium_source);
    check(medium_wire.size()==33*width,"wide cable failed to add one repair after 32 source rows");
    StreamDecoder medium_rx(p,crypto);
    feed_rows(medium_rx,medium_wire,std::array<std::size_t,1>{13});
    medium_rx.finish(false);
    check(!medium_rx.result(),"wide cable published a repaired source at transport EOF");
    medium_rx.finish(true);
    check(medium_rx.result()&&medium_rx.result()->authenticated()&&
          std::ranges::equal(medium_rx.result()->bytes(),medium_source)&&
          medium_rx.snapshot().repaired_burst_cycles==1,
        "wide cable failed to repair and authenticate one erased medium transfer row");

    p.interleave_depth=16;
    const auto bulk_intervals=cycle_intervals(p);
    const auto bulk_area=capacity_source_bytes_per_cycle(p,true);
    for(const auto size:{25'000'000ULL,25'000'001ULL}) {
        const auto data_cycles=2+(size+private_mac_bytes)/bulk_area;
        check(data_cycles<=p.burst_data_cycles,"threshold fixture must fit in the first local group");
        const auto expected=(data_cycles+(size>25'000'000ULL?p.burst_parity_cycles:1))*bulk_intervals;
        check(estimate_transmission(p,true,size).intervals==expected,
            "wide cable estimate lost the inclusive 25 MB repair threshold");
    }
}

void punctured_cable_roundtrip() {
    auto p=capacity_profile(Channel::wire);
    p.constellation=65536;
    p.interleave_depth=16;
    p.extended_line_blocks=true;
    p.code_rate=CodeRate::six_sevenths;
    p.burst_data_cycles=255;
    p.burst_parity_cycles=3;
    const auto intervals=cycle_intervals(p);
    check(capacity_information_bytes(p)==16*6750&&capacity_coded_bits(p)==16*63000&&intervals==500,
        "punctured cable retains B.9 information and emits only 63000 coded bits per frame");
    rejects([&]{fast::testing::capacity_interleave_rotation(p,63000);},
        "punctured cable interleave bounds use the transmitted frame extent");

    const auto crypto=key();
    Bytes source(capacity_source_bytes_per_cycle(p,true)+19);
    std::mt19937 random(6107);
    std::ranges::generate(source,[&] {return static_cast<std::uint8_t>(random());});
    const auto wire=transmit(p,crypto,source);
    check(wire.size()==3*intervals*physical_interval_bits&&
          estimate_transmission(p,true,source.size()).intervals==3*intervals,
        "punctured cable uses the same fixed interval geometry for airtime and source placement");

    StreamDecoder rx(p,crypto);
    const auto erased=(intervals+17)*physical_interval_bits;
    feed(rx,std::span(wire).first(erased));
    rx.push_interval(std::array<float,physical_interval_bits>{});
    feed(rx,std::span(wire).subspan(erased+physical_interval_bits));
    rx.finish(false);
    check(!rx.result()&&!rx.snapshot().physical_end,"punctured cable does not complete at transport EOF");
    rx.finish(true);
    check(rx.result()&&rx.result()->authenticated()&&std::ranges::equal(rx.result()->bytes(),source)&&
          !rx.snapshot().ldpc_failed_frames,
        "punctured cable repairs a received interval erasure and authenticates the exact source");
}
}
int main(int argc,char** argv) {
    try {
        if(argc>1&&std::string_view(argv[1])=="--noise") {live_xz_filler();return 0;}
        if(argc>1 && std::string_view(argv[1])=="--bootstrap-fill") {
            for(const bool long_delay:{false,true})short_bootstrap_fill_recovery(long_delay);
            return 0;
        }
        if(argc>1 && std::string_view(argv[1])=="--final-padding") {
            for(const bool long_delay:{false,true})short_public_final_padding_recovery(short_fill_profile(long_delay));
            compact_short_final_padding_recovery();
            return 0;
        }
        if(argc>1 && std::string_view(argv[1])=="--compact-final-padding") {
            compact_short_final_padding_recovery();return 0;
        }
        if(argc>1 && std::string_view(argv[1])=="--signature-airtime") {signature_airtime();return 0;}
        if(argc>1 && std::string_view(argv[1])=="--parallel") {capacity_parallel_decode();return 0;}
        if(argc>1 && std::string_view(argv[1])=="--continuation") {
            continue_after_damaged_cycle();std::cout<<"fast damaged-cycle continuation tests passed\n";return 0;
        }
        if(argc>1 && std::string_view(argv[1])=="--wire-burst-repair") {
            wire_burst_repair();wire_burst_repair(true);wire_burst_public_text();
            dense_cable_bootstrap_fill();long_cable_burst();
            std::cout<<"fast wire burst repair tests passed\n";return 0;
        }
        if(argc>1 && std::string_view(argv[1])=="--punctured-cable") {
            punctured_cable_roundtrip();return 0;
        }
        if(argc>1 && std::string_view(argv[1])=="--waveform-time") {
            authenticated_waveform_time_binding();public_waveform_time_binding();return 0;
        }
        capacity_rs();capacity_interleaver_balance();capacity_roundtrips();capacity_malformed();capacity_malformed(Channel::acoustic_short);small_ldpc_contracts();capacity_alignment_fill_recovery();
        for(const bool long_delay:{false,true}) {
            short_bootstrap_fill_recovery(long_delay);
            short_public_final_padding_recovery(short_fill_profile(long_delay));
        }
        compact_short_final_padding_recovery();
        signature_airtime();
        continue_after_damaged_cycle();capacity_acoustic_contracts();capacity_ofdm_context();capacity_parallel_decode();
        live_xz_filler();
        streamed(1024);streamed(1024,false);
        private_source_authentication(SourceEncoding::raw);private_source_authentication(SourceEncoding::xz);
        wire_burst_repair();
        wire_burst_repair(true);
        wire_burst_public_text();
        dense_cable_bootstrap_fill();
        long_cable_burst();
        punctured_cable_roundtrip();
        authenticated_waveform_time_binding();
        public_waveform_time_binding();
        std::cout<<"fast fixed-cadence crypto/FEC/source tests passed\n";
    }catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
