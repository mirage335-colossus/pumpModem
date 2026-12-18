#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// RBU and RTZ use the same DXXXW time code. PCM is mono at 8000 Hz.
// The callback's UTC milliseconds refer to its sample count since creation.
// Capture gaps and changes of beat frequency require a fresh decoder.
class RbuDecoder {
public:
    using Announce=std::function<void(double,std::string_view,std::int64_t,std::uint64_t)>;
    explicit RbuDecoder(Announce,double carrier_hz=1000);
    ~RbuDecoder();
    RbuDecoder(const RbuDecoder&)=delete;
    RbuDecoder& operator=(const RbuDecoder&)=delete;
    void push(std::span<const float>);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
