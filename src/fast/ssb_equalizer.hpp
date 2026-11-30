#pragma once

#include <cstddef>
#include <cstdint>

namespace datapump::fast::detail {

struct SsbPayloadPresence {
    double coherence = 0.;
    double amplitude = 0.;
    double projected_power = 0.;
    bool present = false;
};

} // namespace datapump::fast::detail
