#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace datapump::virtual_radio {

// Each independently indexed recording block is a 48 kHz mono signed-16 FLAC
// stream of at most one second. The encoder always uses preset 3.
[[nodiscard]] bool flac_available() noexcept;
[[nodiscard]] std::vector<std::byte> encode_flac(std::span<const std::int16_t> samples);
[[nodiscard]] std::vector<std::int16_t> decode_flac(std::span<const std::byte> encoded,
                                                    std::size_t expected_samples);
// For a bundled starter recording. The FLAC STREAMINFO count is authoritative,
// with the same format/checksum checks and a 300-second maximum.
[[nodiscard]] std::vector<std::int16_t> decode_starter_flac(
    std::span<const std::byte> encoded);

} // namespace datapump::virtual_radio
