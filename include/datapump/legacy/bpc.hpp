#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// Decode the amplitude envelope of the BPC 68.5 kHz time signal after
// conversion to an audio tone. Recreate the decoder when capture has a gap.
class BpcDecoder {
public:
    using Announce=std::function<void(double,std::string_view,std::int64_t,std::uint64_t)>;
    explicit BpcDecoder(Announce announce,double carrier_hz=1000.);
    ~BpcDecoder();
    // 8000 Hz mono PCM. The timestamp refers to the frame's leading edge,
    // expressed as a sample count from the start of this continuous stream.
    void push(std::span<const float> pcm);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
