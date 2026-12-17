#include "datapump/fast/codec.hpp"
#include "datapump/execution.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/attachment.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/ldpc.hpp"
#include "datapump/fast/outer_rs.hpp"
#include "datapump/stream_codec.hpp"
#include "datapump/received_text.hpp"
#include "line_code.hpp"
#include "single_carrier_waveform.hpp"
#include "burst_erasure.hpp"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <exception>
#include <fstream>
#include <limits>
#include <mutex>
#include <new>
#include <numbers>
#include <string_view>
#include <thread>
#include <utility>

namespace datapump::fast {
namespace {
// Only corrupted received data may leave a recoverable hole. Allocation,
// cryptographic-library and geometry errors remain fatal to this decoder.
struct CorruptCycle : Error { using Error::Error; };
struct CorruptOuterRs : CorruptCycle { using CorruptCycle::CorruptCycle; };
constexpr std::size_t private_source_mac_bytes=32;
constexpr std::size_t private_area_check_bytes=16;
constexpr std::size_t transfer_salt_bytes=32;
constexpr std::size_t shredding_key_bytes=16;
constexpr std::size_t bootstrap_tag_bytes=32;
constexpr std::size_t minimum_private_bootstrap_tag_bytes=28;
constexpr std::size_t burst_row_digest_bytes=32;
struct SecretBytes {
    Bytes bytes;
    explicit SecretBytes(Bytes value={}):bytes(std::move(value)) {}
    SecretBytes(const SecretBytes&) = delete;
    SecretBytes& operator=(const SecretBytes&) = delete;
    ~SecretBytes() { OPENSSL_cleanse(bytes.data(),bytes.size()); }
};
struct CloseFile { void operator()(std::FILE* f)const {if(f)std::fclose(f);} };
using File = std::unique_ptr<std::FILE, CloseFile>;
void write_file(std::FILE* f,std::span<const std::uint8_t> data) {
    if(data.empty())return;
    if(std::fwrite(data.data(),1,data.size(),f)!=data.size()) throw Error("Fast destination write failed");
}
void append(Bytes& a,std::span<const std::uint8_t> b) { a.insert(a.end(),b.begin(),b.end()); }
Bytes label(const char* text) {
    const auto* p=reinterpret_cast<const std::uint8_t*>(text);
    return Bytes(p,p+std::char_traits<char>::length(text));
}
void ordinal_bytes(Bytes& bytes,std::uint64_t ordinal) {
    for(unsigned i=0;i<8;++i)bytes.push_back(static_cast<std::uint8_t>(ordinal>>(56-8*i)));
}
Bytes checksum(std::span<const std::uint8_t> input) {
    Bytes output(32);unsigned count=0;
    if(EVP_Digest(input.data(),input.size(),output.data(),&count,EVP_sha256(),nullptr)!=1 || count!=32)
        throw Error("Fast SHA-256 checksum failed");
    return output;
}
using DigestContext = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;
DigestContext new_source_digest() {
    DigestContext context(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    if(!context || EVP_DigestInit_ex(context.get(),EVP_sha512(),nullptr)!=1)
        throw Error("Fast source digest initialization failed");
    return context;
}
Bytes finish_source_digest(EVP_MD_CTX* context) {
    Bytes digest(64);unsigned count=0;
    if(EVP_DigestFinal_ex(context,digest.data(),&count)!=1 || count!=digest.size())
        throw Error("Fast source digest finalization failed");
    return digest;
}
Bytes digest_source(std::span<const std::uint8_t> source) {
    const auto digest=new_source_digest();
    constexpr std::size_t chunk=256*1024;
    for(std::size_t offset=0;offset<source.size();offset+=chunk) {
        const auto part=source.subspan(offset,std::min(chunk,source.size()-offset));
        if(EVP_DigestUpdate(digest.get(),part.data(),part.size())!=1)
            throw Error("Fast source digest update failed");
        execution::checkpoint();
    }
    return finish_source_digest(digest.get());
}
Bytes source_authentication_input(const char* authentication_domain,const Profile& p,
    std::span<const std::uint8_t> salt,SourceEncoding encoding,std::uint64_t source_bytes,
    std::span<const std::uint8_t> digest) {
    Bytes input=label(authentication_domain);
    append(input,profile_id(p));append(input,salt);
    append(input,label(encoding==SourceEncoding::xz?"/xz":"/raw"));
    ordinal_bytes(input,source_bytes);append(input,digest);return input;
}
constexpr const char* amateur_source_domain="DataPump/fast/amateur-auth/v2/source";
constexpr const char* private_source_domain="DataPump/fast/capacity/v3/private/source-mac";
constexpr const char* private_signing_domain="DataPump/fast/capacity/v4/private/source-mac";
using SignatureSet=std::uint8_t;
constexpr std::array signatures{SignatureAlgorithm::mac,SignatureAlgorithm::sqisign_i,SignatureAlgorithm::sqisign_v,
    SignatureAlgorithm::falcon_1024,SignatureAlgorithm::ml_dsa_44,SignatureAlgorithm::rsa_4096};
constexpr SignatureSet signature_bit(SignatureAlgorithm algorithm) {
    return static_cast<SignatureSet>(1U<<static_cast<unsigned>(algorithm));
}
constexpr SignatureSet mac_only=signature_bit(SignatureAlgorithm::mac);
constexpr SignatureSet required_asymmetric=signature_bit(SignatureAlgorithm::sqisign_i);
constexpr SignatureSet all_post_quantum=required_asymmetric|signature_bit(SignatureAlgorithm::sqisign_v)|
    signature_bit(SignatureAlgorithm::falcon_1024)|signature_bit(SignatureAlgorithm::ml_dsa_44);
constexpr SignatureSet all_asymmetric=all_post_quantum|signature_bit(SignatureAlgorithm::rsa_4096);
constexpr std::size_t authentication_footer_bytes=12;
constexpr std::size_t signature_slot_bytes(SignatureAlgorithm algorithm) {
    return signature_max_bytes(algorithm)+(algorithm==SignatureAlgorithm::falcon_1024?2U:0U);
}
constexpr std::size_t trailer_bytes(SignatureSet suite) {
    auto size=authentication_footer_bytes;
    for(const auto algorithm:signatures)if(suite&signature_bit(algorithm))size+=signature_slot_bytes(algorithm);
    // Preserve the fixed final-area recovery alignment used by XZ.
    return (size+3)&~std::size_t{3};
}
constexpr SignatureSet required_suite(SourceDescription source) {
    return source.attachment||source.bytes>unauthenticated_export_limit?required_asymmetric:mac_only;
}
constexpr bool legal_suite(SourceDescription source,SignatureSet suite) {
    if(required_suite(source)==mac_only)return suite==mac_only;
    return (suite&required_asymmetric)&&!(suite&~all_asymmetric)&&
        (!(suite&signature_bit(SignatureAlgorithm::rsa_4096))||(suite&all_post_quantum)==all_post_quantum);
}
Bytes authentication_footer(SourceDescription source,SignatureSet suite) {
    Bytes footer;
    ordinal_bytes(footer,source.bytes);
    footer.push_back(source.attachment?1:0);
    footer.push_back(suite);
    footer.push_back(1); // The first hybrid trailer format.
    footer.push_back(0);
    return footer;
}
Bytes amateur_transcript(const Profile& profile,std::span<const std::uint8_t> salt,SourceEncoding encoding,
                          std::uint64_t encoded_size,std::span<const std::uint8_t> digest,
                          const AmateurKey& key,std::span<const std::uint8_t> footer) {
    auto transcript=source_authentication_input(amateur_source_domain,profile,salt,encoding,encoded_size,digest);
    append(transcript,key.identity());
    append(transcript,footer);
    return transcript;
}
Bytes private_source_mac(const Profile& profile,std::span<const std::uint8_t> salt,SourceEncoding encoding,
                         std::uint64_t size,std::span<const std::uint8_t> digest,const Crypto& crypto,
                         const std::optional<AmateurKey>& signing_key) {
    auto transcript=source_authentication_input(signing_key?private_signing_domain:private_source_domain,
        profile,salt,encoding,size,digest);
    if(!signing_key)return crypto.confidentiality_mac(transcript);
    append(transcript,signing_key->identity());
    return signing_key->sign(SignatureAlgorithm::mac,transcript);
}
bool same(std::span<const std::uint8_t> a,std::span<const std::uint8_t> b) {
    return a.size()==b.size() && CRYPTO_memcmp(a.data(),b.data(),a.size())==0;
}
bool has_confidential_key(const std::optional<Crypto>& crypto) {
    return crypto && crypto->has_private_confidentiality();
}
Crypto amateur_stream_key(std::span<const std::uint8_t> salt) {
    Bytes context=label("DataPump/fast/amateur-zero-stream/v1");append(context,salt);
    return Crypto::amateur().confidentiality_child(context);
}
void xor_public_cipher(const Crypto& crypto,std::uint64_t offset,std::span<std::uint8_t> bytes) {
    const auto mask=crypto.confidentiality_stream(0,offset,bytes.size());
    for(std::size_t i=0;i<bytes.size();++i)bytes[i]^=mask[i];
}
Bytes random_bytes(std::size_t size) {
    Bytes value(size);
    if(RAND_bytes(value.data(),static_cast<int>(size))!=1)throw Error("Fast random generation failed");
    return value;
}
constexpr std::uint64_t maximum_time_anchor_epoch=
    static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())/1'000'000;
Bytes waveform_time_commitment(std::span<const std::uint8_t> salt_prefix,
    std::uint64_t epoch,const std::array<std::uint8_t,16>& nonce,std::uint16_t milliseconds) {
    Bytes input=label("DataPump/fast/waveform-time-anchor/v1");
    append(input,salt_prefix);
    ordinal_bytes(input,epoch);
    append(input,nonce);
    input.push_back(static_cast<std::uint8_t>(milliseconds>>8));
    input.push_back(static_cast<std::uint8_t>(milliseconds));
    auto digest=checksum(input);
    digest.resize(16);
    return digest;
}
std::optional<std::int64_t> match_waveform_start_microseconds(std::span<const std::uint8_t> salt,
    std::uint64_t epoch,const std::array<std::uint8_t,16>& nonce) {
    if(salt.size()!=transfer_salt_bytes||epoch>maximum_time_anchor_epoch)return std::nullopt;
    const auto seconds_us=epoch*1'000'000;
    const auto maximum_milliseconds=
        (static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())-seconds_us)/1000;
    std::optional<std::int64_t> match;
    for(std::uint16_t milliseconds=0;milliseconds<1000;++milliseconds) {
        const auto expected=waveform_time_commitment(salt.first(16),epoch,nonce,milliseconds);
        if(same(expected,salt.subspan(16,16))&&!match&&milliseconds<=maximum_milliseconds)
            match=static_cast<std::int64_t>(seconds_us+static_cast<std::uint64_t>(milliseconds)*1000);
    }
    return match;
}
Bytes transfer_salt(std::function<Bytes(std::size_t)>& entropy,
    const std::optional<Crypto>& crypto,const std::optional<AmateurKey>& signer,
    const std::optional<WaveformTimeAnchor>& anchor) {
    auto salt=entropy(transfer_salt_bytes);
    if(salt.size()!=transfer_salt_bytes)throw Error("Fast entropy source returned an invalid salt width");
    if(!anchor)return salt;
    if(anchor->milliseconds>=1000)throw Error("Fast waveform time anchor milliseconds must be below 1000");
    if(anchor->epoch>maximum_time_anchor_epoch ||
       anchor->milliseconds>(static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())-
           anchor->epoch*1'000'000)/1000)
        throw Error("Fast waveform time anchor epoch is out of range");
    if(crypto&&!has_confidential_key(crypto))throw Error("Fast waveform time anchor requires an authenticated key");
    if(signer&&!signer->can_sign())throw Error("Fast waveform time anchor requires a private signing keyfile");
    const auto digest=waveform_time_commitment(std::span<const std::uint8_t>(salt).first(16),
        anchor->epoch,anchor->nonce,anchor->milliseconds);
    std::copy(digest.begin(),digest.end(),salt.begin()+16);
    return salt;
}
void validate_codec_profile(const Profile& p) {
    validate(p);
    if(!p.capacity_mode)throw Error("Classic Fast stream format is no longer supported");
    if(p.interleave_depth<1 || p.interleave_depth>16)throw Error("Capacity interleave depth must be 1 through 16 LDPC frames");
    (void)ldpc::data_bits(p.code_rate,p.ldpc_frame_bits);
}
std::size_t capacity_info_bytes(const Profile& p) {
    return p.interleave_depth*(ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8);
}
std::size_t capacity_data_bytes(const Profile& p) {return (capacity_info_bytes(p)&~std::size_t{1})-2*capacity_parity_symbols(p);}
std::size_t systematic_bytes(const Profile& p) {
    return capacity_data_bytes(p)-(p.burst_parity_cycles?burst_row_digest_bytes:0);
}

Bytes burst_row_digest(std::span<const std::uint8_t> area,std::uint64_t wire_ordinal,unsigned role) {
    SecretBytes transcript(label("DataPump/fast/capacity/burst-row/v1"));
    ordinal_bytes(transcript.bytes,wire_ordinal);
    transcript.bytes.push_back(static_cast<std::uint8_t>(role));
    append(transcript.bytes,area);
    return checksum(transcript.bytes);
}

void cleanse_rows(std::vector<Bytes>& rows) {
    for(auto& row:rows)OPENSSL_cleanse(row.data(),row.size());
    rows.clear();
}
struct CapacityAlignmentPrior {
    std::size_t first_bit=0;
    std::array<bool,8> informative{},hard{};
    bool applied=false;
};
CapacityAlignmentPrior impose_capacity_alignment_prior(const Profile& p,unsigned block,std::vector<float>& input) {
    CapacityAlignmentPrior prior;
    const auto frame_bytes=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8;
    if((capacity_info_bytes(p)&1U) && block+1==p.interleave_depth) {
        // The odd concatenated information width has one fixed zero byte
        // outside the byte-aligned outer RS word. Feed its known value to the
        // LDPC decoder as strong evidence, then retain the exact post-decode
        // canonical check below in case a noncanonical codeword was sent.
        prior.first_bit=(frame_bytes-1)*8;prior.applied=true;
        for(std::size_t bit=0;bit<8;++bit) {
            prior.informative[bit]=input[prior.first_bit+bit]!=0;
            prior.hard[bit]=input[prior.first_bit+bit]>0;
        }
        std::fill(input.begin()+static_cast<std::ptrdiff_t>(prior.first_bit),
                  input.begin()+static_cast<std::ptrdiff_t>(frame_bytes*8),-50.F);
    }
    return prior;
}
bool changed_from_received(const std::vector<float>& input,const CapacityAlignmentPrior& prior,
                           std::size_t bit,bool decoded) {
    if(prior.applied && bit>=prior.first_bit && bit<prior.first_bit+prior.hard.size()) {
        const auto local=bit-prior.first_bit;
        return prior.informative[local] && prior.hard[local]!=decoded;
    }
    return input[bit]!=0 && ((input[bit]>0)!=decoded);
}
bool combined_source_bootstrap(const Profile& p,bool encrypted) {
    return !encrypted&&source_bootstrap_framing(p);
}
std::size_t public_area_bytes(const Profile& p) {
    return systematic_bytes(p)-(source_bootstrap_framing(p)?transfer_salt_bytes:0);
}
std::size_t private_bootstrap_tag_bytes(const Profile& p) {
    // The smallest locally valid short cycles have 76 systematic bytes.
    const auto data_bytes=systematic_bytes(p);
    constexpr auto fields=transfer_salt_bytes+shredding_key_bytes;
    if(data_bytes<fields+minimum_private_bootstrap_tag_bytes)
        throw Error("Fast private bootstrap exceeds its fixed coding cycle");
    return std::min(bootstrap_tag_bytes,data_bytes-fields);
}
std::size_t bootstrap_prefix_bytes(const Profile& p,bool encrypted) {
    return transfer_salt_bytes+(encrypted?shredding_key_bytes+private_bootstrap_tag_bytes(p):bootstrap_tag_bytes);
}
const char* domain(const Profile&,const char* capacity) {return capacity;}
std::unique_ptr<ConfidentialityCbc> private_cipher(const Profile& p,const Crypto& crypto,
    std::span<const std::uint8_t> salt,std::span<const std::uint8_t> shredding_key) {
    if(shredding_key.size()!=shredding_key_bytes)throw Error("Invalid fixed Fast shredding key width");
    SecretBytes context(label("DataPump/fast/capacity/v4/private/cbc"));
    append(context.bytes,profile_id(p));
    append(context.bytes,shredding_key);
    return crypto.prepare_confidentiality_cbc(context.bytes,salt);
}
Bytes private_area_check(const Profile& p,std::span<const std::uint8_t> salt,std::uint64_t ordinal,
                         std::span<const std::uint8_t> body) {
    auto canonical=label("DataPump/fast/capacity/v3/private/ciphertext-area-check");
    append(canonical,profile_id(p));append(canonical,salt);
    ordinal_bytes(canonical,ordinal);append(canonical,body);
    auto digest=checksum(canonical);
    digest.resize(private_area_check_bytes);
    return digest;
}
Bytes seal(const Profile& p,ConfidentialityCbc& cipher,std::span<const std::uint8_t> salt,
           std::uint64_t ordinal,std::span<const std::uint8_t> iv,std::span<const std::uint8_t> plain) {
    if(plain.size()!=ciphertext_bytes(p))throw Error("Invalid fixed fast plaintext width");
    Bytes systematic(iv.begin(),iv.end());append(systematic,cipher.encrypt(plain,iv));
    append(systematic,private_area_check(p,salt,ordinal,systematic));
    systematic.resize(systematic_bytes(p));
    return systematic;
}
Bytes open(const Profile& p,ConfidentialityCbc& cipher,std::span<const std::uint8_t> salt,
           std::uint64_t ordinal,std::span<const std::uint8_t> systematic) {
    if(systematic.size()!=systematic_bytes(p))throw Error("Invalid fixed fast systematic width");
    const auto body_size=16+ciphertext_bytes(p);
    const auto body=systematic.first(body_size);
    const auto remainder=systematic.subspan(body_size+private_area_check_bytes);
    if(!same(systematic.subspan(body_size,private_area_check_bytes),private_area_check(p,salt,ordinal,body)) ||
       std::ranges::any_of(remainder,[](auto b){return b!=0;}))
        throw CorruptCycle("Fast private ciphertext area check failed");
    return cipher.decrypt(body.subspan(16),body.first(16));
}
Bytes public_tag(const Profile& p,std::span<const std::uint8_t> salt,std::uint64_t ordinal,
                 std::span<const std::uint8_t> plain,SourceEncoding encoding=SourceEncoding::raw,
                 bool signed_mode=false) {
    auto canonical=label(source_bootstrap_framing(p)?"DataPump/fast/short-source/v1/public/group":
        domain(p,"DataPump/fast/capacity/v2/public/group"));
    if(signed_mode)append(canonical,label("/amateur-auth/v2"));
    if(source_bootstrap_framing(p))append(canonical,label(encoding==SourceEncoding::xz?"/source/xz/v1":"/source/raw/v1"));
    append(canonical,profile_id(p));append(canonical,salt);
    ordinal_bytes(canonical,ordinal);append(canonical,plain);return checksum(canonical);
}
Bytes public_seal(const Profile& p,std::span<const std::uint8_t> salt,std::uint64_t ordinal,
                  std::span<const std::uint8_t> plain,SourceEncoding encoding=SourceEncoding::raw,
                  bool signed_mode=false) {
    if(plain.size()!=source_bytes_per_group(p,false))throw Error("Invalid fixed fast public source width");
    Bytes systematic(plain.begin(),plain.end());append(systematic,public_tag(p,salt,ordinal,plain,encoding,signed_mode));return systematic;
}
Bytes public_open(const Profile& p,std::span<const std::uint8_t> salt,std::uint64_t ordinal,
                  std::span<const std::uint8_t> systematic,SourceEncoding encoding=SourceEncoding::raw,
                  bool signed_mode=false) {
    if(systematic.size()!=public_area_bytes(p))throw Error("Invalid fixed fast public systematic width");
    const auto plain=systematic.first(systematic.size()-32);
    if(!same(systematic.last(32),public_tag(p,salt,ordinal,plain,encoding,signed_mode)))throw CorruptCycle("Fast public stream checksum failed");
    return Bytes(plain.begin(),plain.end());
}
Bytes bootstrap_tag(const Profile& p,const std::optional<Crypto>& crypto,std::span<const std::uint8_t> salt,
                    SourceEncoding encoding,bool signed_mode,std::span<const std::uint8_t> shredding_key) {
    SecretBytes canonical(label(crypto?"DataPump/fast/capacity/v4/private/bootstrap-credential":
        domain(p,"DataPump/fast/capacity/v2/public/bootstrap")));
    if(signed_mode)append(canonical.bytes,label("/amateur-auth/v2"));
    append(canonical.bytes,profile_id(p));
    if(encoding==SourceEncoding::xz)append(canonical.bytes,label("/source/xz/v1"));
    append(canonical.bytes,salt);
    append(canonical.bytes,shredding_key);
    if(!crypto)return checksum(canonical.bytes);
    auto tag=crypto->confidentiality_mac(canonical.bytes);
    tag.resize(private_bootstrap_tag_bytes(p));
    return tag;
}
class OuterCipher {
    std::array<std::uint8_t,32> key_;
public:
    OuterCipher(const Profile& p,const std::optional<Crypto>& key,bool signed_mode,
                std::span<const std::uint8_t> salt={}) {
        auto context=label(salt.empty()?"DataPump/fast/outer-ctr/v1/bootstrap":"DataPump/fast/outer-ctr/v1/transfer");
        if(!salt.empty()) {
            append(context,profile_id(p));
            context.push_back(signed_mode?2:0);
            append(context,salt);
        }
        static const auto zero_roots=Crypto::amateur();
        // A mismatched receiver can still decode the fixed public bootstrap
        // and reject its protected tag without spending a full LDPC search.
        // Only the public short layout combines the bootstrap and first source area.
        const SecretBytes seed((key&&!salt.empty()?*key:zero_roots).mac(context));
        std::copy_n(seed.bytes.begin(),key_.size(),key_.begin());
    }
    OuterCipher(const OuterCipher&)=delete;
    OuterCipher& operator=(const OuterCipher&)=delete;
    ~OuterCipher() {OPENSSL_cleanse(key_.data(),key_.size());}

    Bytes mask(std::size_t count,std::uint64_t cycle) const {
        std::array<std::uint8_t,16> counter{};
        // The cycle ordinal selects the high half of the counter. The
        // bounded coding extent cannot advance into the next ordinal.
        for(unsigned i=0;i<8;++i)counter[i]=static_cast<std::uint8_t>(cycle>>(56-8*i));
        Bytes result(count);
        const std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)>
            context(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
        int written=0;
        if(!context||EVP_EncryptInit_ex(context.get(),EVP_aes_256_ctr(),nullptr,key_.data(),counter.data())!=1||
           EVP_EncryptUpdate(context.get(),result.data(),&written,result.data(),static_cast<int>(count))!=1||
           written!=static_cast<int>(count))throw Error("Fast outer AES-CTR failed");
        return result;
    }
};
template<class Visitor>void whitening_bits(const OuterCipher& key,std::size_t count,std::uint64_t cycle,Visitor&& visit) {
    if(!count)return;
    const auto mask=key.mask((count+7)/8,cycle);
    for(std::size_t i=0;i<count;++i)visit(i,(mask[i/8]>>(7-i%8))&1U);
}
const Bytes& capacity_rotations(const Profile& p) {
    validate(p);
    const auto depth=p.interleave_depth,bps=modulation_bits_per_symbol(p);
    struct Cached {std::once_flag once;Bytes rotations;};
    // The finite frame/depth/modulation grid bounds this cache. Normal use
    // initializes only the selected geometry, before audio.
    // One-bit FSK occupies slot zero. Even bit widths 2..24 keep their
    // existing slots. Odd APSK widths 13..23 use six additional slots.
    static std::array<std::array<std::array<Cached,19>,16>,6> cache;
    const auto frame_slot=p.code_rate==CodeRate::six_sevenths?5:p.ldpc_frame_bits==64800?0:
        p.ldpc_frame_bits==16200?1:p.ldpc_frame_bits==648?2:p.ldpc_frame_bits==1296?3:4;
    const auto width_slot=(bps%2&&bps>1)?13+(bps-13)/2:bps/2;
    auto& entry=cache[frame_slot][depth-1][width_slot];
    std::call_once(entry.once,[&] {
        std::array<std::array<unsigned,24>,16> counts{};
        const auto columns=ldpc::transmission_order(p.code_rate,p.ldpc_frame_bits).size();
        entry.rotations.resize(columns);
        for(std::size_t column=0;column<columns;++column) {
            auto best=std::numeric_limits<unsigned>::max();unsigned rotation=0;
            for(unsigned offset=0;offset<depth;++offset) {
                const auto candidate=static_cast<unsigned>((column+offset)%depth);
                unsigned cost=0;
                for(unsigned frame=0;frame<depth;++frame) {
                    const auto position=column*depth+(frame+candidate)%depth;
                    const auto plane=position%bps;
                    cost+=counts[frame][plane];
                }
                if(cost<best){best=cost;rotation=candidate;}
            }
            entry.rotations[column]=static_cast<std::uint8_t>(rotation);
            for(unsigned frame=0;frame<depth;++frame) {
                const auto position=column*depth+(frame+rotation)%depth;
                ++counts[frame][position%bps];
            }
        }
    });
    return entry.rotations;
}
Bytes capacity_encode(const Profile& p,std::span<const std::uint8_t> systematic) {
    auto rs=outer_rs::encode(systematic,capacity_parity_symbols(p));
    // Odd numbers of DVB-S2 3/4 frames have one unpaired information byte.
    // Its fixed zero fill is LDPC-protected and checked independently of RS.
    rs.resize(capacity_info_bytes(p));
    const auto block_bytes=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8;
    const auto order=ldpc::transmission_order(p.code_rate,p.ldpc_frame_bits);
    Bytes wire(p.interleave_depth*order.size());
    const auto& rotations=capacity_rotations(p);
    for(std::size_t block=0;block<p.interleave_depth;++block) {
        const auto bits=ldpc::encode(std::span(rs).subspan(block*block_bytes,block_bytes),p.code_rate,p.ldpc_frame_bits);
        for(std::size_t column=0;column<order.size();++column)
            wire[column*p.interleave_depth+(block+rotations[column])%p.interleave_depth]=bits[order[column]];
    }
    return wire;
}
Bytes encode_capacity_wire(const Profile& p,std::span<const std::uint8_t> systematic,
                           std::uint64_t wire_ordinal,const OuterCipher& mask_key) {
    auto logical=capacity_encode(p,systematic);
    const auto intervals=cycle_intervals(p),width=detail::line_input_bits(p);
    logical.resize(intervals*width);
    Bytes wire(intervals*physical_interval_bits);
    for(std::size_t i=0;i<intervals;++i)
        detail::encode_line_interval(p,std::span(logical).subspan(i*width,width),
                                     std::span(wire).subspan(i*physical_interval_bits,physical_interval_bits));
    // The independently salted capacity stream covers the line-code labels
    // themselves. The PHY then applies its time/address-dependent outer mask.
    whitening_bits(mask_key,wire.size(),wire_ordinal,[&](std::size_t i,unsigned bit){wire[i]^=static_cast<std::uint8_t>(bit);});
    return wire;
}
Bytes capacity_decode(const Profile& p,std::span<const float> wire,DecodeSnapshot& stats,
                      std::optional<unsigned> decode_threads,std::size_t bootstrap_prefix=0,
                      std::span<const int> known_area={}) {
    Bytes decoded;decoded.reserve(capacity_info_bytes(p));
    const auto order=ldpc::transmission_order(p.code_rate,p.ldpc_frame_bits);
    const auto& rotations=capacity_rotations(p);
    const auto decode_frame=[&](unsigned block,std::vector<float>& input) {
        // Scratch starts at zero. Every transmitted coordinate is rewritten
        // per frame, and omitted parity remains an erasure for the mother code.
        for(std::size_t column=0;column<order.size();++column)
            input[order[column]]=wire[column*p.interleave_depth+(block+rotations[column])%p.interleave_depth];
        const auto alignment=impose_capacity_alignment_prior(p,block,input);
        std::vector<float> before_fill;
        if(bootstrap_prefix) {
            // The locally fixed bootstrap prefix is followed by canonical
            // zeros up to the end of the source row. The burst row digest,
            // RS parity and LDPC alignment byte have separate checks.
            const auto frame_bytes=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8;
            const auto frame_start=block*frame_bytes;
            const auto start=std::max(frame_start,bootstrap_prefix);
            const auto end=std::min(frame_start+frame_bytes,systematic_bytes(p));
            if(start<end) {
                before_fill=input;
                std::fill(input.begin()+static_cast<std::ptrdiff_t>((start-frame_start)*8),
                          input.begin()+static_cast<std::ptrdiff_t>((end-frame_start)*8),-50.F);
            }
        }
        if(!known_area.empty()) {
            const auto frame_bytes=ldpc::data_bits(p.code_rate,p.ldpc_frame_bits)/8;
            const auto frame_start=block*frame_bytes;
            before_fill=input;
            for(std::size_t i=0;i<frame_bytes&&frame_start+i<known_area.size();++i) {
                const auto byte=known_area[frame_start+i];
                if(byte<0)continue;
                for(unsigned bit=0;bit<8;++bit)input[i*8+bit]=(byte&(128>>bit))?50.F:-50.F;
            }
        }
        // A failed LDPC syndrome can still leave only a few erroneous symbols.
        // Let the outer RS repair those; the full-cycle digest is mandatory.
        auto result=ldpc::decode(input,p.code_rate,ldpc::default_iterations,p.ldpc_frame_bits);
        const auto& received=before_fill.empty()?input:before_fill;
        std::uint64_t changed_bits=0;
        for(std::size_t bit=0;bit<result.bytes.size()*8;++bit)
            if(changed_from_received(received,alignment,bit,bool((result.bytes[bit/8]>>(7-bit%8))&1U)))++changed_bits;
        return std::pair{std::move(result),changed_bits};
    };
    const auto workers=(p.acoustic_ofdm||p.burst_parity_cycles)?
        std::min({4U,p.interleave_depth,std::max(1U,execution::concurrency()),decode_threads.value_or(4U)}):1U;
    if(workers==1) {
        // Preserve the cable decoder's sequential path and scratch lifetime.
        std::vector<float> block_soft(p.ldpc_frame_bits);
        for(unsigned block=0;block<p.interleave_depth;++block) {
            const auto [result,changed_bits]=decode_frame(block,block_soft);
            ++stats.ldpc_frames;stats.ldpc_iterations+=result.iterations;
            if(!result.converged)++stats.ldpc_failed_frames;
            stats.ldpc_changed_bits+=changed_bits;
            append(decoded,result.bytes);
            execution::checkpoint();
        }
    } else {
        struct Frame {
            ldpc::DecodeResult result;
            std::uint64_t changed_bits=0;
            std::exception_ptr error;
        };
        std::array<Frame,16> frames;
        std::atomic<unsigned> next{0};
        const auto work=[&] {
            for(;;) {
                const auto block=next.fetch_add(1,std::memory_order_relaxed);
                if(block>=p.interleave_depth)return;
                auto& frame=frames[block];
                try {
                    std::vector<float> block_soft(p.ldpc_frame_bits);
                    auto [result,changed_bits]=decode_frame(block,block_soft);
                    frame.result=std::move(result);
                    frame.changed_bits=changed_bits;
                }catch(...) {frame.error=std::current_exception();}
                execution::checkpoint();
            }
        };
        {
            // The caller is one worker. Join all others before touching shared
            // output/statistics, including when thread creation itself throws.
            std::array<execution::Task,3> threads;
            for(unsigned i=1;i<workers;++i)threads[i-1]=execution::Task(work);
            work();
        }
        // Input order determines output, diagnostics and the first exception;
        // scheduling never changes which prefix of frame statistics is kept.
        for(unsigned block=0;block<p.interleave_depth;++block) {
            const auto& frame=frames[block];
            if(frame.error)std::rethrow_exception(frame.error);
            ++stats.ldpc_frames;stats.ldpc_iterations+=frame.result.iterations;
            if(!frame.result.converged)++stats.ldpc_failed_frames;
            stats.ldpc_changed_bits+=frame.changed_bits;
            append(decoded,frame.result.bytes);
        }
    }
    if(decoded.size()%2) {
        // The known-zero prior repairs ordinary received errors, while this
        // guard still rejects any decoded noncanonical transmitted codeword.
        if(decoded.back())throw CorruptCycle("Noncanonical capacity LDPC alignment fill");
        decoded.pop_back();
    }
    auto before=decoded;
    try {(void)outer_rs::correct(decoded,capacity_parity_symbols(p));}
    catch(const Error& error) {
        const std::string_view why=error.what();
        if(why=="Uncorrectable capacity Reed-Solomon cycle" || why=="Too many capacity Reed-Solomon erasures")
            throw CorruptOuterRs(error.what());
        throw;
    }
    for(std::size_t i=0;i<decoded.size();++i)if(decoded[i]!=before[i])++stats.corrected_bytes;
    decoded.resize(capacity_data_bytes(p));return decoded;
}

std::vector<std::pair<double,std::size_t>> rank_xz_final_padding(const Profile& profile,
    std::span<const float> soft,std::size_t width,std::size_t body_offset,std::uint64_t ordinal,bool signed_mode) {
    const auto frame_bits=ldpc::data_bits(profile.code_rate,profile.ldpc_frame_bits)&~std::size_t{7};
    const auto order=ldpc::transmission_order(profile.code_rate,profile.ldpc_frame_bits);
    const auto& rotations=capacity_rotations(profile);
    std::vector<double> zero_gain(width),delimiter_bonus(width);
    for(unsigned frame=0;frame<profile.interleave_depth;++frame) {
        for(std::size_t column=0;column<order.size();++column) {
            const auto bit=order[column];
            if(bit>=frame_bits)continue;
            const auto systematic_byte=(frame*frame_bits+bit)/8;
            if(systematic_byte<body_offset||systematic_byte-body_offset>=width)continue;
            const auto byte=systematic_byte-body_offset;
            const auto position=column*profile.interleave_depth+(frame+rotations[column])%profile.interleave_depth;
            // Line decoding normally preserves this invariant from ingest.
            // Guard ranking independently so its comparator never sees NaN.
            if(!std::isfinite(soft[position]))return {};
            const auto llr=std::clamp(static_cast<double>(soft[position]),-16.,16.);
            // Measure evidence for zero against an unknown uniform source bit.
            // A delimiter flips only its high bit, changing that score by LLR.
            zero_gain[byte]+=std::numbers::ln2-std::log1p(std::exp(llr));
            if(bit%8==0)delimiter_bonus[byte]=llr;
        }
    }
    std::vector<std::pair<double,std::size_t>> ranks;
    const auto preceding=ordinal*(width-1);
    const auto minimum=32+(signed_mode?trailer_bytes(mac_only):0);
    double gain=0.;
    for(auto byte=width;byte>1;) {
        --byte;
        gain+=zero_gain[byte];
        // One XZ stream is four-byte aligned, as is the optional signature.
        // The candidate only sets priors inside the already fixed source area.
        const auto encoded=preceding+byte-1;
        if(encoded>=minimum&&encoded%4==0)ranks.emplace_back(gain+delimiter_bonus[byte],byte);
    }
    const auto count=std::min<std::size_t>(ranks.size(),4);
    std::partial_sort(ranks.begin(),ranks.begin()+static_cast<std::ptrdiff_t>(count),ranks.end(),std::greater<>{});
    ranks.resize(count);
    return ranks;
}
}

std::size_t capacity_parity_symbols(const Profile& p) {
    validate_codec_profile(p);
    // Smallest even parity count reaching 0.3% parity/data. Two-byte symbols
    // necessarily quantize the percentage, especially at interleave depth one.
    const auto symbols=capacity_info_bytes(p)/2;
    return 2*((3*symbols+2005)/2006);
}
std::size_t ciphertext_bytes(const Profile& p) {
    return ((systematic_bytes(p)-16-private_area_check_bytes)/16)*16;
}
std::size_t source_bytes_per_group(const Profile& p,bool encrypted) {return encrypted?ciphertext_bytes(p):public_area_bytes(p)-32;}
std::size_t capacity_source_bytes_per_cycle(const Profile& p,bool encrypted) {
    return source_bytes_per_group(p,encrypted)-1;
}
std::size_t capacity_information_bytes(const Profile& p) {
    validate_codec_profile(p);
    return capacity_info_bytes(p);
}
std::size_t capacity_coded_bits(const Profile& p) {
    validate_codec_profile(p);
    return p.interleave_depth*ldpc::transmission_order(p.code_rate,p.ldpc_frame_bits).size();
}
std::size_t cycle_intervals(const Profile& p) {
    validate_codec_profile(p);
    const auto logical_width=detail::line_input_bits(p);
    return (capacity_coded_bits(p)+logical_width-1)/logical_width;
}
SourceReader file_source(const std::filesystem::path& path) {
    auto input=std::make_shared<std::ifstream>(path,std::ios::binary);
    if(!*input)throw Error("Cannot open fast source file");
    return [input](std::span<std::uint8_t> destination) {
        input->read(reinterpret_cast<char*>(destination.data()),static_cast<std::streamsize>(destination.size()));
        const auto n=input->gcount();
        if(input->bad() || (input->fail() && !input->eof()))throw Error("Fast source read failed");
        return static_cast<std::size_t>(n);
    };
}
SourceReader byte_source(Bytes bytes) {
    return [bytes=std::move(bytes),position=std::size_t{0}](std::span<std::uint8_t> out) mutable {
        const auto count=std::min(out.size(),bytes.size()-position);
        std::copy_n(bytes.begin()+static_cast<std::ptrdiff_t>(position),count,out.begin());position+=count;return count;
    };
}

struct ReceivedFile::Impl {
    Bytes data;
    std::string filename;
    std::size_t prefix_bytes=0;
    bool authenticated=false;
    bool public_audio_profile=false;
    bool locally_generated=false;
    std::optional<Bytes> authenticated_transfer_salt;
};
ReceivedFile::ReceivedFile(std::shared_ptr<Impl> impl):impl_(std::move(impl)){}
std::shared_ptr<const ReceivedFile> ReceivedFile::local_attachment(std::string_view filename,Bytes contents) {
    (void)attachment::prefix(filename); // Apply the same basename validation as the wire format.
    auto impl=std::make_shared<Impl>();
    impl->data=std::move(contents);
    impl->filename=filename;
    impl->locally_generated=true;
    return std::shared_ptr<const ReceivedFile>(new ReceivedFile(std::move(impl)));
}
ReceivedFile::~ReceivedFile()=default;
std::uint64_t ReceivedFile::size()const{return impl_->data.size()-impl_->prefix_bytes;}
bool ReceivedFile::is_attachment()const{return !impl_->filename.empty();}
bool ReceivedFile::authenticated()const{return impl_->authenticated;}
std::optional<std::int64_t> ReceivedFile::waveform_start_microseconds(
    std::uint64_t epoch,const std::array<std::uint8_t,16>& nonce)const {
    if(!impl_->authenticated||!impl_->authenticated_transfer_salt)return std::nullopt;
    return match_waveform_start_microseconds(*impl_->authenticated_transfer_salt,epoch,nonce);
}
bool ReceivedFile::clipboard_allowed(bool shellcode_mode)const{
    return !is_attachment()&&size()<=(save_allowed(shellcode_mode)?text_byte_limit:unauthenticated_export_limit);
}
bool ReceivedFile::save_allowed(bool shellcode_mode)const {
    return impl_->locally_generated||impl_->authenticated||(shellcode_mode&&impl_->public_audio_profile);
}
const std::string& ReceivedFile::filename()const{return impl_->filename;}
bool ReceivedFile::matches_attachment_prefix(std::string_view expected)const {
    return impl_->prefix_bytes && expected.size()==impl_->prefix_bytes &&
        std::string_view(reinterpret_cast<const char*>(impl_->data.data()),impl_->prefix_bytes)==expected;
}
std::span<const std::uint8_t> ReceivedFile::bytes()const{return std::span<const std::uint8_t>(impl_->data).subspan(impl_->prefix_bytes);}
void ReceivedFile::save(const std::filesystem::path& path,bool shellcode_mode)const {
    if(!save_allowed(shellcode_mode))
        throw Error("Saving unauthenticated Fast content requires Shellcode mode and a received Audio cable or Speakers / microphone profile");
#ifdef _WIN32
    auto* raw=_wfopen(path.c_str(),L"wbx");
#else
    auto* raw=std::fopen(path.c_str(),"wbx");
#endif
    if(!raw) {
        if(errno==EEXIST)throw Error("Fast save destination already exists. Choose a different filename.");
        throw Error("Cannot exclusively create fast destination");
    }
    File output(raw);
    try {
        datapump_speculation_barrier();
        write_file(output.get(),bytes());
        if(std::fflush(output.get())!=0)throw Error("Fast destination write failed");
        auto* closed=output.release();if(std::fclose(closed)!=0)throw Error("Fast destination close failed");
    }catch(...) {
        output.reset();std::error_code ignored;std::filesystem::remove(path,ignored);throw;
    }
}

namespace {
unsigned final_first_group_repair_rows(const Profile& p,std::uint64_t encoded_bytes,
                                       std::uint64_t source_rows) {
    if(!detail::uses_long_cable_burst(p)||encoded_bytes>detail::cable_burst_threshold_bytes)
        return p.burst_parity_cycles;
    // One dense-cable DATA row can be lost while the high-order receiver
    // settles at the common-route clock and filter extremes. Protect that
    // row even when the first group is too short for the ordinary reserve.
    if(detail::uses_dense_cable_qam(p)&&
       ((p.constellation==4194304&&p.burst_parity_cycles==detail::max_burst_parity_cycles)||
        p.burst_parity_cycles==detail::dense_apsk_burst_parity_cycles))
        return 1;
    // A single ordinary audio dropout can erase a row. For transfers
    // below the full interruption threshold, spend at most one repair
    // row per 32 source rows on recovery.
    constexpr unsigned min_source_rows=32;
    return source_rows>=min_source_rows?1:0;
}
TransmitEstimate estimate_with_trailer(const Profile& p,bool encrypted,std::uint64_t bytes,
                                      std::size_t trailer_size,bool mark_tape) {
    validate(p);
    const auto payload_bytes=bytes;
    if(payload_bytes>xz_size_bound(attachment::source_limit(256ULL*1024*1024)))throw Error("Fast encoded source exceeds local memory budget");
    bytes+=trailer_size;
    const auto cycles=(combined_source_bootstrap(p,encrypted)?1:2)+bytes/capacity_source_bytes_per_cycle(p,encrypted);
    std::uint64_t parity=0;
    if(p.burst_parity_cycles) {
        parity=cycles<=p.burst_data_cycles?
            final_first_group_repair_rows(p,payload_bytes,cycles):
            (1+(cycles-1)/p.burst_data_cycles)*p.burst_parity_cycles;
    }
    TransmitEstimate out;out.intervals=(cycles+parity)*cycle_intervals(p);
    out.samples=transmission_samples(p,out.intervals)+end_silence_samples(p);
    if(mark_tape)out.samples+=tape_mark_samples(p);
    out.seconds=static_cast<double>(out.samples)/p.sample_rate;
    out.source_bps=8.0*static_cast<double>(payload_bytes)/out.seconds;
    return out;
}

struct SignaturePlan { SignatureSet suite; TransmitEstimate estimate; };
std::uint64_t signed_sample_cap(const Profile& p,std::uint64_t encoded,bool mark_tape) {
    const auto baseline=estimate_with_trailer(p,false,encoded,0,mark_tape).samples;
    // The absolute estimate includes the playback drain. Only transmitted
    // waveform samples contribute to the 10% signature allowance.
    return baseline+(baseline-end_silence_samples(p))/10;
}
SignaturePlan plan_signatures(const Profile& p,std::uint64_t encoded,SourceDescription original,bool mark_tape) {
    auto suite=required_suite(original);
    auto duration=estimate_with_trailer(p,false,encoded,trailer_bytes(suite),mark_tape);
    if(suite==mac_only)return {suite,duration};
    const auto cap=signed_sample_cap(p,encoded,mark_tape);
    for(const auto algorithm:{SignatureAlgorithm::sqisign_v,SignatureAlgorithm::falcon_1024,
                              SignatureAlgorithm::ml_dsa_44,SignatureAlgorithm::rsa_4096}) {
        if(algorithm==SignatureAlgorithm::rsa_4096&&suite!=all_post_quantum)break;
        const auto candidate=static_cast<SignatureSet>(suite|signature_bit(algorithm));
        const auto estimate=estimate_with_trailer(p,false,encoded,trailer_bytes(candidate),mark_tape);
        if(estimate.samples<=cap) {
            suite=candidate;
            duration=estimate;
        }
    }
    return {suite,duration};
}

Bytes make_amateur_trailer(const Profile& p,std::span<const std::uint8_t> salt,SourceEncoding encoding,
                         std::uint64_t encoded_size,std::span<const std::uint8_t> digest,
                         SourceDescription original,const AmateurKey& signer,SignatureSet suite) {
    const auto footer=authentication_footer(original,suite);
    const auto transcript=amateur_transcript(p,salt,encoding,encoded_size,digest,signer,footer);
    const auto size=trailer_bytes(suite);
    Bytes trailer;
    trailer.reserve(size);
    for(const auto algorithm:signatures) {
        if(!(signature_bit(algorithm)&suite))continue;
        const auto signature=signer.sign(algorithm,transcript);
        const auto maximum=signature_max_bytes(algorithm);
        const auto slot=signature_slot_bytes(algorithm);
        const auto last=trailer.size()+slot;
        if(algorithm==SignatureAlgorithm::falcon_1024) {
            if(signature.empty()||signature.size()>maximum)throw Error("Invalid Fast Falcon signature size");
            trailer.push_back(static_cast<std::uint8_t>(signature.size()>>8));
            trailer.push_back(static_cast<std::uint8_t>(signature.size()));
        } else if(signature.size()!=maximum)throw Error("Invalid Fast signature size");
        append(trailer,signature);
        trailer.resize(last);
    }
    trailer.resize(size-footer.size());
    append(trailer,footer);
    return trailer;
}

SourceDescription verify_amateur_trailer(const Profile& p,std::span<const std::uint8_t> salt,SourceEncoding encoding,
                                        Bytes& source,const AmateurKey& verifier) {
    if(source.size()<trailer_bytes(mac_only))throw Error("Fast AMATEUR authentication trailer missing");
    const auto payload=std::span<const std::uint8_t>(source);
    const auto footer=payload.last(authentication_footer_bytes);
    SourceDescription original{0,footer[8]!=0};
    for(const auto byte:footer.first(8))original.bytes=(original.bytes<<8)|byte;
    const auto suite=footer[9];
    if(footer[8]>1||footer[10]!=1||footer[11]!=0||!legal_suite(original,suite)||
       (encoding==SourceEncoding::raw&&original.attachment))
        throw Error("Invalid Fast AMATEUR authentication footer or signature suite");
    const auto size=trailer_bytes(suite);
    if(size>payload.size())throw Error("Truncated Fast AMATEUR signature suite");
    if(suite==mac_only&&!verifier.can_sign())
        throw Error("This Fast AMATEUR message requires the private group authentication key");
    const auto body=payload.first(payload.size()-size);
    const auto transcript=amateur_transcript(p,salt,encoding,body.size(),digest_source(body),verifier,footer);
    auto slots=payload.subspan(body.size(),size-footer.size());
    for(const auto algorithm:signatures) {
        if(!(signature_bit(algorithm)&suite))continue;
        const auto slot=slots.first(signature_slot_bytes(algorithm));
        slots=slots.subspan(slot.size());
        auto signature=slot;
        if(algorithm==SignatureAlgorithm::falcon_1024) {
            const std::size_t actual=(std::size_t(slot[0])<<8)|slot[1];
            if(!actual||actual>slot.size()-2||std::ranges::any_of(slot.subspan(2+actual),[](auto b){return b!=0;}))
                throw Error("Invalid Fast Falcon signature slot");
            signature=slot.subspan(2,actual);
        }
        if(!verifier.verify(algorithm,transcript,signature))throw Error("Fast AMATEUR signature verification failed");
    }
    if(std::ranges::any_of(slots,[](auto b){return b!=0;}))throw Error("Invalid Fast AMATEUR authentication padding");
    source.resize(body.size());
    return original;
}
}

TransmitEstimate estimate_transmission(const Profile& p,bool encrypted,std::uint64_t bytes,bool amateur_signed,
                                       bool mark_tape,std::optional<SourceDescription> original) {
    if(encrypted&&amateur_signed)throw Error("Fast supports one security mode at a time");
    if(amateur_signed)return plan_signatures(p,bytes,original.value_or(SourceDescription{bytes}),mark_tape).estimate;
    return estimate_with_trailer(p,encrypted,bytes,encrypted?private_source_mac_bytes:0,mark_tape);
}

TransmitEstimate estimate_transmission_upper_bound(const Profile& p,bool encrypted,std::uint64_t bytes,
                                    bool amateur_signed,bool mark_tape,SourceDescription original) {
    if(!amateur_signed||required_suite(original)==mac_only)
        return estimate_transmission(p,encrypted,bytes,amateur_signed,mark_tape,original);
    if(encrypted)throw Error("Fast supports one security mode at a time");
    const auto cap=signed_sample_cap(p,bytes,mark_tape);
    // At a smaller encoded size, a suite may fit just before an interval
    // boundary and then become ineligible. A bound must cover that case.
    auto low=trailer_bytes(required_asymmetric),high=trailer_bytes(all_asymmetric);
    while(low<high) {
        const auto middle=low+(high-low+1)/2;
        if(estimate_with_trailer(p,false,bytes,middle,mark_tape).samples<=cap)low=middle;
        else high=middle-1;
    }
    return estimate_with_trailer(p,false,bytes,low,mark_tape);
}

struct StreamEncoder::Impl {
    Profile profile;std::optional<Crypto> crypto;std::optional<AmateurKey> signing_key;std::optional<Crypto> public_stream_key;SourceReader reader;std::function<Bytes(std::size_t)> random;Bytes salt;std::unique_ptr<ConfidentialityCbc> cipher;Bytes wire;
    OuterCipher bootstrap_cipher,transfer_cipher;
    std::size_t offset=0;std::uint64_t source_count=0,intervals=0,ordinal=0;
    std::vector<Bytes> burst_repair;
    std::uint64_t burst_wire_ordinal=0;
    unsigned burst_source_count=0,burst_repair_offset=0;
    bool first_burst_group=true;
    bool bootstrap=true,source_end=false,final_cycle=false;SourceEncoding source_encoding;
    DigestContext source_digest{nullptr,EVP_MD_CTX_free};Bytes authentication;std::size_t authentication_offset=0;
    std::array<std::uint8_t,16384> input{};std::size_t input_pos=0,input_size=0;
    std::size_t input_limit=input.size();
    std::function<SourceDescription()> describe_at_eof;
    bool stream_mark_tape=false;
    std::uint64_t public_stream_offset=0;
    Impl(Profile p,const std::optional<Crypto>& c,SourceReader r,std::function<Bytes(std::size_t)> entropy,
         SourceEncoding encoding,const std::optional<AmateurKey>& signer,
         const std::optional<WaveformTimeAnchor>& waveform_time_anchor={}):
        profile(p),crypto(c),signing_key(signer),reader(std::move(r)),random(std::move(entropy)),
        salt(transfer_salt(random,c,signer,waveform_time_anchor)),
        bootstrap_cipher(p,c,!c&&signer.has_value()),transfer_cipher(p,c,!c&&signer.has_value(),salt),
        source_encoding(encoding) {
        validate_codec_profile(p);
        if(crypto&&!has_confidential_key(crypto))
            throw Error("Fast accepts only its public-zero mode or a non-AMATEUR keyfile");
        if(!crypto)public_stream_key=amateur_stream_key(salt);
        if(signing_key&&!signing_key->can_sign())throw Error("Fast transmission requires a private signing keyfile");
        if(crypto)source_digest=new_source_digest();
        (void)capacity_rotations(p);
    }
    ~Impl() {
        if(crypto&&!ordinal)OPENSSL_cleanse(wire.data(),wire.size());
        cleanse_rows(burst_repair);
    }
    bool amateur_signed() const noexcept {return !crypto&&signing_key.has_value();}
    void prepare_amateur(Bytes encoded,SourceDescription original,bool mark_tape) {
        if(source_encoding==SourceEncoding::raw&&original.attachment)
            throw Error("Fast signed attachments require XZ source framing");
        const auto suite=plan_signatures(profile,encoded.size(),original,mark_tape).suite;
        authentication=make_amateur_trailer(profile,salt,source_encoding,encoded.size(),digest_source(encoded),
                                           original,*signing_key,suite);
        reader=byte_source(std::move(encoded));
    }
    void prepare_reader() {
        if(!reader)throw Error("Missing fast source reader");
        if(!amateur_signed())return;
        // Direct API users can still provide a reader. Stage inputs locally
        // before expensive signature operations so playback never waits at EOF.
        Bytes encoded;
        const auto bound=xz_size_bound(attachment::source_limit(256ULL*1024*1024));
        while(const auto size=reader(input)) {
            if(size>input.size()||size>bound-encoded.size())throw Error("Fast signed source exceeds its local bound");
            append(encoded,std::span(input).first(size));
        }
        SourceDescription original{encoded.size()};
        if(source_encoding==SourceEncoding::xz) {
            const auto decoded=decode_xz(encoded,attachment::source_limit(256ULL*1024*1024));
            const auto prefix=attachment::inspect(decoded).prefix_bytes;
            original={decoded.size()-prefix,prefix!=0};
        }
        prepare_amateur(std::move(encoded),original,false);
    }
    void finish_source_authentication() {
        if(!source_digest)return;
        const auto digest=finish_source_digest(source_digest.get());
        if(crypto) {
            authentication=private_source_mac(profile,salt,source_encoding,source_count,digest,*crypto,signing_key);
            if(authentication.size()!=private_source_mac_bytes)
                throw Error("Fast source authenticator has invalid width");
        } else {
            const auto original=describe_at_eof();
            // At the largest retained-size plan the full signature suite fits
            // with ample margin. Keep the exact streamed count in the transcript.
            const auto planning_limit=xz_size_bound(attachment::source_limit(256ULL*1024*1024));
            const auto planning_size=std::min(source_count,planning_limit);
            const auto suite=plan_signatures(profile,planning_size,original,stream_mark_tape).suite;
            authentication=make_amateur_trailer(profile,salt,source_encoding,source_count,digest,original,*signing_key,suite);
        }
    }
    bool next_source_byte(std::uint8_t& byte) {
        if(input_pos==input_size && !source_end) {
            input_size=reader(std::span(input).first(input_limit));input_pos=0;
            if(input_size>input_limit)throw Error("Fast source reader exceeded its buffer");
            if(!input_size) {
                source_end=true;
                finish_source_authentication();
            } else if(source_digest && EVP_DigestUpdate(source_digest.get(),input.data(),input_size)!=1)
                throw Error("Fast source digest update failed");
            if(input_size && public_stream_key) {
                if(input_size>std::numeric_limits<std::uint64_t>::max()-public_stream_offset)
                    throw Error("Fast AMATEUR cipher stream offset exhausted");
                xor_public_cipher(*public_stream_key,public_stream_offset,std::span(input).first(input_size));
                public_stream_offset+=input_size;
            }
            if(source_end && amateur_signed()) {
                if(authentication.size()>std::numeric_limits<std::uint64_t>::max()-public_stream_offset)
                    throw Error("Fast AMATEUR cipher stream offset exhausted");
                xor_public_cipher(*public_stream_key,public_stream_offset,authentication);
            }
        }
        if(source_end) {
            if(authentication_offset==authentication.size())return false;
            byte=authentication[authentication_offset++];return true;
        }
        if(source_count==std::numeric_limits<std::uint64_t>::max())throw Error("Fast source counter exhausted");
        byte=input[input_pos++];++source_count;return true;
    }
    std::uint64_t source_cycle(Bytes& systematic) {
        std::uint64_t wire_ordinal=0;
        const bool combined=combined_source_bootstrap(profile,crypto.has_value());
        if(bootstrap&&!combined) {
            const SecretBytes shredding_key(crypto?random(shredding_key_bytes):Bytes{});
            if(crypto)cipher=private_cipher(profile,*crypto,salt,shredding_key.bytes);
            systematic.reserve(systematic_bytes(profile));
            append(systematic,salt);
            append(systematic,shredding_key.bytes);
            append(systematic,bootstrap_tag(profile,crypto,salt,source_encoding,amateur_signed(),shredding_key.bytes));
            systematic.resize(systematic_bytes(profile));
            bootstrap=false;
        } else {
            if(ordinal==std::numeric_limits<std::uint64_t>::max())throw Error("Fast cycle counter exhausted");
            wire_ordinal=ordinal+(combined?0:1);
            Bytes area(source_bytes_per_group(profile,crypto.has_value()));
            for(std::size_t position=1;position<area.size();++position) {
                if(!next_source_byte(area[position])) {
                    area[0]=1;area[position]=0x80;final_cycle=true;break;
                }
            }
            auto protected_area=cipher?seal(profile,*cipher,salt,ordinal,random(16),area):
                public_seal(profile,salt,ordinal,area,source_encoding,amateur_signed());
            if(combined) {
                systematic=bootstrap?salt:Bytes(transfer_salt_bytes);
                append(systematic,protected_area);
                bootstrap=false;
            } else systematic=std::move(protected_area);
            ++ordinal;OPENSSL_cleanse(area.data(),area.size());
        }
        if(final_cycle)cipher.reset();
        return wire_ordinal;
    }
    void emit_burst_row(const Bytes& row,unsigned role) {
        if(burst_wire_ordinal==std::numeric_limits<std::uint64_t>::max())throw Error("Fast cycle counter exhausted");
        SecretBytes tagged;
        tagged.bytes.reserve(row.size()+burst_row_digest_bytes);
        append(tagged.bytes,row);
        append(tagged.bytes,burst_row_digest(row,burst_wire_ordinal,role));
        // Any rows in the first group may be needed to repair the bootstrap.
        // Only later groups use the recovered salt for the capacity mask.
        wire=encode_capacity_wire(profile,tagged.bytes,burst_wire_ordinal++,
            first_burst_group?bootstrap_cipher:transfer_cipher);
    }
    bool next_burst_cycle() {
        if(final_cycle||burst_source_count==profile.burst_data_cycles) {
            if(!burst_source_count)return false;
            // An early final group may send a shortened repair suffix.
            // The receiver still uses its physical terminal and local bounds.
            const auto repairs=first_burst_group&&final_cycle?
                final_first_group_repair_rows(profile,source_count,burst_source_count):
                profile.burst_parity_cycles;
            if(!repairs) {
                cleanse_rows(burst_repair);
                burst_source_count=0;
                return false;
            }
            emit_burst_row(burst_repair[burst_repair_offset],burst_repair_offset+1);
            if(++burst_repair_offset==repairs) {
                cleanse_rows(burst_repair);
                burst_source_count=0;
                burst_repair_offset=0;
                first_burst_group=false;
            }
        } else {
            SecretBytes row;
            (void)source_cycle(row.bytes);
            // Accumulate while transmitting DATA so a long group does not
            // retain source rows or pause for an end-of-group parity pass.
            detail::accumulate_burst_parity(burst_repair,profile.burst_parity_cycles,
                                            row.bytes,burst_source_count++);
            emit_burst_row(row.bytes,0);
        }
        return true;
    }
    bool next_cycle() {
        if(profile.burst_parity_cycles) {
            if(!next_burst_cycle())return false;
        } else {
            if(final_cycle)return false;
            SecretBytes storage;
            const auto index=source_cycle(storage.bytes);
            wire=encode_capacity_wire(profile,storage.bytes,index,index?transfer_cipher:bootstrap_cipher);
        }
        offset=0;
        return true;
    }
};
StreamEncoder::StreamEncoder(Profile p,const std::optional<Crypto>& c,SourceReader r,SourceEncoding encoding,
                             const std::optional<AmateurKey>& signer):
    impl_(std::make_unique<Impl>(p,c,std::move(r),random_bytes,encoding,signer)){impl_->prepare_reader();}
StreamEncoder::StreamEncoder(Profile p,const std::optional<Crypto>& c,Bytes encoded,SourceDescription original,
                             SourceEncoding encoding,const std::optional<AmateurKey>& signer,bool mark_tape,
                             std::optional<WaveformTimeAnchor> waveform_time_anchor):
    impl_(std::make_unique<Impl>(p,c,SourceReader{},random_bytes,encoding,signer,waveform_time_anchor)){
    if(impl_->amateur_signed())impl_->prepare_amateur(std::move(encoded),original,mark_tape);
    else impl_->reader=byte_source(std::move(encoded));
}
StreamEncoder::StreamEncoder(std::unique_ptr<Impl> impl):impl_(std::move(impl)){}
StreamEncoder StreamEncoder::stream_xz(Profile p,const std::optional<Crypto>& c,SourceReader encoded,
                                       std::function<SourceDescription()> describe,
                                       const std::optional<AmateurKey>& signer,bool mark_tape,
                                       std::optional<WaveformTimeAnchor> waveform_time_anchor) {
    if(!encoded||!describe)throw Error("Fast streaming XZ requires a source reader and description");
    auto impl=std::make_unique<Impl>(p,c,std::move(encoded),random_bytes,SourceEncoding::xz,signer,waveform_time_anchor);
    impl->input_limit=std::min(impl->input_limit,capacity_source_bytes_per_cycle(p,c.has_value()));
    if(impl->amateur_signed()) {
        impl->source_digest=new_source_digest();
        impl->describe_at_eof=std::move(describe);
        impl->stream_mark_tape=mark_tape;
    }
    return StreamEncoder(std::move(impl));
}
StreamEncoder::StreamEncoder(Profile p,const std::optional<Crypto>& c,SourceReader r,std::function<Bytes(std::size_t)> random,
                             SourceEncoding encoding,const std::optional<AmateurKey>& signer):
    impl_(std::make_unique<Impl>(p,c,std::move(r),std::move(random),encoding,signer)){impl_->prepare_reader();}
StreamEncoder::~StreamEncoder()=default;
StreamEncoder::StreamEncoder(StreamEncoder&&) noexcept=default;
StreamEncoder& StreamEncoder::operator=(StreamEncoder&&) noexcept=default;
bool StreamEncoder::next_interval(std::span<std::uint8_t> bits) {
    if(bits.size()!=physical_interval_bits)throw Error("Fast interval must have exactly 2048 positions");
    if(impl_->offset==impl_->wire.size()&&!impl_->next_cycle())return false;
    std::copy_n(impl_->wire.begin()+static_cast<std::ptrdiff_t>(impl_->offset),bits.size(),bits.begin());
    impl_->offset+=bits.size();
    if(impl_->crypto&&!impl_->ordinal&&impl_->offset==impl_->wire.size())
        OPENSSL_cleanse(impl_->wire.data(),impl_->wire.size());
    ++impl_->intervals;return true;
}
std::uint64_t StreamEncoder::source_bytes()const{return impl_->source_count;}
std::uint64_t StreamEncoder::intervals_emitted()const{return impl_->intervals;}

struct StreamDecoder::Impl {
    struct FailedFinalCandidate {
        std::uint64_t ordinal;
        DecodeSnapshot before_decode;
        std::vector<float> soft;
    };
    Profile profile;std::optional<Crypto> crypto;std::optional<AmateurKey> signing_key;std::optional<Crypto> public_stream_key;std::uint64_t quota;DecodeSnapshot stats;Bytes plain,valid_areas;
    std::vector<float> soft;Bytes salt,cycle_mask;std::unique_ptr<ConfidentialityCbc> cipher;std::uint64_t ordinal=0,cycles=0;
    OuterCipher bootstrap_cipher;
    std::optional<OuterCipher> transfer_cipher;
    const std::size_t logical_width,logical_cycle;
    std::vector<std::optional<Bytes>> burst_rows;
    std::array<unsigned,detail::max_burst_data_cycles+detail::dense_apsk_burst_parity_cycles> burst_roles{};
    std::uint64_t burst_wire_ordinal=0;
    const bool public_attachments;
    const bool permit_public_timing;
    const std::optional<unsigned> decode_threads;
    bool bootstrap_received=false;SourceEncoding source_encoding;
    bool public_timing_ready=false;
    std::optional<FailedFinalCandidate> failed_final;
    std::shared_ptr<const ReceivedFile> received;
    Impl(Profile p,const std::optional<Crypto>& c,std::uint64_t q,SourceEncoding encoding,
         const std::optional<AmateurKey>& verifier,bool shellcode_mode,std::optional<unsigned> workers)
        :profile(p),crypto(c),signing_key(verifier),quota(std::min<std::uint64_t>(q,256ULL*1024*1024)),
        bootstrap_cipher(p,c,!c&&verifier.has_value()),logical_width(detail::line_input_bits(p)),
        logical_cycle(cycle_intervals(p)*logical_width),
        public_attachments(shellcode_mode&&public_audio_transfer_profile(p.channel)),
        permit_public_timing(shellcode_mode&&!c&&!verifier),
        decode_threads(workers),source_encoding(encoding) {
        validate_codec_profile(p);
        if(decode_threads&&!*decode_threads)throw Error("Fast decode thread limit must be positive");
        if(crypto&&!has_confidential_key(crypto))
            throw Error("Fast accepts only its public-zero mode or a non-AMATEUR keyfile");
        (void)capacity_rotations(p);
        if(crypto&&signing_key&&!signing_key->can_sign())
            throw Error("Fast private reception requires the private source MAC key");
        if(!crypto&&!signing_key&&!public_attachments&&encoding==SourceEncoding::xz) {
            const auto width=source_bytes_per_group(p,false);
            const auto areas=1+xz_size_bound(text_byte_limit)/(width-1);
            quota=std::min<std::uint64_t>(quota,areas*width);
        }
        soft.reserve(logical_cycle);
        burst_rows.reserve(p.burst_data_cycles+p.burst_parity_cycles);
        stats.encrypted=has_confidential_key(crypto);
    }
    bool amateur_signed() const noexcept {return !crypto&&signing_key.has_value();}
    ~Impl() {clear_soft();clear_burst_rows();}
    void clear_soft() {
        if(crypto&&stats.coding_cycles<=1)OPENSSL_cleanse(soft.data(),soft.size()*sizeof(float));
        soft.clear();
    }
    void fail(const std::string& why) {
        cipher.reset();stats.failed=true;stats.decoding_stopped=true;stats.status=why;
    }
    void clear_burst_rows() {
        for(auto& row:burst_rows)if(row)OPENSSL_cleanse(row->data(),row->size());
        burst_rows.clear();
    }
    const OuterCipher& capacity_mask(std::uint64_t index) const {
        const auto first_group=profile.burst_data_cycles+profile.burst_parity_cycles;
        if(index<(first_group?first_group:1))return bootstrap_cipher;
        if(!transfer_cipher)throw Error("Fast outer cipher bootstrap is missing");
        return *transfer_cipher;
    }
    std::optional<ValidatedCapacityCycle> cycle(bool want_feedback,std::optional<Bytes>* repaired=nullptr) {
        // A rejected interior cycle must keep its hole. Only the most recent
        // complete coding cycle can turn out to be the physically final area.
        failed_final.reset();
        if(stats.coding_cycles==std::numeric_limits<std::uint64_t>::max())throw Error("Fast cycle counter exhausted");
        const auto source_cycle=stats.coding_cycles++;
        const bool bootstrap=!bootstrap_received;
        const bool combined=combined_source_bootstrap(profile,crypto.has_value());
        const bool separate_bootstrap=bootstrap&&!combined;
        const auto receiving=crypto?"Receiving private Fast areas; whole-source authentication pending":signing_key?
            "Receiving Fast areas; whole-source signature pending":"Receiving Fast AMATEUR zeros areas";
        constexpr unsigned groups=1;
        const auto width=source_bytes_per_group(profile,has_confidential_key(crypto));
        const auto first_ordinal=ordinal;
        if(!separate_bootstrap) {
            if(groups>std::numeric_limits<std::uint64_t>::max()-ordinal)throw Error("Fast group counter exhausted");
            const auto bytes=static_cast<std::uint64_t>(groups)*width;
            // Charge every local fixed position, including rejected cycles, so
            // an indefinitely corrupt stream cannot evade the receive quota.
            if(bytes>quota-stats.spool_bytes)throw Error("Fast receive memory quota exceeded");
            const auto required=plain.size()+static_cast<std::size_t>(bytes);
            if(required>plain.capacity())
                plain.reserve(static_cast<std::size_t>(std::min<std::uint64_t>(quota,
                    std::max<std::uint64_t>(required,plain.capacity()*2))));
            plain.resize(required,0);
            stats.spool_bytes=plain.size();
            valid_areas.resize(valid_areas.size()+groups,0);
            ordinal+=groups;++cycles;
        }
        bool rejected=false;
        const auto reject=[&](const std::string& why) {
            if(!rejected) {++stats.failed_cycles;rejected=true;}
            if(!stats.failed)stats.status=why;
            stats.failed=true;
        };
        SecretBytes storage;
        auto& systematic=storage.bytes;
        const auto prefix_bytes=separate_bootstrap?bootstrap_prefix_bytes(profile,crypto.has_value()):0;
        // Short interleaved OFDM uses the same fixed-capacity format in
        // both room and long-delay waveforms. Reuse the known-fill retries
        // within the existing Short frame and interleave work limits.
        const bool short_known_fill=uses_short_acoustic_waveform(profile)&&profile.ofdm_interleaved&&
            profile.ldpc_frame_bits<=1944&&profile.interleave_depth<=2;
        const auto before_bootstrap=separate_bootstrap&&(profile.ofdm_long_delay||short_known_fill)&&
            systematic_bytes(profile)>prefix_bytes?std::optional{stats}:std::nullopt;
        const bool allow_final_retry=(short_known_fill||detail::uses_narrow_acoustic_tracking(profile))&&
            !crypto&&source_encoding==SourceEncoding::xz;
        // The first combined area contains the real salt. Only a later
        // area's reserved zero prefix is available as a decoding prior.
        const auto before_final=!bootstrap&&!stats.failed&&allow_final_retry?std::optional{stats}:std::nullopt;
        try {
            if(repaired) {
                if(!*repaired)throw CorruptCycle("Unrecoverable Fast burst coding cycle");
                systematic=std::move(**repaired);
            } else {
                try {
                    systematic=capacity_decode(profile,soft,stats,decode_threads);
                }catch(const CorruptCycle& first_error) {
                    if(!before_bootstrap)throw;
                    // Retry only a failed fixed FEC word. A decodable malformed
                    // bootstrap still reaches the unchanged canonical fill check.
                    auto retry=*before_bootstrap;
                    retry.ldpc_iterations=stats.ldpc_iterations;
                    try {
                        systematic=capacity_decode(profile,soft,retry,decode_threads,prefix_bytes);
                    }catch(const CorruptCycle&) {
                        stats.ldpc_iterations=retry.ldpc_iterations;
                        throw CorruptCycle(first_error.what());
                    }
                    stats=std::move(retry);
                }
            }
        }catch(const CorruptCycle& error) {
            if(before_final&&dynamic_cast<const CorruptOuterRs*>(&error))
                failed_final.emplace(FailedFinalCandidate{first_ordinal,*before_final,std::move(soft)});
            reject(error.what());
            if(bootstrap)fail(error.what());
            clear_soft();return std::nullopt;
        }
        if(separate_bootstrap) {
            const auto opening=std::span<const std::uint8_t>(systematic);
            const auto key_bytes=crypto?shredding_key_bytes:0;
            const auto key=opening.subspan(transfer_salt_bytes,key_bytes);
            const auto tag=opening.first(prefix_bytes).subspan(transfer_salt_bytes+key_bytes);
            salt.assign(opening.begin(),opening.begin()+transfer_salt_bytes);
            if(!same(tag,bootstrap_tag(profile,crypto,salt,source_encoding,amateur_signed(),key)) ||
               std::ranges::any_of(opening.subspan(prefix_bytes),[](auto b){return b!=0;})) {
                const auto why=crypto?"Fast bootstrap credential verification failed":"Fast public bootstrap checksum failed";
                reject(why);fail(why);clear_soft();return std::nullopt;
            }
            if(crypto)cipher=private_cipher(profile,*crypto,salt,key);
            else public_stream_key=amateur_stream_key(salt);
            bootstrap_received=true;
            stats.status=receiving;
        }else {
            if(bootstrap) {
                salt.assign(systematic.begin(),systematic.begin()+transfer_salt_bytes);
                public_stream_key=amateur_stream_key(salt);
            }
            for(unsigned group=0;group<groups;++group) {
                const auto k=systematic_bytes(profile);
                auto body=std::span(systematic).subspan(group*k,k);
                const auto area_ordinal=first_ordinal+group;
                try {
                    if(combined) {
                        if(!bootstrap&&std::ranges::any_of(body.first(transfer_salt_bytes),[](auto b){return b!=0;}))
                            throw CorruptCycle("Noncanonical Fast source header fill");
                        body=body.subspan(transfer_salt_bytes);
                    }
                    auto area=cipher?open(profile,*cipher,salt,area_ordinal,body):
                        public_open(profile,salt,area_ordinal,body,source_encoding,amateur_signed());
                    if(area.size()!=width)throw Error("Invalid fixed fast source width");
                    std::copy(area.begin(),area.end(),plain.begin()+static_cast<std::ptrdiff_t>(area_ordinal*width));
                    valid_areas[static_cast<std::size_t>(area_ordinal)]=1;
                    stats.verified_bytes+=area.size();
                    ++stats.checksum_groups;
                    OPENSSL_cleanse(area.data(),area.size());
                    if(bootstrap) {
                        bootstrap_received=true;
                        stats.status=receiving;
                    }
                }catch(const CorruptCycle& error) {
                    reject(error.what());
                    if(bootstrap)fail(error.what());
                }
            }
        }
        clear_soft();
        if(bootstrap_received&&!transfer_cipher)
            transfer_cipher.emplace(profile,crypto,amateur_signed(),salt);
        if(!want_feedback || rejected)return std::nullopt;
        try {
            return ValidatedCapacityCycle{source_cycle,
                crypto&&bootstrap?CapacityCycleValidation::bootstrap_credential_verified:CapacityCycleValidation::checksummed,
                encode_capacity_wire(profile,systematic,source_cycle,capacity_mask(source_cycle))};
        }catch(const std::bad_alloc&) {
            // Decoding and integrity checks have already succeeded. Optional
            // channel evidence can be dropped if its allocation fails.
            return std::nullopt;
        }
    }
    void accept_burst_group(bool full) {
        const auto parity=profile.burst_parity_cycles;
        const auto maximum=profile.burst_data_cycles;
        std::optional<unsigned> data_count=full?std::optional{maximum}:std::nullopt;
        unsigned last_data=0;
        for(unsigned slot=0;slot<burst_rows.size();++slot) {
            if(!burst_rows[slot])continue;
            const auto role=burst_roles[slot];
            if(!role) {
                last_data=slot+1;
                continue;
            }
            if(slot<role)throw Error("Fast burst repair role precedes source data");
            const auto implied=slot+1-role;
            if(implied>maximum||(data_count&&*data_count!=implied))
                throw Error("Inconsistent Fast burst repair role");
            data_count=implied;
        }
        // A shortened final group has the same local parity limit. Surviving
        // parity roles locate its end even if a trailing parity row was lost.
        // With no parity, only the already verified data prefix can count.
        const auto count=data_count.value_or(last_data);
        if(!count||last_data>count||count>maximum||burst_rows.size()>count+parity)
            throw Error("Incomplete or inconsistent Fast burst coding group");
        burst_rows.resize(count+parity);
        const auto sources=std::span(burst_rows).first(count);
        const auto missing=std::ranges::count_if(sources,[](const auto& row){return !row;});
        if(detail::repair_burst(burst_rows,count,systematic_bytes(profile)))
            stats.repaired_burst_cycles+=missing;
        for(auto& row:sources) {
            (void)cycle(false,&row);
            if(stats.decoding_stopped)break;
        }
        clear_burst_rows();
    }
    void accept_burst_cycle() {
        if(burst_wire_ordinal==std::numeric_limits<std::uint64_t>::max())throw Error("Fast cycle counter exhausted");
        const auto index=burst_wire_ordinal++;
        const auto slot=burst_rows.size();
        if(detail::uses_long_cable_burst(profile)) {
            // Charge timed positions before retaining a long group's rows.
            // At most the bounded local repair suffix and separate opening
            // can be additional to the remaining fixed source-area quota.
            const auto width=source_bytes_per_group(profile,crypto.has_value());
            const auto separate_bootstrap=!bootstrap_received&&!combined_source_bootstrap(profile,crypto.has_value());
            const auto row_limit=(quota-stats.spool_bytes)/width+profile.burst_parity_cycles+separate_bootstrap;
            if(slot>=row_limit)throw Error("Fast receive memory quota exceeded");
        }
        auto& row=burst_rows.emplace_back();
        if(std::ranges::all_of(soft,[](float llr){return llr==0.F;})) {
            // No LDPC work can recover an entirely absent word.
            stats.ldpc_frames+=profile.interleave_depth;
            stats.ldpc_failed_frames+=profile.interleave_depth;
        } else {
            const auto keep_row=[&](SecretBytes tagged,unsigned last_role) {
                const auto bits=std::span<const std::uint8_t>(tagged.bytes);
                const auto body=bits.first(systematic_bytes(profile));
                for(unsigned role=0;role<=last_role;++role) {
                    if(!same(bits.last(burst_row_digest_bytes),burst_row_digest(body,index,role)))continue;
                    burst_roles[slot]=role;
                    row.emplace(body.begin(),body.end());
                    break;
                }
            };
            const bool known_opening=index==0&&detail::uses_dense_cable_qam(profile)&&
                !combined_source_bootstrap(profile,crypto.has_value());
            const auto before=known_opening?std::optional{stats}:std::nullopt;
            try {
                keep_row(SecretBytes(capacity_decode(profile,soft,stats,decode_threads)),profile.burst_parity_cycles);
            }catch(const CorruptCycle&) {
                // The erasure code can recover a rejected row at its original position.
            }
            if(!row&&before) {
                // The first fixed source row has canonical padding after
                // the bootstrap prefix. Use it once after normal decoding
                // fails. Admit only its normal digest and source role.
                auto retry=*before;
                retry.ldpc_iterations=stats.ldpc_iterations;
                try {
                    keep_row(SecretBytes(capacity_decode(profile,soft,retry,decode_threads,
                        bootstrap_prefix_bytes(profile,crypto.has_value()))),0);
                }catch(const CorruptCycle&) {}
                if(row)stats=std::move(retry);
                else stats.ldpc_iterations=retry.ldpc_iterations;
            }
        }
        clear_soft();
        if(burst_rows.size()==profile.burst_data_cycles+profile.burst_parity_cycles)
            accept_burst_group(true);
    }
    void recover_final_area() {
        if(!failed_final||stats.decoding_stopped||stats.failed_cycles!=1||!soft.empty()||
           !bootstrap_received||!public_stream_key||!cycles||failed_final->ordinal!=cycles-1)return;
        if(valid_areas.size()!=cycles||valid_areas.back()!=0||
           std::ranges::any_of(std::span(valid_areas).first(valid_areas.size()-1),[](auto valid){return !valid;}))return;
        auto candidate=std::move(*failed_final);
        failed_final.reset();
        const auto width=source_bytes_per_group(profile,false);
        const std::size_t body_offset=source_bootstrap_framing(profile)?transfer_salt_bytes:0;
        const auto ranks=rank_xz_final_padding(profile,candidate.soft,width,body_offset,
            candidate.ordinal,amateur_signed());
        for(const auto& [gain,delimiter]:ranks) {
            std::vector<int> known_area(width+body_offset,-1);
            std::fill_n(known_area.begin(),body_offset,0);
            auto known_body=std::span(known_area).subspan(body_offset);
            known_body[0]=1;
            if(!candidate.ordinal&&delimiter>12) {
                // The selected XZ source format requires CRC32. Its fixed
                // stream header is known under the public stream mask.
                Bytes header{0xfd,0x37,0x7a,0x58,0x5a,0,0,1,0x69,0x22,0xde,0x36};
                xor_public_cipher(*public_stream_key,0,header);
                std::copy(header.begin(),header.end(),known_body.begin()+1);
            }
            known_body[delimiter]=0x80;
            std::fill(known_body.begin()+static_cast<std::ptrdiff_t>(delimiter+1),known_body.end(),0);
            auto retry=candidate.before_decode;
            retry.ldpc_iterations=stats.ldpc_iterations;
            try {
                const auto systematic=capacity_decode(profile,candidate.soft,retry,decode_threads,0,known_area);
                stats.ldpc_iterations=retry.ldpc_iterations;
                const auto bytes=std::span(systematic);
                if(std::ranges::any_of(bytes.first(body_offset),[](auto byte){return byte!=0;}))continue;
                auto area=public_open(profile,salt,candidate.ordinal,bytes.subspan(body_offset),
                    source_encoding,amateur_signed());
                const bool canonical=area[0]==1&&area[delimiter]==0x80&&
                    std::ranges::all_of(std::span(area).subspan(delimiter+1),[](auto byte){return byte==0;});
                if(canonical)std::copy(area.begin(),area.end(),plain.end()-static_cast<std::ptrdiff_t>(width));
                OPENSSL_cleanse(area.data(),area.size());
                if(!canonical)continue;
                valid_areas.back()=1;
                stats.ldpc_frames=retry.ldpc_frames;
                stats.ldpc_failed_frames=retry.ldpc_failed_frames;
                stats.ldpc_changed_bits=retry.ldpc_changed_bits;
                stats.corrected_bytes=retry.corrected_bytes;
                stats.verified_bytes+=width;
                ++stats.checksum_groups;
                --stats.failed_cycles;
                stats.failed=false;
                return;
            }catch(const CorruptCycle&) {
                stats.ldpc_iterations=retry.ldpc_iterations;
            }
        }
    }
    std::shared_ptr<ReceivedFile::Impl> interpret_capacity() {
        const auto width=source_bytes_per_group(profile,has_confidential_key(crypto));
        if(plain.size()!=cycles*width)throw Error("Invalid capacity source geometry");
        std::size_t final_end=plain.size();
        for(std::size_t cycle=0;cycle<cycles;++cycle) {
            const auto begin=cycle*width;const bool last=cycle+1==cycles;
            if(plain[begin]!=(last?1:0))throw Error("Missing or noncanonical capacity final flag");
            auto end=begin+width;
            if(last) {
                while(end>begin+1 && plain[end-1]==0)--end;
                if(end==begin+1 || plain[end-1]!=0x80)throw Error("Invalid capacity final padding");
                --end;
                final_end=end;
            }
        }
        // Validate every area before changing any opaque retained bytes.
        auto output=std::make_shared<ReceivedFile::Impl>();std::size_t used=0;
        for(std::size_t cycle=0;cycle<cycles;++cycle) {
            const auto begin=cycle*width;
            const auto end=cycle+1==cycles?final_end:begin+width;
            for(std::size_t read=begin+1;read<end;++read)plain[used++]=plain[read];
        }
        plain.resize(used);output->data=std::move(plain);
        if(public_stream_key) {
            constexpr std::size_t chunk=16384;
            for(std::size_t offset=0;offset<used;offset+=chunk) {
                xor_public_cipher(*public_stream_key,offset,std::span(output->data).subspan(offset,std::min(chunk,used-offset)));
                execution::checkpoint();
            }
        }
        return output;
    }
    std::shared_ptr<ReceivedFile::Impl> interpret() {
        if(!bootstrap_received || !cycles || !soft.empty())throw Error("Fast stream ended within fixed coding geometry");
        return interpret_capacity();
    }
};
StreamDecoder::StreamDecoder(Profile p,const std::optional<Crypto>& c,std::uint64_t quota,SourceEncoding encoding,
                             const std::optional<AmateurKey>& verifier,bool shellcode_mode,
                             std::optional<unsigned> decode_threads)
    :impl_(std::make_unique<Impl>(p,c,quota,encoding,verifier,shellcode_mode,decode_threads)){}
StreamDecoder::~StreamDecoder()=default;
StreamDecoder::StreamDecoder(StreamDecoder&&) noexcept=default;
StreamDecoder& StreamDecoder::operator=(StreamDecoder&&) noexcept=default;
void StreamDecoder::push_interval(std::span<const float> soft_bits) {
    (void)ingest_interval(soft_bits,false);
}
std::optional<ValidatedCapacityCycle> StreamDecoder::push_interval_with_feedback(std::span<const float> soft_bits) {
    return ingest_interval(soft_bits,true);
}
std::optional<ValidatedCapacityCycle> StreamDecoder::push_interval(std::span<const float> soft_bits,bool request_feedback) {
    return ingest_interval(soft_bits,request_feedback);
}
std::optional<ValidatedCapacityCycle> StreamDecoder::ingest_interval(std::span<const float> soft_bits,bool want_feedback) {
    if(soft_bits.size()!=physical_interval_bits)throw Error("Fast interval must have exactly 2048 positions");
    if(impl_->stats.physical_end)throw Error("Fast reception already physically ended");
    if(impl_->stats.intervals==std::numeric_limits<std::uint64_t>::max()) {
        impl_->clear_soft();impl_->fail("Fast interval counter exhausted");
        throw Error("Fast interval counter exhausted");
    }
    ++impl_->stats.intervals;if(impl_->stats.decoding_stopped)return std::nullopt;
    try {
        if(std::any_of(soft_bits.begin(),soft_bits.end(),[](float x){return !std::isfinite(x);}))
            throw Error("Non-finite fast soft evidence");
        const auto offset=impl_->soft.size();
        if(!offset) {
            const auto cycle=impl_->profile.burst_parity_cycles?impl_->burst_wire_ordinal:impl_->stats.coding_cycles;
            const auto& key=impl_->capacity_mask(cycle);
            impl_->cycle_mask=key.mask((impl_->logical_cycle/impl_->logical_width)*physical_interval_bits/8,cycle);
        }
        const auto start=(offset/impl_->logical_width)*physical_interval_bits/8;
        std::array<float,physical_interval_bits> unmasked;
        for(std::size_t i=0;i<unmasked.size();++i) {
            const auto bit=(impl_->cycle_mask[start+i/8]>>(7-i%8))&1U;
            unmasked[i]=bit?-soft_bits[i]:soft_bits[i];
        }
        impl_->soft.resize(offset+impl_->logical_width);
        detail::decode_line_interval(impl_->profile,unmasked,std::span(impl_->soft).subspan(offset));
        if(impl_->soft.size()==impl_->logical_cycle) {
            if(impl_->profile.burst_parity_cycles) {
                impl_->accept_burst_cycle();
                return std::nullopt;
            }
            return impl_->cycle(want_feedback);
        }
    }catch(const std::exception& error) {impl_->clear_soft();impl_->fail(error.what());}
    return std::nullopt;
}
void StreamDecoder::finish(bool physical_end) {
    if(impl_->stats.physical_end)return;
    if(!physical_end) {
        if(!impl_->stats.failed)impl_->stats.status="Incomplete: no verified terminal or observed loss-of-lock timeout";
        return;
    }
    impl_->stats.physical_end=true;
    bool private_source_verified=false;
    try {
        if(impl_->profile.burst_parity_cycles&&!impl_->stats.decoding_stopped) {
            impl_->clear_soft();
            if(!impl_->burst_rows.empty())impl_->accept_burst_group(false);
        }
        impl_->cipher.reset();
        if(impl_->stats.failed) {
            impl_->recover_final_area();
            if(impl_->stats.failed)return;
        }
        auto output=impl_->interpret();
        // The wire source is complete. Local decompression and file admission
        // can still refuse its content without discarding this timing reference.
        impl_->public_timing_ready=impl_->permit_public_timing;
        std::optional<SourceDescription> signed_source;
        if(impl_->crypto) {
            constexpr auto trailer_size=private_source_mac_bytes;
            if(output->data.size()<trailer_size)throw Error("Fast source authenticator is truncated");
            const auto source_size=output->data.size()-trailer_size;
            const auto source=std::span<const std::uint8_t>(output->data).first(source_size);
            const auto authentication=std::span<const std::uint8_t>(output->data).last(trailer_size);
            if(!same(authentication,private_source_mac(impl_->profile,impl_->salt,impl_->source_encoding,
                source_size,digest_source(source),*impl_->crypto,impl_->signing_key)))
                throw Error("Fast private source authentication failed");
            private_source_verified=true;
            impl_->stats.authenticated_groups=impl_->stats.checksum_groups;
            impl_->stats.checksum_groups=0;
            output->data.resize(source_size);output->authenticated=true;
        } else if(impl_->amateur_signed()) {
            signed_source=verify_amateur_trailer(impl_->profile,impl_->salt,impl_->source_encoding,
                output->data,*impl_->signing_key);
            if(signed_source->bytes>impl_->quota)throw Error("Fast signed source exceeds local source quota");
            output->authenticated=true;
        }
        output->public_audio_profile=public_audio_transfer_profile(impl_->profile.channel);
        if(impl_->source_encoding==SourceEncoding::xz) {
            const bool attachments_allowed=output->authenticated||impl_->public_attachments;
            const auto decode_limit=attachments_allowed?attachment::source_limit(impl_->quota):std::min<std::uint64_t>(impl_->quota,text_byte_limit);
            output->data=decode_xz(output->data,decode_limit);
            auto description=attachment::inspect(output->data);
            if(!attachments_allowed&&description.prefix_bytes)
                throw Error(output->public_audio_profile?
                    "Fast refuses unauthenticated file transfers with Shellcode mode off at receive start":
                    "Fast refuses unauthenticated file transfers on this profile");
            const auto content_bytes=output->data.size()-description.prefix_bytes;
            if(content_bytes>impl_->quota)throw Error("Fast decoded content exceeds local source quota");
            output->filename=std::move(description.filename);output->prefix_bytes=description.prefix_bytes;
        }
        if(signed_source&&(signed_source->bytes!=output->data.size()-output->prefix_bytes||
                           signed_source->attachment!=(output->prefix_bytes!=0)))
            throw Error("Fast authenticated source description does not match the payload");
        if(!output->authenticated && !output->prefix_bytes && output->data.size()>text_byte_limit)
            throw Error("Fast unauthenticated text exceeds the local presentation limit");
        if(output->authenticated)output->authenticated_transfer_salt=impl_->salt;
        impl_->received=std::shared_ptr<const ReceivedFile>(new ReceivedFile(std::move(output)));
        impl_->stats.source_bytes=impl_->received->size();
        impl_->stats.complete=true;impl_->stats.authenticated=impl_->received->authenticated();
        impl_->stats.status=impl_->received->authenticated()?"Verified and physically complete":
            "AMATEUR zeros received and physically complete (no sender authentication)";
    }catch(const std::exception& error) {
        impl_->fail(impl_->crypto&&!private_source_verified?"Fast private source verification failed":error.what());
    }
}
DecodeSnapshot StreamDecoder::snapshot()const{return impl_->stats;}
std::shared_ptr<const ReceivedFile> StreamDecoder::result()const{return impl_->received;}
std::optional<std::int64_t> StreamDecoder::public_waveform_start_microseconds(
    std::uint64_t epoch,const std::array<std::uint8_t,16>& nonce)const {
    if(!impl_->public_timing_ready)return std::nullopt;
    return match_waveform_start_microseconds(impl_->salt,epoch,nonce);
}

namespace testing {
std::optional<Bytes> retained_source_area(const StreamDecoder& decoder,std::uint64_t ordinal) {
    const auto& impl=*decoder.impl_;
    if(!impl.stats.physical_end || impl.stats.complete || ordinal>=impl.valid_areas.size() ||
       !impl.valid_areas[static_cast<std::size_t>(ordinal)])return std::nullopt;
    const auto width=source_bytes_per_group(impl.profile,has_confidential_key(impl.crypto));
    const auto begin=static_cast<std::size_t>(ordinal)*width;
    if(begin>impl.plain.size() || width>impl.plain.size()-begin)return std::nullopt;
    return Bytes(impl.plain.begin()+static_cast<std::ptrdiff_t>(begin),
                 impl.plain.begin()+static_cast<std::ptrdiff_t>(begin+width));
}
std::size_t capacity_interleave_rotation(const Profile& p,std::size_t column) {
    const auto& rotations=capacity_rotations(p);
    if(column>=rotations.size())throw Error("Capacity interleave column outside fixed frame");
    return rotations[column];
}
Bytes capacity_whitening_mask(const Profile& p,std::size_t bits,std::uint64_t cycle,
                              const std::optional<Crypto>& key,std::span<const std::uint8_t> salt) {
    if(bits>cycle_intervals(p)*physical_interval_bits)throw Error("Invalid bounded capacity whitening geometry");
    Bytes mask(bits);
    const OuterCipher cipher(p,key,false,cycle?salt:std::span<const std::uint8_t>{});
    whitening_bits(cipher,bits,cycle,[&](std::size_t i,unsigned bit){mask[i]=static_cast<std::uint8_t>(bit);});
    return mask;
}
StreamEncoder deterministic_encoder(Profile p,const Crypto& crypto,SourceReader source,std::uint64_t seed) {
    return deterministic_encoder(p,std::optional<Crypto>{crypto},std::move(source),seed,SourceEncoding::raw);
}
StreamEncoder deterministic_encoder(Profile p,const std::optional<Crypto>& crypto,SourceReader source,std::uint64_t seed,SourceEncoding encoding) {
    // SplitMix64 is intentionally a test-only byte source, scoped to this
    // encoder. It neither seeds nor replaces OpenSSL's production RNG.
    auto random=[state=seed](std::size_t size) mutable {
        Bytes bytes(size);std::uint64_t word=0;
        for(std::size_t i=0;i<size;++i) {
            if(i%8==0) {
                auto z=(state+=0x9e3779b97f4a7c15ULL);
                z=(z^(z>>30))*0xbf58476d1ce4e5b9ULL;
                z=(z^(z>>27))*0x94d049bb133111ebULL;word=z^(z>>31);
            }
            bytes[i]=static_cast<std::uint8_t>(word>>(8*(i%8)));
        }
        return bytes;
    };
    return StreamEncoder(p,crypto,std::move(source),std::move(random),encoding);
}
Bytes seal_group(const Profile& p,const Crypto& crypto,std::span<const std::uint8_t> salt,
    std::span<const std::uint8_t> shredding_key,
    std::uint64_t ordinal,std::span<const std::uint8_t> iv,std::span<const std::uint8_t> plaintext) {
    validate_codec_profile(p);
    auto cipher=private_cipher(p,crypto,salt,shredding_key);
    return seal(p,*cipher,salt,ordinal,iv,plaintext);
}
Bytes open_group(const Profile& p,const Crypto& crypto,std::span<const std::uint8_t> salt,
    std::span<const std::uint8_t> shredding_key,
    std::uint64_t ordinal,std::span<const std::uint8_t> systematic) {
    validate_codec_profile(p);
    auto cipher=private_cipher(p,crypto,salt,shredding_key);
    return open(p,*cipher,salt,ordinal,systematic);
}
}
}
