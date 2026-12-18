#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// PCSK225 phase time code. Input is mono 8000 Hz beat audio. Recreate on
// capture gaps or a changed beat frequency. Two coherent CRC/parity-valid
// frames are required. UTC refers to the returned sample count, not EOF.
class PcskDecoder {
public:
    using Callback=std::function<void(double,std::string_view,std::int64_t,std::uint64_t)>;
    explicit PcskDecoder(Callback announce,double carrier_hz=1000);
    ~PcskDecoder();
    PcskDecoder(const PcskDecoder&)=delete;
    PcskDecoder& operator=(const PcskDecoder&)=delete;
    void push(std::span<const float> pcm);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
