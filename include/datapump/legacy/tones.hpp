#pragma once
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// Observes mono 8000 Hz demodulated audio. The callback runs synchronously
// during push, and its text is valid only for the duration of the call.
// Recreate the decoder when capture continuity is lost.
class ToneDecoder {
public:
    using Announce=std::function<void(double,std::string_view)>;
    explicit ToneDecoder(Announce announce);
    ~ToneDecoder();
    void push(std::span<const float> pcm);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
