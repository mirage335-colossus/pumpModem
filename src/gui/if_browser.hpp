#pragma once

#include "datapump/if_slice.hpp"
#include <vector>

namespace datapump::gui {

// Center the 8 kHz browser's useful audio in the measured FM FIL1
// shoulders (-8.7 / +6.8 kHz). Keep the logical dial, including its
// sideband sign, independent of the physical receive VFO.
inline double browser_if_dial(double dial,bool lsb=false) {
    return dial+(lsb?-1850.:1850.)+950.;
}

inline constexpr int browser_if_radius=2*audio::IfSlice::browser_step;
inline std::vector<int> browser_if_offsets(bool include_probes=false) {
    using Lane=audio::IfSlice;
    std::vector<int> offsets{0};
    for(int hz=-browser_if_radius;hz<=browser_if_radius;hz+=Lane::browser_step)
        if(hz)offsets.push_back(hz);
    if(include_probes)
        for(int hz=-browser_if_radius;hz<=browser_if_radius;hz+=Lane::probe_step)
            if(hz%Lane::browser_step)offsets.push_back(hz);
    return offsets;
}

} // namespace datapump::gui
