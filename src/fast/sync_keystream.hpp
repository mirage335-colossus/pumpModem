#pragma once

#include "datapump/fast/modem.hpp"
#include <array>
#include <cstdint>
#include <stop_token>

namespace datapump::fast::detail {

enum class WaveformDomain : std::uint8_t {opening=1,timing,frame,terminal,data,fill,nonce};
using WireNonce=std::array<std::uint8_t,16>;
inline constexpr std::size_t waveform_nonce_bits=480;
inline constexpr std::size_t extended_waveform_nonce_bits=640;

WireNonce new_waveform_nonce();
std::array<std::uint8_t,waveform_nonce_bits> encode_waveform_nonce(const WireNonce&);
void encode_waveform_nonce(const WireNonce&,std::span<std::uint8_t> output);
std::optional<WireNonce> decode_waveform_nonce(std::span<const float>);
std::optional<WireNonce> decode_waveform_nonce_gmd(std::span<const float>,std::stop_token);

// Every backend supplies its fixed physical block and label ordinals. A read
// is repeatable for receiver scoring and can never advance another address.
class WaveformContext {
public:
    WaveformContext(const Profile&,const WaveformSettings&,std::uint64_t epoch);
    std::uint64_t epoch() const noexcept {return epoch_;}
    unsigned label(WaveformDomain,std::uint64_t ordinal,std::uint64_t index,unsigned width) const;
    WireNonce transmit_nonce() const;
    WaveformContext with_nonce(const WireNonce&) const;
private:
    struct Key;
    std::shared_ptr<const Key> key_;
    std::uint64_t epoch_;
    std::optional<WireNonce> nonce_fixture_;
};

std::uint64_t random_waveform_epoch();
std::uint64_t reserve_waveform_epoch();
double waveform_clock_seconds();
WaveformContext transmit_waveform(const Profile&,const WaveformSettings&);
std::vector<WaveformContext> receive_waveforms(const Profile&,const WaveformSettings&,
                                             double seconds_since_candidate_start=0.);

}
