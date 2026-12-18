#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace datapump::legacy::auth {
inline constexpr std::size_t protected_wire_limit=32768;
// Compact the canonical DPL1 hex fields and protect them with independently
// synchronized, checksummed groups and shortened Reed-Solomon words. Output
// is one printable ASCII line beginning DPF1. and contains no newline.
std::string protect(std::string_view canonical);
// Returns the exact canonical DPL1 line or throws. The caller must then verify
// its SQIsign signature. Error correction alone never authenticates a sender.
std::string recover(std::string_view wire);
}
