#pragma once

#include "datapump/fast/profile.hpp"
#include <complex>
#include <cstdint>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::fast::detail::tape_mark {

struct Search {
    std::span<const float> pcm;
    std::size_t first_origin,last_origin;
    double frequency_bound_hz;
    std::stop_token stop;
};

struct Detection {
    std::uint64_t epoch;
    std::size_t origin;
    double score;
};

bool valid_epoch(std::uint64_t) noexcept;
std::uint64_t current_epoch();
std::uint64_t simulated_epoch();
std::vector<std::uint8_t> timestamp_bits(std::uint64_t epoch,std::size_t word_bytes);
std::optional<std::uint64_t> timestamp_from_soft(std::span<const float>,std::stop_token={});
std::vector<std::uint32_t> random_labels(std::size_t count,unsigned order);

std::size_t fsk_samples(const Profile&);
std::vector<std::complex<float>> encode_fsk(const Profile&,std::uint64_t);
std::optional<Detection> decode_fsk(const Profile&,const Search&);

std::size_t ofdm_samples(const Profile&);
std::vector<std::complex<float>> encode_ofdm(const Profile&,std::uint64_t);
std::optional<Detection> decode_ofdm(const Profile&,const Search&);

std::size_t single_carrier_samples(const Profile&);
std::vector<std::complex<float>> encode_single_carrier(const Profile&,std::uint64_t);
std::optional<Detection> decode_single_carrier(const Profile&,const Search&);

std::size_t sample_count(const Profile&);
std::vector<std::complex<float>> encode(const Profile&,std::uint64_t);

// Receive only a rolling region large enough for the fixed timestamp mark.
// The recovered UTC selects neither the region nor the waveform geometry.
class Scanner {
public:
    Scanner(Profile,double frequency_bound_hz,double delay_ms,std::stop_token,
        std::optional<std::uint64_t> expected_epoch={});
    std::size_t consume(std::span<const float>);
    const std::optional<Detection>& hit() const noexcept {return hit_;}
    std::span<const float> handoff() const noexcept;
    std::uint64_t handoff_origin() const noexcept;
    std::uint64_t addressed_opening() const noexcept;
    std::span<const float> ambient() const noexcept;
    void continue_after_mark();
    void release();
    std::size_t workspace_bytes() const noexcept;
private:
    Profile profile_;
    double frequency_bound_hz_;
    std::stop_token stop_;
    std::optional<std::uint64_t> expected_epoch_;
    std::size_t prefix_,region_,lookback_,retention_,padding_;
    std::vector<float> samples_;
    std::uint64_t front_=0;
    std::size_t first_origin_=0;
    std::optional<Detection> hit_;
};

}
