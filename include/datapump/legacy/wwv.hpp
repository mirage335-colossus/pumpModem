#pragma once
#include "datapump/legacy/radio_time.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// WWV/WWVH modified IRIG-H on the 100 Hz AM-demodulated subcarrier,
// or on the 900/1100 Hz sidebands of a 1000 Hz SSB carrier beat.
// The UTC milliseconds and native 8000 Hz sample count identify the same
// received second boundary. The count starts at zero for a new decoder.
// No system time is read or changed. Recreate after lost capture samples.
class WwvDecoder {
public:
    using Announce=TimeCallback;
    // Pulse-code structure only. This does not establish station identity,
    // calendar format, or time scale. The sample is a position marker.
    using Activity=std::function<void(double,std::uint64_t)>;
    // Candidate IRIG-H time of year, without a year or a UTC assertion.
    // Two consecutive frames must agree. The sample marks the first frame
    // second, and day is one-based. HLA's historical use is documented as KST.
    using HlaTime=std::function<void(double,unsigned,unsigned,unsigned,std::uint64_t)>;
    // Lower-confidence phase evidence only. Period in seconds (1, 60 or
    // 3600), second within that period, and measured sample boundary.
    using Phase=std::function<void(unsigned,unsigned,std::uint64_t)>;
    explicit WwvDecoder(Announce,Activity = {},bool enable_usb = true,HlaTime = {},Phase = {});
    ~WwvDecoder();
    WwvDecoder(const WwvDecoder&)=delete;
    WwvDecoder& operator=(const WwvDecoder&)=delete;
    void push(std::span<const float>);
private:
    struct Impl;
    struct Usb;
    struct Matched;
    std::unique_ptr<Matched> matched_;
    std::unique_ptr<Impl> impl_;
    std::unique_ptr<Impl> usb_lower_,usb_upper_;
    std::unique_ptr<Usb> usb_;
};
}
