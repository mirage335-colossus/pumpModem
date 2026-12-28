#include "datapump/matrix/message.hpp"

#include "datapump/attachment.hpp"
#include "datapump/compression.hpp"
#include "datapump/crypto.hpp"
#include "datapump/speculation.h"

#include <algorithm>
#include <array>
#include <bit>
#include <utility>

namespace datapump::matrix {
namespace {

void validate_limit(std::size_t limit) {
    if (limit > message_text_limit_max) throw Error("Matrix message limit exceeds 256 bytes");
}

void check_bits(std::span<const std::uint8_t> bits) {
    if (std::any_of(bits.begin(), bits.end(), [](std::uint8_t b) { return b > 1; }))
        throw Error("Matrix message contains a non-bit value");
}

std::vector<std::uint16_t> pack_words(std::span<const std::uint8_t> bits, bool pad_with_ones) {
    std::vector<std::uint16_t> words((bits.size() + 9) / 10, 0);
    for (std::size_t i = 0; i < bits.size(); ++i)
        words[i / 10] |= static_cast<std::uint16_t>(bits[i] << (9 - i % 10));
    const auto padding = words.size() * 10 - bits.size();
    if (pad_with_ones && padding)
        words.back() |= static_cast<std::uint16_t>((1U << padding) - 1U);
    return words;
}

Bytes unpack_bits(std::span<const std::uint16_t> words) {
    Bytes serial(words.size() * 10);
    std::size_t cursor = 0;
    for (auto word : words) {
        if (word > 0x3ffU) throw Error("Matrix message word exceeds ten bits");
        for (int shift = 9; shift >= 0; --shift)
            serial[cursor++] = static_cast<std::uint8_t>((word >> shift) & 1U);
    }
    return serial;
}

// The shared ASCII opening occupies exactly twelve DATA words. Compare
// it once at offset zero. No content following it can start a new message.
constexpr auto file_prefix = [] {
    static_assert(attachment::prefix.size() * 8 == 12 * 10);
    std::array<std::uint16_t, 12> prefix{};
    for (std::size_t i = 0; i < prefix.size() * 10; ++i)
        prefix[i / 10] |= ((attachment::prefix[i / 8] >> (7 - i % 8)) & 1u) << (9 - i % 10);
    return prefix;
}();
static_assert((private_xz_limit + attachment::marker_limit) * 8 / 10 + 1 <= private_word_limit);

// Rarely, dictionary text itself packs to the raw ASCII file prefix.
// Setting its first five bits to ones makes the reserved ten-bit word
// 1111101101. The adjacent word 1111101100 is ordinary dictionary text.
// Restore only a full match at the start. This costs no extra bits.
constexpr auto text_prefix = [] {
    auto prefix = file_prefix;
    prefix.front() |= 0x3e0u;
    return prefix;
}();
static_assert(text_prefix.front() == compression::short_attachment_escape);

void check_private_source(std::span<const std::uint8_t> text, std::string_view filename, std::size_t file_bytes) {
    if (text.size() > private_text_limit || file_bytes > private_xz_limit ||
        (filename.empty() ? (file_bytes || text.empty()) : !text.empty()))
        throw Error("Select a Matrix text message or a single named file within the local limit");
}

} // namespace

PrivateMessage prepare_private_file(std::string filename, std::span<const std::uint8_t> data) {
    if (data.size() > private_file_limit) throw Error("Matrix attachment exceeds 4 MiB");
    (void)attachment::marker(filename);
    return {{}, std::move(filename), compression::encode_xz(data, private_xz_limit)};
}

Bytes restore_private_file(const PrivateMessage& message) {
    if (message.filename.empty() || !message.text.empty() || message.xz_file.size() > private_xz_limit)
        throw Error("Invalid Matrix attachment");
    datapump_speculation_barrier();
    return compression::decode_xz(message.xz_file, private_file_limit);
}

bool private_message_prefix(std::span<const std::uint16_t> words) {
    return words.size() >= file_prefix.size() && std::equal(file_prefix.begin(), file_prefix.end(), words.begin());
}

std::size_t private_message_word_count(std::span<const std::uint8_t> text, std::string_view filename,
                                       std::size_t file_bytes) {
    check_private_source(text, filename, file_bytes);
    if (filename.empty()) return (compression::short_bit_count(text) + 9) / 10;
    return (attachment::marker(filename).size() + file_bytes) * 8 / 10 + 1;
}

std::vector<std::uint16_t> encode_private_message(const PrivateMessage& message, const Crypto& key) {
    if (!key.has_private_confidentiality()) throw Error("Select a private Matrix keyfile");
    check_private_source(message.text, message.filename, message.xz_file.size());
    if (message.filename.empty()) {
        auto words = pack_words(compression::encode_short_bits(message.text), true);
        if (private_message_prefix(words)) words.front() = text_prefix.front();
        return words;
    }

    const auto marker = attachment::marker(message.filename);
    std::vector<std::uint16_t> words;
    words.reserve((marker.size() + message.xz_file.size()) * 8 / 10 + 1);
    unsigned buffer = 0, bits = 0;
    const auto append = [&](std::uint8_t byte) {
        buffer = (buffer << 8) | byte;
        bits += 8;
        if (bits >= 10) {
            bits -= 10;
            words.push_back((buffer >> bits) & 1023u);
        }
    };
    for (auto byte : marker) append(static_cast<std::uint8_t>(byte));
    for (auto byte : message.xz_file) append(byte);
    // A 1 then zeros makes the final partial byte unambiguous, even for
    // files ending in zero bytes. A full last word gets a full pad word.
    words.push_back(((buffer << (10 - bits)) & 1023u) | (1u << (9 - bits)));
    return words;
}

PrivateMessage decode_private_message(std::span<const std::uint16_t> words, const Crypto& key) {
    if (!key.has_private_confidentiality() || words.empty() || words.size() > private_word_limit)
        throw Error("Invalid Matrix private message or key");
    PrivateMessage message;
    if (!private_message_prefix(words)) {
        auto serial = unpack_bits(words);
        if (words.size() >= text_prefix.size() && std::equal(text_prefix.begin(), text_prefix.end(), words.begin())) {
            for (int i = 0; i < 5; ++i) serial[i] = (file_prefix.front() >> (9 - i)) & 1u;
        }
        message.text = compression::decode_short_bits_with_ones_padding(serial, private_text_limit, 9).data;
        if (message.text.empty()) throw Error("Empty Matrix dictionary text");
        return message;
    }

    const auto padding = 1u + std::countr_zero(words.back());
    const auto data_bits = words.size() * 10 - padding;
    if (padding > 10 || data_bits % 8 || data_bits / 8 > attachment::source_limit(private_xz_limit))
        throw Error("Invalid Matrix attachment padding or size");
    datapump_speculation_barrier();
    datapump::Message source;
    source.data.reserve(data_bits / 8);
    unsigned buffer = 0, bits = 0;
    for (auto word : words) {
        if (word > 1023) throw Error("Invalid Matrix DATA word");
        buffer = (buffer << 10) | word;
        bits += 10;
        while (bits >= 8 && source.data.size() < data_bits / 8) {
            bits -= 8;
            source.data.push_back(static_cast<std::uint8_t>(buffer >> bits));
        }
    }
    attachment::interpret(source, private_xz_limit);
    if (source.kind != datapump::MessageKind::file) throw Error("Invalid Matrix attachment marker");
    message.filename = std::move(source.filename);
    message.xz_file = std::move(source.data);
    return message;
}

std::vector<std::uint16_t> encode_message(MessageKind kind,
                                          std::span<const std::uint8_t> data,
                                          std::size_t max_text_bytes) {
    validate_limit(max_text_bytes);
    if (data.empty()) throw Error("Matrix message payload must be nonempty");

    if (kind == MessageKind::raw_bits) {
        if (data.size() > message_raw_bit_limit(max_text_bytes))
            throw Error("Matrix raw bits exceed configured limit");
        check_bits(data);
        return pack_words(data, false);
    }

    if (kind != MessageKind::text) throw Error("Invalid Matrix message kind");
    if (data.size() > max_text_bytes) throw Error("Matrix text exceeds configured byte limit");
    const auto encoded = compression::encode_short_bits(data, compression::short_max_bits_per_byte * max_text_bytes);
    return pack_words(encoded, true);
}

Message decode_message(MessageKind kind, std::span<const std::uint16_t> words,
                       std::size_t max_text_bytes) {
    validate_limit(max_text_bytes);
    if (kind != MessageKind::text && kind != MessageKind::raw_bits)
        throw Error("Invalid Matrix message kind");
    const auto word_limit = kind == MessageKind::raw_bits ?
        message_raw_bit_limit(max_text_bytes) / 10 : (compression::short_max_bits_per_byte * max_text_bytes + 9) / 10;
    if (words.empty() || words.size() > word_limit)
        throw Error("Matrix message word extent is invalid");
    auto serial = unpack_bits(words);
    if (kind == MessageKind::raw_bits) return {kind, std::move(serial), {}};

    auto decoded = compression::decode_short_bits_with_ones_padding(serial, max_text_bytes, 9);
    if (decoded.data.empty()) throw Error("Matrix text payload is empty");
    serial.resize(decoded.consumed_bits);
    return {kind, std::move(serial), std::move(decoded.data)};
}

std::span<const std::uint16_t> acquisition_words() {
    static const auto words = encode_message(MessageKind::text,
        {reinterpret_cast<const std::uint8_t*>(acquisition_text.data()), acquisition_text.size()});
    return words;
}

std::vector<std::uint16_t> acquisition_train(std::span<const std::uint16_t> payload,
                                           unsigned repeats, unsigned quiet_slots, bool allow_private) {
    if (repeats > max_acquisition_repeats || !valid_quiet_slots(quiet_slots) ||
        payload.empty() || payload.size() > (allow_private ? private_word_limit : message_word_limit()) ||
        std::ranges::any_of(payload, [](auto word) { return word >= quiet_transmit_slot; }))
        throw Error("Matrix acquisition train requires a bounded DATA message, 0–8 repeats and 1, 2 or 5 quiet slots.");
    const auto preamble = acquisition_words();
    std::vector<std::uint16_t> slots;
    slots.reserve(repeats * (preamble.size() + quiet_slots) + payload.size());
    for (unsigned i = 0; i < repeats; ++i) {
        slots.insert(slots.end(), preamble.begin(), preamble.end());
        slots.insert(slots.end(), quiet_slots, quiet_transmit_slot);
    }
    slots.insert(slots.end(), payload.begin(), payload.end());
    return slots;
}

} // namespace datapump::matrix
