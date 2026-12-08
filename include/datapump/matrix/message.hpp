#pragma once

#include "datapump/types.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace datapump::matrix {

inline constexpr std::size_t message_text_limit = 64;
inline constexpr std::size_t message_text_limit_max = 256;

enum class MessageKind : std::uint8_t { text = 0, raw_bits = 1 };

struct Message {
    MessageKind kind = MessageKind::text;
    // Text provides the dictionary bitstream and the decoded `text` bytes.
    // Raw mode provides the full received bitstream, including any padding.
    Bytes bits;
    Bytes text;
};

// Round the raw capacity down to complete 10-bit words.
constexpr std::size_t message_raw_bit_limit(std::size_t max_text_bytes = message_text_limit) {
    return (14 * max_text_bytes / 10) * 10;
}

// Text framing is at most 13 bits per byte plus CRC and marker.
constexpr std::size_t message_word_limit(std::size_t max_text_bytes = message_text_limit) {
    const auto text_words = (13 * max_text_bytes + 17 + 9) / 10;
    const auto raw_words = message_raw_bit_limit(max_text_bytes) / 10;
    return text_words > raw_words ? text_words : raw_words;
}

// Words carry ten serial bits each, most significant bit first. Raw mode sends
// the submitted nonempty bitstream followed by zeros to complete the last word.
// Text uses the fixed short dictionary and CRC-16/CCITT-FALSE over ASCII
// "DPM1" followed by its exact dictionary bits, then a marker and zero pad.
// The checksum is an accidental-corruption check, not authentication.
std::vector<std::uint16_t> encode_message(
    MessageKind kind, std::span<const std::uint8_t> data,
    std::size_t max_text_bytes = message_text_limit);

// Decode through the supplied endpoint using the configured message format.
// Only scored physical quiet establishes an endpoint. A first-quiet preview
// remains provisional while a receiver configured for two quiet slots waits.
// Rejects malformed text framing, noncanonical codes, invalid words and
// data beyond the configured bound.
Message decode_message(MessageKind kind, std::span<const std::uint16_t> words,
                       std::size_t max_text_bytes = message_text_limit);

} // namespace datapump::matrix
