#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// ALS162 phase modulation received as an SSB/CW beat in 8000 Hz mono PCM.
// UTC milliseconds and the native sample count refer to the same received
// second boundary. The decoder reads no host clock. Recreate after a gap.
class AlsDecoder {
public:
    using Announce=std::function<void(double,std::string_view,std::int64_t,std::uint64_t)>;
    explicit AlsDecoder(Announce,double carrier_hz=1000);
    ~AlsDecoder();
    AlsDecoder(const AlsDecoder&)=delete;
    AlsDecoder& operator=(const AlsDecoder&)=delete;
    void push(std::span<const float>);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
