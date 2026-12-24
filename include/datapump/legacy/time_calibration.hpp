#pragma once

#include <cstdint>

namespace datapump::legacy::detail {

// Diagnostic measurements of the received audio beat. Phase is relative to
// cos(2*pi*nominal_hz*n/8000), where n=0 is the first input sample. It is
// evaluated at the midpoint of the newest 10 ms integration block. For a
// phase-keyed carrier the sign is ambiguous by 180 degrees. These quantities
// describe the audio, including receiver and propagation effects.
struct CarrierReading {
    std::int32_t offset_microhz=0;
    std::int16_t phase_centideg=0;
    std::uint16_t seconds=0;
};

} // namespace datapump::legacy::detail
