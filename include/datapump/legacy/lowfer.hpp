#pragma once
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// LowFER signal observations from mono 8000 Hz audio. The caller owns
// continuity and recreates this decoder after missing or discontinuous PCM.
// Announcements are complete, bounded waterfall labels, with audio frequency
// in Hz. They do not identify an RF band, a station or an authenticated sender.
class LowferDecoder {
public:
    using Callback=std::function<void(double,std::string_view)>;
    explicit LowferDecoder(Callback announce);
    ~LowferDecoder();
    LowferDecoder(const LowferDecoder&)=delete;
    LowferDecoder& operator=(const LowferDecoder&)=delete;
    void push(std::span<const float> pcm);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
