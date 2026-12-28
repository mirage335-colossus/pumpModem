#pragma once

#include "datapump/compression.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace datapump { class Crypto; }

namespace datapump::matrix {

inline constexpr std::size_t message_text_limit = 64;
inline constexpr std::size_t message_text_limit_max = 256;
inline constexpr std::size_t max_acquisition_repeats = 8;
// Local receive policy. No quiet count or end marker is sent on the wire.
inline constexpr unsigned satellite_quiet_slots = 5;
constexpr bool valid_quiet_slots(unsigned count) {
    return count == 1 || count == 2 || count == satellite_quiet_slots;
}
// Outside the ten-bit payload range. Accepted only on an explicit TX train.
inline constexpr std::uint16_t quiet_transmit_slot = 1024;
inline constexpr std::string_view acquisition_text =
    "preamble the quick brown fox jumps over the lazy dog preamble - ";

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

// A literal needs the full dictionary escape. Raw capacity is independent.
constexpr std::size_t message_word_limit(std::size_t max_text_bytes = message_text_limit) {
    const auto text_words = (compression::short_max_bits_per_byte * max_text_bytes + 9) / 10;
    const auto raw_words = message_raw_bit_limit(max_text_bytes) / 10;
    return text_words > raw_words ? text_words : raw_words;
}

// Local content bounds. Neither the DATA count nor the quiet-slot policy
// depends on lengths declared by a sender. Use the general Data Pump editor
// bound for private text and one 64th of the receive cache per attachment.
inline constexpr std::size_t private_text_limit = 4 * 1024 * 1024;
inline constexpr std::size_t private_file_limit = default_memory_limit / 64;
// Allow for XZ framing and incompressible LZMA2 chunks at the source limit.
inline constexpr std::size_t private_xz_limit = private_file_limit + 64 * 1024;
// A message is either dictionary text or a file, never a concatenation.
// The longest possible dictionary text exceeds the maximum packed file.
inline constexpr std::size_t private_word_limit = (compression::short_max_bits_per_byte * private_text_limit + 9) / 10;
inline constexpr std::size_t private_train_limit =
    private_word_limit + max_acquisition_repeats * (message_word_limit() + satellite_quiet_slots);

struct PrivateMessage {
    Bytes text;
    std::string filename; // Empty for text. A named file may itself be empty.
    Bytes xz_file; // One opaque outer stream. Check before offering Save.
    bool operator==(const PrivateMessage&) const = default;
};

// Prepare an attachment once, independently of its filename extension. Save
// removes precisely this layer and never interprets the restored contents.
PrivateMessage prepare_private_file(std::string filename, std::span<const std::uint8_t> data);
Bytes restore_private_file(const PrivateMessage&);

// Only an initial attachment marker selects the file interpretation.
bool private_message_prefix(std::span<const std::uint16_t> words);
std::size_t private_message_word_count(std::span<const std::uint8_t> text, std::string_view filename,
                                       std::size_t xz_bytes);
// The key gates private features. The waveform masks individual DATA
// words. These source codecs do not authenticate the sender or contents.
std::vector<std::uint16_t> encode_private_message(const PrivateMessage&, const Crypto&);
// Only call after scored physical completion. Treat decoded bytes as untrusted.
PrivateMessage decode_private_message(std::span<const std::uint16_t>, const Crypto&);

// Words carry ten serial bits each, most significant bit first. Raw mode sends
// the submitted nonempty bitstream followed by zeros to complete the last word.
// Text uses the fixed short dictionary followed by ones to complete the last
// word. A suffix of one to nine ones cannot form a complete prefix token.
// Text and raw words can have identical bit patterns.
std::vector<std::uint16_t> encode_message(
    MessageKind kind, std::span<const std::uint8_t> data,
    std::size_t max_text_bytes = message_text_limit);

std::span<const std::uint16_t> acquisition_words();
std::vector<std::uint16_t> acquisition_train(std::span<const std::uint16_t> payload,
                                           unsigned repeats, unsigned quiet_slots, bool allow_private = false);

// Decode through the supplied endpoint using the configured message format.
// Only scored physical quiet establishes an endpoint. A first-quiet preview
// remains provisional while a receiver configured for two quiet slots waits.
// Rejects malformed text framing, noncanonical codes, invalid words and
// data beyond the configured bound.
Message decode_message(MessageKind kind, std::span<const std::uint16_t> words,
                       std::size_t max_text_bytes = message_text_limit);

} // namespace datapump::matrix
