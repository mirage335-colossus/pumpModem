#pragma once
#include "datapump/legacy/modem.hpp"
#include <chrono>

namespace datapump::legacy::detail {
// International Morse symbols shared by the transmitter and practice keyer.
std::string_view morse_code(char letter);
// Straight-key edges bypass audio detection, but use the same duration
// hypotheses and delayed decisions as a received carrier. UI thread only.
class MorseKeyTiming {
    using Time=std::chrono::steady_clock::time_point;
public:
    explicit MorseKeyTiming(TextCallback output);
    ~MorseKeyTiming();
    void key(bool down,Time);
    void tick(Time);
    void finish_character();
    void reset();
    double wpm() const; // Zero until there is evidence for a speed.
    std::string marks() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
