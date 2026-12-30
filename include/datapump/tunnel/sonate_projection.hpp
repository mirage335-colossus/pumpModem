#pragma once

#include <span>
#include <vector>

namespace datapump::tunnel::sonate {

// Wide USB audio captured at 48 ksample/s, projected around its measured
// carrier to 12 ksample/s post-FM-like audio for the scheduled byte detector.
// Projection keeps the first samples' public time origin. A caller must split
// at capture gaps and retain the matching UTC origin itself.
struct Projection {
    std::vector<float> pcm;
    double carrier_hz = 0;
    // Independent nominal projection when the strongest line is displaced.
    std::vector<float> nominal;
};

// Accept a single continuous, finite 48 ksample/s block of 0.64 to 1.75 s.
// This bounded size covers acquisition uncertainty around one 96-byte reply.
Projection project_usb(std::span<const float> input,bool include_nominal=false);

} // namespace datapump::tunnel::sonate
