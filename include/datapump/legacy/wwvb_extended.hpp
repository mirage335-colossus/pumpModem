#pragma once
#include <complex>
#include <functional>
#include <memory>
#include <string_view>

namespace datapump::legacy {
// Accepts carrier-corrected complex phasors in consecutive 10 ms blocks.
// Reports a candidate time of day and DST indication only. No date is carried
// by the six-minute WWVB symbols.
class WwvbExtendedDecoder {
public:
    using Callback=std::function<void(double,std::string_view)>;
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
