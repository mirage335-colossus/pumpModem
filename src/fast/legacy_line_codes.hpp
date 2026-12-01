#pragma once

#include "datapump/fast/profile.hpp"
#include <cstdint>
#include <span>

namespace datapump::fast::detail {

// These codes operate on MSB-first payload bits. Input and output extents are
// fixed by the selected 8/10 or 8/17 ratio. EFM merge bits are selected from
// the adjacent codewords, with each coding cycle beginning at a reset boundary.
void encode_legacy_line_code(LineCode code, std::span<const std::uint8_t> input,
                             std::span<std::uint8_t> output);
void decode_legacy_line_code(LineCode code, std::span<const float> input,
                             std::span<float> output);

}
