#pragma once

#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// Observes repeated audio ticks and, where a complete marker sequence permits,
// DUT1/dUT1 codes. Reports are candidate signal observations. A pulse pattern
// alone cannot establish a station identity, UTC date, or time of day.
class TickDecoder {
public:
    explicit TickDecoder(std::function<void(double,std::string_view)> announce);
    ~TickDecoder();
    TickDecoder(const TickDecoder&)=delete;
    TickDecoder& operator=(const TickDecoder&)=delete;
    // 8000 Hz mono PCM. Construct a new decoder after a capture gap.
    void push(std::span<const float> pcm);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
