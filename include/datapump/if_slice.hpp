#pragma once
#include <span>

namespace datapump::audio {
// A parallel USB channel on the primary 8 kHz sample clock. Its synthetic
// dial is the primary virtual receiver dial plus this signed RF displacement.
struct IfSlice {
    // Browser channels overlap at 3 kHz. A center probe has a narrower
    // detector, so it also needs the intermediate 1.5 kHz channels.
    static constexpr int browser_step=3000, probe_step=1500;
    static constexpr unsigned max_browser=6, max_adjacent=8;
    int offset_hz=0;
    std::span<const float> pcm;
};
}
