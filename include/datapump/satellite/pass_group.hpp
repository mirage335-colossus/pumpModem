#pragma once

#include "datapump/satellite/passes.hpp"

#include <algorithm>
#include <cstddef>

namespace datapump::satellite {

// Predictions are sorted by rise time. The last valid instant of a fit
// can be one representable timestamp before its parent's first instant.
// Count these pieces as one pass for selection. Never join them for RF
// or propagate a trajectory beyond its own validity window.
inline std::size_t pass_group_size(std::span<const Pass> passes) {
    if(passes.empty())return 0;
    double end=passes.front().end_utc;
    std::size_t n=1;
    while(n<passes.size()&&passes[n].start_utc<=end+1.e-6) {
        end=std::max(end,passes[n].end_utc);
        ++n;
    }
    return n;
}

} // namespace datapump::satellite
