#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// WWV/WWVH modified IRIG-H on the 100 Hz AM-demodulated subcarrier.
// The UTC milliseconds and native 8000 Hz sample count identify the same
// received second boundary. The count starts at zero for a new decoder.
// No system time is read or changed. Recreate after lost capture samples.
class WwvDecoder {
public:
    using Announce=std::function<void(double,std::string_view,std::int64_t,std::uint64_t)>;
    explicit WwvDecoder(Announce);
    ~WwvDecoder();
    WwvDecoder(const WwvDecoder&)=delete;
    WwvDecoder& operator=(const WwvDecoder&)=delete;
    void push(std::span<const float>);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
