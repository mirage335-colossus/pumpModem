#pragma once
#include <cstdint>
#include <span>

namespace datapump::fast::detail {
// ECMA-267 Annex G EFMPlus main 8-to-16 conversion table. States are 1..4.
void encode_efm_plus(std::span<const std::uint8_t> input_bits,
                     std::span<std::uint8_t> output_bits);
void decode_efm_plus(std::span<const float> input_bits,
                     std::span<float> output_bits);
}
