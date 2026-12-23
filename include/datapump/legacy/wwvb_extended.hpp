#pragma once
#include <complex>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace datapump::legacy {
struct WwvbExtendedObservation {
    enum class Dst : std::uint8_t { off,on,starts_today,ends_today };
    std::uint8_t hour=0,minute=0;
    Dst dst=Dst::off;
};
// Presentation only. The candidate contains no broadcast-provided text.
std::string wwvb_extended_description(const WwvbExtendedObservation&);
// Accepts carrier-corrected complex phasors in consecutive 10 ms blocks.
// Reports a candidate time of day and DST indication only. No date is carried
// by the six-minute WWVB symbols.
class WwvbExtendedDecoder {
public:
    using Callback=std::function<void(double,WwvbExtendedObservation)>;
    explicit WwvbExtendedDecoder(Callback report);
    ~WwvbExtendedDecoder();
    WwvbExtendedDecoder(const WwvbExtendedDecoder&)=delete;
    WwvbExtendedDecoder& operator=(const WwvbExtendedDecoder&)=delete;
    void push(std::complex<double> corrected);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
