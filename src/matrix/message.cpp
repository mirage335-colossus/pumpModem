#include "datapump/matrix/message.hpp"

#include "datapump/compression.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

namespace datapump::matrix {
namespace {

void validate_limit(std::size_t limit) {
    if (limit > message_text_limit_max) throw Error("Matrix message limit exceeds 256 bytes");
}

std::uint16_t crc_bit(std::uint16_t crc, std::uint8_t bit) {
    const auto feedback = static_cast<std::uint8_t>(((crc >> 15) & 1U) ^ bit);
    crc = static_cast<std::uint16_t>(crc << 1);
    if (feedback) crc ^= 0x1021U;
    return crc;
}

std::uint16_t message_crc(std::span<const std::uint8_t> data) {
    std::uint16_t crc = 0xffffU;
    for (const auto c : std::string_view("DPM1")) {
        for (int shift = 7; shift >= 0; --shift)
            crc = crc_bit(crc, static_cast<std::uint8_t>((static_cast<unsigned char>(c) >> shift) & 1U));
    }
    for (auto bit : data) crc = crc_bit(crc, bit);
    return crc;
}

void check_bits(std::span<const std::uint8_t> bits) {
    if (std::any_of(bits.begin(), bits.end(), [](std::uint8_t b) { return b > 1; }))
        throw Error("Matrix message contains a non-bit value");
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
        std::vector<std::uint16_t> words((data.size() + 9) / 10, 0);
        for (std::size_t i = 0; i < data.size(); ++i)
            words[i / 10] |= static_cast<std::uint16_t>(data[i] << (9 - i % 10));
        return words;
    }

    Bytes encoded;
    if (kind == MessageKind::text) {
        if (data.size() > max_text_bytes) throw Error("Matrix text exceeds configured byte limit");
        encoded = compression::encode_short_bits(data, 13 * max_text_bytes);
    } else {
        throw Error("Invalid Matrix message kind");
    }
    if (encoded.empty()) throw Error("Matrix message payload must be nonempty");

    const auto unpadded_size = encoded.size() + 16 + 1;
    const auto padded_size = ((unpadded_size + 9) / 10) * 10;
    Bytes serial(padded_size, 0);
    std::size_t cursor = encoded.size();
    std::copy(encoded.begin(), encoded.end(), serial.begin());
    const auto crc = message_crc(encoded);
    for (int shift = 15; shift >= 0; --shift)
        serial[cursor++] = static_cast<std::uint8_t>((crc >> shift) & 1U);
    serial[cursor] = 1; // mandatory end marker; remaining preallocated bits are zero padding.

    std::vector<std::uint16_t> words(serial.size() / 10, 0);
    for (std::size_t start = 0; start < serial.size(); start += 10) {
        std::uint16_t word = 0;
        for (std::size_t offset = 0; offset < 10; ++offset)
            word = static_cast<std::uint16_t>((word << 1) | serial[start + offset]);
        words[start / 10] = word;
    }
    return words;
}

Message decode_message(MessageKind kind, std::span<const std::uint16_t> words,
                       std::size_t max_text_bytes) {
    validate_limit(max_text_bytes);
    if (words.empty() || words.size() > message_word_limit(max_text_bytes))
        throw Error("Matrix message word extent is invalid");
    if (kind != MessageKind::text && kind != MessageKind::raw_bits)
        throw Error("Invalid Matrix message kind");
    if (kind == MessageKind::raw_bits && words.size() > message_raw_bit_limit(max_text_bytes) / 10)
        throw Error("Matrix raw bits exceed configured limit");
    Bytes serial(words.size() * 10, 0);
    std::size_t cursor = 0;
    for (auto word : words) {
        if (word > 0x3ffU) throw Error("Matrix message word exceeds ten bits");
        for (int shift = 9; shift >= 0; --shift)
            serial[cursor++] = static_cast<std::uint8_t>((word >> shift) & 1U);
    }

    Message result;
    result.kind = kind;
    if (kind == MessageKind::raw_bits) {
        result.bits = std::move(serial);
        return result;
    }

    auto end = serial.size();
    while (end && serial[end - 1] == 0) --end;
    if (!end || serial.size() - end >= 10) throw Error("Matrix message has no terminator in the final word");
    const auto marker = end - 1;
    if (marker < 1 + 16) throw Error("Matrix message payload is empty or truncated");

    const auto data_begin = std::size_t{0};
    const auto data_end = marker - 16;
    if (data_end <= data_begin) throw Error("Matrix message payload is empty");
    const auto data_size = data_end - data_begin;
    const auto expected_crc_begin = data_end;
    const auto expected_crc = message_crc(std::span<const std::uint8_t>(serial).subspan(data_begin, data_size));
    std::uint16_t received_crc = 0;
    for (std::size_t i = expected_crc_begin; i < marker; ++i)
        received_crc = static_cast<std::uint16_t>((received_crc << 1) | serial[i]);
    if (received_crc != expected_crc) throw Error("Matrix message checksum mismatch");

    result.bits.assign(serial.begin() + static_cast<std::ptrdiff_t>(data_begin),
                       serial.begin() + static_cast<std::ptrdiff_t>(data_end));
    if (result.kind == MessageKind::text) {
        if (result.bits.size() > 13 * max_text_bytes) throw Error("Matrix text encoding exceeds configured limit");
        result.text = compression::decode_short_bits(result.bits, max_text_bytes);
        if (result.text.empty()) throw Error("Matrix text payload is empty");
    }
    return result;
}

} // namespace datapump::matrix
