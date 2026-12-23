#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace datapump::legacy {
// Enhanced WWVB BPSK time frames, translated to an audio beat. Input is
// 8000 Hz mono PCM. Recreate on discontinuity or a change of beat frequency.
class WwvbPhaseDecoder {
public:
    using Callback=std::function<void(double,std::string_view,std::int64_t,std::uint64_t)>;
    // The alternate six-minute symbols have no date. They must stay
    // separate from callbacks carrying complete UTC observations.
    using Partial=std::function<void(double,std::string_view)>;
    explicit WwvbPhaseDecoder(Callback announce,double carrier_hz=1000,Partial partial={});
    ~WwvbPhaseDecoder();
    WwvbPhaseDecoder(const WwvbPhaseDecoder&)=delete;
    WwvbPhaseDecoder& operator=(const WwvbPhaseDecoder&)=delete;
    void push(std::span<const float> pcm);
    bool awaiting_confirmation() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
