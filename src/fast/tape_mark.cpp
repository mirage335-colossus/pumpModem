#include "tape_mark.hpp"
#include "datapump/stream_codec.hpp"
#include "sync_keystream.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numeric>
#include <openssl/rand.h>
#include <openssl/sha.h>

namespace datapump::fast::detail::tape_mark {
namespace {
constexpr std::size_t timestamp_bytes=8;
constexpr std::size_t body_bytes=2*timestamp_bytes;
constexpr std::size_t maximum_word_bytes=128;
constexpr std::uint64_t last_epoch=253402300799ULL;

auto digest(std::span<const std::uint8_t> bytes) {
    std::array<std::uint8_t,SHA256_DIGEST_LENGTH> result{};
    SHA256(bytes.data(),bytes.size(),result.data());
    return result;
}

std::array<std::uint8_t,timestamp_bytes> epoch_bytes(std::uint64_t epoch) {
    std::array<std::uint8_t,timestamp_bytes> result{};
    for(auto out=result.rbegin();out!=result.rend();++out) {
        *out=static_cast<std::uint8_t>(epoch);
        epoch>>=8;
    }
    return result;
}

std::optional<std::uint64_t> read_timestamp(const Bytes& corrected) {
    const auto check=std::span(corrected).first(timestamp_bytes);
    const auto whitening=digest(check);
    std::array<std::uint8_t,timestamp_bytes> stamp{};
    std::uint64_t epoch=0;
    for(std::size_t i=0;i<stamp.size();++i) {
        stamp[i]=corrected[i+timestamp_bytes]^whitening[i];
        epoch=(epoch<<8)|stamp[i];
    }
    const auto calculated=digest(stamp);
    if(!valid_epoch(epoch)||!std::ranges::equal(check,std::span(calculated).first(timestamp_bytes)))return {};
    return epoch;
}

std::size_t region_samples(const Profile& p) {
    if(p.acoustic_ofdm)return std::max<std::size_t>(256,p.ofdm_fft_size/2);
    if(p.modulation==ModulationFamily::fsk)return p.sample_rate/8;
    return std::max<std::size_t>(p.sample_rate/25,single_carrier_samples(p)/8);
}
}

bool valid_epoch(std::uint64_t epoch) noexcept {return epoch>0&&epoch<=last_epoch;}

std::uint64_t current_epoch() {
    const auto now=reserve_waveform_epoch();
    if(!valid_epoch(now))throw Error("Fast tape timestamp is outside its supported UTC range");
    return now;
}

std::uint64_t simulated_epoch() {return 1+random_waveform_epoch()%last_epoch;}

std::vector<std::uint8_t> timestamp_bits(std::uint64_t epoch,std::size_t word_bytes) {
    if(!valid_epoch(epoch)||word_bytes<=body_bytes||word_bytes>maximum_word_bytes)
        throw Error("Invalid Fast tape timestamp code parameters");
    const auto stamp=epoch_bytes(epoch);
    const auto check=digest(stamp);
    Bytes body(check.begin(),check.begin()+timestamp_bytes);
    const auto whitening=digest(body);
    for(std::size_t i=0;i<stamp.size();++i)body.push_back(stamp[i]^whitening[i]);
    const auto word=fec::rs_encode(body,word_bytes-body_bytes);
    std::vector<std::uint8_t> bits;
    bits.reserve(word_bytes*8);
    for(auto byte:word)for(int shift=7;shift>=0;--shift)bits.push_back((byte>>shift)&1U);
    return bits;
}

std::optional<std::uint64_t> timestamp_from_soft(std::span<const float> soft,std::stop_token stop) {
    const auto bytes=soft.size()/8;
    if(soft.size()%8||bytes<=body_bytes||bytes>maximum_word_bytes||stop.stop_requested())return {};
    Bytes hard(bytes);
    std::array<float,maximum_word_bytes> confidence{};
    std::array<std::size_t,maximum_word_bytes> indexes{};
    std::iota(indexes.begin(),indexes.begin()+bytes,0);
    for(std::size_t byte=0;byte<bytes;++byte) {
        auto least=std::numeric_limits<float>::infinity();
        for(const auto bit:soft.subspan(byte*8,8)) {
            if(!std::isfinite(bit))return {};
            hard[byte]=static_cast<std::uint8_t>((hard[byte]<<1)|(bit>0.F));
            least=std::min(least,std::abs(bit));
        }
        confidence[byte]=least;
    }
    const auto order=std::span(indexes).first(bytes);
    std::ranges::sort(order,[&](auto a,auto b){return confidence[a]<confidence[b];});
    const auto parity=bytes-body_bytes;
    for(const auto erased:{std::size_t{0},parity/2,parity*3/4,parity}) {
        if(stop.stop_requested())return {};
        auto corrected=hard;
        try {(void)fec::rs_correct(corrected,parity,order.first(erased));}
        catch(const Error&) {continue;}
        if(const auto epoch=read_timestamp(corrected))return epoch;
    }
    return {};
}

std::vector<std::uint32_t> random_labels(std::size_t count,unsigned order) {
    if(!std::has_single_bit(order)||count>static_cast<std::size_t>(std::numeric_limits<int>::max()/4))
        throw Error("Invalid Fast tape constellation size");
    std::vector<std::uint32_t> labels(count);
    if(!labels.empty()&&RAND_bytes(reinterpret_cast<unsigned char*>(labels.data()),static_cast<int>(count*4))!=1)
        throw Error("Could not generate Fast tape constellation points");
    for(auto& label:labels)label&=order-1U;
    return labels;
}

std::size_t sample_count(const Profile& p) {
    if(p.modulation==ModulationFamily::fsk)return fsk_samples(p);
    if(p.acoustic_ofdm)return ofdm_samples(p);
    return single_carrier_samples(p);
}

std::vector<std::complex<float>> encode(const Profile& p,std::uint64_t epoch) {
    if(p.modulation==ModulationFamily::fsk)return encode_fsk(p,epoch);
    if(p.acoustic_ofdm)return encode_ofdm(p,epoch);
    return encode_single_carrier(p,epoch);
}

Scanner::Scanner(Profile profile,double frequency_bound_hz,double delay_ms,std::stop_token stop,
                 std::optional<std::uint64_t> expected_epoch)
    :profile_(profile),frequency_bound_hz_(frequency_bound_hz),stop_(stop),expected_epoch_(expected_epoch),prefix_(sample_count(profile)),
     region_(region_samples(profile)),
     lookback_(static_cast<std::size_t>(std::ceil(profile.sample_rate*(.012+delay_ms/1000.)))+
         (profile.acoustic_ofdm?profile.ofdm_fft_size:static_cast<std::size_t>(std::ceil(profile.sample_rate/profile.symbol_rate)))),
     retention_(std::max<std::size_t>(lookback_,profile.sample_rate/3)),padding_(profile.sample_rate/50) {
    if(!prefix_||prefix_>120ULL*profile.sample_rate)throw Error("Fast tape mark exceeds its fixed receive window");
    samples_.reserve(2*(prefix_+region_+padding_)+retention_);
}

std::size_t Scanner::consume(std::span<const float> input) {
    std::size_t used=0;
    while(!input.empty()&&!hit_&&!stop_.stop_requested()) {
        const auto target=first_origin_+region_-1+prefix_+padding_;
        const auto count=std::min(input.size(),target-samples_.size());
        if(!std::ranges::all_of(input.first(count),[](float sample){return std::isfinite(sample);}))
            throw Error("Fast tape mark receiver encountered nonfinite PCM");
        samples_.insert(samples_.end(),input.begin(),input.begin()+count);
        used+=count;
        input=input.subspan(count);
        if(samples_.size()!=target)break;
        const Search search{samples_,first_origin_,first_origin_+region_-1,frequency_bound_hz_,stop_};
        if(profile_.modulation==ModulationFamily::fsk)hit_=decode_fsk(profile_,search);
        else if(profile_.acoustic_ofdm)hit_=decode_ofdm(profile_,search);
        else hit_=decode_single_carrier(profile_,search);
        if(hit_&&expected_epoch_&&hit_->epoch!=*expected_epoch_)hit_.reset();
        if(hit_)break;
        first_origin_+=region_;
        if(first_origin_>prefix_+retention_) {
            const auto discard=first_origin_-retention_;
            samples_.erase(samples_.begin(),samples_.begin()+discard);
            first_origin_-=discard;
            front_+=discard;
        }
    }
    return used;
}

std::span<const float> Scanner::handoff() const noexcept {
    if(!hit_)return {};
    return std::span(samples_).subspan(handoff_origin()-front_);
}

std::uint64_t Scanner::handoff_origin() const noexcept {
    if(!hit_)return front_;
    const auto end=hit_->origin+prefix_;
    return front_+end-std::min(end,lookback_);
}

std::uint64_t Scanner::addressed_opening() const noexcept {
    return hit_?front_+hit_->origin+prefix_:front_;
}

std::span<const float> Scanner::ambient() const noexcept {
    if(!hit_)return {};
    const auto guard=profile_.sample_rate/20;
    const auto end=hit_->origin-std::min<std::size_t>(hit_->origin,guard);
    const auto count=std::min<std::size_t>(end,profile_.sample_rate/5);
    return std::span(samples_).subspan(end-count,count);
}

void Scanner::continue_after_mark() {
    const auto next=handoff_origin();
    samples_.erase(samples_.begin(),samples_.begin()+static_cast<std::ptrdiff_t>(next-front_));
    front_=next;
    first_origin_=0;
    hit_.reset();
}

void Scanner::release() {std::vector<float>{}.swap(samples_);}

std::size_t Scanner::workspace_bytes() const noexcept {return samples_.capacity()*sizeof(float);}

}
