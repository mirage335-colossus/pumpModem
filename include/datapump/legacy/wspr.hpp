#pragma once
#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// Strong-signal WSPR receiver. Share the existing LowFER FFT peaks, in Hz,
// with 4096/1024 and 65536/8192 sample window/hop pairs at 8000 Hz. Every
// hop is significant, including an empty peak set. Reset on discontinuity.
class WsprDecoder {
public:
    using Callback=std::function<void(double,std::string_view)>;
    explicit WsprDecoder(Callback announce);
    ~WsprDecoder();
    WsprDecoder(const WsprDecoder&)=delete;
    WsprDecoder& operator=(const WsprDecoder&)=delete;
    void spectrum(std::size_t fft_size,std::span<const double> strongest_first_hz);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
