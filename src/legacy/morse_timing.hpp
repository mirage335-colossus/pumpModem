#pragma once
#include "datapump/legacy/modem.hpp"
#include <chrono>

namespace datapump::legacy::detail {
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
