#include "sync_keystream.hpp"
#include "datapump/stream_codec.hpp"
#include "datapump/types.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <span>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

namespace datapump::fast::detail {
namespace {
void put_be(std::span<std::uint8_t> output,std::uint64_t value) {
    for(auto i=output.rbegin();i!=output.rend();++i) {
        *i=static_cast<std::uint8_t>(value);
        value>>=8;
    }
}

std::uint64_t clock_epoch(double when) {
    if(!std::isfinite(when)||when<1.||when>=0x1p63)
        throw Error("Fast waveform time is outside the supported clock range");
    return static_cast<std::uint64_t>(when);
}

std::uint64_t next_live_epoch() {
    static std::atomic<std::uint64_t> last{};
    const auto now=clock_epoch(waveform_clock_seconds());
    auto previous=last.load(std::memory_order_relaxed);
    do {
        if(now<=previous)throw Error("Fast waveform clock has not advanced to a fresh transmit epoch");
    } while(!last.compare_exchange_weak(previous,now,std::memory_order_relaxed));
    return now;
}

}

struct WaveformContext::Key {
    std::array<std::uint8_t,32> bytes{};
    ~Key() {OPENSSL_cleanse(bytes.data(),bytes.size());}
};

WaveformContext::WaveformContext(const Profile& profile,const WaveformSettings& settings,std::uint64_t epoch)
    :epoch_(epoch),nonce_fixture_(settings.nonce) {
    static const auto public_roots=Crypto::amateur();
    constexpr std::string_view domain="DataPump/Fast/physical-label-AES/v1";
    const auto identity=profile_id(profile);
    Bytes input(domain.begin(),domain.end());
    input.insert(input.end(),identity.begin(),identity.end());
    input.resize(input.size()+8);
    put_be(std::span(input).last(8),epoch);
    auto seed=(settings.key?*settings.key:public_roots).mac(input);
    auto key=std::make_shared<Key>();
    std::ranges::copy(seed,key->bytes.begin());
    OPENSSL_cleanse(seed.data(),seed.size());
    key_=std::move(key);
}

WireNonce new_waveform_nonce() {
    WireNonce nonce{};
    if(RAND_bytes(nonce.data(),static_cast<int>(nonce.size()))!=1)
        throw Error("Fast waveform nonce generation failed");
    return nonce;
}

WireNonce WaveformContext::transmit_nonce() const {
    return nonce_fixture_?*nonce_fixture_:new_waveform_nonce();
}

WaveformContext WaveformContext::with_nonce(const WireNonce& nonce) const {
    constexpr std::string_view domain="DataPump/Fast/stream-nonce/v1";
    Bytes input(domain.begin(),domain.end());
    input.insert(input.end(),nonce.begin(),nonce.end());
    auto seed=Crypto(key_->bytes).mac(input);
    auto key=std::make_shared<Key>();
    std::ranges::copy(seed,key->bytes.begin());
    OPENSSL_cleanse(seed.data(),seed.size());
    auto result=*this;
    result.key_=std::move(key);
    result.nonce_fixture_.reset();
    return result;
}

namespace {
constexpr auto nonce_credential_bytes=4U;
constexpr auto nonce_body_bytes=WireNonce{}.size()+nonce_credential_bytes;
constexpr auto maximum_nonce_wire_bytes=extended_waveform_nonce_bits/8;

std::array<std::uint8_t,nonce_credential_bytes> nonce_credential(const WireNonce& nonce) {
    std::array<std::uint8_t,32> digest{};
    unsigned written=0;
    if(EVP_Digest(nonce.data(),nonce.size(),digest.data(),&written,EVP_sha256(),nullptr)!=1||written!=digest.size())
        throw Error("Fast waveform nonce checksum failed");
    std::array<std::uint8_t,nonce_credential_bytes> result{};
    std::copy_n(digest.begin(),result.size(),result.begin());
    return result;
}
}

std::array<std::uint8_t,waveform_nonce_bits> encode_waveform_nonce(const WireNonce& nonce) {
    std::array<std::uint8_t,waveform_nonce_bits> result{};
    encode_waveform_nonce(nonce,result);
    return result;
}

void encode_waveform_nonce(const WireNonce& nonce,std::span<std::uint8_t> result) {
    if(result.size()!=waveform_nonce_bits&&result.size()!=extended_waveform_nonce_bits)
        throw Error("Fast waveform nonce requires its fixed coded width");
    const auto credential=nonce_credential(nonce);
    Bytes body(nonce.begin(),nonce.end());
    body.insert(body.end(),credential.begin(),credential.end());
    const auto codeword=fec::rs_encode(body,result.size()/8-nonce_body_bytes);
    for(std::size_t i=0;i<result.size();++i)result[i]=(codeword[i/8]>>(7-i%8))&1U;
}

namespace {
std::optional<WireNonce> decode_nonce(std::span<const float> evidence,bool extended_gmd,std::stop_token stop) {
    if(evidence.size()!=waveform_nonce_bits&&evidence.size()!=extended_waveform_nonce_bits)return {};
    const auto nonce_wire_bytes=evidence.size()/8;
    const auto nonce_parity=nonce_wire_bytes-nonce_body_bytes;
    Bytes received(nonce_wire_bytes);
    std::array<float,maximum_nonce_wire_bytes> storage;
    auto confidence=std::span(storage).first(nonce_wire_bytes);
    std::ranges::fill(confidence,std::numeric_limits<float>::infinity());
    for(std::size_t i=0;i<evidence.size();++i) {
        if(!std::isfinite(evidence[i]))return {};
        confidence[i/8]=std::min(confidence[i/8],std::abs(evidence[i]));
        if(evidence[i]>0.F)received[i/8]|=static_cast<std::uint8_t>(1U<<(7-i%8));
    }
    std::array<std::size_t,maximum_nonce_wire_bytes> sorted{};
    auto least_confident=std::span(sorted).first(nonce_wire_bytes);
    for(std::size_t i=0;i<least_confident.size();++i)least_confident[i]=i;
    std::ranges::stable_sort(least_confident,[&](auto a,auto b){return confidence[a]<confidence[b];});
    const auto erasures=static_cast<std::size_t>(std::ranges::count(confidence,0.F));
    if(erasures>nonce_parity)return {};
    // Bounded generalized-minimum-distance trials on each fixed short code
    // word. Each candidate must pass its independent nonce checksum.
    const auto long_word=evidence.size()==extended_waveform_nonce_bits;
    const std::size_t maximum_extra=extended_gmd?nonce_parity:long_word?48:24;
    const std::size_t step=extended_gmd?2:long_word?4:8;
    const auto first_extra=extended_gmd&&(nonce_parity-erasures)%2!=0?1:step;
    const auto trial=[&](std::size_t erasure_count) -> std::optional<WireNonce> {
        auto candidate=received;
        try {(void)fec::rs_correct(candidate,nonce_parity,least_confident.first(erasure_count));}
        catch(const Error&) {return {};}
        WireNonce nonce{};
        std::copy_n(candidate.begin(),nonce.size(),nonce.begin());
        const auto credential=nonce_credential(nonce);
        if(std::equal(credential.begin(),credential.end(),candidate.begin()+nonce.size()))return nonce;
        return {};
    };
    const auto search=[&]() -> std::optional<WireNonce> {
        // Align the total erasure count, including zero-evidence bytes, to
        // the parity budget so a full erasure-budget attempt is reachable.
        for(auto extra=first_extra;extra<=maximum_extra&&erasures+extra<=nonce_parity;extra+=step) {
            if(stop.stop_requested())return {};
            if(const auto nonce=trial(erasures+extra))return nonce;
        }
        return {};
    };
    if(stop.stop_requested())return {};
    if(const auto nonce=trial(erasures))return nonce;
    if(const auto nonce=search())return nonce;
    if(!extended_gmd||stop.stop_requested())return {};

    // Sum the per-bit log losses using a soft-metric scale of four. Exact
    // erasures take precedence over the ranking of observed bytes.
    std::array<double,maximum_nonce_wire_bytes> log_loss{};
    for(std::size_t i=0;i<evidence.size();++i)
        log_loss[i/8]+=std::log1p(std::exp(-std::abs(evidence[i])/4.F));
    std::ranges::stable_sort(least_confident,[&](auto a,auto b){
        if(confidence[a]==0.F||confidence[b]==0.F)return confidence[a]<confidence[b];
        return log_loss[a]>log_loss[b];
    });
    return search();
}
}

std::optional<WireNonce> decode_waveform_nonce(std::span<const float> evidence) {
    return decode_nonce(evidence,false,{});
}

std::optional<WireNonce> decode_waveform_nonce_gmd(std::span<const float> evidence,std::stop_token stop) {
    return decode_nonce(evidence,true,stop);
}

unsigned WaveformContext::label(WaveformDomain domain,std::uint64_t ordinal,std::uint64_t index,unsigned width) const {
    constexpr std::size_t page_labels=512;
    constexpr auto maximum_ordinal=(std::uint64_t{1}<<56)-1;
    if(!width||width>22||ordinal>maximum_ordinal||index>std::numeric_limits<std::uint64_t>::max()/4)
        throw Error("Fast physical label address exceeds its fixed AES partition");
    const auto partition=static_cast<std::uint8_t>(domain);
    const auto page_index=index/page_labels;
    // This cache owns no keys. Each page occupies distinct CTR blocks within
    // its purpose/ordinal high half and can be regenerated by the receiver.
    struct Page {
        std::weak_ptr<const Key> owner;
        std::uint64_t ordinal=0,index=0;
        std::uint8_t domain=0;
        std::array<std::uint8_t,4*page_labels> bytes{};
        ~Page(){OPENSSL_cleanse(bytes.data(),bytes.size());}
    };
    thread_local std::array<Page,16> pages;
    const auto slot=(std::hash<const Key*>{}(key_.get())/16+7*partition+3*ordinal+page_index)%pages.size();
    auto& page=pages[slot];
    if(page.owner.lock()!=key_||page.domain!=partition||page.ordinal!=ordinal||page.index!=page_index) {
        std::array<std::uint8_t,16> counter{};
        counter[0]=partition;
        put_be(std::span(counter).subspan(1,7),ordinal);
        put_be(std::span(counter).last(8),page_index*(page.bytes.size()/16));
        std::ranges::fill(page.bytes,0);
        const std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)>
            aes(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
        int written=0;
        if(!aes||EVP_EncryptInit_ex(aes.get(),EVP_aes_256_ctr(),nullptr,key_->bytes.data(),counter.data())!=1||
           EVP_EncryptUpdate(aes.get(),page.bytes.data(),&written,page.bytes.data(),static_cast<int>(page.bytes.size()))!=1||
           written!=static_cast<int>(page.bytes.size()))throw Error("Fast physical label AES failed");
        page.owner=key_;page.domain=partition;page.ordinal=ordinal;page.index=page_index;
    }
    const auto base=static_cast<std::size_t>(index%page_labels)*4;
    unsigned word=0;
    for(unsigned i=0;i<4;++i)word=(word<<8U)|page.bytes[base+i];
    return word&((1U<<width)-1U);
}

std::uint64_t random_waveform_epoch() {
    std::array<std::uint8_t,8> random{};
    if(RAND_bytes(random.data(),static_cast<int>(random.size()))!=1)
        throw Error("Fast waveform epoch generation failed");
    std::uint64_t result=0;
    for(auto byte:random)result=(result<<8U)|byte;
    return result|(std::uint64_t{1}<<63);
}

double waveform_clock_seconds() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::uint64_t reserve_waveform_epoch() {return next_live_epoch();}

WaveformContext transmit_waveform(const Profile& profile,const WaveformSettings& settings) {
    if(settings.nonce&&!settings.epoch)throw Error("A fixed Fast waveform nonce requires an explicit local epoch");
    return {profile,settings,settings.epoch?*settings.epoch:next_live_epoch()};
}

std::vector<WaveformContext> receive_waveforms(const Profile& profile,const WaveformSettings& settings,
                                              double seconds_since_candidate_start) {
    if(settings.epoch)return {WaveformContext(profile,settings,*settings.epoch)};
    constexpr std::uint64_t radius=1;
    const auto captured=settings.capture_clock?settings.capture_clock->load(std::memory_order_relaxed):0.;
    const auto now=clock_epoch((captured>0.?captured:waveform_clock_seconds())-seconds_since_candidate_start);
    std::vector<WaveformContext> result;
    result.reserve(1+2*radius);
    result.emplace_back(profile,settings,now);
    for(std::uint64_t d=1;d<=radius;++d) {
        if(now>=d)result.emplace_back(profile,settings,now-d);
        result.emplace_back(profile,settings,now+d);
    }
    return result;
}

}
