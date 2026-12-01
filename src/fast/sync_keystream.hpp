#pragma once

#include <array>
#include <cstdint>

namespace datapump::fast::detail {

// Public, deterministic AES reference for locally reproducible acquisition
// words. Distinct marker families consume disjoint positions.
const std::array<std::uint8_t,16384>& sync_keystream();
const std::array<std::uint8_t,4096>& sync_block(std::uint64_t ordinal,bool terminal);

enum class FskReference { practice,startup,terminal,opening_binary,opening_four };
const std::array<std::uint8_t,512>& fsk_reference(FskReference);

}
