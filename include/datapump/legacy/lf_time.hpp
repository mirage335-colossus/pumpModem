#pragma once
#include "datapump/legacy/radio_time.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace datapump::legacy {
namespace detail {
// Shared by amplitude DCF77 and the compatible ALS162 calendar fields.
// Exactly 59 binary bits. The result is the UTC start of the next minute.
std::optional<std::int64_t> decode_dcf_time(std::span<const int> bits);
}
// Receives the amplitude time codes of WWVB, DCF77, MSF and JJY on a
// translated audio carrier. Recreate the decoder when capture continuity or
// the selected beat frequency changes. Input is mono 8000 Hz PCM.
struct LfProgress {
    enum class State : std::uint8_t { searching, no_beat, steady, no_contrast, pulses };
    State state{};
    std::uint16_t beat_hz=0;
    std::uint16_t pulses=0;
    TimeSource source{};
    std::uint8_t frames=0;
};
class LfTimeDecoder {
public:
    // UTC milliseconds refer to the reported sample count from stream start.
    // Validation requires two complete consecutive coherent minute frames.
    using Callback=TimeCallback;
    // MIKES is an explicit station choice. Its DCF-format calendar is UTC,
    // independently of the DCF77 zone flags. Other LF formats are disabled.
    enum class Channel { discover, shared60, jjy40, dcf77, mikes };
    LfTimeDecoder(Callback announce,double carrier_hz,Channel channel);
    explicit LfTimeDecoder(Callback announce,double carrier_hz=1000,bool mikes=false);
    ~LfTimeDecoder();
    LfTimeDecoder(const LfTimeDecoder&)=delete;
    LfTimeDecoder& operator=(const LfTimeDecoder&)=delete;
    void push(std::span<const float> pcm);
    // Acquisition progress for display. Call on the same thread as push().
    LfProgress status() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
