#pragma once

// Test-only regeneration and framing checks for candidate SONATE fields.
#include "datapump/tunnel/transmit.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::tunnel::regenerated_test {

struct Frame {
    std::vector<float> audio;
    // Absolute 48 kHz sample position of character 10 (first bit).
    std::size_t data_sample{};
    // NRZI mark/space state immediately before character 10.
    bool initial_mark{};
};

namespace detail {

struct Address {
    std::string base;
    unsigned ssid{};
};

inline Address parse_address(std::string_view value) {
    const auto dash = value.find('-');
    const auto base = value.substr(0, dash);
    const auto suffix = dash == std::string_view::npos ? std::string_view{} : value.substr(dash + 1);
    return {std::string(base), suffix.empty() ? 0u : static_cast<unsigned>(std::stoul(std::string(suffix)))};
}

inline void append_address(std::vector<std::uint8_t>& out, const Address& a,
                           bool last, bool command_or_repeated = false) {
    for (std::size_t i = 0; i < 6; ++i) {
        const auto c = i < a.base.size() ? static_cast<unsigned char>(a.base[i]) : ' ';
        out.push_back(static_cast<std::uint8_t>(c << 1));
    }
    out.push_back(static_cast<std::uint8_t>(0x60u | (a.ssid << 1) |
        (command_or_repeated ? 0x80u : 0u) | (last ? 1u : 0u)));
}

inline std::uint16_t crc_state(std::span<const std::uint8_t> bytes) {
    std::uint16_t crc = 0xffff;
    for (const auto byte : bytes) {
        crc ^= byte;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = static_cast<std::uint16_t>((crc >> 1) ^ ((crc & 1u) ? 0x8408u : 0u));
    }
    return crc;
}

inline void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

} // namespace detail

inline Frame regenerate(std::span<const std::uint8_t> payload,
                        std::string_view call, std::string_view path, double phase) {
    using detail::require;
    require(payload.size() > 10, "regenerated field must include character 10");
    require(payload.size() >= 3 && payload[0] == '{' && payload[1] == '{' && payload[2] == 'D',
            "regenerated payload must begin with {{D");

    constexpr TransmitOptions options{true, 18, 4, 0.0};
    auto actual_options = options;
    actual_options.initial_phase = phase;
    const auto tones = transmit_tones(call, path, payload, actual_options);
    Frame result{transmit(call, path, payload, actual_options), 0, false};
    require(result.audio.size() == tones.size() * samples_per_bit,
            "PCM and tone streams have different extents");

    // The transmitter starts from mark (false tone value). Decode NRZI and
    // verify all configured opening flags before parsing the frame body.
    bool previous = false;
    std::size_t raw = 0;
    auto read_bit = [&]() -> bool {
        if (raw >= tones.size()) throw std::runtime_error("truncated regenerated frame");
        const bool tone = tones[raw++] != 0;
        const bool bit = tone == previous;
        previous = tone;
        return bit;
    };
    for (unsigned flag_index = 0; flag_index < options.opening_flags; ++flag_index) {
        std::uint8_t flag = 0;
        for (unsigned bit = 0; bit < 8; ++bit)
            if (read_bit()) flag |= static_cast<std::uint8_t>(1u << bit);
        require(flag == 0x7e, "opening flag mismatch");
    }

    std::vector<std::uint8_t> body;
    body.reserve(23 + payload.size() + 2);
    std::vector<std::size_t> raw_bit;
    raw_bit.reserve((23 + payload.size() + 2) * 8);
    unsigned ones = 0;
    const std::size_t expected_bytes = 23 + payload.size() + 2;
    for (std::size_t byte_index = 0; byte_index < expected_bytes; ++byte_index) {
        std::uint8_t byte = 0;
        for (unsigned bit = 0; bit < 8; ++bit) {
            raw_bit.push_back(raw);
            const bool one = read_bit();
            if (one) byte |= static_cast<std::uint8_t>(1u << bit);
            if (one) {
                if (++ones == 5) {
                    require(!read_bit(), "missing/invalid HDLC stuffed zero");
                    ones = 0;
                }
            } else {
                ones = 0;
            }
        }
        body.push_back(byte);
    }

    std::vector<std::uint8_t> expected;
    expected.reserve(23 + payload.size());
    detail::append_address(expected, detail::Address{"APZDP1", 0}, false, true);
    detail::append_address(expected, detail::parse_address(call), false);
    detail::append_address(expected, detail::parse_address(path), true, true);
    expected.push_back(0x03);
    expected.push_back(0xf0);
    expected.insert(expected.end(), payload.begin(), payload.end());
    require(std::equal(expected.begin(), expected.end(), body.begin()),
            "regenerated AX.25 header or payload mismatch");
    require(detail::crc_state(body) == 0xf0b8u, "regenerated frame has invalid AX.25 FCS");
    require((body[20] & 0x80u) != 0 && (body[20] & 1u) != 0,
            "regenerated path H-bit or last-address bit mismatch");

    const std::size_t payload_bit = 23 * 8;
    // PID 0xf0 ends in four ones, so the first '{' may be preceded by one
    // stuffed zero. Permit precisely that first-character width variation;
    // every bit from character 1 onward must be contiguous at 40 samples/bit.
    const auto first_width = raw_bit[payload_bit + 8] - raw_bit[payload_bit];
    require(first_width == 8 || first_width == 9,
            "unexpected stuffing at first payload character");
    const auto first_start = raw_bit[payload_bit];
    require(raw_bit[payload_bit + 1] == first_start + (first_width == 9 ? 2u : 1u),
            "unexpected stuffed-bit position in first payload character");
    for (unsigned bit = 2; bit < 8; ++bit)
        require(raw_bit[payload_bit + bit] == first_start + bit + (first_width == 9 ? 1u : 0u),
                "unexpected stuffed-bit position in first payload character");
    for (std::size_t character = 1; character < payload.size(); ++character) {
        const auto start = raw_bit[payload_bit + character * 8];
        for (unsigned bit = 0; bit < 8; ++bit)
            require(raw_bit[payload_bit + character * 8 + bit] == start + bit,
                    "stuffing found inside scheduled data field");
        if (character + 1 < payload.size())
            require(raw_bit[payload_bit + (character + 1) * 8] == start + 8,
                    "stuffing found between scheduled data characters");
    }

    const auto data_bit = payload_bit + 10 * 8;
    const auto data_raw = raw_bit[data_bit];
    require(data_raw > 0, "data field has no preceding NRZI state");
    result.data_sample = data_raw * samples_per_bit;
    // Tone false is mark (1200 Hz); symbol helpers use true for mark.
    result.initial_mark = tones[data_raw - 1] == 0;
    require(result.data_sample + (payload.size() - 10) * 8 * samples_per_bit <= result.audio.size(),
            "recovered data field exceeds regenerated audio");

    // The fixed close sequence must immediately follow the body and all four
    // flags must decode correctly, with no unparsed tail.
    for (unsigned flag_index = 0; flag_index < options.closing_flags; ++flag_index) {
        std::uint8_t flag = 0;
        for (unsigned bit = 0; bit < 8; ++bit)
            if (read_bit()) flag |= static_cast<std::uint8_t>(1u << bit);
        require(flag == 0x7e, "closing flag mismatch");
    }
    require(raw == tones.size(), "unexpected bits after regenerated closing flags");
    return result;
}

} // namespace datapump::tunnel::regenerated_test
