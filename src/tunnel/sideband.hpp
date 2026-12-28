#pragma once
#include "datapump/tunnel/receiver.hpp"

namespace datapump::tunnel::detail {
// Complex upper FM sideband, translated to its modulation frequencies.
// A 6 kHz complex stream has five samples per native Bell 202 interval.
inline constexpr unsigned decimation=8;
inline constexpr double carrier_threshold=18.,pilot_shoulder_hz=1.5;
using IQ=std::complex<float>;
struct SidebandHit {
    std::size_t first;
    bool mark;
    float score;
    double carrier;
};
// One ephemeral workspace for the receivers listening to the same input
// block. Every decoder keeps its own alignment and ciphertext evidence.
struct SidebandHistory {
    std::vector<float> pcm;
    std::vector<IQ> signal,spectrum,differential;
    std::vector<double> power;
};
std::optional<Stripe> detect_history(std::span<const float>,unsigned,const Search&,
                                     SidebandHistory&,std::stop_token={});
std::vector<SidebandHit> acquire_sideband(std::span<const float>,unsigned divider,const Search&,
                          const std::array<std::vector<IQ>,2>& pilots,SidebandHistory&,std::stop_token,
                          bool include_incomplete=false);
}
