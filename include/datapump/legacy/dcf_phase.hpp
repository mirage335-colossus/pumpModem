#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// DCF77 pseudo-random phase modulation, translated to a nominal 1000 Hz
// audio beat. Feed contiguous mono 8000 Hz PCM; recreate after discontinuities.
// UTC milliseconds correspond to the reported sample (the next minute edge).
class DcfPhaseDecoder {
public:
    using Callback=std::function<void(double,std::string_view,std::int64_t,std::uint64_t)>;
    explicit DcfPhaseDecoder(Callback callback);
    ~DcfPhaseDecoder();
    DcfPhaseDecoder(const DcfPhaseDecoder&)=delete;
    DcfPhaseDecoder& operator=(const DcfPhaseDecoder&)=delete;
    void push(std::span<const float> pcm);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
