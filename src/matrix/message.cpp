#include "datapump/matrix/message.hpp"

#include "datapump/compression.hpp"

#include <algorithm>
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

} // namespace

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
                                           unsigned repeats, unsigned quiet_slots) {
    if (repeats > max_acquisition_repeats || (quiet_slots != 1 && quiet_slots != 2) ||
        payload.empty() || payload.size() > message_word_limit() ||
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
