#include "datapump/matrix/message.hpp"

#include "datapump/attachment.hpp"
#include "datapump/compression.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/speculation.h"

#include <algorithm>
#include <array>
#include <bit>
#include <openssl/crypto.h>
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

// The first 13 bits escape 'e', which has a shorter mandatory dictionary
// spelling. No canonical compact text can begin with this 40-bit marker.
constexpr std::array<std::uint8_t, 5> private_marker{0xfb, 0x2b, 'M', 'X', 1};
constexpr std::size_t header_size = private_marker.size() + 4;
constexpr std::size_t tag_size = 32;
static_assert(attachment::marker_limit <= 288);
constexpr std::uint32_t prefix_coded = 1u << 31;
static_assert(private_text_limit < prefix_coded);

// A literal-heavy caption should never cost more than its original bytes.
struct PrivateLayout {
    std::string marker;
    std::size_t encoded_bytes;
    std::size_t frame_bytes;
};

PrivateLayout private_layout(std::span<const std::uint8_t> text, std::string_view filename, std::size_t file_bytes) {
    if (text.size() > private_text_limit || file_bytes > private_file_limit ||
        (filename.empty() && (file_bytes || text.empty())))
        throw Error("Invalid Matrix private message size or attachment");
    auto marker = filename.empty() ? std::string{} : attachment::marker(filename);
    const auto encoded = std::min(text.size(), (compression::short_bit_count(text) + 7) / 8);
    const auto total = header_size + encoded + marker.size() + file_bytes + tag_size;
    return {std::move(marker), encoded, total};
}

Bytes private_tag(const Crypto& key, const ChannelAddress& channel, std::span<const std::uint8_t> body) {
    constexpr std::string_view domain = "datapump/matrix-fsk/private-message/v1";
    const auto label = channel.fec_channel.text();
    Bytes input(domain.begin(), domain.end());
    input.reserve(input.size() + 13 + label.size() + body.size());
    const auto append_be = [&](auto n) {
        for (auto i = sizeof(n); i; --i)
            input.push_back(static_cast<std::uint8_t>(n >> (8 * (i - 1))));
    };
    append_be(static_cast<std::uint64_t>(channel.center_millihz));
    append_be(channel.interval_millihz);
    input.push_back(static_cast<std::uint8_t>(label.size()));
    input.insert(input.end(), label.begin(), label.end());
    input.insert(input.end(), body.begin(), body.end());
    return key.confidentiality_mac(input);
}

std::vector<std::uint16_t> private_words(std::span<const std::uint8_t> bytes, bool terminate) {
    std::vector<std::uint16_t> result;
    result.reserve(bytes.size() * 8 / 10 + 1);
    unsigned buffer = 0, bits = 0;
    for (auto byte : bytes) {
        buffer = (buffer << 8) | byte;
        bits += 8;
        if (bits >= 10) {
            bits -= 10;
            result.push_back((buffer >> bits) & 1023u);
        }
    }
    // A tenth bit can leave eight spare bits, indistinguishable from a
    // full trailing zero byte. A single 1 then zeros disambiguates the tail.
    if (terminate) result.push_back(((buffer << (10 - bits)) & 1023u) | (1u << (9 - bits)));
    return result;
}

} // namespace

bool private_message_prefix(std::span<const std::uint16_t> words) {
    static const auto prefix = private_words(private_marker, false);
    return words.size() >= prefix.size() && std::equal(prefix.begin(), prefix.end(), words.begin());
}

std::size_t private_message_word_count(std::span<const std::uint8_t> text, std::string_view filename,
                                       std::size_t file_bytes) {
    return private_layout(text, filename, file_bytes).frame_bytes * 8 / 10 + 1;
}

std::vector<std::uint16_t> encode_private_message(const PrivateMessage& message, const Crypto& key,
                                                  const ChannelAddress& channel) {
    if (!key.has_private_confidentiality()) throw Error("Select a private Matrix keyfile");
    const auto layout = private_layout(message.text, message.filename, message.file.size());
    const bool packed = layout.encoded_bytes < message.text.size();
    const auto length = static_cast<std::uint32_t>(layout.encoded_bytes) | (packed ? prefix_coded : 0u);
    Bytes body(private_marker.begin(), private_marker.end());
    body.reserve(layout.frame_bytes);
    for (int shift = 24; shift >= 0; shift -= 8)
        body.push_back(static_cast<std::uint8_t>(length >> shift));
    if (packed) {
        const auto bits = compression::encode_short_bits(message.text, layout.encoded_bytes * 8);
        body.resize(header_size + layout.encoded_bytes, 0xff);
        for (std::size_t i = 0; i < bits.size(); ++i)
            if (!bits[i]) body[header_size + i / 8] &= ~(0x80u >> (i % 8));
    } else body.insert(body.end(), message.text.begin(), message.text.end());
    body.insert(body.end(), layout.marker.begin(), layout.marker.end());
    body.insert(body.end(), message.file.begin(), message.file.end());
    const auto tag = private_tag(key, channel, body);
    body.insert(body.end(), tag.begin(), tag.end());
    return private_words(body, true);
}

PrivateMessage decode_private_message(std::span<const std::uint16_t> words, const Crypto& key,
                                      const ChannelAddress& channel) {
    if (!key.has_private_confidentiality() || words.size() > private_word_limit || !private_message_prefix(words))
        throw Error("Unverified Matrix private message");
    const auto padding = 1u + std::countr_zero(words.back());
    const auto data_bits = words.size() * 10 - padding;
    const auto size = data_bits / 8;
    if (padding > 10 || data_bits % 8 || size < header_size + tag_size)
        throw Error("Invalid Matrix private message extent");
    datapump_speculation_barrier();
    Bytes bytes;
    bytes.reserve(size);
    unsigned buffer = 0, bits = 0;
    for (const auto word : words) {
        if (word > 1023) throw Error("Invalid Matrix DATA word");
        buffer = (buffer << 10) | word;
        bits += 10;
        while (bits >= 8 && bytes.size() < size) {
            bits -= 8;
            bytes.push_back(static_cast<std::uint8_t>(buffer >> bits));
        }
    }
    const auto body = std::span(bytes).first(bytes.size() - tag_size);
    const auto tag = private_tag(key, channel, body);
    if (CRYPTO_memcmp(tag.data(), bytes.data() + body.size(), tag_size) != 0)
        throw Error("Unverified Matrix private message");
    datapump_speculation_barrier();
    std::uint32_t length = 0;
    for (std::size_t i = private_marker.size(); i < header_size; ++i) length = (length << 8) | body[i];
    const auto text_size = length & ~prefix_coded;
    if (text_size > private_text_limit) throw Error("Invalid Matrix private text size");
    const auto start = header_size + text_size;
    if (start > body.size() ||
        body.size() - start > attachment::source_limit(private_file_limit) || body.size() == header_size)
        throw Error("Invalid Matrix private content");
    datapump_speculation_barrier();
    PrivateMessage message;
    if (length & prefix_coded) {
        Bytes bits(text_size * 8);
        for (std::size_t i = 0; i < bits.size(); ++i)
            bits[i] = (body[header_size + i / 8] >> (7 - i % 8)) & 1u;
        message.text = compression::decode_short_bits_with_ones_padding(bits, private_text_limit, 7).data;
        if (message.text.size() <= text_size) throw Error("Noncanonical Matrix private text");
    } else message.text.assign(body.begin() + header_size, body.begin() + start);
    if (start < body.size()) {
        datapump::Message source;
        source.data.assign(body.begin() + start, body.end());
        attachment::interpret(source, private_file_limit);
        if (source.kind != datapump::MessageKind::file) throw Error("Invalid Matrix attachment marker");
        message.filename = std::move(source.filename);
        message.file = std::move(source.data);
    }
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
    const auto encoded = compression::encode_short_bits(data, 13 * max_text_bytes);
    return pack_words(encoded, true);
}

Message decode_message(MessageKind kind, std::span<const std::uint16_t> words,
                       std::size_t max_text_bytes) {
    validate_limit(max_text_bytes);
    if (kind != MessageKind::text && kind != MessageKind::raw_bits)
        throw Error("Invalid Matrix message kind");
    const auto word_limit = kind == MessageKind::raw_bits ?
        message_raw_bit_limit(max_text_bytes) / 10 : (13 * max_text_bytes + 9) / 10;
    if (words.empty() || words.size() > word_limit)
        throw Error("Matrix message word extent is invalid");
    Bytes serial(words.size() * 10, 0);
    std::size_t cursor = 0;
    for (auto word : words) {
        if (word > 0x3ffU) throw Error("Matrix message word exceeds ten bits");
        for (int shift = 9; shift >= 0; --shift)
            serial[cursor++] = static_cast<std::uint8_t>((word >> shift) & 1U);
    }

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
    if (repeats > max_acquisition_repeats || (quiet_slots != 1 && quiet_slots != 2) ||
        payload.empty() || payload.size() > (allow_private ? private_word_limit : message_word_limit()) ||
        std::ranges::any_of(payload, [](auto word) { return word >= quiet_transmit_slot; }))
        throw Error("Matrix acquisition train requires a bounded DATA message, 0–8 repeats and 1 or 2 quiet slots.");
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
