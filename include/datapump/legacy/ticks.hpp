#pragma once

#include <functional>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <type_traits>

namespace datapump::legacy {
// A bounded observation of audio markers. No received text is retained.
struct TickObservation {
    enum class Kind : std::uint8_t {
        fast, fast_marker, forty, rwm, hla, lol, seconds_short, seconds_100ms
    };
    Kind kind=Kind::fast;
    std::uint16_t hz=0,marker_ms=0;
    std::int16_t dut_ms=0,fine_ms=0;
    std::uint8_t hour=0;
    // First detected edge in the decoder's 8 kHz capture segment. This is a
    // sample position, never remote text or a clock value.
    std::uint32_t sample_index=0; // 8 kHz position; saturates after 6.2 days.
    bool correction() const {
        return kind==Kind::rwm||kind==Kind::hla||kind==Kind::lol;
    }
};
static_assert(std::is_trivially_copyable_v<TickObservation>);
static_assert(sizeof(TickObservation)<=16);
// Presentation uses only local labels and bounded numeric fields.
std::string tick_description(const TickObservation&);
// Observes repeated audio ticks and, where a complete marker sequence permits,
// DUT1/dUT1 codes. Reports are candidate signal observations. A pulse pattern
// alone cannot establish a station identity, UTC date, or time of day.
class TickDecoder {
public:
    using Announce=std::function<void(double,TickObservation)>;
    explicit TickDecoder(Announce announce);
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
