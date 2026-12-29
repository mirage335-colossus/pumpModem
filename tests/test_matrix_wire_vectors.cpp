#include "datapump/crypto.hpp"
#include "datapump/attachment.hpp"
#include "datapump/compression.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/matrix/preview.hpp"
#include <lzma.h>

#include <array>
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <iostream>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace datapump::matrix;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class F>
void require_error(F&& operation, std::string_view message) {
    bool threw = false;
    try { operation(); } catch (const datapump::Error&) { threw = true; }
    require(threw, message);
}

void check_message_codec() {
    using namespace datapump::matrix;
    const auto check_compact_text = [](const datapump::Bytes& text,
                                       const std::vector<std::uint16_t>& expected) {
        const auto words = encode_message(MessageKind::text, text);
        require(words == expected, "text did not use its minimal padded word sequence");
        const auto decoded = decode_message(MessageKind::text, words);
        require(decoded.text == text && decoded.bits == datapump::compression::encode_short_bits(text),
                "compact text lost exact bytes or retained word padding");
    };
    check_compact_text({'t'}, {0x30f});
    check_compact_text({'t', ' '}, {0x300});
    check_compact_text({'t', ' ', ' '}, {0x300,0x03f});
    check_compact_text({'t', '1'}, {0x307}); // Exactly ten bits, ending in ones.
    check_compact_text({'A'}, {0x3fd,0x01f});
    check_compact_text({'t', 0xff}, {0x30f,0x3ff,0x3ff}); // A complete all-one escape followed by padding.
    check_compact_text({'a','b','3','p','i'}, {0x3ec});
    check_compact_text({'a','b','3','p','i',' ','0'}, {0x3ec,0x01b});
    check_compact_text({'a','b','3','p','i',' ','1'}, {0x3ec,0x01f});
    check_compact_text({'a','b','3','p','i',' ','1',' ','g','o'}, {0x3ec,0x01c,0x096,0x2ff});
    const std::array<std::uint16_t, 1> call_word{0x3ec};
    require_error([&] { (void)decode_message(MessageKind::text, call_word, 4); },
                  "single-word callsign expanded beyond the configured byte limit");
    for (std::uint16_t word : {0x3ed, 0x3ee, 0x3ef}) {
        const std::array<std::uint16_t, 1> reserved{word};
        require_error([&] { (void)decode_message(MessageKind::text, reserved); },
                      "reserved dictionary word became public text");
        const auto raw = decode_message(MessageKind::raw_bits, reserved);
        require(encode_message(MessageKind::raw_bits, raw.bits).front() == word,
                "text reservations affected raw DATA");
    }

    const std::array<std::uint8_t, 5> common{{' ', 'e', 't', 'a', 'o'}};
    const auto common_words = encode_message(MessageKind::text, common);
    const auto common_decoded = decode_message(MessageKind::text, common_words);
    require(common_decoded.kind == MessageKind::text &&
            std::equal(common.begin(), common.end(), common_decoded.text.begin(), common_decoded.text.end()),
            "fixed short table text round trip failed");
    require(common_decoded.bits == datapump::compression::encode_short_bits(common),
            "text does not reuse the fixed short prefix table");

    const std::array<std::uint8_t, 8> escaped{{'A', 'I', '7', '!', 0, 'z', 0xff, ' '}};
    const auto escaped_decoded = decode_message(MessageKind::text, encode_message(MessageKind::text, escaped));
    require(escaped_decoded.text == datapump::Bytes(escaped.begin(), escaped.end()),
            "escaped text bytes were not preserved exactly");
    const datapump::Bytes full_text(message_text_limit, 0xff);
    const auto full_words = encode_message(MessageKind::text, full_text);
    require(full_words.size() == (16 * full_text.size() + 9) / 10 &&
            decode_message(MessageKind::text, full_words).text == full_text,
            "maximum-size compact text did not survive its final word padding");

    for (const std::size_t count : {std::size_t{10}, std::size_t{20}, message_raw_bit_limit()}) {
        datapump::Bytes raw(count);
        for (std::size_t i = 0; i < count; ++i) raw[i] = static_cast<std::uint8_t>((i * 7 + count) & 1U);
        raw.back() = 0;
        const auto words = encode_message(MessageKind::raw_bits, raw);
        require(words.size() == count / 10, "raw mode added framing symbols");
        require(words.front() == static_cast<std::uint16_t>((raw[0] << 9) | (raw[1] << 8) |
                (raw[2] << 7) | (raw[3] << 6) | (raw[4] << 5) | (raw[5] << 4) |
                (raw[6] << 3) | (raw[7] << 2) | (raw[8] << 1) | raw[9]),
                "raw mode did not transmit the first exact 10-bit word");
        const auto decoded = decode_message(MessageKind::raw_bits, words);
        require(decoded.kind == MessageKind::raw_bits && decoded.bits == raw,
                "raw bits changed or trailing zero bits were lost");
        require(decoded.text.empty(), "raw bit message unexpectedly returned text");
    }

    const datapump::Bytes one_bit{1};
    require(encode_message(MessageKind::raw_bits, one_bit) == std::vector<std::uint16_t>{0x200},
            "one-bit payload did not occupy exactly one word with zero padding");
    const datapump::Bytes eleven_bits{0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 1};
    const auto partial_words = encode_message(MessageKind::raw_bits, eleven_bits);
    require(partial_words == std::vector<std::uint16_t>{0x0ad, 0x200},
            "raw partial word did not preserve the bit order across a word boundary");
    auto padded_bits = eleven_bits;
    padded_bits.resize(20, 0);
    require(decode_message(MessageKind::raw_bits, partial_words).bits == padded_bits,
            "raw decoder did not return all the received bits including padding");
    require_error([&] { (void)encode_message(MessageKind::raw_bits, eleven_bits, 1); },
                  "raw encoder allocated beyond the configured one-word bound");

    const std::array<std::uint16_t, 1> mixed_padding{0x30e};
    require_error([&] { (void)decode_message(MessageKind::text, mixed_padding); }, "mixed text padding was accepted");
    const std::array<std::uint16_t, 2> extra_word{0x307, 0x3ff};
    require_error([&] { (void)decode_message(MessageKind::text, extra_word); }, "an entire word was mistaken for text padding");
    const std::array<std::uint16_t, 2> noncanonical{0x3fd, 0x34f}; // Escaped 't' followed by four ones.
    require_error([&] { (void)decode_message(MessageKind::text, noncanonical); }, "noncanonical escaped byte was accepted");
    const std::array<std::uint16_t, 1> incomplete_escape{0x3fc};
    require_error([&] { (void)decode_message(MessageKind::text, incomplete_escape); }, "truncated literal was accepted");
    const std::array<std::uint16_t, 1> only_ones{0x3ff};
    require_error([&] { (void)decode_message(MessageKind::text, only_ones); }, "a word without complete tokens was accepted");
    const datapump::Bytes padded_exact_bits{0, 1, 0, 1, 1};
    require_error([&] { (void)datapump::compression::decode_short_bits(padded_exact_bits); },
                  "the shared exact-bit decoder accepted Matrix word padding");
    auto oversized_word = common_words;
    oversized_word[0] |= 0x400U;
    require_error([&] { (void)decode_message(MessageKind::text, oversized_word); }, "non-10-bit word was accepted");
    require_error([&] { (void)decode_message(MessageKind::text, common_words, 4); }, "decoded text above configured bound was accepted");
    require_error([&] { (void)encode_message(MessageKind::text, escaped, 1); }, "text encoder ignored configured byte limit");
    require_error([&] { (void)encode_message(MessageKind::text, std::span<const std::uint8_t>{}); },
                  "empty text message was accepted");
    const std::array<std::uint8_t, 2> invalid_raw{{0, 2}};
    require_error([&] { (void)encode_message(MessageKind::raw_bits, invalid_raw); },
                  "non-bit raw payload was accepted");
    const datapump::Bytes over_raw_limit(message_raw_bit_limit() + 1, 0);
    require_error([&] { (void)encode_message(MessageKind::raw_bits, over_raw_limit); },
                  "raw encoder ignored configured bit limit");
    require_error([&] { (void)encode_message(MessageKind::raw_bits, std::span<const std::uint8_t>{}); },
                  "empty raw message was accepted");
    require_error([&] { (void)encode_message(MessageKind::raw_bits, common, 257); },
                  "caller limit above hard cap was accepted");
}

// Reference the same vendored library in one uninterrupted call. A UI yield
// must never imply an XZ flush, dictionary reset, or extra on-air bytes.
datapump::Bytes uninterrupted_xz(std::span<const std::uint8_t> input) {
    struct Encoder {
        lzma_stream stream = LZMA_STREAM_INIT;
        ~Encoder() { lzma_end(&stream); }
    } encoder;
    lzma_options_lzma options{};
    require(!lzma_lzma_preset(&options, 9U | LZMA_PRESET_EXTREME), "XZ extreme preset unavailable");
    options.dict_size = static_cast<std::uint32_t>(std::max<std::size_t>(4096, input.size()));
    const lzma_filter filters[]{{LZMA_FILTER_LZMA2, &options}, {LZMA_VLI_UNKNOWN, nullptr}};
    auto& s = encoder.stream;
    require(lzma_stream_encoder(&s, filters, LZMA_CHECK_CRC64) == LZMA_OK, "XZ reference failed to initialize");
    datapump::Bytes result(lzma_stream_buffer_bound(input.size()));
    s.next_in = input.data();
    s.avail_in = input.size();
    s.next_out = result.data();
    s.avail_out = result.size();
    require(lzma_code(&s, LZMA_FINISH) == LZMA_STREAM_END && !s.avail_in, "XZ reference did not finish");
    result.resize(result.size() - s.avail_out);
    return result;
}

void check_xz_integrity() {
    using datapump::compression::decode_xz;
    using datapump::compression::encode_xz;
    using datapump::compression::XzCheck;
    using datapump::compression::XzStatus;
    const auto hex = [](std::string_view text) {
        const auto digit = [](char c) -> unsigned {
            if (c >= '0' && c <= '9') return static_cast<unsigned>(c - '0');
            if (c >= 'a' && c <= 'f') return static_cast<unsigned>(c - 'a' + 10);
            throw std::runtime_error("invalid XZ test fixture");
        };
        require(text.size() % 2 == 0, "odd XZ test fixture");
        datapump::Bytes bytes;
        for (std::size_t i = 0; i < text.size(); i += 2)
            bytes.push_back(static_cast<std::uint8_t>((digit(text[i]) << 4) | digit(text[i + 1])));
        return bytes;
    };
    // XZ Utils 5.8.1, printf 'matrix attachment\n' | xz -c --check=TYPE.
    const auto crc64 = hex("fd377a585a000004e6d6b44604c01612210116000000000000000000a751779e"
                           "0100116d6174726978206174746163686d656e740a0000003ec4bf518fae53a5"
                           "0001321212904f3e1fb6f37d010000000004595a");
    const auto crc32 = hex("fd377a585a0000016922de3604c01612210116000000000000000000a751779e"
                           "0100116d6174726978206174746163686d656e740a000000c24662fd00012e12"
                           "4fcd38d89042990d010000000001595a");
    const auto no_check = hex("fd377a585a000000ff12d94104c01612210116000000000000000000a751779e"
                              "0100116d6174726978206174746163686d656e740a00000000012a124b0854"
                              "bc06729e7a010000000000595a");
    const datapump::Bytes expected{'m','a','t','r','i','x',' ','a','t','t','a','c','h','m','e','n','t','\n'};
    const auto verify = [](std::span<const std::uint8_t> input, std::size_t limit) {
        XzCheck check(limit);
        for (unsigned i = 0; i < 4096; ++i) {
            const auto status = check.advance(input);
            if (status != XzStatus::checking) return status;
        }
        throw std::runtime_error("XZ verifier did not finish within step budget");
    };
    require(verify(crc64, expected.size()) == XzStatus::passed &&
            decode_xz(crc64, expected.size()) == expected, "CRC64 XZ fixture rejected");
    {
        XzCheck check(expected.size());
        XzStatus status = XzStatus::checking;
        for (unsigned i = 0; i < 4096 && status == XzStatus::checking; ++i) status = check.advance(crc64);
        require(status == XzStatus::passed && check.decoded_size() == expected.size(), "incorrect XZ decoded size");
    }
    require(verify(crc32, expected.size()) == XzStatus::corrupted &&
            verify(no_check, expected.size()) == XzStatus::corrupted, "non-CRC64 XZ accepted");
    require_error([&] { (void)decode_xz(crc32, expected.size()); }, "CRC32 XZ decoded");
    require_error([&] { (void)decode_xz(no_check, expected.size()); }, "unchecked XZ decoded");

    auto corrupt = crc64;
    corrupt[48] ^= 1; // Block check, after compressed data and alignment.
    require(verify(corrupt, expected.size()) == XzStatus::corrupted, "corrupt XZ check accepted");
    require_error([&] { (void)decode_xz(corrupt, expected.size()); }, "corrupt XZ decoded");
    corrupt = crc64;
    corrupt.pop_back();
    require(verify(corrupt, expected.size()) == XzStatus::corrupted, "truncated XZ accepted");
    require_error([&] { (void)decode_xz(corrupt, expected.size()); }, "truncated XZ decoded");
    for (const std::size_t padding : {std::size_t{1}, std::size_t{4}}) {
        corrupt = crc64;
        corrupt.insert(corrupt.end(), padding, 0);
        require(verify(corrupt, expected.size()) == XzStatus::corrupted, "trailing XZ padding accepted");
    }
    corrupt = crc64;
    corrupt.push_back(0x7f);
    require(verify(corrupt, expected.size()) == XzStatus::corrupted, "trailing XZ garbage accepted");
    corrupt = crc64;
    corrupt.insert(corrupt.end(), crc64.begin(), crc64.end());
    require(verify(corrupt, expected.size() * 2) == XzStatus::corrupted, "concatenated XZ accepted");
    require_error([&] { (void)decode_xz(corrupt, expected.size() * 2); }, "concatenated XZ decoded");
    require(verify(crc64, expected.size() - 1) == XzStatus::limited, "XZ output limit ignored");
    require_error([&] { (void)decode_xz(crc64, expected.size() - 1); }, "oversized XZ decoded");
    require(verify({}, 0) == XzStatus::corrupted, "empty input accepted as XZ");
    require_error([&] { (void)decode_xz({}, 0); }, "empty input decoded as XZ");

    const auto empty = encode_xz({}, 4096);
    require(decode_xz(empty, 0).empty(), "empty XZ did not round trip");
    require_error([&] { (void)encode_xz(expected, 1); }, "XZ encoder ignored output limit");
    const auto encoded = encode_xz(expected, 4096);
    constexpr std::array<std::uint8_t, 6> magic{0xfd, '7', 'z', 'X', 'Z', 0};
    require(encoded.size() >= 8 && std::equal(magic.begin(), magic.end(), encoded.begin()) &&
            encoded[7] == 4 && decode_xz(encoded, expected.size()) == expected, "encoder did not produce CRC64 XZ");
    const auto outer = encode_xz(encoded, 4096);
    require(decode_xz(outer, encoded.size()) == encoded, "nested XZ was recursively decoded");

    // The local file quota applies before XZ. Even incompressible input
    // at that boundary must fit, including the separate container overhead.
    datapump::Bytes data(private_file_limit);
    std::uint32_t state = 0x12345678U;
    for (auto& byte : data) {
        state = state * 1664525U + 1013904223U;
        byte = static_cast<std::uint8_t>(state >> 24);
    }
    const auto large = encode_xz(data, private_xz_limit);
    require(large.size() > private_file_limit, "boundary fixture no longer exercises XZ expansion");
    require(large == uninterrupted_xz(data), "incremental compression changed an incompressible file");
    // Reuse data across many scheduling slices. Resetting the dictionary
    // between slices would lose the distant matches in this file.
    auto repeated = datapump::Bytes(data.begin(), data.begin() + 32771);
    for (int i = 0; i < 7; ++i) repeated.insert(repeated.end(), data.begin(), data.begin() + 32771);
    const auto dense = encode_xz(repeated, private_xz_limit);
    require(dense.size() < repeated.size() / 4 && dense == uninterrupted_xz(repeated),
            "incremental compression lost long-distance matches or increased airtime");
    XzCheck check(data.size());
    require(check.advance(large) == XzStatus::checking, "large XZ did not yield");
    XzStatus status = XzStatus::checking;
    for (unsigned i = 0; i < 4096 && status == XzStatus::checking; ++i) status = check.advance(large);
    require(status == XzStatus::passed && check.decoded_size() == data.size() &&
            decode_xz(large, data.size()) == data, "incremental XZ round trip failed");
}

datapump::Crypto test_key();

void check_private_message_codec() {
    const auto key = [] {
        std::array<std::uint8_t, 64> serpent{}, aes{};
        for (std::size_t i = 0; i < serpent.size(); ++i) {
            serpent[i] = static_cast<std::uint8_t>(i + 17);
            aes[i] = static_cast<std::uint8_t>(231 - i);
        }
        return datapump::Crypto::from_independent_roots(serpent, aes);
    }();
    const auto other_key = test_key();
    // Independent fixtures for the two wire encodings. Text uses ones to
    // finish its last word. Attachments use a single 1 followed by zeros.
    const auto pack_bits = [](std::span<const std::uint8_t> bits, bool ones) {
        std::vector<std::uint16_t> result((bits.size() + 9) / 10, 0);
        for (std::size_t i = 0; i < bits.size(); ++i)
            result[i / 10] |= static_cast<std::uint16_t>(bits[i] << (9 - i % 10));
        if (ones && bits.size() % 10)
            result.back() |= static_cast<std::uint16_t>((1U << (10 - bits.size() % 10)) - 1U);
        return result;
    };
    const auto attachment_words = [&](std::span<const std::uint8_t> source) {
        datapump::Bytes bits;
        bits.reserve(source.size() * 8 + 1);
        for (const auto byte : source)
            for (int shift = 7; shift >= 0; --shift) bits.push_back((byte >> shift) & 1U);
        bits.push_back(1);
        return pack_bits(bits, false);
    };
    const auto round_trip = [&](const PrivateMessage& message) {
        const auto words = encode_private_message(message, key);
        require(words.size() == private_message_word_count(message.text, message.filename, message.xz_file.size()),
                "private editor airtime estimate does not match encoded word count");
        require(!words.empty() && words.size() <= private_word_limit, "private message exceeded word bound");
        require(decode_private_message(words, key) == message, "private message round trip failed");
        return words;
    };

    const auto public_key = datapump::Crypto::amateur();
    const PrivateMessage text{{'t', 'e', 'x', 't', 0, 0xff}, {}, {}};
    const auto words = round_trip(text);
    require(words == encode_message(MessageKind::text, text.text) && !private_message_prefix(words),
            "short private text acquired framing");
    require_error([&] { (void)decode_private_message(words, public_key); }, "public key decoded private message");
    require_error([&] { (void)encode_private_message(text, public_key); }, "public key encoded private message");
    require(words == encode_private_message(text, other_key) && decode_private_message(words, other_key) == text,
            "logical DATA codec unexpectedly depended on private key");
    require(!private_message_prefix({}), "empty words recognized as attachment");
    const auto call = round_trip(PrivateMessage{{'a','b','3','p','i'}, {}, {}});
    require(call == std::vector<std::uint16_t>{0x3ec}, "private callsign acquired framing");

    // Include arbitrary binary bytes, trailing zeros and lengths above the
    // ordinary public text limit. No length or other frame is added.
    for (const std::size_t n : {std::size_t{1}, std::size_t{5}, std::size_t{63}, std::size_t{64},
                                std::size_t{65}, std::size_t{127}, std::size_t{256}}) {
        PrivateMessage sample{datapump::Bytes(n), {}, {}};
        for (std::size_t i = 0; i < n; ++i) sample.text[i] = static_cast<std::uint8_t>(i * 73U + 0xf9U);
        sample.text.back() = 0;
        const auto encoded = round_trip(sample);
        require(encoded == pack_bits(datapump::compression::encode_short_bits(sample.text), true) &&
                !private_message_prefix(encoded), "private text differs from canonical dictionary words");
    }
    constexpr std::string_view literal = "#ATTACHMENT### note.txt ###ATTACHMENT# ordinary text";
    const PrivateMessage marker_text{{literal.begin(), literal.end()}, {}, {}};
    const auto marker_text_words = round_trip(marker_text);
    require(!private_message_prefix(marker_text_words), "dictionary text mistaken for raw attachment");
    // These dictionary tokens pack to exactly the 120-bit raw file prefix.
    // The existing five-bit substitution must still be impossible in text.
    constexpr std::string_view spelling = "knwa3w3wwawnwcn3a3ngwknknknk ";
    const datapump::Bytes collision_text(spelling.begin(),spelling.end());
    const auto collision = encode_message(MessageKind::text, collision_text, 256);
    require(private_message_prefix(collision) && collision.size()==12, "missing private prefix collision fixture");
    const auto escaped = round_trip(PrivateMessage{collision_text, {}, {}});
    require(escaped.size() == collision.size() && !private_message_prefix(escaped) &&
            escaped.front() == 0x3ed && std::equal(escaped.begin()+1,escaped.end(),collision.begin()+1),
            "literal marker collision changed the dictionary word count or selected a file");
    auto adjacent_text = escaped;
    adjacent_text.front() = call.front();
    constexpr std::string_view neighboring = "ab3pi 33a3a 3 ycn3a3ngwknknknk ";
    require(round_trip(PrivateMessage{{neighboring.begin(), neighboring.end()}, {}, {}}) == adjacent_text,
            "private marker handling mistook the adjacent callsign for an attachment escape");
    require_error([&] { (void)decode_message(MessageKind::text, escaped); }, "reserved prefix became ordinary text");
    auto near_collision=escaped;
    near_collision.back()^=1;
    require_error([&] { (void)decode_private_message(near_collision,key); }, "partial collision escape accepted");

    // The packing layer treats a prepared stream as opaque, including
    // malformed bodies. XZ validation happens only after physical closure.
    // The marker is raw ASCII at byte zero. The five consecutive lengths
    // exercise every byte/word alignment, including a whole padding word.
    const auto marker = datapump::attachment::marker("sample.bin");
    for (std::size_t n = 0; n < 5; ++n) {
        PrivateMessage file{{}, "sample.bin", datapump::Bytes(n, 0)};
        const auto encoded = round_trip(file);
        datapump::Bytes source(marker.begin(), marker.end());
        source.insert(source.end(), file.xz_file.begin(), file.xz_file.end());
        require(encoded == attachment_words(source) && private_message_prefix(encoded),
                "attachment marker, raw bytes or terminal padding changed");
        require(encoded.size() == (source.size() * 8 + 10) / 10, "attachment added unexpected overhead");
    }
    const PrivateMessage file{{}, "sample.bin", {0, 1, 127, 128, 255, 0, 0}};
    const auto file_words = round_trip(file);
    auto bad_padding = file_words;
    bad_padding.back() = 0;
    require_error([&] { (void)decode_private_message(bad_padding, key); }, "missing terminal padding accepted");
    // A bad initial basename is replaced without scanning the opaque payload
    // for another marker.
    std::string invalid = "#ATTACHMENT### ../bad ###ATTACHMENT# " + datapump::attachment::marker("later.bin");
    const auto invalid_words = attachment_words(datapump::Bytes(invalid.begin(), invalid.end()));
    const auto invalid_file = decode_private_message(invalid_words, key);
    const auto nested_source = datapump::attachment::marker("later.bin");
    require(invalid_file.filename == "received.bin" &&
            invalid_file.xz_file == datapump::Bytes(nested_source.begin(), nested_source.end()),
            "unsafe initial basename discarded or rescanned attachment bytes");
    const auto nested_marker = datapump::attachment::marker("other.bin");
    auto nested = file;
    nested.xz_file.insert(nested.xz_file.end(), nested_marker.begin(), nested_marker.end());
    nested.xz_file.insert(nested.xz_file.end(), {0, 0xff, 0});
    round_trip(nested); // A later marker is file content.
    auto changed = file;
    changed.xz_file[4] ^= 1;
    require(decode_private_message(encode_private_message(changed, key), key) == changed,
            "same-length file change was not preserved");
    require_error([&] { (void)decode_private_message(file_words, public_key); }, "public key decoded attachment");
    auto invalid_word = file_words;
    invalid_word.back() |= 0x400;
    require_error([&] { (void)decode_private_message(invalid_word, key); }, "non-10-bit private word accepted");
    // Construct an older or hostile sender's wire marker directly. The local
    // encoder rejects this name, while the receiver keeps the opaque bytes.
    const std::string unicode_source = "#ATTACHMENT### caf\xc3\xa9.bin ###ATTACHMENT# ";
    datapump::Bytes unicode_bytes(unicode_source.begin(),unicode_source.end());
    const datapump::Bytes unicode_payload{0,1,0xff,0,0};
    unicode_bytes.insert(unicode_bytes.end(),unicode_payload.begin(),unicode_payload.end());
    const auto received_unicode = decode_private_message(attachment_words(unicode_bytes),key);
    require(received_unicode.filename == "received.bin" && received_unicode.xz_file == unicode_payload,
            "unsafe UTF-8 filename changed the file payload");
    round_trip(PrivateMessage{{}, std::string(255, 'a'), {}});

    require_error([&] { (void)encode_private_message(PrivateMessage{{'a'}, "sample.bin", {1}}, key); },
                  "caption and attachment accepted together");
    require_error([&] { (void)private_message_word_count(datapump::Bytes{'a'}, "sample.bin", 1); },
                  "caption and attachment accepted by airtime estimate");
    require_error([&] { (void)encode_private_message(PrivateMessage{{'a'}, {}, {1}}, key); },
                  "unnamed private file accepted");
    for (const auto& name : {std::string("../file"), std::string("dir/file"), std::string("dir\\file"),
                             std::string("."), std::string(".."), std::string("a\0b", 3),
                             std::string("a\nb"), std::string("\xff"), std::string(256, 'a'),
                             std::string("caf\xc3\xa9.bin"),std::string("a b"),std::string("NUL.txt"),
                             std::string(".hidden"),std::string("trailing.")}) {
        require_error([&] { (void)encode_private_message(PrivateMessage{{}, name, {1}}, key); },
                      "invalid private filename accepted");
    }

    // Text and files have independent bounds.
    {
        PrivateMessage maximum{datapump::Bytes(private_text_limit, 0xff), {}, {}};
        round_trip(maximum);
        maximum.text.push_back('a');
        require_error([&] { (void)encode_private_message(maximum, key); }, "oversized private text accepted");
    }
    {
        auto empty = prepare_private_file("empty", {});
        require(!empty.xz_file.empty() && restore_private_file(decode_private_message(round_trip(empty), key)).empty(),
                "empty file omitted its XZ layer");
        const auto nested = prepare_private_file("original.xz", empty.xz_file);
        require(restore_private_file(decode_private_message(round_trip(nested), key)) == empty.xz_file,
                "Matrix inspected or removed the original XZ archive");
        datapump::Bytes original(private_file_limit);
        for (std::size_t i = 0; i < original.size(); ++i) original[i] = static_cast<std::uint8_t>(i);
        const auto maximum = prepare_private_file("max.bin", original);
        require(maximum.xz_file.size() < original.size() &&
                restore_private_file(decode_private_message(round_trip(maximum), key)) == original,
                "maximum private file did not compress and restore");
        original.push_back(0);
        require_error([&] { (void)prepare_private_file("max.bin", original); }, "oversized private file accepted");
        require_error([&] { (void)private_message_word_count({}, "max.bin", private_xz_limit + 1); },
                      "oversized XZ source accepted");
    }
}

struct Fingerprints {
    std::uint32_t fnv32 = 2166136261U;
    std::uint64_t fnv64 = 14695981039346656037ULL;

    void byte(std::uint8_t value) {
        fnv32 = (fnv32 ^ value) * 16777619U;
        fnv64 = (fnv64 ^ value) * 1099511628211ULL;
    }

    void u16(std::uint16_t value) {
        byte(static_cast<std::uint8_t>(value >> 8));
        byte(static_cast<std::uint8_t>(value));
    }

    void u32(std::uint32_t value) {
        for (int shift = 24; shift >= 0; shift -= 8) byte(static_cast<std::uint8_t>(value >> shift));
    }

    void u64(std::uint64_t value) {
        for (int shift = 56; shift >= 0; shift -= 8) byte(static_cast<std::uint8_t>(value >> shift));
    }
};

// Hash bytes in this order: version string and NUL, epoch, ordinal, copy and
// hold counts, signed nominal shift as its uint32 two's-complement value,
// hopping and pool bytes, fixed base-grid and hop geometry, configured pool bounds,
// word mask, hop count and signed hop bytes, tone count, then each tone's
// symbol, phase, and all 1,024 position entries. Every multi-byte integer is
// serialized big-endian before feeding standard FNV-1a 32- and 64-bit hashes.
Fingerprints fingerprint(const Profile& profile, const Schedule& schedule) {
    Fingerprints hash;
    constexpr std::string_view version = "MatrixFSK-wire-vector-v1";
    for (const auto character : version) hash.byte(static_cast<std::uint8_t>(character));
    hash.byte(0);
    hash.u64(profile.epoch);
    hash.u64(schedule.ordinal);
    hash.u32(profile.copies);
    hash.u32(profile.cells_per_tone);
    hash.u32(static_cast<std::uint32_t>(profile.nominal_shift_hz));
    hash.byte(profile.hopping ? 1 : 0);
    hash.byte(static_cast<std::uint8_t>(profile.position_pool));
    hash.u32(sample_rate);
    hash.u32(cell_samples);
    hash.u32(grid_center_hz);
    hash.u32(static_cast<std::uint32_t>(first_bin));
    hash.u32(grid_positions);
    hash.u32(static_cast<std::uint32_t>(spacing_hz * 4.0f));
    hash.u32(hop_samples);
    hash.u32(hop_quiet_samples);
    hash.u32(hop_ramp_samples);
    hash.u32(static_cast<std::uint32_t>(profile.position_begin()));
    hash.u32(static_cast<std::uint32_t>(profile.position_count()));
    hash.u16(schedule.word_mask);
    hash.u32(static_cast<std::uint32_t>(schedule.hop_shift_bins.size()));
    for (const auto shift : schedule.hop_shift_bins) hash.byte(static_cast<std::uint8_t>(shift));
    hash.u32(static_cast<std::uint32_t>(schedule.tones.size()));
    for (const auto& tone : schedule.tones) {
        hash.byte(tone.symbol);
        hash.byte(tone.phase_quarters);
        for (const auto position : tone.position) hash.u16(position);
    }
    return hash;
}

struct VectorCase {
    std::string_view name;
    Profile profile;
    std::uint64_t ordinal;
    std::uint16_t payload;
    std::uint32_t expected_fnv32;
    std::uint64_t expected_fnv64;
    std::uint16_t expected_word_mask;
    std::array<std::uint16_t, 6> selected_tone_indices;
    std::array<std::uint16_t, 6> expected_positions;
    std::array<std::uint8_t, 6> expected_symbols;
    std::array<std::uint8_t, 6> expected_phases;
};

datapump::Crypto test_key() {
    std::array<std::uint8_t, 64> serpent{};
    std::array<std::uint8_t, 64> aes{};
    for (std::size_t index = 0; index < serpent.size(); ++index) {
        serpent[index] = static_cast<std::uint8_t>(0x21U + index * 3U);
        aes[index] = static_cast<std::uint8_t>(0xe7U - index * 5U);
    }
    return datapump::Crypto::from_independent_roots(serpent, aes);
}

void check_vector(const VectorCase& test, const datapump::Crypto& key,
                  std::optional<std::uint64_t> opening = {}) {
    const auto schedule = opening ? make_utc_opening_schedule(test.profile, key, *opening) :
                                    make_schedule(test.profile, key, test.ordinal);
    const auto opening_matches = test.profile.utc_uniform_calendar() ? !schedule.utc_opening : schedule.utc_opening == opening;
    require(schedule.ordinal == test.ordinal && opening_matches,
            std::string(test.name) + " opening index or logical word address changed");
    const auto actual = fingerprint(test.profile, schedule);
    require(actual.fnv32 == test.expected_fnv32, std::string(test.name) + " FNV-1a 32-bit fingerprint changed");
    require(actual.fnv64 == test.expected_fnv64, std::string(test.name) + " FNV-1a 64-bit fingerprint changed");
    require(schedule.word_mask == test.expected_word_mask, std::string(test.name) + " payload whitening mask changed");

    const auto coded_word = static_cast<std::uint16_t>(test.payload ^ schedule.word_mask);
    for (std::size_t index = 0; index < test.selected_tone_indices.size(); ++index) {
        const auto tone_index = test.selected_tone_indices[index];
        require(tone_index < schedule.tones.size(), std::string(test.name) + " selected tone is out of range");
        const auto& tone = schedule.tones[tone_index];
        require(tone.position[coded_word] == test.expected_positions[index], std::string(test.name) + " selected payload tone position changed");
        require(tone.symbol == test.expected_symbols[index], std::string(test.name) + " selected coded symbol changed");
        require(tone.phase_quarters == test.expected_phases[index], std::string(test.name) + " selected keyed phase changed");
        require(test.profile.contains_position(tone.position[coded_word]),
                std::string(test.name) + " selected tone escaped the configured position pool");
    }
}

void check_utc_opening(const datapump::Crypto& key) {
    using namespace std::chrono_literals;
    constexpr auto unix_time = UtcTime{std::chrono::milliseconds{1'800'000'000'000LL}};
    constexpr auto start = unix_time + 2s;
    constexpr std::uint64_t first_opening = 900'000'001;
    constexpr std::uint64_t second_opening = first_opening + 1;
    require(utc_opening_address(start) == first_opening && utc_opening_time(first_opening) == start &&
            utc_opening_time(second_opening) == start + 2s,
            "Matrix opening did not use the exact even UTC index");
    require(utc_candidate_openings(start + 6s, start + 6s) == UtcAddressRange{first_opening, 7} &&
            utc_candidate_openings(start - 6s, start - 6s) == UtcAddressRange{first_opening - 6, 7} &&
            utc_candidate_openings(start + 6s + 1ns, start + 6s + 1ns) == UtcAddressRange{second_opening, 6} &&
            utc_candidate_openings(start + 6s, start + 8s) == UtcAddressRange{first_opening, 8},
            "Matrix opening search lost an exact ±6 s boundary or included an off-grid start");
    constexpr UtcArrivalWindow lunar{2564ms - 25ms, 2564ms + 165ms};
    const auto lower = start + lunar.earliest, upper = start + lunar.latest;
    require(utc_candidate_openings(lower, lower, lunar) == UtcAddressRange{first_opening, 1} &&
            utc_candidate_openings(upper, upper, lunar) == UtcAddressRange{first_opening, 1} &&
            !utc_candidate_openings(lower - 1ns, lower - 1ns, lunar).count &&
            !utc_candidate_openings(upper + 1ns, upper + 1ns, lunar).count &&
            !utc_candidate_openings(UtcTime{}, UtcTime{}, lunar).count &&
            !utc_candidate_addresses(UtcTime{}, UtcTime{}, 2s, lunar).count &&
            utc_candidate_addresses(lower, lower, 2s, lunar) == UtcAddressRange{first_opening - 1, 2} &&
            utc_candidate_word_points(lower, lower, 2s, max_utc_candidates, lunar) == UtcAddressRange{first_opening, 1},
            "Guided Matrix UTC dates lost an inclusive edge or confused a key bucket with an exact instant");
    const auto last_opening = static_cast<std::uint64_t>(UtcTime::max().time_since_epoch() / utc_data_start_period);
    const auto last_range = utc_candidate_openings(UtcTime::max(), UtcTime::max());
    require(utc_candidate_openings(UtcTime{}, UtcTime{}) == UtcAddressRange{0, 4} &&
            last_range.first + last_range.count - 1 == last_opening &&
            utc_opening_time(last_range.first) >= UtcTime::max() - 6s &&
            utc_opening_time(last_range.first - 1) < UtcTime::max() - 6s,
            "Matrix opening search did not clip to the representable time range");

    const auto rejects = [](auto&& operation) {
        try { operation(); } catch (const std::exception&) { return true; }
        return false;
    };
    require(rejects([&] { (void)utc_opening_address(start + 1ns); }) &&
            rejects([&] { (void)utc_opening_time(last_opening + 1); }) &&
            rejects([&] { (void)utc_candidate_openings(start, start + 4s); }) &&
            rejects([&] { (void)make_utc_opening_schedule(Profile{}, key, first_opening); }),
            "Matrix accepted an invalid opening index or oversized opening menu");

    const Profile profile{.nominal_shift_hz = -30, .epoch = 0x1020304050607080ULL, .address_mode = AddressMode::utc};
    constexpr std::uint64_t q = 175'781'250;
    require(utc_address_for(start, profile.utc_slot()) == q && utc_address_for(start + 2s, profile.utc_slot()) == q,
            "Matrix restart fixture no longer places both openings in one logical bucket");
    check_vector({"first opening at q", profile, q, 0x16d, 0xed18ce70U, 0x9008b6bb077ffd50ULL, 0x010a,
                  {0, 1, 7, 16, 31, 63}, {313, 176, 259, 40, 135, 299}, {9, 3, 8, 21, 12, 6}, {3, 1, 0, 0, 2, 1}},
                 key, first_opening);
    check_vector({"restarted opening at q", profile, q, 0x16d, 0x00d1e38eU, 0x56c5fa332d08574eULL, 0x00f8,
                  {0, 1, 7, 16, 31, 63}, {276, 202, 318, 208, 198, 31}, {15, 30, 16, 31, 9, 18}, {1, 1, 3, 1, 1, 2}},
                 key, second_opening);
    check_vector({"continuation at q", profile, q, 0x16d, 0x296c79beU, 0xdbf97be5637a3d7eULL, 0x02ef,
                  {0, 1, 7, 16, 31, 63}, {268, 82, 138, 308, 40, 275}, {27, 14, 16, 19, 21, 5}, {2, 3, 0, 0, 2, 2}}, key);
}

void check_utc_addressing(const datapump::Crypto& key) {
    using namespace std::chrono_literals;
    constexpr auto unix_time = UtcTime{std::chrono::milliseconds{1'800'000'000'000LL}};
    constexpr auto transmit_start = unix_time + 2s;
    require(utc_data_start_period == 2s &&
            utc_data_start_at_or_after(unix_time - 1ns) == unix_time &&
            utc_data_start_at_or_after(unix_time) == unix_time &&
            utc_data_start_at_or_after(unix_time + 1ns) == transmit_start &&
            utc_data_start_at_or_after(UtcTime{}) == UtcTime{},
            "Matrix first DATA did not round up to the next even UTC second");

    constexpr auto word_duration = Profile{}.utc_slot();
    constexpr std::uint64_t address = 175'781'250;
    require(word_duration == 10240ms && utc_address_time(address, word_duration) == unix_time &&
            utc_address_for(unix_time - 1ns, word_duration) == address - 1 &&
            utc_address_for(unix_time, word_duration) == address &&
            utc_address_for(transmit_start, word_duration) == address &&
            utc_address_for(transmit_start + word_duration, word_duration) == address + 1,
            "Matrix UTC bucket did not floor the off-grid start or advance one address per word");

    const auto late_capture = utc_candidate_addresses(transmit_start + 6s, transmit_start + 6s, word_duration);
    const auto early_capture = utc_candidate_addresses(transmit_start - 6s, transmit_start - 6s, word_duration);
    require(late_capture.first == address && late_capture.count == 2 &&
            early_capture.first == address - 1 && early_capture.count == 2,
            "Matrix UTC search excluded a partially intersected bucket at the exact clock limit");
    const auto past_bucket = utc_address_time(address + 1, word_duration) + 6s;
    const auto outside = utc_candidate_addresses(past_bucket, past_bucket, word_duration);
    require(outside.first == address + 1, "Matrix UTC search admitted a bucket wholly outside its clock range");
    const auto first_range = utc_candidate_addresses(UtcTime{}, UtcTime{}, word_duration);
    const auto last_range = utc_candidate_addresses(UtcTime::max(), UtcTime::max(), word_duration);
    const auto last_address = utc_address_for(UtcTime::max(), word_duration);
    const auto last_first_edge = utc_address_time(last_range.first, word_duration);
    require(first_range.first == 0 && first_range.count == 1 &&
            last_range.first + last_range.count - 1 == last_address &&
            last_first_edge <= UtcTime::max() - 6s &&
            (UtcTime::max() - 6s) - last_first_edge < word_duration,
            "Matrix UTC search did not clamp to the representable time range");

    const auto rejects = [](auto&& operation) {
        try { operation(); } catch (const std::exception&) { return true; }
        return false;
    };
    constexpr auto shortest = Profile{.copies = 1, .waveform = Waveform::fast_62}.utc_key_slot();
    const auto broad = utc_candidate_addresses(transmit_start + 6s, transmit_start + 6s, shortest);
    require(broad.count > 16 && broad.count <= max_utc_candidates,
            "Matrix shortest word did not widen its UTC address menu");
    require(rejects([&] { (void)utc_data_start_at_or_after(UtcTime{} - 1ns); }) &&
            rejects([&] { (void)utc_data_start_at_or_after(UtcTime::max()); }) &&
            rejects([&] { (void)utc_address_for(UtcTime{} - 1ns, word_duration); }) &&
            rejects([&] { (void)utc_address_for(unix_time, 0ns); }) &&
            rejects([&] { (void)utc_address_time(last_address + 1, word_duration); }) &&
            rejects([&] { (void)utc_candidate_addresses(unix_time + 1ns, unix_time, word_duration); }) &&
            rejects([&] { (void)utc_candidate_addresses(unix_time, unix_time + 25s, shortest); }),
            "Matrix accepted an invalid UTC time or candidate range");

    Profile profile;
    require(profile.address_step() == 1, "Matrix explicit ordinal calendar changed its step");
    profile.address_mode = AddressMode::utc;
    profile.epoch = 0x1020304050607080ULL;
    profile.nominal_shift_hz = -30;
    require(profile.address_step() == 1, "Matrix UTC flat waveform did not advance by one word");
    auto held = profile;
    held.cells_per_tone = 3;
    require(held.utc_slot() == 3 * word_duration && held.address_step() == 1,
            "Matrix UTC word duration does not include held cells");
    profile.hopping = true;
    require(profile.utc_slot() == 12800ms && profile.address_step() == 1,
            "Matrix UTC word duration does not include hopping guard time");
    const auto hop_address = utc_address_for(transmit_start, profile.utc_slot());
    const VectorCase utc_vector{"UTC hopping", profile, hop_address, 0x16d, 0x92318829U, 0x3f38b29486df5429ULL,
        0x0096, {0, 1, 7, 16, 31, 63}, {114, 155, 130, 177, 65, 78}, {26, 5, 22, 14, 25, 29}, {2, 2, 3, 2, 3, 2}};
    check_vector(utc_vector, key);
    require(make_schedule(profile, key, hop_address + 1).word_mask == 0x01bb,
            "Matrix UTC payload mask did not advance with the next DATA block");
    auto alternate = profile;
    alternate.address_mode = AddressMode::ordinal;
    require(make_schedule(alternate, key, hop_address).word_mask == 0x0102,
            "Matrix UTC and explicit ordinal masks share an address domain");
    alternate = profile;
    alternate.copies = 4;
    require(make_schedule(alternate, key, hop_address).word_mask == 0x031e,
            "Matrix UTC payload mask did not distinguish waveform geometry");
}

void check_utc_uniform_cadence(const datapump::Crypto& key) {
    using namespace std::chrono_literals;
    constexpr auto start = UtcTime{std::chrono::milliseconds{1'800'000'000'000LL}};
    constexpr Profile fastest{.copies = 1, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    constexpr Profile repeated{.copies = 3, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    constexpr Profile five{.copies = 5, .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    constexpr Profile repeated_slow{.copies = 3, .address_mode = AddressMode::utc, .waveform = Waveform::fast_31};
    constexpr Profile held{.cells_per_tone = 3, .address_mode = AddressMode::utc, .waveform = Waveform::fast_31};
    constexpr Profile wide{.nominal_shift_hz = -30, .epoch = 0x1020304050607080ULL,
                           .address_mode = AddressMode::utc, .waveform = Waveform::wide_125};
    static_assert(fastest.utc_slot() == 512ms && fastest.utc_key_slot() == 512ms && fastest.address_step() == 1 &&
                  repeated.utc_slot() == 1536ms && repeated.utc_key_slot() == 1536ms && repeated.address_step() == 1 &&
                  repeated.utc_opening_period() == 1536ms && five.utc_opening_period() == 2560ms &&
                  five.utc_key_slot() == 2560ms && five.address_step() == 1 &&
                  repeated_slow.utc_opening_period() == 3072ms && repeated_slow.utc_key_slot() == 3072ms &&
                  repeated_slow.address_step() == 1 &&
                  held.utc_slot() == 6144ms && held.utc_key_slot() == 2048ms && held.address_step() == 3 &&
                  wide.utc_slot() == 4096ms && wide.utc_key_slot() == 2048ms && wide.address_step() == 2);
    constexpr auto opening_period = wide.utc_opening_period();
    const auto opening = utc_opening_address(start, opening_period);
    require(opening_period == 2048ms && utc_opening_time(opening, opening_period) == start &&
            utc_data_start_at_or_after(start - 1ns, opening_period) == start &&
            utc_data_start_at_or_after(start + 1ns, opening_period) == start + 2048ms,
            "Matrix compact opening did not use exact 2.048 s UTC alignment");

    for (const auto& profile : {fastest, repeated, five, repeated_slow, held, wide}) {
        const auto duration = profile.utc_slot();
        const auto slot = profile.utc_key_slot();
        const auto first_start = utc_data_start_at_or_after(start, profile.utc_opening_period());
        const auto previous = utc_transmit_word_address(profile, first_start, 0);
        for (std::size_t word = 1; word <= 64; ++word) {
            const auto next = utc_transmit_word_address(profile, first_start, word);
            require(next == previous + word * profile.address_step() &&
                    utc_address_time(next, slot) == first_start + word * duration,
                    "Matrix compact DATA cadence left the exact UTC key lattice");
        }
    }

    const auto restart = start + opening_period;
    require(utc_address_for(start, wide.utc_slot()) == utc_address_for(restart, wide.utc_slot()),
            "Matrix compact restart fixture no longer shares a full-word bucket");
    const auto first = make_utc_opening_schedule(wide, key, opening);
    const auto restarted = make_utc_opening_schedule(wide, key, utc_opening_address(restart, opening_period));
    require(!first.utc_opening && !restarted.utc_opening && first.ordinal + 1 == restarted.ordinal &&
            first.word_mask == 0x00d1 && restarted.word_mask == 0x03cf,
            "Matrix compact restart reused the canceled opening's key");
    const auto slot = fastest.utc_key_slot();
    const auto ordinal = utc_transmit_word_address(fastest, start, 0);
    const auto intersect = utc_candidate_word_points(start + 6s, start + 6s, slot);
    const auto beyond = utc_candidate_word_points(start + 6s + 1ns, start + 6s + 1ns, slot);
    const auto at_epoch = utc_candidate_word_points(UtcTime{}, UtcTime{}, slot);
    require(intersect.first == ordinal && beyond.first == ordinal + 1 && at_epoch.first == 0,
            "Matrix compact candidate search admitted a bucket without its exact point");

    const auto last_opening = utc_opening_time(UtcTime::max().time_since_epoch() / opening_period, opening_period);
    const auto last_word = static_cast<std::size_t>((UtcTime::max() - last_opening) / fastest.utc_slot());
    require(utc_address_time(utc_transmit_word_address(fastest, last_opening, last_word), slot) <= UtcTime::max(),
            "Matrix compact word rejected its final representable onset");
    try {
        (void)utc_transmit_word_address(fastest, last_opening, last_word + 1);
        require(false, "Matrix compact word accepted an overflowing transmit onset");
    } catch (const std::overflow_error&) {}
    try {
        (void)utc_transmit_word_address(fastest, start + 1ns, 0);
        require(false, "Matrix compact word accepted an off-grid opening");
    } catch (const std::invalid_argument&) {}
}

void check_utc_compatible_periods(const datapump::Crypto& key) {
    using namespace std::chrono_literals;
    constexpr auto instant = UtcTime{std::chrono::milliseconds{1'800'000'000'000LL}} + 1ns;
    constexpr Profile fallback{.copies = 7, .nominal_shift_hz = -30, .epoch = 0x1020304050607080ULL,
                               .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    static_assert(fallback.utc_uniform_calendar() && !fallback.utc_exact_calendar() &&
                  fallback.utc_slot() == 3584ms && fallback.utc_opening_period() == 2s &&
                  fallback.utc_key_slot() == 2s && fallback.address_step() == 1);
    const auto start = utc_data_start_at_or_after(instant, fallback.utc_opening_period());
    constexpr std::array<std::uint64_t, 9> baseline_addresses{
        900'000'001, 900'000'002, 900'000'004, 900'000'006, 900'000'008, 900'000'009,
        900'000'011, 900'000'013, 900'000'015};
    for (std::size_t word = 0; word < baseline_addresses.size(); ++word)
        require(utc_transmit_word_address(fallback, start, word) == baseline_addresses[word],
                "Matrix compact fallback changed the v6 cadence");
    const VectorCase v6{"62.5 Hz seven-copy v6 fallback", fallback, baseline_addresses[0], 0x16d,
        0x0b671b2eU, 0xf535bc89052ce7aeULL, 0x00b0, {0, 1, 7, 16, 31, 223},
        {188, 181, 173, 181, 166, 185}, {19, 21, 29, 13, 27, 4}, {3, 1, 2, 2, 0, 1}};
    check_vector(v6, key, utc_opening_address(start, fallback.utc_opening_period()));
    check_vector(v6, key);

    for (const auto waveform : supported_waveforms) {
        if (waveform == Waveform::standard || waveform == Waveform::sub9) continue;
        for (unsigned copies = 1; copies <= 64; ++copies) {
            for (unsigned hold = 1; hold <= 32; ++hold) {
                const Profile profile{.copies = copies, .cells_per_tone = hold,
                                      .address_mode = AddressMode::utc, .waveform = waveform};
                const auto duration = profile.utc_slot();
                const auto slot = profile.utc_key_slot();
                const auto period = profile.utc_opening_period();
                const auto base_slot = duration >= 2s ? 2s : duration >= 1s ? 1s : 500ms;
                require(slot >= base_slot && slot <= duration,
                        "Matrix compatible calendar increased the key density or skipped a physical word");
                if (hold == 1 && (copies & (copies - 1)) == 0)
                    require(period <= max_automatic_utc_opening_period,
                            "Matrix automatic profile exceeds the opening-period limit");
                if (profile.utc_exact_calendar()) {
                    require(period % slot == 0ns && duration % slot == 0ns &&
                            profile.address_step() * slot == duration,
                            "Matrix exact key lattice does not divide every start in its profile");
                } else {
                    require(period == 2s && slot == base_slot && profile.address_step() == 1,
                            "Matrix compact bucket fallback changed its previous calendar");
                }
            }
        }
    }
}

void check_long_tone_visits(const datapump::Crypto& key) {
    using namespace std::chrono_literals;
    constexpr auto instant = UtcTime{std::chrono::milliseconds{1'800'000'000'000LL}};
    constexpr Profile single{.copies = 1, .cells_per_tone = 6400, .address_mode = AddressMode::utc};
    constexpr auto period = single.utc_opening_period();
    const auto start = utc_data_start_at_or_after(instant, period);
    const auto opening = utc_opening_address(start, period);
    const auto first = utc_transmit_word_address(single, start, 0);
    const auto next = utc_transmit_word_address(single, start, 1);
    const Profile extended{.copies = 4, .cells_per_tone = 81920, .address_mode = AddressMode::utc};
    if (std::numeric_limits<std::size_t>::max() <= std::numeric_limits<std::uint32_t>::max()) {
        require(!extended.long_waveform_samples_fit(), "Matrix truncated a native long waveform on a 32-bit platform");
        bool rejected = false;
        try { extended.validate(); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "Matrix admitted a native-only waveform before checking its sample ranges");
    } else {
        extended.validate();
        require(extended.long_waveform_samples_fit() && extended.address_step() == 819200 &&
                extended.utc_opening_period() == period,
            "Matrix changed the native long waveform calendar at 64-bit sample lengths");
    }

    static_assert(valid_long_tone_hold(2, 8000) && valid_long_tone_hold(4, 4000) &&
                  !valid_long_tone_hold(0, 400) && !valid_long_tone_hold(3, 400) &&
                  !valid_long_tone_hold(4, 200) && !valid_long_tone_hold(2, 416) &&
                  !valid_long_tone_hold(2, 8001));
    constexpr std::array<Fingerprints, 3> expected{{
        {0x0ba5ecdbU, 0x2c1a165f909af91bULL},
        {0x40f75badU, 0xe25536e15dcf50edULL},
        {0x5257a8c3U, 0x282aedc425153c03ULL},
    }};
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const unsigned copies = 1u << index;
        auto profile = single;
        profile.copies = copies;
        profile.cells_per_tone /= copies;
        profile.validate();
        require(profile.block_samples() == single.block_samples() &&
                profile.utc_opening_period() == period && profile.utc_key_slot() == single.utc_key_slot() &&
                utc_transmit_word_address(profile, start, 0) == first &&
                utc_transmit_word_address(profile, start, 1) == next,
                "Matrix long visits changed the word duration or UTC cadence");
        const auto schedule = make_utc_opening_schedule(profile, key, opening);
        const auto address_schedule = make_schedule(profile, key, first);
        const auto actual = fingerprint(profile, schedule);
        require(schedule.tones.size() == copies * symbols && schedule.hop_shift_bins.empty() &&
                schedule.ordinal == first && !schedule.utc_opening &&
                actual.fnv32 == expected[index].fnv32 && actual.fnv64 == expected[index].fnv64 &&
                actual.fnv64 == fingerprint(profile, address_schedule).fnv64,
                "Matrix long visits did not preserve the keyed UTC schedule");
        for (unsigned round = 0; round < copies; ++round) {
            const auto visit = std::span(schedule.tones).subspan(round * symbols, symbols);
            std::array<bool, symbols> seen{};
            for (unsigned i = 0; i < symbols; ++i) {
                const auto symbol = visit[i].symbol;
                require(symbol < symbols && !seen[symbol] && symbol == schedule.tones[i].symbol,
                        "Matrix long visits did not space each symbol exactly one round apart");
                seen[symbol] = true;
            }
        }
    }
}

// Independent continuous-time reference. Start on the old oscillator and
// integrate the instantaneous frequency all the way through the join.
std::complex<double> expected_baseband(const Profile& profile, const Schedule& schedule,
                                       unsigned word, std::size_t slot, std::size_t local, unsigned rate) {
    const auto duration = rate == audio_rate ? profile.audio_samples(profile.tone_samples()) : profile.tone_samples();
    const auto frequency = [&](std::size_t i) { return profile.position_hz(schedule.tones[i].position[word]); };
    const auto phase = [&](std::size_t i) { return schedule.tones[i].phase_quarters * .25; };
    double cycles = phase(slot) + frequency(slot) * local / rate;
    double gain = 1.;
    const bool after = local < duration / 2;
    const auto distance = after ? local : duration - local - 1;
    if (after ? slot == 0 : slot + 1 == schedule.tones.size()) {
        const auto ramp = std::lround(rate * (profile.coded_mfsk ? .004 : std::min(.004, .0625 / profile.fsk_rate_hz())));
        if (!profile.long_tone_energy() && distance < static_cast<std::size_t>(ramp))
            gain = std::pow(std::sin(.5 * std::numbers::pi * distance / (ramp - 1)), 2);
    } else {
        const auto old = after ? slot - 1 : slot;
        const auto turn = std::remainder(phase(old + 1) - phase(old), 1.);
        const auto middle = .5 * (frequency(old) + frequency(old + 1));
        double width = turn == 0. ? .0015 :
            (1. + 2. * std::abs(turn)) / (1400. - (turn > 0. ? middle : -middle));
        if (profile.coded_mfsk) {
            const auto before = schedule.tones[old].position[word];
            const auto next = schedule.tones[old + 1].position[word];
            const auto step = std::abs(int(next) - int(before));
            const auto edge = std::max(std::abs(int(before) + first_bin), std::abs(int(next) + first_bin));
            unsigned half = 6;
            if (profile.tone_samples() >= 512 &&
                (step >= 64 || (step >= 32 && edge >= 48))) half = 24;
            else if (profile.tone_samples() >= 256 && step >= 16) half = 12;
            if (turn != 0.) {
                const auto guard = 1400. - (turn > 0. ? middle : -middle);
                const auto needed = std::abs(turn) == .25 ? 6000. : 8000.;
                if (half * guard < needed) half = 12;
                if (half * guard < needed) half = 24;
            }
            width = 2. * half / profile.iq_rate();
        } else {
            const auto jump = std::abs(frequency(old + 1) - frequency(old));
            const auto edge = std::max(std::abs(frequency(old)), std::abs(frequency(old + 1)));
            if (profile.fsk_rate_hz() <= 15.625 && (jump >= 1000. || (jump >= 500. && edge >= 750.)))
                width = std::max(width, .006);
            else if (profile.fsk_rate_hz() <= 31.25 && jump >= 250.)
                width = std::max(width, .003);
        }
        const double t = (double(local) - (after ? 0. : duration)) / rate;
        if (std::abs(t) < width / 2.) {
            const double u = .5 + t / width;
            const auto integral = std::pow(u, 6) - 3 * std::pow(u, 5) + 2.5 * std::pow(u, 4);
            const auto step = 6 * std::pow(u, 5) - 15 * std::pow(u, 4) + 10 * std::pow(u, 3);
            cycles = phase(old) + frequency(old) * t +
                (frequency(old + 1) - frequency(old)) * width * integral + turn * step;
        }
    }
    return std::polar(gain, 2 * std::numbers::pi * cycles);
}

void check_rolling_joins(const datapump::Crypto& key) {
    // Keep the materialized reference small, even in the Wasm build.
    // With 16 cells per tone the preview samples every cell exactly.
    const Profile p{.copies = 1, .cells_per_tone = 16, .position_pool = PositionPool::hf_wide_offset,
                    .address_mode = AddressMode::utc, .waveform = Waveform::fast_62};
    require(p.long_tone_energy() && p.smooth_tones(), "Expected a join-capable rolling profile");
    constexpr std::uint16_t payload = 341;
    constexpr unsigned ordinal = 100;
    constexpr double tau = 2 * std::numbers::pi;
    const auto schedule = make_schedule(p, key, ordinal);
    const auto word = payload ^ schedule.word_mask;
    std::vector<Sample> iq(p.word_samples(ordinal));
    modulate_into(p, schedule, payload, iq, 1.);
    const AudioWaveform audio(p, schedule, payload);
    const auto preview = preview_transmission(p, key, ordinal, payload, {.block_en0_db = 80.});
    const auto n = p.tone_samples();
    const auto frames = p.audio_samples(n);
    bool changed = false;
    for (std::size_t slot = 0; slot < p.tone_count(); ++slot) {
        for (auto local : {std::size_t{}, n / 2, n - cell_samples}) {
            const auto first = slot * n + local;
            const auto& row = preview.rows.at(first / cell_samples);
            const int bin = first_bin + schedule.tones[slot].position[word];
            std::complex<double> projected{};
            for (unsigned i = 0; i < cell_samples; ++i) {
                const auto expected = expected_baseband(p, schedule, word, slot, local + i, p.iq_rate());
                require(std::abs(expected - std::complex<double>(iq[first + i])) < 1.e-6,
                        "Rolling IQ join changed an interior cell or missed a phase turn");
                projected += expected * std::polar(1., -tau * bin * i / cell_samples);
            }
            const auto power = std::norm(projected / double(cell_samples));
            changed |= power < .99;
            const auto expected_db = 10. * std::log10(power + std::pow(10., preview.noise_reference_db / 10.));
            require(row.first_sample == first && std::abs(row.power_db[preview_columns / 2 + bin] - expected_db) < .001,
                    "Rolling preview did not reproduce the transmitted join");
        }
        if (!slot) continue;
        std::array<float, 322> pcm{};
        const auto start = slot * frames - pcm.size() / 2;
        require(audio.render(pcm, start) == pcm.size(), "Short rolling seek");
        for (unsigned i = 0; i < pcm.size(); ++i) {
            const auto frame = start + i;
            const auto z = expected_baseband(p, schedule, word, frame / frames, frame % frames, audio_rate);
            const auto carrier = std::polar(1., tau * p.transmit_audio_center_hz() * frame / audio_rate);
            require(std::abs((z * carrier).real() - pcm[i]) < 1.e-6, "Rolling PCM lost a keyed transition");
        }
    }
    require(changed, "Rolling join oracle sampled only flat cells");
}

void check_waveform_profiles(const datapump::Crypto& key) {
    check_rolling_joins(key);
    using namespace std::chrono_literals;
    constexpr auto unix_time = UtcTime{std::chrono::milliseconds{1'800'000'000'000LL}};
    const auto utc_profile = [](Waveform waveform) {
        return Profile{.nominal_shift_hz = -30, .epoch = 0x1020304050607080ULL,
                       .address_mode = AddressMode::utc, .waveform = waveform};
    };
    struct Geometry {
        VectorCase wire;
        int iq_rate;
        double rate, spacing;
        std::chrono::nanoseconds word_duration, key_slot;
        std::size_t positions;
    };
    const std::array<Geometry, 7> geometries{{
        {{"31.25 Hz UTC", utc_profile(Waveform::fast_31), 878'906'251, 0x16d,
          0xf072ffbaU, 0x5b3e2b7bca29857aULL, 0x0399, {0, 1, 7, 16, 31, 63},
          {188, 195, 181, 164, 178, 198}, {11, 30, 15, 4, 20, 3}, {1, 1, 3, 3, 2, 2}},
         16000, 31.25, 31.25, 2048ms, 2048ms, 64},
        {{"62.5 Hz UTC", utc_profile(Waveform::fast_62), 1'757'812'502, 0x16d,
          0x49b5e82bU, 0x08b75b4284c8f68bULL, 0x03f6, {0, 1, 7, 16, 31, 63},
          {165, 186, 191, 166, 163, 189}, {17, 24, 12, 24, 11, 4}, {3, 3, 0, 1, 0, 2}},
         32000, 62.5, 62.5, 1024ms, 1024ms, 32},
        {{"125 Hz spacing UTC", utc_profile(Waveform::wide_125), 878'906'251, 0x16d,
          0x06198ba4U, 0x8d0593cf39285ae4ULL, 0x03cf, {0, 1, 7, 16, 31, 63},
          {112, 136, 136, 144, 224, 176}, {4, 20, 13, 9, 4, 24}, {3, 1, 2, 3, 1, 0}},
         8000, 15.625, 125., 4096ms, 2048ms, 16},
        {{"15.625 Hz UTC", utc_profile(Waveform::mid_15), 878'906'251, 0x16d,
          0x90c4d75cU, 0x7b79c71bd1dc00dcULL, 0x038a, {0, 1, 7, 16, 31, 63},
          {239, 219, 159, 239, 184, 209}, {9, 14, 4, 25, 4, 19}, {2, 1, 2, 2, 2, 1}},
         8000, 15.625, 15.625, 4096ms, 2048ms, 128},
        {{"15.625/31.25 Hz UTC", utc_profile(Waveform::mid_15_31), 878'906'251, 0x16d,
          0x843f0c0fU, 0xe3adbe718f95daafULL, 0x0398, {0, 1, 7, 16, 31, 63},
          {212, 136, 134, 178, 150, 172}, {10, 8, 9, 30, 15, 31}, {0, 0, 1, 2, 3, 0}},
         8000, 15.625, 31.25, 4096ms, 2048ms, 64},
        {{"15.625/62.5 Hz UTC", utc_profile(Waveform::mid_15_62), 878'906'251, 0x16d,
          0xac22cfd5U, 0x1579f0bd887e7815ULL, 0x002f, {0, 1, 7, 16, 31, 63},
          {140, 228, 164, 172, 184, 168}, {22, 18, 14, 1, 27, 7}, {0, 2, 3, 3, 2, 2}},
         8000, 15.625, 62.5, 4096ms, 2048ms, 32},
        {{"31.25/62.5 Hz UTC", utc_profile(Waveform::fast_31_62), 878'906'251, 0x16d,
          0xac99b10eU, 0xf23f1a181164598eULL, 0x01ed, {0, 1, 7, 16, 31, 63},
          {192, 198, 196, 166, 196, 200}, {26, 31, 22, 30, 29, 16}, {3, 1, 0, 3, 3, 2}},
         16000, 31.25, 62.5, 2048ms, 2048ms, 32},
    }};
    for (const auto& geometry : geometries) {
        const auto& test = geometry.wire;
        const auto& profile = test.profile;
        const auto start = utc_data_start_at_or_after(unix_time + 1ns, profile.utc_opening_period());
        require(profile.iq_rate() == geometry.iq_rate && profile.fsk_rate_hz() == geometry.rate &&
                profile.tone_spacing_hz() == geometry.spacing && profile.utc_slot() == geometry.word_duration &&
                profile.utc_uniform_calendar() && profile.utc_key_slot() == geometry.key_slot &&
                profile.position_count() == geometry.positions &&
                parse_waveform(waveform_id(profile.waveform)) == profile.waveform,
                "Matrix waveform profile has inconsistent sample, spacing or calendar geometry");
        require(utc_address_time(test.ordinal, profile.utc_key_slot()) == start &&
                utc_transmit_word_address(profile, start, 0) == test.ordinal &&
                utc_transmit_word_address(profile, start, 1) == test.ordinal + geometry.word_duration / geometry.key_slot,
                "Matrix waveform did not select the expected UTC key bucket");
        const auto late = utc_candidate_word_points(start + 6s, start + 6s, profile.utc_key_slot());
        const auto early = utc_candidate_word_points(start - 6s, start - 6s, profile.utc_key_slot());
        require(late.first == test.ordinal && early.first + early.count - 1 == test.ordinal,
                "Matrix waveform discarded a start on the declared UTC search boundary");

        check_vector(test, key, utc_opening_address(start, profile.utc_opening_period()));
        const auto schedule = make_schedule(profile, key, test.ordinal);
        const auto hash = fingerprint(profile, schedule);
        require(hash.fnv64 == test.expected_fnv64 && schedule.word_mask == test.expected_word_mask && !schedule.utc_opening,
                "Matrix compact opening and direct UTC key bucket produced different schedules");
        for (const auto& tone : schedule.tones) {
            std::array<unsigned, grid_positions> hits{};
            for (const auto position : tone.position) {
                require(profile.contains_position(position), "Matrix waveform emitted a mark outside its lattice");
                ++hits[position];
            }
            for (std::size_t p = profile.position_begin(); p < profile.position_begin() + profile.position_extent();
                 p += profile.position_stride())
                require(hits[p] == words / geometry.positions, "Matrix waveform did not balance its reduced tone alphabet");
        }

        const auto pcm = modulate_audio(profile, schedule, test.payload);
        const auto frames_per_tone = static_cast<std::size_t>(audio_rate / geometry.rate);
        require(pcm.size() == frames_per_tone * symbols * profile.copies,
                "Matrix waveform PCM duration does not match its symbol rate");
        const auto iq = modulate(profile, schedule, test.payload);
        constexpr auto tau = 2 * std::numbers::pi_v<double>;
        for (std::size_t i = 0; i < test.selected_tone_indices.size(); ++i) {
            const auto tone_index = test.selected_tone_indices[i];
            const auto first = tone_index * frames_per_tone;
            const auto bin = int(test.expected_positions[i]) + first_bin;
            const auto word = test.payload ^ schedule.word_mask;
            for (const auto local : {std::size_t{0}, frames_per_tone / 3, frames_per_tone - 1}) {
                const auto center = (grid_center_hz + profile.nominal_shift_hz) * double(first + local) / audio_rate;
                const auto intended = std::real(expected_baseband(profile, schedule, word, tone_index, local, audio_rate) *
                                                std::polar(1., tau * center));
                if (std::abs(pcm[first + local] - intended) >= 1.e-6)
                    throw std::runtime_error("PCM reference mismatch " + std::string(test.name) + " slot=" +
                        std::to_string(tone_index) + " local=" + std::to_string(local) + " diff=" +
                        std::to_string(std::abs(pcm[first + local] - intended)));
            }
            std::complex<double> signal = 0., adjacent = 0.;
            double energy = 0.;
            for (std::size_t sample = 0; sample < cell_samples; ++sample) {
                const auto actual = std::complex<double>(iq[tone_index * cell_samples + sample]);
                const auto shaped = expected_baseband(profile, schedule, word, tone_index, sample, geometry.iq_rate);
                if (std::abs(actual - shaped) >= 1.e-6)
                    throw std::runtime_error("IQ reference mismatch " + std::string(test.name) + " slot=" +
                        std::to_string(tone_index) + " sample=" + std::to_string(sample) + " diff=" +
                        std::to_string(std::abs(actual-shaped)));
                signal += actual * std::conj(shaped);
                energy += std::norm(shaped);
                adjacent += (actual - shaped) * std::polar(1., -tau * (bin + 1) * sample / cell_samples);
            }
            require(energy > .8 * cell_samples && std::abs(signal / energy - 1.) < 1.e-4 &&
                    std::abs(adjacent / double(cell_samples)) < 1.e-4,
                    "Matrix waveform I/Q did not agree with its scheduled frequency bin and phase");
        }
    }
}

void check_coded_interleaved_boundary(const datapump::Crypto& key) {
    // Two 32 ms looks give 15.625 baud. This fixture makes the word
    // boundary itself a full-span transition so the first and last coded
    // symbols exercise the adaptive policy across separate DATA blocks.
    const Profile profile{.copies = 1, .waveform = Waveform::mid_15_31,
                          .coded_mfsk = true, .mfsk_looks = 2};
    require(profile.iq_rate() == 8000 && profile.fsk_rate_hz() == 15.625 &&
            profile.tone_spacing_hz() == 31.25 && profile.tone_samples() == 512,
            "Coded MFSK 64 ms cross-word fixture has the wrong physical geometry");
    const std::uint16_t first_payload = 173, second_payload = 270;
    auto previous = make_schedule(profile, key, 0);
    auto next = make_schedule(profile, key, profile.address_step());
    for (auto& tone : previous.tones) {
        tone.position.fill(profile.position_begin());
        tone.phase_quarters = 0;
    }
    for (auto& tone : next.tones) {
        tone.position.fill(std::uint16_t(profile.position_begin() + profile.position_extent() - 1));
        tone.phase_quarters = 1;
    }
    const auto before = selected_tone(previous.tones.back(),
        std::uint16_t(first_payload ^ previous.word_mask));
    const auto after = selected_tone(next.tones.front(),
        std::uint16_t(second_payload ^ next.word_mask));
    constexpr unsigned half = 24;
    require(after.position - before.position == 126 && before.phase_quarters != after.phase_quarters,
            "Expected a keyed phase turn across the entire dense coded alphabet");

    const auto before_iq = modulate(profile, previous, first_payload, 1.f,
        {.next = true, .next_tone = after});
    const auto after_iq = modulate(profile, next, second_payload, 1.f,
        {.previous = true, .previous_tone = before});
    AudioWaveform before_audio(profile, previous, first_payload, 1.f, 0,
        {.next = true, .next_tone = after});
    AudioWaveform after_audio(profile, next, second_payload, 1.f, before_audio.size_samples(),
        {.previous = true, .previous_tone = before});
    std::vector<float> before_pcm(before_audio.size_samples()), after_pcm(after_audio.size_samples());
    before_audio.render(before_pcm, 0);
    after_audio.render(after_pcm, 0);
    Schedule joined;
    Tone old_tone{}, new_tone{};
    old_tone.position.fill(before.position);
    new_tone.position.fill(after.position);
    old_tone.phase_quarters = before.phase_quarters;
    new_tone.phase_quarters = after.phase_quarters;
    joined.tones = {old_tone, new_tone};
    const auto support = half + 2; // includes both the edge and the first flat sample
    for (std::size_t d = 0; d < support; ++d) {
        const auto old_local = profile.tone_samples() - d - 1;
        const auto old_expected = expected_baseband(profile, joined, 0, 0, old_local, profile.iq_rate());
        const auto new_expected = expected_baseband(profile, joined, 0, 1, d, profile.iq_rate());
        require(std::abs(std::complex<double>(before_iq[before_iq.size() - 1 - d]) - old_expected) < 1.e-6 &&
                std::abs(std::complex<double>(after_iq[d]) - new_expected) < 1.e-6,
                "Coded MFSK 64 ms interleaved cross-word boundary disagreed with independent phase reference");
        require(std::abs(std::abs(before_iq[before_iq.size() - 1 - d]) - 1.f) < 1.e-6f &&
                std::abs(std::abs(after_iq[d]) - 1.f) < 1.e-6f,
                "Coded MFSK 64 ms interleaved cross-word boundary lost constant amplitude");
    }
    for (std::size_t d = 0; d < half * 6 + 2; ++d) {
        const auto old_local = profile.audio_samples(profile.tone_samples()) - d - 1;
        const auto old_frame = before_pcm.size() - 1 - d;
        const auto new_frame = before_pcm.size() + d;
        const auto old_baseband = expected_baseband(profile, joined, 0, 0, old_local, audio_rate);
        const auto new_baseband = expected_baseband(profile, joined, 0, 1, d, audio_rate);
        const auto old_expected = std::real(old_baseband * std::polar(1., 2. * std::numbers::pi *
            profile.transmit_audio_center_hz() * old_frame / audio_rate));
        const auto new_expected = std::real(new_baseband * std::polar(1., 2. * std::numbers::pi *
            profile.transmit_audio_center_hz() * new_frame / audio_rate));
        require(std::abs(before_pcm[old_frame] - old_expected) < 2.e-5 &&
                std::abs(after_pcm[d] - new_expected) < 2.e-5,
                "Coded MFSK PCM did not scale the adaptive IQ transition by six");
    }

    auto phase_only = make_schedule(profile, key, 17);
    for (auto& tone : phase_only.tones) {
        tone.position.fill(profile.position_begin() + profile.position_count() / 2 * profile.position_stride());
        tone.phase_quarters = 0;
    }
    phase_only.tones[1].phase_quarters = 1;
    const auto phase_only_iq = modulate(profile, phase_only, first_payload);
    const auto phase_only_word = std::uint16_t(first_payload ^ phase_only.word_mask);
    for (const auto local : {std::size_t{0}, std::size_t{12}, std::size_t{23}, std::size_t{24},
                             profile.tone_samples() - 24, profile.tone_samples() - 13,
                             profile.tone_samples() - 1}) {
        const auto expected = expected_baseband(profile, phase_only, phase_only_word, 1, local, profile.iq_rate());
        require(std::abs(std::complex<double>(phase_only_iq[profile.tone_samples() + local]) - expected) < 1.e-6,
                "Coded MFSK skipped the phase transition when adjacent tones shared a frequency");
    }
}

bool same_schedule(const Schedule& a, const Schedule& b) {
    return a.ordinal == b.ordinal && a.utc_opening == b.utc_opening &&
           a.word_mask == b.word_mask && a.hop_shift_bins == b.hop_shift_bins &&
           std::ranges::equal(a.tones, b.tones, [](const Tone& x, const Tone& y) {
               return x.symbol == y.symbol && x.phase_quarters == y.phase_quarters &&
                      x.fhss_channel == y.fhss_channel && x.position == y.position;
           });
}

void check_named_channels(const datapump::Crypto& private_key) {
    const std::array labels{"0", "01", "11", "10000", "12525", "99999", "a", "b", "dog", "field"};
    const std::array keys{datapump::Crypto::amateur(), private_key};
    constexpr std::uint64_t ordinal = 731;
    const Fhss hops{.mode = FhssMode::list, .dwell_ms = 400,
                    .shifts_hz = {0., 10'000., 20'000., 30'000., 40'000.}};
    for (const auto& key : keys) {
        std::vector<Schedule> schedules;
        std::vector<std::vector<double>> shifts;
        for (const auto label : labels) {
            const auto channel = FecChannel::parse(label);
            require(channel.text() == label, "Matrix changed a named FEC spelling");
            Profile profile{.epoch = 0x1020304050607080ULL, .fec_channel = channel, .fhss = hops};
            profile.validate();
            require(profile.channel_address().fec_channel == channel, "Matrix lost the named channel address");
            const auto count = 1 + (profile.block_samples() - 1) / profile.dwell_samples();
            const auto order = fhss_shifts(profile, key, ordinal, {}, 0, count);
            require(fhss_shifts(profile, key, ordinal, {}, 2, 3) ==
                        std::vector<double>(order.begin() + 2, order.begin() + 5),
                    "Matrix named channel changed FHSS random access");
            const auto schedule = make_schedule(profile, key, ordinal);
            require(same_schedule(schedule, make_schedule(profile, key, ordinal)),
                    "Matrix named channel schedule was not repeatable");
            for (std::size_t i = 0; i < schedules.size(); ++i) {
                const auto& other = schedules[i];
                require(schedule.word_mask != other.word_mask ||
                        schedule.tones.front().position != other.tones.front().position,
                        "Matrix named channels shared DATA whitening and keyed positions");
                require(order != shifts[i], "Matrix named channels shared FHSS hop order");
            }
            schedules.push_back(schedule);
            shifts.push_back(order);
        }
    }

    LinkInputs link{.transmit_dbm = 30., .path_loss_db = 120., .noise_dbm_hz = -146.,
                    .shift_hz = 144000100., .shift_oscillator = "ic-7100", .spread = "hf-best",
                    .if_radio = IfRadio{10000000., "gpsdo-tcxo"}, .nominal_rf_shift_hz = 144e6,
                    .fec_channel = FecChannel::parse("01"), .fhss = {.mode = FhssMode::fcc, .dwell_ms = 1000}};
    Profile manual{.fec_channel = FecChannel::parse("a")};
    link.apply_channel(manual);
    require(manual.fec_channel.text() == "01", "Matrix link did not route the named FEC channel");
    const auto plan = plan_link(link, Profile{.address_mode = AddressMode::utc});
    require(plan.fits && plan.profile.fec_channel == manual.fec_channel,
            "Matrix link planning lost the named FEC channel");
    link.fec_channel.reset();
    link.apply_channel(manual);
    require(manual.fec_channel.text() == "01", "Matrix absent link override replaced the profile channel");
}

void check_channel_address(const datapump::Crypto& key) {
    constexpr Profile microwave{.hopping = true, .rf_shift_hz = 5'800'000'000.};
    constexpr ChannelAddress center{5'800'001'550'000, 25'000, 0};
    require(microwave.channel_address() == center, "Matrix default channel lost the GHz translation or audio center");
    constexpr std::uint64_t ordinal = 7;
    const auto original = make_schedule(microwave, key, ordinal);
    auto shifted = microwave;
    shifted.nominal_shift_hz = 30;
    shifted.rf_shift_hz -= 30.;
    require(shifted.channel_address() == center && same_schedule(original, make_schedule(shifted, key, ordinal)),
            "Matrix keyed the individual shift settings instead of the effective carrier");
    shifted = microwave;
    shifted.nominal_shift_hz = -10;
    require(shifted.channel_address() == center && !original.hop_shift_bins.empty() &&
            same_schedule(original, make_schedule(shifted, key, ordinal)),
            "Matrix changed keyed DATA or scheduled hops within one FDMA interval");
    shifted = microwave;
    shifted.rf_shift_hz = std::nextafter(5'800'000'012.5, 0.);
    require(shifted.channel_address() == center, "Matrix rounded the last GHz value below the FDMA midpoint up");
    shifted.rf_shift_hz = 5'800'000'012.5;
    const auto adjacent = make_schedule(shifted, key, ordinal);
    require(shifted.channel_address() == ChannelAddress{5'800'001'575'000, 25'000, 0} &&
            adjacent.word_mask != original.word_mask && adjacent.hop_shift_bins != original.hop_shift_bins &&
            adjacent.tones.front().position != original.tones.front().position,
            "Matrix adjacent FDMA fixture did not separate whitening, hops and keyed tones");
    require(Profile{.rf_shift_hz = -1562.5}.channel_address() == ChannelAddress{-25'000, 25'000, 0} &&
            Profile{.rf_shift_hz = -1537.5}.channel_address() == ChannelAddress{25'000, 25'000, 0} &&
            Profile{.rf_shift_hz = -1550.}.channel_address() == ChannelAddress{0, 25'000, 0},
            "Matrix signed FDMA midpoints must round away from zero");

    // Fingerprint the generated schedules. The fingerprint header does not encode FEC.
    std::array<std::uint64_t, 11> hashes{};
    for (unsigned channel = 0; channel < hashes.size(); ++channel) {
        auto profile = microwave;
        profile.fec_channel = channel;
        profile.validate();
        require(profile.channel_address() == ChannelAddress{center.center_millihz, center.interval_millihz, channel},
                "Matrix FEC selection changed its FDMA address");
        hashes[channel] = fingerprint(profile, make_schedule(profile, key, ordinal)).fnv64;
    }
    std::ranges::sort(hashes);
    require(std::ranges::adjacent_find(hashes) == hashes.end(), "Matrix reused a keyed schedule across FEC channels");

    // Satellite addressing uses the spacecraft and operating context. The
    // physical RF profile still validates and remains available to planners,
    // while fine tuning, Doppler and transponder choice do not enter the key.
    const auto scheduled = SatelliteChannel::scheduled(44909);
    const auto console = SatelliteChannel::console(44909);
    require(scheduled.text() == "RS-44/scheduled" && console.text() == "RS-44/console",
            "Matrix satellite address did not expose the canonical spacecraft and context");
    Profile rs_console;
    rs_console.address_mode = AddressMode::utc;
    rs_console.epoch = 17;
    rs_console.satellite_channel = console;
    rs_console.rf_shift_hz = 145'969'000.;
    rs_console.fec_channel = FecChannel::parse("0");
    rs_console.validate();
    const auto rs_address = rs_console.channel_address();
    require(rs_address.satellite_channel == console && rs_address.fec_channel == FecChannel::parse("0"),
            "Matrix satellite address omitted its identity, context, or default FEC channel");
    const auto rs_schedule = make_schedule(rs_console, key, 7);
    auto terrestrial = rs_console;
    terrestrial.satellite_channel.reset();
    require(terrestrial.channel_address() != rs_address &&
            !same_schedule(rs_schedule, make_schedule(terrestrial, key, 7)),
            "Matrix terrestrial and satellite addressing overlapped on the same RF carrier");

    // Independent byte fixture for the new domain, epoch 17, word 7,
    // 13-byte channel label, FEC preset 0 and item index 0. No RF fields.
    constexpr char context[] =
        "datapump/matrix-fsk/address/v1/satellite-channel/v1\0"
        "datapump/matrix-fsk/payload-whitening/v1\0"
        "\0\0\0\0\0\0\0\x11\0\0\0\0\0\0\0\x07"
        "\x0d" "RS-44/console" "\0\0\0\0\0";
    const auto child = key.confidentiality_child(
        {reinterpret_cast<const std::uint8_t*>(context), sizeof(context) - 1});
    const auto mask = child.confidentiality_stream(17, 0, 2);
    auto explicit_word = rs_console;
    explicit_word.address_mode = AddressMode::ordinal;
    require(make_schedule(explicit_word, key, 7).word_mask == ((mask[0] | (mask[1] << 8)) & 0x03ff),
            "Matrix satellite channel serialization changed");
    auto fine_tuned = rs_console;
    fine_tuned.rf_shift_hz = 145'981'000.;
    fine_tuned.absolute_carrier_hz = 145'982'517.25;
    fine_tuned.validate();
    require(fine_tuned.nominal_carrier_hz() != rs_console.nominal_carrier_hz() &&
            fine_tuned.channel_address() == rs_address &&
            same_schedule(rs_schedule, make_schedule(fine_tuned, key, 7)),
            "Matrix satellite fine tuning changed its logical channel address or keyed schedule");

    auto rs_scheduled = fine_tuned;
    rs_scheduled.satellite_channel = scheduled;
    const auto scheduled_address = rs_scheduled.channel_address();
    require(scheduled_address.satellite_channel == scheduled &&
            scheduled_address != rs_address &&
            !same_schedule(rs_schedule, make_schedule(rs_scheduled, key, 7)),
            "Matrix did not isolate RS-44 Console and scheduled channels");
    auto jo_console = rs_console;
    jo_console.satellite_channel = SatelliteChannel::console(43803);
    require(jo_console.channel_address() != rs_address &&
            !same_schedule(rs_schedule, make_schedule(jo_console, key, 7)),
            "Matrix reused a satellite channel address across spacecraft");
    auto rs_other_fec = rs_console;
    rs_other_fec.fec_channel = FecChannel::parse("1");
    require(rs_other_fec.channel_address() != rs_address &&
            !same_schedule(rs_schedule, make_schedule(rs_other_fec, key, 7)),
            "Matrix reused a satellite channel address across FEC channels");
    rs_other_fec = rs_console;
    rs_other_fec.fec_channel = FecChannel::parse("a");
    require(rs_other_fec.channel_address() != rs_address &&
            !same_schedule(rs_schedule, make_schedule(rs_other_fec, key, 7)),
            "Matrix satellite address did not separate a named FEC channel");

    auto ao7_a = Profile{};
    ao7_a.satellite_channel = SatelliteChannel::scheduled(7530);
    ao7_a.rf_shift_hz = 145'887'000.;
    auto ao7_b = ao7_a;
    ao7_b.rf_shift_hz = 432'135'000.;
    require(ao7_a.channel_address() == ao7_b.channel_address() &&
            same_schedule(make_schedule(ao7_a, key, 7), make_schedule(ao7_b, key, 7)),
            "AO-7 transponder diversity changed the spacecraft logical address");
    require(SatelliteChannel::console(101101).text() == "SO-131/console" &&
            SatelliteChannel::scheduled(101101).text() == "SO-131/scheduled",
            "SO-131 and UNNE-1B do not share a canonical spacecraft identity");
    const auto reject = [](const Profile& profile) {
        try { profile.validate(); } catch (const std::invalid_argument&) { return; }
        throw std::runtime_error("Matrix accepted an invalid channel profile");
    };
    const auto invalid_channel = [](auto&& operation) {
        try { operation(); } catch (const std::invalid_argument&) { return; }
        throw std::runtime_error("Matrix accepted an invalid FEC channel");
    };
    invalid_channel([] { (void)SatelliteChannel::console(0); });
    invalid_channel([] { (void)SatelliteChannel::scheduled(999999); });
    invalid_channel([] { (void)FecChannel{11}; });
    invalid_channel([] { (void)FecChannel{std::numeric_limits<unsigned>::max()}; });
    for (const auto label : {"", "123456", "abcdef", "suggest", "dog25", "25dog", "1e0", "a0", "0a",
                             "a b", "a-b", "a_b", "A", "aB", "\xC3\xA9"}) {
        invalid_channel([&] { (void)FecChannel::parse(label); });
    }
    for (unsigned preset = 0; preset <= 10; ++preset) {
        const auto label = std::to_string(preset);
        const auto parsed = FecChannel::parse(label);
        require(parsed == FecChannel{preset} && parsed.text() == label,
                "Matrix FEC preset did not retain its canonical spelling");
    }
    reject(Profile{.rf_shift_hz = std::numeric_limits<double>::quiet_NaN()});
    reject(Profile{.rf_shift_hz = std::numeric_limits<double>::infinity()});
    reject(Profile{.rf_shift_hz = max_rf_shift_hz + 1.});
    reject(Profile{.rf_shift_hz = -max_rf_shift_hz - 1.});
}

void check_wide_capture_waveform(const datapump::Crypto& key) {
    using namespace std::chrono_literals;
    constexpr auto variant = Waveform::fast_62_125;
    constexpr Profile base{.waveform = variant};
    static_assert(base.iq_rate() == 32000 && base.fsk_rate_hz() == 62.5 && base.tone_spacing_hz() == 125.);
    static_assert(base.position_count() == 16 && base.position_stride() == 2);
    static_assert(base.position_hz(base.position_begin()) == -1000. &&
                  base.position_hz(base.position_begin() + base.position_extent() - 1) == 875.);
    base.validate();
    require(parse_waveform("62.5-125") == variant && waveform_id(variant) == "62.5-125" &&
            waveform_label(variant) == "62.5 Hz rate / 125 Hz spacing",
            "Matrix wide capture did not have a distinct waveform selection");

    constexpr std::uint16_t payload = 0x16d;
    constexpr auto instant = UtcTime{std::chrono::seconds{1'800'000'000}};
    for (const auto hold : {short_wide_offset_hold, short_wide_offset_two_checkpoint_hold}) {
        const Profile receive{.copies = 1, .cells_per_tone = hold, .epoch = 0x1020304050607080ULL,
            .position_pool = PositionPool::hf_wide_offset, .address_mode = AddressMode::utc,
            .waveform = variant, .wide_eme_capture = true};
        auto transmit = receive;
        transmit.wide_eme_capture = false;
        require(receive.wide_capture_rolling_waveform() && transmit.wide_capture_rolling_waveform() &&
                receive.long_tone_energy() && !receive.eme_rolling_waveform() &&
                !receive.short_ssb_rolling_waveform() &&
                2 * receive.acquisition_step_samples() == receive.tone_samples() &&
                receive.fsk_rate_hz() == 62.5 / hold && receive.tone_spacing_hz() == 125. &&
                receive.utc_slot() == hold * 512ms && receive.utc_opening_period() == 2048ms &&
                receive.utc_key_slot() == 2048ms,
                "Matrix wide capture did not preserve its rolling hold and UTC geometry");

        const auto start = utc_data_start_at_or_after(instant, receive.utc_opening_period());
        const auto opening = utc_opening_address(start, receive.utc_opening_period());
        const auto ordinal = utc_transmit_word_address(transmit, start, 0);
        const auto rx_schedule = make_schedule(receive, key, ordinal);
        const auto tx_schedule = make_utc_opening_schedule(transmit, key, opening);
        require(same_schedule(rx_schedule, tx_schedule),
                "Matrix wide capture changed the keyed transmit schedule");
        if (hold == short_wide_offset_hold) {
            auto legacy = receive;
            legacy.waveform = Waveform::fast_62;
            const auto legacy_schedule = make_schedule(legacy, key, ordinal);
            require(legacy_schedule.word_mask != rx_schedule.word_mask ||
                    !std::ranges::equal(legacy_schedule.tones, rx_schedule.tones, [](const Tone& a, const Tone& b) {
                        return a.symbol == b.symbol && a.phase_quarters == b.phase_quarters;
                    }),
                    "Matrix wide capture reused the 62.5 Hz spacing waveform's keyed domain");
        }

        const AudioWaveform rx_audio(receive, rx_schedule, payload), tx_audio(transmit, tx_schedule, payload);
        const auto frames_per_tone = std::size_t{768} * hold;
        require(rx_audio.size_samples() == symbols * frames_per_tone &&
                tx_audio.size_samples() == rx_audio.size_samples(),
                "Matrix wide capture changed the 48 kHz transmit duration");
        const auto check_audio = [&](std::size_t first) {
            std::array<float, 128> rx_pcm{}, tx_pcm{};
            require(rx_audio.render(rx_pcm, first) == rx_pcm.size() &&
                    tx_audio.render(tx_pcm, first) == tx_pcm.size() && rx_pcm == tx_pcm,
                    "Matrix wide capture changed transmitted audio samples");
            constexpr auto tau = 2 * std::numbers::pi_v<double>;
            for (std::size_t i = 0; i < tx_pcm.size(); ++i) {
                const auto frame = first + i;
                const auto& tone = tx_schedule.tones[frame / frames_per_tone];
                const auto position = tone.position[payload ^ tx_schedule.word_mask];
                require(transmit.contains_position(position), "Matrix wide capture emitted a tone outside its pool");
                const auto baseband = expected_baseband(transmit, tx_schedule, payload ^ tx_schedule.word_mask,
                    frame / frames_per_tone, frame % frames_per_tone, audio_rate);
                const auto carrier = std::polar(1., tau * transmit.transmit_audio_center_hz() * frame / audio_rate);
                require(std::abs(tx_pcm[i] - std::real(baseband * carrier)) < 1.e-6,
                        "Matrix wide capture did not render its scheduled physical tone and keyed transition");
            }
        };
        check_audio(frames_per_tone - 64);
        check_audio(tx_audio.size_samples() - 128);
    }
}

void check_sub9_waveform(const datapump::Crypto& key) {
    using namespace std::chrono_literals;
    constexpr Profile profile{.copies = 1, .cells_per_tone = sub9_cells_per_tone,
                              .address_mode = AddressMode::utc, .waveform = Waveform::sub9,
                              .audio_carrier_hz = 8125.15};
    static_assert(profile.iq_sample_period_ns() == 390625000 && profile.utc_slot() == 128000s &&
                  profile.utc_opening_period() == 2048ms && profile.utc_key_slot() == 2048ms &&
                  profile.address_step() == 62500 && profile.block_samples() == 327680);
    static_assert(profile.position_begin() == 174 && profile.position_count() == 5 && profile.position_extent() == 5);
    profile.validate();
    require(parse_waveform("sub9") == profile.waveform && profile.fsk_rate_hz() == .00025 &&
            profile.tone_spacing_hz() == .005 && profile.tone_spacing_hz() * profile.position_count() == .025 &&
            profile.position_hz(profile.position_begin()) == -.01 &&
            profile.position_hz(profile.position_begin() + 4) == .01,
            "Matrix Sub9 is not the exact 25 mHz nominal allocation with 4,000-second tones");

    auto invalid = profile;
    invalid.cells_per_tone = 1;
    bool rejected = false;
    try { invalid.validate(); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Matrix Sub9 accepted a hold shorter than two cells");

    constexpr auto instant = UtcTime{std::chrono::seconds{1'800'000'000}};
    const auto start = utc_data_start_at_or_after(instant, profile.utc_opening_period());
    const auto opening = utc_opening_address(start, profile.utc_opening_period());
    require(utc_address_time(utc_transmit_word_address(profile, start, 1), profile.utc_key_slot()) ==
            start + profile.utc_slot(), "Matrix Sub9 continuation does not preserve its exact UTC lattice");
    const auto schedule = make_utc_opening_schedule(profile, key, opening);
    check_vector({"Sub9 UTC", profile, schedule.ordinal, 0x16d, 0x5c842e99U, 0xb130d0f6cf8bf4d9ULL, 0x00a0,
                  {0, 1, 7, 16, 26, 31}, {178, 178, 177, 174, 175, 175}, {6, 29, 8, 22, 9, 18}, {1, 0, 2, 3, 0, 2}}, key, opening);
    auto fast = profile;
    fast.cells_per_tone = sub9_tone_holds.front();
    fast.validate();
    const auto fast_schedule = make_utc_opening_schedule(fast, key, opening);
    require(fast.utc_opening_period() == 2048ms && fast.utc_slot() == 12800s && fast.address_step() == 6250 &&
            fast_schedule.tones.front().position != schedule.tones.front().position,
            "Matrix Sub9 Auto hold changed the public UTC grid or reused the fixed hold's keyed tones");
    auto translated = profile;
    translated.audio_carrier_hz = 8125.45;
    const auto translated_schedule = make_utc_opening_schedule(translated, key, opening);
    require(profile.channel_address() == ChannelAddress{8'125'150, 10, 0} &&
            translated.channel_address() == ChannelAddress{8'125'450, 10, 0} &&
            schedule.tones.front().position != translated_schedule.tones.front().position,
            "Matrix Sub9 reused keyed positions across separate 10 mHz channels");
    translated.rf_shift_hz = -.30;
    require(same_schedule(schedule, make_utc_opening_schedule(translated, key, opening)),
            "Matrix Sub9 translated audio changed the schedule at the same absolute frequency");
    translated.rf_shift_hz = 0.;
    translated.audio_carrier_hz = std::nextafter(8125.005, 0.);
    require(translated.channel_address() == ChannelAddress{8'125'000, 10, 0},
            "Matrix Sub9 rounded the value below a decimal midpoint up");
    translated.audio_carrier_hz = 8125.005;
    require(translated.channel_address() == ChannelAddress{8'125'010, 10, 0},
            "Matrix Sub9 rounded a decimal midpoint down");

    // The audio center for a negative translation can lose one bit of the
    // explicit carrier. Key exactly the same DATA as a direct-audio station.
    LinkInputs tuning{.shift_hz = -100., .carrier_hz = 8125.015, .fec_channel = 3};
    tuning.apply_channel(translated);
    auto direct = profile;
    direct.audio_carrier_hz = 8125.015;
    direct.fec_channel = 3;
    require(translated.channel_address() == ChannelAddress{8'125'020, 10, 3} &&
            same_schedule(make_utc_opening_schedule(direct, key, opening),
                          make_utc_opening_schedule(translated, key, opening)),
            "Explicit Sub9 tuning changed the keys at a decimal midpoint");
    tuning.carrier_hz.reset();
    translated.waveform = Waveform::standard;
    tuning.apply_channel(translated);
    require(!translated.audio_carrier_hz && !translated.absolute_carrier_hz &&
            translated.channel_address() == ChannelAddress{1'450'000, 25'000, 3},
            "Matrix Auto retained an earlier explicit carrier");

    std::array<std::array<std::uint8_t, symbols>, words> codewords{};
    for (std::size_t slot = 0; slot < schedule.tones.size(); ++slot) {
        std::array<unsigned, sub9_tone_positions> hits{};
        for (std::size_t word = 0; word < words; ++word) {
            const auto position = schedule.tones[slot].position[word];
            require(profile.contains_position(position), "Matrix Sub9 selected a tone outside the requested band");
            const auto label = position - profile.position_begin();
            codewords[word][slot] = static_cast<std::uint8_t>(label);
            ++hits[label];
        }
        require(std::ranges::all_of(hits, [](unsigned n) { return n == 204 || n == 205; }),
                "Matrix Sub9 did not use and balance all five FSK positions");
    }
    std::ranges::sort(codewords);
    require(std::ranges::adjacent_find(codewords) == codewords.end(),
            "Matrix Sub9 assigned identical tone sequences to distinct words");

    constexpr std::uint16_t payload = 0x16d;
    const auto iq = modulate(profile, schedule, payload);
    require(iq.size() == profile.block_samples(), "Matrix Sub9 IQ expanded to the physical PCM length");
    if (!profile.audio_samples_fit(profile.block_samples())) {
        bool overflow_rejected = false;
        try { (void)AudioWaveform(profile, schedule, payload); }
        catch (const std::invalid_argument&) { overflow_rejected = true; }
        require(overflow_rejected, "Matrix Sub9 PCM silently wrapped on a 32-bit platform");
        return;
    }

    const AudioWaveform waveform(profile, schedule, payload);
    require(waveform.size_samples() == 6'144'000'000ULL,
            "Matrix Sub9 PCM rounded or truncated the exact word duration");
    const auto tone_frames = profile.audio_samples(profile.tone_samples());
    const auto check_slice = [&](std::size_t first) {
        std::array<float, 128> full{}, sliced{};
        require(waveform.render(full, first) == full.size() &&
                waveform.render(std::span(sliced).first(39), first) == 39 &&
                waveform.render(std::span(sliced).subspan(39), first + 39) == sliced.size() - 39,
                "Matrix Sub9 could not render a multi-day PCM offset in bounded chunks");
        constexpr auto tau = 2 * std::numbers::pi_v<double>;
        for (std::size_t i = 0; i < full.size(); ++i) {
            const auto frame = first + i;
            const auto slot = frame / tone_frames;
            const auto local = frame % tone_frames;
            const auto& tone = schedule.tones[slot];
            const int bin = int(tone.position[payload ^ schedule.word_mask]) + first_bin;
            // 8125.15 Hz has a 20-second phase period and each 5 mHz
            // baseband step has a 200-second period.
            const auto carrier_cycles = 8125.15 * (frame % (20 * audio_rate)) / audio_rate;
            const auto tone_cycles = bin * .005 * (local % (200 * audio_rate)) / audio_rate;
            const auto expected = std::cos(tau * (carrier_cycles + tone_cycles + tone.phase_quarters / 4.));
            require(std::abs(full[i] - expected) < 1.e-6 && std::abs(full[i] - sliced[i]) < 1.e-6,
                    "Matrix Sub9 rounded the carrier or changed phase when PCM chunk boundaries moved");
        }
    };
    check_slice(29 * tone_frames - 52);
    check_slice(31 * tone_frames + 201 * audio_rate - 52);
}

void check_fhss_planning() {
    Profile p{.copies = 1, .address_mode = AddressMode::utc};
    const auto dense_mean = [](const Profile& profile) {
        const auto capacity = (profile.dwell_samples() - 2 * profile.flat_offset()) / profile.tone_samples();
        const auto q = std::gcd(profile.tone_count(), capacity);
        return (profile.fhss.dwell_ms / 1000.) * (profile.tone_count() / q) / (capacity / q);
    };
    const Fhss list{.mode = FhssMode::list, .shifts_hz = {1e6, 2e6, 3e6, 4e6}};
    p.rf_shift_hz = 800e6 - p.transmit_audio_center_hz();
    configure_fhss(p, list, 20.);
    require(p.fhss.dwell_ms == 400, "Matrix FHSS failed to apply the 800 MHz boundary at the RF carrier");
    p.rf_shift_hz -= 1.;
    configure_fhss(p, list, 90.);
    require(p.fhss.dwell_ms == 40000 && std::abs(p.mean_word_seconds() - dense_mean(p)) < 1.e-9,
            "Matrix did not minimize the dense word for a strong signal");
    // At 20 dB-Hz the tone bank still detects within this word.
    configure_fhss(p, list, 20.);
    const auto strong = estimate_data_observer(LinkPlan{.profile = p, .fits = true, .cn0_db_hz = 20.,
        .word_seconds = p.mean_word_seconds()});
    require(p.fhss.dwell_ms == 40000 && strong && strong->method == ObserverMethod::tone_power &&
            strong->time_ratio < 1.,
            "Matrix lost the tone search or the compact fallback when choosing Auto dwell");
    const auto weak_ratio = [](const Profile& p) {
        LinkPlan plan{.profile = p, .fits = true, .cn0_db_hz = 14.,
                      .word_seconds = p.mean_word_seconds()};
        const auto bound = estimate_data_observer(plan);
        const auto guard = bound ? bound->time_ratio * plan.word_seconds - bound->seconds_from_emission : -1.;
        require(bound && bound->method == ObserverMethod::wideband &&
                bound->seconds_from_emission > 0. &&
                (std::abs(guard - .060) < 1.e-8 || (p.packed() && std::abs(guard) < 1.e-8)),
                "Matrix weak FHSS estimate lost the radiometer or real guard time");
        return bound->time_ratio;
    };
    configure_fhss(p, list, 14.);
    const auto original = weak_ratio(p);
    require(p.fhss.dwell_ms == 4000 && original > 1.,
            "Matrix did not choose the longest shorter dwell clearing 1x");
    // The full-bank detector counts occupied bandwidth once, excluding gaps.
    auto sparse = list;
    sparse.shifts_hz = {1e6, 1e9, 2e9, 3e9};
    configure_fhss(p, sparse, 14.);
    require(p.fhss.dwell_ms == 4000 && weak_ratio(p) == original,
            "Matrix observer lost coverage of widely separated channels");
    auto crowded = list;
    crowded.shifts_hz = {1e6, 1e6+1, 1e6+2, 1e6+3};
    configure_fhss(p, crowded, 14.);
    const auto narrow = weak_ratio(p);
    require(narrow > .23 * original && narrow < .27 * original,
            "Matrix double-counted noise bandwidth in overlapping hops");
    // A two-channel bank has intermediate noise bandwidth.
    const auto dwell = p.fhss.dwell_ms;
    auto pair = list;
    pair.shifts_hz = {1e6, 3e9};
    configure_fhss(p, pair, 14.);
    require(p.fhss.dwell_ms == dwell && weak_ratio(p) > narrow &&
            weak_ratio(p) < original, "Matrix observer ignored a channel or repeated dwell");
    const auto named = [&](FhssMode mode, double rf, unsigned count, double spacing, unsigned dwell) {
        p.rf_shift_hz = rf - p.transmit_audio_center_hz();
        configure_fhss(p, Fhss{.mode = mode});
        const auto& shifts = p.fhss.shifts_hz;
        require(p.fhss.dwell_ms == dwell && shifts.size() == count && shifts[1] - shifts[0] == spacing,
                "Matrix illustrated RF channel plan or dwell changed");
    };
    named(FhssMode::fcc, 450e6, 200, 2750., 40000);
    named(FhssMode::eu, 144e6, 200, 2750., 40000);
    named(FhssMode::fcc, 175000., 200, 2750., 40000);
    named(FhssMode::eu, 175000., 200, 2750., 40000);
    named(FhssMode::fcc, 915e6, 50, 25000., 400);
    named(FhssMode::eu, 865e6, 47, 100000., 400);
    configure_fhss(p, Fhss{.mode = FhssMode::eu, .range = {.lower_hz = -5000.}});
    require(p.fhss.shifts_hz.front() == p.rf_shift_hz - 5000. &&
            p.fhss.shifts_hz.back() == p.rf_shift_hz - 5000. + 46. * 100000.,
            "Auto FHSS upper lost the selected EU profile span");
    configure_fhss(p, Fhss{.mode = FhssMode::list, .shifts_hz = {25., 10., 15.},
                            .range = {.relative = true}});
    require(p.fhss.shifts_hz == std::vector<double>{p.rf_shift_hz + 15., p.rf_shift_hz, p.rf_shift_hz + 5.},
            "Explicit 0/Auto failed to translate a supplied list to the nominal RF shift");
    configure_fhss(p, Fhss{.mode = FhssMode::eu, .dwell_ms = 10000}, 20.);
    require(p.fhss.dwell_ms == 10000, "Matrix ignored the manual dwell");
    configure_fhss(p, {});
    require(p.fhss == Fhss{}, "Matrix kept a stale RF schedule after disabling FHSS");

    // The most demanding entry need not be the nominal dial or the
    // last hop. Preserve list order and key address while covering it.
    LinkInputs lf{.transmit_dbm = 10. * std::log10(500.), .path_loss_db = 127.,
        .noise_dbm_hz = -100., .shift_hz = 175000., .shift_oscillator = "ic-7100", .spread = "hf-best",
        .fhss = {.mode = FhssMode::list, .shifts_hz = {165000., 180000., 175000., 170000.}}};
    const auto weak = plan_link(lf, Profile{.address_mode = AddressMode::utc});
    const auto& packet = weak.profile;
    require(weak.fits && weak.margin_db >= lf.reserve_db && packet.fhss.shifts_hz == lf.fhss.shifts_hz &&
            packet.rf_shift_hz == lf.shift_hz && weak.declared_oscillators.shift_hz == 180000. &&
            std::abs(weak.uncompensated_rf_error_hz - .18) < 1.e-9 &&
            weak.search.carrier_radius_hz >= .42875 && packet.coded_mfsk && packet.fsk_rate_hz() == 3.125 &&
            weak.search.mfsk_coherent_symbol && plan_search_for_profile(lf, packet).mfsk_coherent_symbol &&
            weak.word_seconds < 2000., "A supplied shift list lost RF coverage or useful coherent accumulation");
    auto remapped = lf;
    remapped.transmit_dbm += 10.;
    remapped.fhss.range = {.lower_hz = -5000., .upper_hz = 25000.};
    const auto remapped_plan = plan_link(remapped, Profile{.address_mode = AddressMode::utc});
    require(remapped_plan.fits && remapped_plan.declared_oscillators.shift_hz == 200000. &&
            remapped_plan.profile.fhss.shifts_hz == std::vector<double>{170000., 200000., 190000., 180000.} &&
            remapped_plan.profile.rf_shift_hz == lf.shift_hz,
            "Matrix upper/lower overrides lost the ordered list or quoted its old converter excursion");
    lf.fhss.shifts_hz = {170000., 165000.};
    const auto lower_dials = plan_link(lf, Profile{.address_mode = AddressMode::utc});
    require(lower_dials.fits && lower_dials.declared_oscillators.shift_hz == lf.shift_hz &&
            lower_dials.profile.channel_address() == packet.channel_address(),
            "A supplied list narrowed the nominal oscillator envelope or changed the keyed channel");
    // Named sets can extend well beyond the nominal dial. Their generated
    // bandwidth depends on the selected waveform, so quote the resolved list.
    for (const auto mode : {FhssMode::fcc, FhssMode::eu}) {
        LinkInputs named_link{.transmit_dbm = 30., .path_loss_db = 120., .noise_dbm_hz = -146.,
            .shift_hz = 144000100., .shift_oscillator = "ic-7100", .spread = "hf-best",
            .if_radio = IfRadio{10000000., "gpsdo-tcxo"}, .nominal_rf_shift_hz = 144e6,
            .fhss = {.mode = mode, .dwell_ms = 1000}};
        const auto named_plan = plan_link(named_link, Profile{.address_mode = AddressMode::utc});
        require(named_plan.fits && !named_plan.profile.fhss.shifts_hz.empty(), "Named FHSS plan failed");
        const auto& model = named_plan.declared_oscillators;
        double converter = named_link.shift_hz - named_link.if_radio->frequency_hz;
        for (const auto dial : named_plan.profile.fhss.shifts_hz)
            converter = std::max(converter, std::abs(dial + 100. - 10000000.));
        const auto motion = estimate_oscillator_motion(named_link);
        const auto if_error = 10000000. * 1.e-6 * motion.if_radio->ppm;
        const auto expected = converter * 1.e-6 * motion.rf.ppm + if_error;
        require(converter > named_link.shift_hz - named_link.if_radio->frequency_hz &&
                std::abs(model.shift_hz - (10000000. + converter)) < 1.e-7 &&
                std::abs(named_plan.uncompensated_rf_error_hz - expected) < 1.e-8 &&
                model.fhss_correction_hz == 100. && model.fhss_if_hz == 10000000. &&
                std::abs(model.fhss_if_error_hz - if_error) < 1.e-10 &&
                plan_search_for_profile(named_link, named_plan.profile).carrier_radius_hz ==
                    named_plan.search.carrier_radius_hz,
                "Named FHSS lost its worst converter, IF, correction or receive bound");
    }
    LinkInputs zero_dial{.transmit_dbm = 30., .path_loss_db = 120., .noise_dbm_hz = -146.,
        .shift_hz = 0., .shift_oscillator = "ic-7100", .spread = "hf-best",
        .fhss = {.mode = FhssMode::fcc, .dwell_ms = 1000}};
    const auto zero = plan_link(zero_dial, Profile{.address_mode = AddressMode::utc});
    require(zero.fits && zero.declared_oscillators.shift_hz > 0. &&
            zero.uncompensated_rf_error_hz > 0. && zero.declared_oscillators.fhss_correction_hz == 0. &&
            plan_search_for_profile(zero_dial, zero.profile).carrier_radius_hz == zero.search.carrier_radius_hz,
            "Named FHSS from a zero nominal dial lost the RF oscillator bound");
    lf.spread = "hf-worst";
    require(!plan_search_for_profile(lf, packet).mfsk_coherent_symbol,
            "Wide Doppler was allowed to cohere across a full long symbol");

    LinkInputs inputs{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 130.,
        .noise_dbm_hz = -137., .reserve_db = 10., .shift_hz = 14e6, .baseband_oscillator = "crystal",
        .shift_oscillator = "ic-7100", .spread = "ft8-disturbed", .fhss = {.mode = FhssMode::fcc}};
    const auto plan = plan_link(inputs, Profile{.address_mode = AddressMode::utc});
    require(plan.fits && plan.profile.fhss.enabled() && plan.margin_db >= inputs.reserve_db &&
            plan.word_seconds == plan.profile.mean_word_seconds() &&
            radiometer_data_time_ratio(plan).has_value(), "Matrix default link lost its FHSS timing or margin");
    const auto quote = [&](double loss, unsigned dwell = 0) {
        auto link = inputs;
        link.path_loss_db = loss;
        link.fhss.dwell_ms = dwell;
        return plan_link(link, Profile{.address_mode = AddressMode::utc});
    };
    const auto compact = quote(90.), manual = quote(90., 4000);
    require(compact.fits && compact.profile.fhss.dwell_ms == 40000 &&
            std::abs(compact.word_seconds - dense_mean(compact.profile)) < 1.e-9 &&
            manual.fits && manual.profile.fhss.dwell_ms == 4000 &&
            std::abs(manual.word_seconds - dense_mean(manual.profile)) < 1.e-9 &&
            compact.profile.data_energy_samples() == manual.profile.data_energy_samples() &&
            compact.margin_db >= inputs.reserve_db && manual.margin_db >= inputs.reserve_db &&
            compact.tx_joules_per_bit < manual.tx_joules_per_bit,
            "Matrix FHSS fallback changed a manual dwell or useful tone energy");
    for (const auto* link : {&compact, &manual}) {
        const auto& profile = link->profile;
        const double ramps_per_word = 2. * profile.groups_per_word() / profile.groups_per_dwell();
        const double ramp = profile.ramp_samples(), ramp_energy = (3. * ramp + 1.) / 8.;
        const double active = profile.data_energy_samples() + ramps_per_word * ramp;
        const double energy = profile.data_energy_samples() + ramps_per_word * ramp_energy;
        require(std::abs(profile.mean_tx_active_samples() - active) < 1.e-8 &&
                std::abs(profile.mean_tx_energy_samples() - energy) < 1.e-8 &&
                std::abs(link->tx_joules_per_bit - .002 * energy / (profile.iq_rate_hz() * 10)) < 1.e-12,
                "Matrix FHSS failed to charge the joined tones and physical ramps to transmitted energy");
    }
    const auto longer = quote(110.), shortest = quote(110., 400), middle = quote(110., 2000);
    require(longer.fits && shortest.fits && middle.fits && longer.profile.fhss.dwell_ms == 40000 &&
            std::abs(longer.word_seconds - dense_mean(longer.profile)) < 1.e-9 &&
            std::abs(middle.word_seconds - dense_mean(middle.profile)) < 1.e-9 &&
            std::abs(shortest.word_seconds - dense_mean(shortest.profile)) < 1.e-9,
            "Matrix did not minimize mean word duration across shared and split dwells");
    // The 40 s profile's first word lasts 5.20 s, but a word crossing
    // a hop lasts 5.28 s. Both drift settings exceed the radius floor.
    auto drifting = inputs;
    drifting.path_loss_db = 110.;
    const auto held = plan_link(drifting, Profile{.address_mode = AddressMode::utc}, Waveform::standard);
    drifting.drift_hz_per_second = .9;
    const auto lower = plan_search_for_profile(drifting, held.profile);
    drifting.drift_hz_per_second = 1.;
    const auto upper = plan_search_for_profile(drifting, held.profile);
    require(std::abs(upper.carrier_radius_hz - lower.carrier_radius_hz - .1 * 5.28 / 2.) < 1.e-5,
            "Matrix FHSS carrier search did not cover drift over the longest word");
    const auto mfsk = quote(120.);
    require(mfsk.fits && mfsk.profile.coded_mfsk && mfsk.profile.fsk_rate_hz() == 6.25 &&
            mfsk.margin_db >= inputs.reserve_db && mfsk.profile.fhss.dwell_ms == 40000,
            "Matrix lost a shorter weak-link cadence");
    // The generated RF channels extend beyond the nominal 14 MHz dial.
    // At 130 dB their full oscillator bound moves the short-cadence
    // qualification boundary. Even the 2 s dwell now has a public-grid
    // bound below one word. Auto falls back to the shortest mean word.
    const auto guarded = quote(130.), nearby = quote(129.5), short_dwell = quote(130., 4000);
    const auto two_seconds = quote(129.5, 2000);
    const auto grid = estimate_data_observer(two_seconds);
    const auto observer = estimate_data_observer(nearby);
    require(guarded.fits && guarded.profile.coded_mfsk && guarded.margin_db >= inputs.reserve_db &&
            guarded.declared_oscillators.shift_hz > inputs.shift_hz &&
            guarded.search.carrier_radius_hz == plan_search_for_profile(inputs, guarded.profile).carrier_radius_hz &&
            nearby.fits && nearby.profile.coded_mfsk && nearby.profile.fsk_rate_hz() == .78125 &&
            nearby.profile.fhss.dwell_ms == 40000 && nearby.margin_db >= inputs.reserve_db &&
            observer && observer->time_ratio < 1. && two_seconds.fits && grid &&
            grid->method == ObserverMethod::tone_grid && grid->time_ratio < 1. &&
            nearby.word_seconds < two_seconds.word_seconds &&
            short_dwell.fits && short_dwell.profile.coded_mfsk && short_dwell.profile.fsk_rate_hz() == .78125 &&
            short_dwell.margin_db >= inputs.reserve_db && short_dwell.word_seconds < 1.1 * guarded.word_seconds,
            "Matrix lost the guarded weak-link bound or a viable shorter cadence");
}

void check_eme_observer() {
    LinkInputs in{.transmit_dbm = 10. * std::log10(1.5e6), .path_loss_db = 186.,
        .noise_dbm_hz = -178., .reserve_db = 3., .shift_hz = 5.8e9, .baseband_oscillator = "crystal",
        .shift_oscillator = "gpsdo-xo", .spread = "eme-focused",
        .oscillator_environment = OscillatorEnvironment::verified_lock};
    const auto quote = [&](FhssMode mode, unsigned dwell = 0) {
        in.fhss = {.mode = mode, .dwell_ms = dwell};
        return plan_link(in, Profile{.address_mode = AddressMode::utc}, Waveform::fast_31);
    };
    const auto off = quote(FhssMode::off), eu = quote(FhssMode::eu), fcc = quote(FhssMode::fcc);
    // Independent midpoint covariance calculation in observer-screen/eme-onset.cpp.
    const auto check_onset = [](const LinkPlan& plan, double word, double quiet, double emitted) {
        const auto estimate = estimate_data_observer(plan);
        require(plan.fits && plan.simulation_channel == Channel::diffuse && plan.profile.position_count() == 64 &&
                plan.profile.fsk_rate_hz() == 31.25 && plan.word_seconds == word &&
                estimate && estimate->method == ObserverMethod::first_tone &&
                std::abs(estimate->seconds_from_emission - emitted) < 1.e-7 &&
                std::abs(estimate->time_ratio * word - quiet - emitted) < 1.e-7 &&
                radiometer_data_time_ratio(plan) == estimate->time_ratio,
                "Matrix EME observer lost the first-tone search, ramp, guard or word time");
    };
    check_onset(off, 1.024, 0., .001787314); // 2 ms internal rise on this manual grid.
    check_onset(eu, 1.28, .020, .009806933);
    check_onset(fcc, 1.28, .020, .010041309);
    check_onset(quote(FhssMode::fcc, 1000), 16./13., .060, .010041309);

    // Across the old gap both kinds of estimate use a physical elapsed time.
    for (const auto* plan : {&off, &fcc}) {
        double previous = 0.;
        for (double level : {35.25, 35., 34.5, 34.25, 32.5, 32.25, 30.75, 30.5, 20., 10.}) {
            const auto q = estimate_data_observer(*plan, level);
            const auto guard = q ? q->time_ratio * plan->word_seconds - q->seconds_from_emission : -1.;
            require(q && q->time_ratio >= previous && q->seconds_from_emission > 0. &&
                    (std::abs(guard) < 1.e-8 || (plan == &fcc && std::abs(guard - .020) < 1.e-8)),
                    "Matrix returned an earlier or missing estimate for a weaker replay");
            previous = q->time_ratio;
        }
    }
    require(estimate_data_observer(fcc, 40.)->method == ObserverMethod::first_tone &&
            estimate_data_observer(fcc, 35.)->method != ObserverMethod::first_tone &&
            !estimate_data_observer(fcc, std::numeric_limits<double>::quiet_NaN()),
            "Matrix lost the first-tone boundary or accepted an invalid level");
}

void check_observer_presets() {
    const Profile utc{.address_mode = AddressMode::utc};
    const auto elapsed = [](const LinkPlan& plan, ObserverMethod method) {
        const auto observation = estimate_data_observer(plan);
        require(plan.fits && observation && observation->method == method,
                "Matrix observer failed to select the expected detector for a preset");
        return observation->time_ratio * plan.word_seconds;
    };
    // Independent disk integration and split midpoint controls in
    // _appraisal/algorithms-matrixModem/observer-screen/eme-onset.cpp.
    LinkInputs acoustic{.transmit_dbm = 30., .path_loss_db = 4.21, .noise_dbm_hz = -73.5, .reserve_db = 60.,
        .shift_oscillator = "crystal", .spread = "none"};
    const auto flat = plan_link(acoustic, utc);
    const auto limit = estimate_data_observer(flat, 120.);
    const auto tapered = estimate_data_observer(flat);
    const auto moderate = estimate_data_observer(flat, 35.);
    const auto uncertain = estimate_data_observer(flat, 35., 100);
    require(limit && limit->resolution_limited && limit->seconds_from_emission == 2. / flat.profile.iq_rate_hz() &&
            tapered && !tapered->resolution_limited && tapered->seconds_from_emission == 3./8000. &&
            moderate && !moderate->resolution_limited && moderate->method == ObserverMethod::first_tone &&
            moderate->seconds_from_emission == 54./8000. && uncertain && uncertain->seconds_from_emission == 69./8000.,
            "Matrix flat-channel detection lost the native cadence or noncentral power law");
    acoustic.fhss.mode = FhssMode::fcc;
    const auto gated = plan_link(acoustic, utc);
    require(gated.profile.fhss.dwell_ms == 40000 && gated.profile.groups_per_dwell() == 1245 && gated.profile.groups_per_word() == 16 &&
            std::abs(elapsed(gated, ObserverMethod::first_tone) - .060875) < 1.e-8,
            "Matrix detected Acoustic FHSS during its quiet guard or ignored its ramp");

    LinkInputs vhf{.transmit_dbm = 10. * std::log10(4.e4), .path_loss_db = 200., .noise_dbm_hz = -174.,
        .shift_hz = 144.e6, .shift_oscillator = "ic-7100", .spread = "hf-best"};
    for (const double rf : {144.e6, 450.e6}) {
        vhf.shift_hz = rf;
        vhf.fhss = {};
        const auto off = plan_link(vhf, utc);
        vhf.fhss.mode = FhssMode::fcc;
        const auto hops = plan_link(vhf, utc);
        const bool uhf = rf == 450.e6;
        require(off.profile.coded_mfsk && hops.profile.coded_mfsk &&
                std::abs(elapsed(off, ObserverMethod::tone_grid) - (uhf ? 10.88 : 16.512)) < 1.e-6 &&
                std::abs(elapsed(hops, ObserverMethod::tone_grid) - (uhf ? 16.48 : 35.456)) < 1.e-6 &&
                hops.profile.fhss.dwell_ms == (uhf ? 40000u : 10000u),
                "Matrix VHF/UHF observer or Auto dwell changed");
        // Keep the independent single-tone onset controls on the original
        // explicitly selected 15.625 Hz lattice with extended holds.
        const auto held_hops = plan_link(vhf, utc, Waveform::mid_15);
        vhf.fhss = {};
        const auto held = plan_link(vhf, utc, Waveform::mid_15);
        require(std::abs(elapsed(held, ObserverMethod::first_tone) - .889643232) < 1.e-6 &&
                std::abs(elapsed(held_hops, ObserverMethod::first_tone) - 1.47909894) < 1.e-6 &&
                held_hops.profile.fhss.dwell_ms == 40000, "Matrix held VHF/UHF observer or dwell changed");
        if (rf == 144.e6) {
            vhf.fhss = {.mode = FhssMode::fcc, .dwell_ms = 1000};
            const auto manual = plan_link(vhf, utc, Waveform::mid_15);
            require(manual.profile.fhss.dwell_ms == 1000 && elapsed(manual, ObserverMethod::tone_power) > 1.,
                    "Matrix rolling detection extrapolated the opening tone through a retune");
        }
    }
    LinkInputs sub9{.transmit_dbm = 10. * std::log10(50.), .path_loss_db = 109., .noise_dbm_hz = -89.,
        .baseband_oscillator = "gpsdo-xo", .spread = "sub9-best",
        .oscillator_environment = OscillatorEnvironment::verified_lock, .carrier_hz = 8125.};
    require(std::abs(elapsed(plan_link(sub9, utc), ObserverMethod::first_tone) - 117.2773) < .001,
            "Matrix Sub9 observer lost the physical clock or delay units");
    LinkInputs hf{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 150., .noise_dbm_hz = -170.,
        .shift_hz = 30.e6, .shift_oscillator = "cb-ssb", .spread = "hf-worst"};
    const auto off = plan_link(hf, utc);
    hf.fhss.mode = FhssMode::eu;
    const auto hops = plan_link(hf, utc);
    const double first = elapsed(off, ObserverMethod::tone_power), across = elapsed(hops, ObserverMethod::tone_power);
    require(std::abs(first - .372802168) < 1.e-7 && std::abs(across - .586079670) < 1.e-7,
            "Matrix HF search lost the clipped opening or rolling retune");
    const auto single = estimate_data_observer(hops, 14.);
    const auto repeated = estimate_data_observer(hops, 10.);
    require(single && single->method == ObserverMethod::channel_power &&
            single->time_ratio * hops.word_seconds < 40. && repeated &&
            repeated->method == ObserverMethod::tone_power && repeated->time_ratio > 1.,
            "Matrix lost the channel search or incorrectly reset a weak observation at the word boundary");

    // The current HF Console preset uses a different link from the historical
    // independent 200 Hz C/N0 control above.
    LinkInputs console_hf{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 140.,
        .noise_dbm_hz = -146., .shift_hz = 30.e6, .shift_oscillator = "ic-7100", .spread = "hf-worst"};
    const auto console_off = plan_link(console_hf, utc);
    console_hf.fhss.mode = FhssMode::eu;
    const auto console_eu = plan_link(console_hf, utc);
    console_hf.fhss.mode = FhssMode::fcc;
    const auto console_fcc = plan_link(console_hf, utc);
    require(console_off.fits && console_eu.fits && console_fcc.fits &&
            std::abs(console_off.cn0_db_hz - 9.01029995664) < 1.e-8 &&
            console_off.word_seconds == 1126.40 && console_off.profile.mfsk_interleave_depth() == 5 &&
            console_off.profile.mfsk_page_search && console_off.profile.copies == 55 &&
            console_eu.profile.fhss.dwell_ms == 20000 &&
            console_fcc.profile.fhss.dwell_ms == 20000 && console_eu.profile.copies == 113 &&
            console_fcc.profile.copies == 113 && console_off.profile.position_count() == 32 &&
            std::abs(elapsed(console_off, ObserverMethod::wideband) - 850.551177357) < 1.e-6 &&
            std::abs(elapsed(console_eu, ObserverMethod::wideband) - 170784.6024) < .001 &&
            std::abs(elapsed(console_fcc, ObserverMethod::wideband) - 170784.6024) < .001,
            "Matrix HF Console preset lost its link budget or observer timing");

    for (const auto* plan : {&console_off, &console_eu, &console_fcc}) {
        const auto& p = plan->profile;
        require(p.coded_mfsk && p.fsk_rate_hz() == (p.fhss.enabled() ? 3.125 : 1.5625) &&
                p.tone_spacing_hz() == 62.5 && p.tone_count() == (p.fhss.enabled() ? 3616u : 1760u) && plan->margin_db >= console_hf.reserve_db &&
                plan->word_seconds <= 1322. && plan->tx_joules_per_bit <= .263 &&
                plan->estimated_receiver_work <= 1. && plan->search.clock_trial_ppm == 100.f &&
                plan->search.spread && plan->search.carrier_radius_hz >= 30.f,
                "Matrix Auto lost the weak HF MFSK rate, receiver envelope, reserve or cost limits");
    }
    for (auto dwell : fhss_dwells_ms) {
        console_hf.fhss.dwell_ms = dwell;
        const auto trial = plan_link(console_hf, utc);
        const auto peer = plan_search_for_profile(console_hf, trial.profile);
        // Full-envelope planning keeps this weak peer link at 3.125 Hz
        // across the tested dwell settings. Mandatory keyed-turn energy is
        // included in the copy count and duration.
        require(trial.fits && trial.profile.coded_mfsk && trial.profile.fsk_rate_hz() == 3.125 &&
                trial.profile.fhss.dwell_ms == dwell &&
                trial.word_seconds <= 1856. && trial.tx_joules_per_bit <= .263 &&
                trial.estimated_receiver_work <= 1.0656 &&
                trial.margin_db >= console_hf.reserve_db && trial.search.spread == peer.spread &&
                trial.search.clock_trial_ppm == peer.clock_trial_ppm && trial.search.carrier_radius_hz == peer.carrier_radius_hz,
                "Matrix HF peer lost the selected dwell or short-symbol receiver");
    }

    // Explicit rolling waveform control. Tightening the reserve steps
    // back through equal-energy schedules.
    // At two visits the observer crosses its threshold partway through
    // the second tone. Preserve the original single-visit control too.
    console_hf.fhss = {};
    struct VisitCase { double reserve; unsigned copies; double seconds; std::uint64_t hash; };
    for (const auto test : {VisitCase{3., 10, 850.547177357, 0x1c1f27d14e3fa6d8ULL},
                            VisitCase{3.5, 5, 156.692701383, 0x20ce88df94b0199dULL},
                            VisitCase{3.9, 2, 73.0877770182, 0xef57ed25cdb90f34ULL},
                            VisitCase{4., 1, 57.5680449219, 0x763c86ed4ca76dabULL}}) {
        console_hf.reserve_db = test.reserve;
        const auto plan = plan_link(console_hf, utc, Waveform::mid_15_62);
        const auto& p = plan.profile;
        const auto peer = plan_search_for_profile(console_hf, p);
        require(plan.fits && plan.margin_db >= test.reserve && p.copies == test.copies &&
                p.cells_per_tone * p.copies == 1600 && p.acquisition_step_samples() == 32 * cell_samples &&
                p.utc_key_slot() == std::chrono::milliseconds(2048) && p.address_step() == 1600 &&
                std::abs(plan.tx_joules_per_bit - .65536) < 1.e-10 && plan.estimated_receiver_work <= 1. &&
                plan.search.carrier_restart_bins == 3 && peer.carrier_restart_bins == plan.search.carrier_restart_bins &&
                peer.spread_bins == plan.search.spread_bins && peer.wide_offset_section_bins == plan.search.wide_offset_section_bins &&
                std::abs(elapsed(plan, p.copies == 10 ? ObserverMethod::wideband : ObserverMethod::tone_power) -
                         test.seconds) < 1.e-6,
                "Matrix HF visit selection lost reserve, UTC timing, restart coverage or observer prefix");
        const auto schedule = make_schedule(p, test_key(), 878906250);
        require(fingerprint(p, schedule).fnv64 == test.hash, "Matrix HF interleaved keyed schedule changed");
        for (std::size_t i = symbols; i < schedule.tones.size(); ++i)
            require(schedule.tones[i].symbol == schedule.tones[i % symbols].symbol,
                    "Matrix HF interleaved symbols lost round spacing");
    }
}

void check_fhss(const datapump::Crypto& key) {
    using namespace std::chrono_literals;
    constexpr std::uint64_t ordinal = 731;
    constexpr std::uint16_t payload = 0x16d;
    const Fhss channels{.mode = FhssMode::list, .dwell_ms = 400,
                        .shifts_hz = {0., 10'000., 20'000., 30'000., 40'000., 50'000.}};
    Profile base{.epoch = 0x1020304050607080ULL, .fhss = channels};
    // At 16 kHz each fast-31 tone occupies 512 samples. Every useful
    // opportunity is scored, including those crossing a DATA word boundary.
    for (const auto [dwell, tones] : std::array<std::pair<unsigned, unsigned>, 5>{{
             {400, 10}, {1000, 26}, {2000, 57}, {4000, 120}, {40000, 1245}}}) {
        auto p = base;
        p.copies = 1;
        p.waveform = Waveform::fast_31;
        p.fhss.dwell_ms = dwell;
        require((p.dwell_samples() - 2 * p.flat_offset()) / p.tone_samples() == tones &&
                p.tones_per_hop() * p.groups_per_dwell() == tones,
                "Matrix FHSS discarded useful tone opportunities");
        if (dwell == 4000)
            require(p.groups_per_word() == 4 && p.groups_per_dwell() == 15 &&
                    p.word_offset(0, 15) == 4 * p.dwell_samples(),
                    "Matrix four-second dwells lost the 15-word calendar");
    }
    // With 16 or 17 cells, the leftover part of a 10 s dwell used to
    // force a whole word's wait or more than 32 cold UTC candidates.
    for (unsigned cells : {16u, 17u}) {
        auto p = base;
        p.address_mode = AddressMode::utc;
        p.waveform = Waveform::standard;
        p.copies = 1;
        p.cells_per_tone = cells;
        p.fhss.dwell_ms = 10000;
        p.validate();
        const auto start = utc_data_start_at_or_after(UtcTime{1'800'000'000s}, p);
        const auto address = utc_opening_address(start, p);
        const auto menu = utc_packed_addresses(p, start, start, {});
        require(p.utc_key_slot() >= 500ms && p.utc_opening_period() < 3s &&
                menu.first <= address && address - menu.first < menu.count &&
                utc_opening_time(address + p.address_step(), p) - start ==
                    p.word_samples(address) * std::chrono::nanoseconds{p.iq_sample_period_ns()},
                "Matrix manual long tones exceeded the UTC menu or lost the physical dwell cadence");
    }
    // A late opening, including one between 2 s and 4 s, must preserve
    // the exact RF clock. Exercise every sampled phase at each IQ rate.
    for (const auto waveform : supported_waveforms) {
        if (waveform == Waveform::sub9) continue;
        for (const auto dwell : fhss_dwells_ms) {
            auto p = base;
            p.address_mode = AddressMode::utc;
            p.waveform = waveform;
            p.copies = 1;
            p.fhss.dwell_ms = dwell;
            p.validate();
            const auto n = p.tone_count(), tone = p.tone_samples(), dwell_samples = p.dwell_samples();
            const auto edge = p.flat_offset(), ramp = p.ramp_samples();
            const auto capacity = (dwell_samples - 2 * edge) / tone;
            const auto q = std::gcd(n, capacity), g = n / q, k = capacity / q;
            const auto stride = p.address_step();
            const auto cycle = g * dwell_samples;
            const auto first = (1'800'000'000ULL * p.iq_rate() / cycle) * k * stride;
            require(p.tones_per_hop() == q && p.groups_per_word() == g && p.groups_per_dwell() == k &&
                    p.packed() == (k > 1) && p.fractional_dwell() == (k > 1 && g > 1) &&
                    p.single_tone_dwell() == (capacity == 1) &&
                    p.word_offset(first, k) == cycle,
                    "Matrix dense word and physical dwell cycles diverged");
            const auto slot_start = [&](std::size_t slot) {
                return slot ? edge + slot * q * tone : std::size_t{0};
            };
            auto shortest = std::numeric_limits<std::size_t>::max(), longest = std::size_t{0};
            for (std::size_t j = 0; j < k; ++j) {
                const auto address = first + j * stride;
                const auto phase = j * g % k;
                const auto offset = [&](std::size_t group) {
                    const auto total = phase + group;
                    return total / k * dwell_samples + slot_start(total % k) - slot_start(phase);
                };
                require(p.dwell_phase(address) == slot_start(phase) && p.word_samples(address) == offset(g) &&
                        p.word_index(address, p.word_samples(address) - 1) == 0 &&
                        p.word_index(address, p.word_samples(address)) == 1 &&
                        p.word_index(address, cycle - 1) == k - 1 && p.word_index(address, cycle) == k,
                        "Matrix dense word clock changed its phase or inverse");
                shortest = std::min(shortest, offset(g));
                longest = std::max(longest, offset(g));
                const auto isolated = p.train_fades(address, {});
                const auto joined = p.train_fades(address, {true, true});
                require(isolated.previous == (phase != 0) &&
                        isolated.next == ((phase + g) % k != 0) && !joined.previous && !joined.next,
                        "Matrix dense train edge fades changed");
                for (std::size_t group = 0; group < g; ++group) {
                    const auto slot = (phase + group) % k;
                    const auto onset = offset(group) + (slot ? 0 : edge);
                    const auto finish = onset + q * tone;
                    const auto envelope = p.group_envelope(group, address);
                    require(p.group_offset(group, address) == offset(group) &&
                            p.tone_offset(group * q, address) == onset &&
                            p.tone_offset(group * q + q - 1, address) == finish - tone &&
                            envelope.begin == onset - (slot ? 0 : ramp) &&
                            envelope.end == finish + (slot + 1 == k ? ramp : 0) &&
                            envelope.ramp_up == (slot == 0) && envelope.ramp_down == (slot + 1 == k),
                            "Matrix dense group crossed a physical dwell or left a filler gap");
                }
                // Non-packed calendars retain their existing UTC bucket
                // addressing. For packed words check every launch substep.
                if (!p.packed()) continue;
                for (std::size_t launch = 0; launch < stride; ++launch) {
                    const auto at = address + launch;
                    const auto epoch = utc_opening_time(at, p);
                    const auto next = utc_opening_time(at + 1, p);
                    const auto tick = std::chrono::nanoseconds{p.iq_sample_period_ns()};
                    require(utc_data_start_at_or_after(epoch - 1ns, p) == epoch &&
                            utc_data_start_at_or_after(epoch, p) == epoch &&
                            utc_data_start_at_or_after(epoch + 1ns, p) == next &&
                            utc_opening_address(epoch, p) == at &&
                            next - epoch <= p.utc_opening_period() && next - epoch >= p.utc_key_slot() &&
                            p.utc_opening_period() <= max_automatic_utc_opening_period &&
                            utc_transmit_word_address(p, epoch, 1) == at + stride &&
                            utc_opening_time(at + stride, p) - epoch == p.word_samples(at) * tick &&
                            p.audio_samples(p.word_samples(at)) * p.iq_rate() == p.word_samples(at) * audio_rate,
                            "Matrix dense UTC launch clock rounded or accumulated a sample gap");
                    const auto exact = utc_packed_addresses(p, epoch, next - 1ns, {0ns, 0ns});
                    require(exact.first == at && exact.count == 1,
                            "Matrix dense UTC packed acquisition changed a grid endpoint");
                }
            }
            require(p.block_samples() == p.word_samples(0) && p.min_word_samples() == shortest &&
                    p.max_word_samples() == longest &&
                    std::abs(p.mean_word_seconds() - double(cycle) / (k * p.iq_rate())) < 1.e-9,
                    "Matrix dense word duration bounds or average changed");

        }
    }
    const auto preview = [&](const Profile& profile, const datapump::Crypto& k, std::uint64_t address) {
        const auto n = 1 + (profile.block_samples() - 1) / profile.dwell_samples();
        return fhss_shifts(profile, k, address, {}, 0, n);
    };
    const auto shifts = preview(base, key, ordinal);
    require(shifts.size() >= 2 * channels.shifts_hz.size() && shifts == preview(base, key, ordinal),
            "Matrix FHSS did not repeat its keyed schedule");
    for (std::size_t first = 0; first + channels.shifts_hz.size() <= shifts.size(); first += channels.shifts_hz.size()) {
        std::vector<double> cycle(shifts.begin() + first, shifts.begin() + first + channels.shifts_hz.size());
        std::ranges::sort(cycle);
        require(cycle == channels.shifts_hz, "Matrix FHSS cycle is not a permutation of the configured list");
    }
    require(fhss_shifts(base, key, ordinal, {}, 3, 5) == std::vector<double>(shifts.begin() + 3, shifts.begin() + 8),
            "Matrix FHSS random access changed the hop order");
    const auto schedule = make_schedule(base, key, ordinal);
    require(same_schedule(schedule, make_schedule(base, key, ordinal)), "Matrix FHSS schedule is not repeatable");
    for (std::size_t i = 0; i < schedule.tones.size(); ++i) {
        const auto channel = schedule.tones[i].fhss_channel;
        require(channel < channels.shifts_hz.size() &&
                channels.shifts_hz[channel] == shifts[base.tone_offset(i) / base.dwell_samples()],
                "Matrix FHSS tone did not use the RF shift at its onset");
    }

    auto changed = base;
    changed.nominal_shift_hz = 10;
    require(changed.channel_address() == base.channel_address() && preview(changed, key, ordinal) == shifts &&
            same_schedule(schedule, make_schedule(changed, key, ordinal)),
            "Matrix FHSS changed within the same nominal FDMA interval");
    changed = base;
    changed.rf_shift_hz = 25'000.;
    require(preview(changed, key, ordinal) != shifts, "Matrix FHSS ignored the FDMA address");
    changed = base;
    changed.fec_channel = 1;
    require(preview(changed, key, ordinal) != shifts, "Matrix FHSS ignored the FEC address");
    require(preview(base, key, ordinal + 1) != shifts, "Matrix FHSS ignored the word address");
    changed = base;
    changed.epoch++;
    require(preview(changed, key, ordinal) != shifts, "Matrix FHSS ignored the epoch");
    changed = base;
    changed.fhss.shifts_hz.back() += 5000.;
    require(preview(changed, key, ordinal) != shifts, "Matrix FHSS ignored a list value");
    changed = base;
    std::swap(changed.fhss.shifts_hz[0], changed.fhss.shifts_hz[1]);
    require(preview(changed, key, ordinal) != shifts, "Matrix FHSS ignored list order");
    std::array<std::uint8_t, 64> root_a{}, root_b{};
    root_a.fill(0x42);
    root_b.fill(0xb7);
    const auto other_key = datapump::Crypto::from_independent_roots(root_a, root_b);
    require(preview(base, other_key, ordinal) != shifts, "Matrix FHSS ignored the key");

    auto utc = base;
    utc.address_mode = AddressMode::utc;
    constexpr std::uint64_t opening = 900'000'001;
    const auto first = make_utc_opening_schedule(utc, key, opening);
    const auto restarted = make_utc_opening_schedule(utc, key, opening + 1);
    require(first.ordinal == restarted.ordinal && first.utc_opening != restarted.utc_opening,
            "Matrix FHSS restart fixture no longer shares a UTC bucket");
    const auto utc_count = 1 + (utc.block_samples() - 1) / utc.dwell_samples();
    const auto utc_first = fhss_shifts(utc, key, first.ordinal, opening, 0, utc_count);
    const auto utc_restart = fhss_shifts(utc, key, restarted.ordinal, opening + 1, 0, utc_count);
    require(utc_first != utc_restart &&
            same_schedule(first, make_utc_opening_schedule(utc, key, opening)),
            "Matrix FHSS UTC restart did not independently address the opening");

    const auto rejects = [](auto&& operation) {
        try { operation(); } catch (const std::invalid_argument&) { return true; }
        return false;
    };
    const auto reject_profile = [&](const Profile& profile) {
        require(rejects([&] { profile.validate(); }), "Matrix accepted invalid FHSS settings");
    };
    changed = base;
    changed.fhss.dwell_ms = 401;
    reject_profile(changed);
    changed = base;
    changed.fhss.shifts_hz = {0.};
    reject_profile(changed);
    changed.fhss.shifts_hz = {0., 0.};
    reject_profile(changed);
    changed.fhss.shifts_hz = {-1., 0.};
    reject_profile(changed);
    changed.fhss.shifts_hz = {0., std::numeric_limits<double>::quiet_NaN()};
    reject_profile(changed);
    changed.fhss.shifts_hz.clear();
    for (unsigned i = 0; i < max_fhss_list_size; ++i)
        changed.fhss.shifts_hz.push_back(159512.5 + 62.5 * i);
    changed.copies = 32; // Two tones per dwell and one complete 512-hop permutation.
    const auto dense = preview(changed, key, 0);
    auto ordered = dense;
    std::ranges::sort(ordered);
    require(ordered == changed.fhss.shifts_hz, "Dense Matrix FHSS cycle wrapped or omitted high channels");
    auto named_list = changed;
    named_list.fec_channel = FecChannel::parse("field");
    require(preview(named_list, key, 0) != dense, "Long FHSS list ignored a full-length FEC name");
    named_list.fhss.shifts_hz.resize(200);
    require(fhss_shifts(named_list, key, 0, {}, 0, 200).size() == 200,
            "Full-length FEC name prevented a 200-hop permutation");
    const auto actual = make_schedule(changed, key, 0);
    for (std::size_t i = 0; i < actual.tones.size(); ++i)
        require(changed.fhss.shifts_hz.at(actual.tones[i].fhss_channel) == dense.at(i / 2),
                "Dense Matrix FHSS DATA and RF preview chose different channels");
    std::swap(changed.fhss.shifts_hz[500], changed.fhss.shifts_hz[501]);
    const auto reordered = preview(changed, key, 0);
    require(std::inner_product(reordered.begin(), reordered.end(), dense.begin(), 0,
                               std::plus<>{}, std::not_equal_to<>{}) > 2,
            "Matrix FHSS ignored the order of entries beyond the original list limit");
    changed.copies = 64;
    require(rejects([&] { (void)fhss_shifts(changed, key, ordinal, {}, 0, max_fhss_list_size + 1); }),
            "Matrix FHSS accepted an oversized preview");
    changed.fhss.shifts_hz.push_back(200000.);
    reject_profile(changed);
    changed.fhss.shifts_hz.pop_back();
    changed.fhss.shifts_hz.back() = changed.fhss.shifts_hz.front();
    reject_profile(changed);
    changed = base;
    changed.hopping = true;
    reject_profile(changed);
    changed = base;
    changed.waveform = Waveform::sub9;
    reject_profile(changed);
    changed = base;
    changed.cells_per_tone = 8;
    reject_profile(changed);
    require(rejects([&] { (void)fhss_shifts(base, key, ordinal, {}, shifts.size(), 1); }),
            "Matrix FHSS accepted an out-of-word preview");

    for (const auto waveform : {Waveform::standard, Waveform::fast_62}) {
        for (const unsigned dwell : {400u, 1000u}) {
            auto profile = base;
            profile.waveform = waveform;
            profile.fhss.dwell_ms = dwell;
            profile.validate();
            const auto s = make_schedule(profile, key, ordinal);
            const auto iq = modulate(profile, s, payload, 1.f, {true, true});
            const auto isolated_iq = modulate(profile, s, payload);
            require(iq.size() == profile.word_samples(ordinal) && isolated_iq.size() == iq.size(),
                    "Matrix FHSS IQ length changed");
            const auto group = profile.tones_per_hop(), ramp = profile.ramp_samples();
            const auto fades = profile.train_fades(ordinal, {});
            if (fades.previous)
                require(std::abs(isolated_iq.front()) < 1.e-6 &&
                        std::abs(std::abs(isolated_iq[ramp / 2]) - .5) < .05 &&
                        std::abs(std::abs(iq.front()) - 1.) < 2.5e-5,
                        "Matrix isolated FHSS train lost its leading taper");
            if (fades.next)
                require(std::abs(isolated_iq.back()) < 1.e-6 &&
                        std::abs(std::abs(isolated_iq[iq.size() - 1 - ramp / 2]) - .5) < .05 &&
                        std::abs(std::abs(iq.back()) - 1.) < 2.5e-5,
                        "Matrix isolated FHSS train lost its trailing taper");
            for (std::size_t t = 0; t < s.tones.size(); t += group) {
                const auto end = std::min(t + group, s.tones.size()) - 1;
                const auto envelope = profile.group_envelope(t / group, ordinal);
                const auto onset = profile.tone_offset(t, ordinal);
                const auto finish = profile.tone_offset(end, ordinal) + profile.tone_samples();
                if (envelope.ramp_up) {
                    const auto start = profile.group_offset(t / group, ordinal);
                    require(std::abs(iq[envelope.begin]) < 1.e-6 &&
                            std::abs(std::abs(iq[envelope.begin + ramp / 2]) - .5) < .05,
                            "Matrix FHSS IQ leading physical ramp is incorrect");
                    for (auto sample = start; sample < envelope.begin; ++sample)
                        require(std::abs(iq[sample]) < 1.e-6, "Matrix FHSS emitted during a leading quiet guard");
                } else {
                    require(envelope.begin == onset && std::abs(std::abs(iq[onset]) - 1.) < 2.5e-5,
                            "Matrix FHSS tapered inside a physical dwell");
                }
                if (envelope.ramp_down) {
                    require(std::abs(iq[envelope.end - 1]) < 1.e-6 &&
                            std::abs(std::abs(iq[finish + ramp / 2]) - .5) < .05,
                            "Matrix FHSS IQ trailing physical ramp is incorrect");
                    const auto end_group = profile.group_offset(t / group + 1, ordinal);
                    for (auto sample = envelope.end; sample < end_group; ++sample)
                        require(std::abs(iq[sample]) < 1.e-6, "Matrix FHSS emitted during a trailing quiet guard");
                } else {
                    require(envelope.end == finish && std::abs(std::abs(iq[finish - 1]) - 1.) < 2.5e-5,
                            "Matrix FHSS tapered inside a physical dwell");
                }
            }
            const AudioWaveform audio(profile, s, payload);
            const auto pcm = modulate_audio(profile, s, payload);
            require(pcm.size() == profile.audio_samples(iq.size()) && audio.size_samples() == pcm.size(),
                    "Matrix FHSS PCM length differs from IQ duration");
            // Seek across the beginning, a dwell boundary, and the final partial dwell.
            for (const auto start : {std::size_t{0}, std::min(profile.audio_samples(profile.dwell_samples()), pcm.size() / 2) - 37,
                                     pcm.size() - 97}) {
                std::array<float, 128> chunk{};
                const auto n = audio.render(chunk, start);
                require(n == std::min(chunk.size(), pcm.size() - start), "Matrix FHSS PCM seek length changed");
                for (std::size_t i = 0; i < n; ++i)
                    require(std::abs(chunk[i] - pcm[start + i]) < 1.e-6,
                            "Matrix FHSS PCM changed when rendered in chunks");
            }
            std::array<float, 128> split{};
            const auto start = std::min(profile.audio_samples(profile.dwell_samples()), pcm.size() / 2) - 37;
            require(audio.render(std::span(split).first(39), start) == 39 &&
                    audio.render(std::span(split).subspan(39), start + 39) == split.size() - 39,
                    "Matrix FHSS split PCM render failed");
            for (std::size_t i = 0; i < split.size(); ++i)
                require(std::abs(split[i] - pcm[start + i]) < 1.e-6, "Matrix FHSS PCM split changed samples");
        }
    }

    auto rolling = base;
    rolling.copies = 1;
    rolling.cells_per_tone = 800;
    rolling.fhss.dwell_ms = 10000;
    rolling.validate();
    require(rolling.long_tone_energy() && !rolling.guarded_hops(), "Matrix FHSS rolling geometry changed");
    const auto dwell = rolling.dwell_samples();
    const auto total = rolling.block_samples();
    require(total % dwell != 0 && rolling.fhss_gain(0) == 0 &&
            rolling.fhss_gain(dwell - 1) == 0 && rolling.fhss_gain(dwell) == 0 &&
            rolling.fhss_gain(total - 1) == 0 && rolling.fhss_gain(total) == 0 &&
            rolling.fhss_gain(dwell / 2) == 1 && rolling.fhss_gain(total - dwell / 8) == 1,
            "Matrix FHSS rolling envelope did not guard complete and partial dwells");
    const auto rolling_schedule = make_schedule(rolling, key, ordinal);
    const AudioWaveform rolling_audio(rolling, rolling_schedule, payload);
    const auto audio_dwell = rolling.audio_samples(dwell);
    const auto audio_total = rolling_audio.size_samples();
    for (const auto start : {audio_dwell - 50, audio_dwell + 300, audio_total - 200}) {
        std::array<float, 128> whole{}, split{};
        require(rolling_audio.render(whole, start) == whole.size() &&
                rolling_audio.render(std::span(split).first(39), start) == 39 &&
                rolling_audio.render(std::span(split).subspan(39), start + 39) == split.size() - 39,
                "Matrix FHSS rolling PCM seek failed");
        for (std::size_t i = 0; i < whole.size(); ++i)
            require(std::abs(whole[i] - split[i]) < 1.e-6, "Matrix FHSS rolling PCM seek changed samples");
    }
}

void check_guarded_mfsk_aperture() {
    constexpr Profile utc{.address_mode = AddressMode::utc};
    // Independent absolute carriers, including both sides of the first
    // two guarded transitions for this oscillator pair.
    struct Point { double carrier, dbm; unsigned side; double rate; };
    for (const auto [carrier, dbm, side, rate] : {
            Point{50'000, 3.5, 1, 1.5625}, Point{28'719'317, 4.5, 1, 1.5625},
            Point{31'000'000, 5.1, 1, 1.5625}, Point{31'005'000, 5.1, 2, 3.125},
            Point{48'707'967, 5.1, 2, 1.5625}, Point{50'000'000, 5.1, 2, 1.5625},
            Point{62'220'000, 7., 3, 3.125}, Point{62'230'000, 7., 4, 3.125}}) {
        const auto audio = side == 1 ? 1550. : 1850.;
        const LinkInputs input{.transmit_dbm = dbm, .path_loss_db = 140., .noise_dbm_hz = -146.,
            .reserve_db = 3., .shift_hz = carrier - audio, .shift_oscillator = "ic-7100",
            .spread = "hf-worst", .carrier_hz = carrier};
        const auto plan = plan_link(input, utc);
        const auto& p = plan.profile;
        const auto s = plan_search_for_profile(input, p);
        // All eight original ten-minute budgets must still pass. Longer
        // tones buy five complete opening layouts at the same power.
        require(plan.fits && plan.margin_db >= input.reserve_db && plan.word_seconds <= 600. &&
                p.coded_mfsk && p.mfsk_layout_count() == 5 && p.fsk_rate_hz() <= rate && p.fsk_rate_hz() >= 1.5625 &&
                p.tone_spacing_hz() == 62.5 && plan.estimated_receiver_work <= 1. &&
                p.nominal_carrier_hz() == carrier &&
                p.receive_audio_center_hz() == audio && !p.fhss.enabled() &&
                s.spread && s.spread_bins == side && plan.search.spread_bins == side &&
                s.carrier_radius_hz <= side * Profile::mfsk_bin_hz,
                "Auto missed the HF power budget, RF center or full MFSK coverage");
        if (side > 1) {
            const double guard = double(s.carrier_radius_hz) + s.wide_offset_guard_hz;
            require(s.carrier_slew_hz_per_second && guard >= side * Profile::mfsk_bin_hz + 50. &&
                    guard >= s.carrier_radius_hz + plan.doppler_hz + 50. &&
                    plan.minimum_capture_audio_hz >= p.capture_audio_low_hz() &&
                    plan.maximum_capture_audio_hz <= p.capture_audio_high_hz(),
                    "MFSK aperture choice lost its spectral or Doppler guard");
        }
    }
}

void check_low_band_auto() {
    constexpr Profile utc{.address_mode = AddressMode::utc};
    LinkInputs link{.transmit_dbm = 10. * std::log10(13.), .path_loss_db = 120., .noise_dbm_hz = -108.,
        .reserve_db = 10., .shift_hz = 1.e6, .shift_oscillator = "ic-7100", .spread = "ft8-disturbed",
        .fhss = {.mode = FhssMode::fcc}};
    Profile reference{.copies = 4, .cells_per_tone = 12800, .address_mode = AddressMode::utc};
    if (reference.long_waveform_samples_fit()) {
        const auto plan = plan_link(link, utc);
        const auto& p = plan.profile;
        link.apply_channel(reference);
        configure_fhss(reference, link.fhss, plan.cn0_db_hz, link.spread);
        require(plan.fits && plan.margin_db >= link.reserve_db && p.copies == 16 && p.cells_per_tone == 3200 &&
                p.fhss == reference.fhss && p.fhss.dwell_ms == 20000 &&
                p.block_samples() == reference.block_samples() && p.utc_key_slot() == reference.utc_key_slot() &&
                p.mean_tx_energy_samples() == reference.mean_tx_energy_samples() &&
                p.acquisition_step_samples() == reference.acquisition_step_samples(),
                "Weak-link Auto changed energy, RF cadence or calendar instead of shortening FSK visits");
        auto search = plan_search_for_profile(link, p);
        search.quiet_slots = 2;
        (void)search.tracking_radius_steps(p);
        auto excess = p;
        excess.copies = 20;
        excess.cells_per_tone = 2560;
        excess.validate();
        require_error([&] { (void)search.tracking_radius_steps(excess); },
                      "Extra visits evaded the tracked scoring bound at the second quiet slot");
    }
    link.fhss = {};
    link.shift_hz = 1.9e6;
    link.path_loss_db = 140.;
    link.noise_dbm_hz = -146.;
    link.reserve_db = 3.;
    // Charge all blind layouts. Check both sides of the sub-minute
    // transition (11 to 12 copies) and keep the original weaker links.
    for (const auto [mw, rate, limit] : {std::array{13., 15.625, 10.24}, {3.6, 6.25, 61.44},
                                         {3.5, 6.25, 61.44}, {3.3, 6.25, 71.68},
                                         {1., 6.25, 563.2}}) {
        link.transmit_dbm = 10. * std::log10(mw);
        // Keep testing the compact coherent receiver independently. The
        // 1 mW blind page needs a longer power-integrated exposure.
        auto compact = link;
        compact.allow_dense_mfsk = true;
        const auto plan = plan_link(compact, utc);
        require(plan.fits && plan.margin_db >= link.reserve_db && plan.word_seconds <= limit &&
                plan.profile.coded_mfsk && plan.profile.fsk_rate_hz() == rate && plan.carrier_error_hz > 2. &&
                plan.search.mfsk_coherent_symbol && plan_search_for_profile(link, plan.profile).mfsk_coherent_symbol &&
                plan.estimated_receiver_work <= 1.,
                "160 m Auto lost short coherent symbols at a supported carrier error");
        auto longer = plan.profile;
        longer.mfsk_looks = 20;
        require(!plan_search_for_profile(link, longer).mfsk_coherent_symbol,
                "Coherent MFSK exceeded half a cycle of carrier error");
        const auto page = plan_link(link, utc);
        require(page.fits && page.profile.mfsk_interleave_depth() >= 5 &&
                page.margin_db >= link.reserve_db && page.estimated_receiver_work <= 1. &&
                (mw == 1. ? page.word_seconds <= 1638.4 && !page.search.mfsk_coherent_symbol &&
                            page.preferred_rate_note.find("compact airtime") != std::string::npos :
                            page.word_seconds <= limit && page.profile.fsk_rate_hz() == rate &&
                            page.search.mfsk_coherent_symbol),
                "160 m Auto lost full interleaving, its reserve or the short coherent option");
        auto distant = link;
        distant.transmit_dbm += 19.;
        distant.path_loss_db += 19.;
        require(plan_link(distant, utc).word_seconds == page.word_seconds,
                "Equivalent low-band power and loss changes altered the DATA schedule");
    }
}

void check_preferred_rates() {
    const Profile utc{.address_mode = AddressMode::utc};
    LinkInputs hf{.transmit_dbm = 10. * std::log10(2.), .path_loss_db = 130.,
        .noise_dbm_hz = -137., .reserve_db = 10., .shift_hz = 14.e6,
        .shift_oscillator = "ic-7100", .spread = "ft8-disturbed"};
    const auto weak = plan_link(hf, utc);
    require(weak.fits && weak.profile.coded_mfsk && weak.profile.fsk_rate_hz() == .390625 &&
            weak.profile.mfsk_layout_count() == 5 && weak.profile.copies == 108 &&
            weak.word_seconds == 8847.36 && weak.margin_db >= hf.reserve_db &&
            weak.estimated_receiver_work < 1., "Auto missed the weak-HF schedule with priced keyed turns");
    auto locked = hf;
    locked.shift_oscillator = "gpsdo-xo";
    const auto coherent = plan_link(locked, utc);
    require(coherent.fits && coherent.margin_db >= locked.reserve_db && coherent.search.mfsk_coherent_symbol &&
            coherent.profile.fsk_rate_hz() == 1.5625 && coherent.word_seconds == 450.56 &&
            coherent.profile.mfsk_layout_count() == 5 && coherent.estimated_receiver_work <= 1. &&
            coherent.preferred_rate_note.empty(),
            "Auto lost preferred coherent symbols on the narrow HF link");
    const LinkInputs disciplined{.transmit_dbm = 40., .path_loss_db = 218., .shift_hz = 14.e6,
        .shift_oscillator = "gpsdo-xo", .spread = "hf-midlatitude-moderate"};
    const auto lower = plan_link(disciplined, utc);
    auto exact = disciplined;
    exact.carrier_hz = 14.e6 + grid_center_hz;
    const auto retained = plan_link(exact, utc);
    require(lower.fits && lower.profile.mfsk_group(5, 0).depth == 5 && lower.search.mfsk_coherent_symbol &&
            lower.profile.transmit_audio_center_hz() == 1400. && lower.margin_db >= disciplined.reserve_db &&
            lower.estimated_receiver_work <= 1. && lower.word_seconds <= 8500. &&
            retained.fits && retained.profile.nominal_carrier_hz() == *exact.carrier_hz &&
            (retained.profile.mfsk_interleave_depth() >= 5 || !retained.preferred_rate_note.empty()),
            "HF Auto lost the lower coherent center, or overrode a fixed RF channel");
    // The six carrier windows cost more than three compact histories.
    // Usable full protection takes precedence over relative cost targets.
    for (const auto spread : {"none", "hf-best", "hf-moderate", "hf-worst"}) {
        const LinkInputs wide{.transmit_dbm = 40., .path_loss_db = 198., .shift_hz = 14.e6,
            .shift_oscillator = "cb-ssb", .spread = spread};
        const auto full = plan_link(wide, utc);
        require(full.fits && full.profile.mfsk_group(5, 0).depth == 5 && full.search.mfsk_windows() == 6 &&
                full.margin_db >= wide.reserve_db && full.estimated_receiver_work <= 1. &&
                full.preferred_rate_note.find("compact airtime") != std::string::npos,
                "Full HF page lost coverage or concealed its cost on the broad CB-SSB search");
    }
    auto marginal = hf;
    marginal.shift_hz = 1.9e6;
    marginal.path_loss_db = 129.8;
    const auto extended = plan_link(marginal, utc);
    // Unrestricted Auto reference at the same reserve. Without hopping
    // both emitted energy and time scale with the 8 x 32-cell duration.
    constexpr Profile reference{.copies = 8, .cells_per_tone = 32, .address_mode = AddressMode::utc};
    const auto cost = extended.word_seconds / reference.mean_word_seconds();
    require(extended.fits && extended.margin_db >= marginal.reserve_db &&
            extended.profile.fsk_rate_hz() >= 2 * reference.fsk_rate_hz() &&
            cost > std::pow(10., .6) && cost <= std::pow(10., .9) &&
            extended.preferred_rate_note.find("9 dB") != std::string::npos,
            "Auto lost the bounded short-tone allowance or silently reduced reserve");

    // Changing the same link budget via power, path loss, noise or margin
    // must select the same schedule. Cross every preferred rate in turn.
    double previous = weak.word_seconds;
    for (const auto [gain, rate] : {std::pair{6., 1.5625}, {10., 6.25}, {16., 6.25},
                                   {19., 15.625}, {22., 31.25}, {27., 62.5}, {28., 62.5}}) {
        auto loss = hf, power = hf, noise = hf, margin = hf;
        loss.path_loss_db -= gain;
        power.transmit_dbm += gain;
        noise.noise_dbm_hz -= gain;
        margin.path_loss_db -= gain - 5.;
        margin.reserve_db -= 5.;
        const auto plan = plan_link(loss, utc);
        require(plan.fits && plan.profile.fsk_rate_hz() == rate && plan.word_seconds < previous &&
                plan.margin_db >= loss.reserve_db && plan.estimated_receiver_work <= 1.,
                "Matrix Auto lost a preferred cadence or granularity as signal improved");
        for (const auto& equivalent : {power, noise, margin}) {
            const auto peer = plan_link(equivalent, utc);
            require(peer.fits && peer.margin_db >= equivalent.reserve_db && peer.word_seconds == plan.word_seconds &&
                    peer.profile.copies == plan.profile.copies && peer.profile.waveform == plan.profile.waveform &&
                    peer.profile.mfsk_looks == plan.profile.mfsk_looks &&
                    peer.profile.mfsk_layout_count() == plan.profile.mfsk_layout_count() &&
                    peer.profile.coded_mfsk == plan.profile.coded_mfsk,
                    "Equivalent Console budgets produced different automatic schedules");
        }
        previous = plan.word_seconds;
    }
    // The old 32-copy affine receiver in this budget fell behind continuous
    // input. Check that the replacement can coherently combine all ten looks.
    LinkInputs flat{.path_loss_db = 161., .shift_oscillator = "ic-7100", .spread = "none"};
    const auto stable = plan_link(flat, utc);
    require(stable.fits && stable.profile.coded_mfsk && stable.search.mfsk_coherent_symbol &&
            stable.margin_db >= flat.reserve_db && stable.word_seconds <= 81.92 &&
            stable.estimated_receiver_work < 1.,
            "Matrix lost coherent full-symbol reception or promoted the overloaded 32-copy search");
    flat.path_loss_db = 156.;
    for (const unsigned dwell : {400u, 1000u}) {
        flat.fhss = {.mode = FhssMode::fcc, .dwell_ms = dwell};
        const auto short_dwell = plan_link(flat, utc);
        // A 0.2 dB stronger point crosses back to a coherent two-copy
        // 15.625 Hz calendar after the keyed-turn cost is priced.
        auto nearby = flat;
        nearby.path_loss_db = 155.8;
        const auto repeated = plan_link(nearby, utc);
        const auto repeated_seconds = dwell == 400 ? 5.12 : 4.92308;
        require(short_dwell.fits && short_dwell.margin_db >= flat.reserve_db &&
                short_dwell.profile.fhss.dwell_ms == dwell && short_dwell.profile.fsk_rate_hz() == 6.25 &&
                short_dwell.profile.coded_mfsk && short_dwell.search.mfsk_coherent_symbol &&
                short_dwell.profile.copies == 1 && short_dwell.word_seconds <= 6.4 &&
                repeated.fits && repeated.margin_db >= nearby.reserve_db && repeated.profile.coded_mfsk &&
                repeated.search.mfsk_coherent_symbol && repeated.profile.fsk_rate_hz() == 15.625 &&
                repeated.profile.copies == 2 && repeated.word_seconds <= repeated_seconds + 1.e-5,
                "Matrix lost coherent MFSK with a short selected dwell");
    }

    LinkInputs radio{.transmit_dbm = 10. * std::log10(4.e4), .path_loss_db = 200.,
                     .shift_oscillator = "ic-7100", .spread = "hf-best"};
    const auto guarded = [&](const LinkInputs& link) {
        const auto plan = plan_link(link, utc);
        const auto& s = plan.search;
        // The marginal 202 dB fixed-frequency case trades cadence for
        // five blind widths. The other radio and FHSS cases keep 6.25+.
        const bool deep = link.path_loss_db == 202. && !link.fhss.enabled();
        require(plan.fits && plan.profile.coded_mfsk &&
                (deep ? plan.profile.mfsk_page_search && plan.profile.mfsk_interleave_depth() == 5 &&
                        plan.profile.fsk_rate_hz() == 3.125 && plan.word_seconds <= 378.88 :
                        plan.profile.fsk_rate_hz() >= 6.25) &&
                plan.margin_db >= link.reserve_db && plan.estimated_receiver_work <= 1. &&
                plan.profile.transmit_audio_center_hz() == 1850. && s.carrier_slew_hz_per_second &&
                s.spread && s.spread_bins * Profile::mfsk_bin_hz >= plan.carrier_error_hz &&
                plan.minimum_capture_audio_hz >= 250. && plan.maximum_capture_audio_hz <= 3500.,
                "Auto lost the guarded MFSK plan or under-covered its declared radio");
        return plan;
    };
    for (const double shift : {50.e6, 144.e6, 450.e6}) {
        radio.shift_hz = shift;
        const auto plan = guarded(radio);
        const auto held = plan_link(radio, utc, Waveform::mid_15);
        const auto cap = std::pow(10., .6);
        require(held.fits && !held.profile.coded_mfsk && plan.word_seconds <= cap * held.word_seconds &&
                plan.tx_joules_per_bit <= cap * held.tx_joules_per_bit,
                "Auto bypassed the time or energy limit or replaced an explicit waveform");
        if (shift == 50.e6) continue;
        for (const auto dwell : fhss_dwells_ms) {
            auto hopping = radio;
            hopping.fhss = {.mode = FhssMode::fcc, .dwell_ms = dwell};
            const auto result = guarded(hopping);
            const auto reference = plan_link(hopping, utc, Waveform::mid_15);
            require(result.profile.fhss.dwell_ms == dwell && result.word_seconds <= cap * reference.word_seconds &&
                    result.tx_joules_per_bit <= cap * reference.tx_joules_per_bit,
                    "Guarded MFSK lost the requested dwell or exceeded the guarded DATA budget");
        }
        auto moving = radio;
        moving.oscillator_environment = OscillatorEnvironment::rapid_thermal;
        require(!guarded(moving).preferred_rate_note.empty(),
                "Auto omitted the missing held-waveform comparison at high carrier slew");
        moving.oscillator_environment = OscillatorEnvironment::offset_only;
        require(!plan_link(moving, utc).fits, "Wide MFSK assumed a slew bound from oscillator ppm alone");
        for (const double slew : {0., .3}) {
            auto measured = radio;
            measured.carrier_slew_hz_per_second = slew;
            require(guarded(measured).declared_oscillators.carrier_slew_hz_per_second == slew,
                    "Guarded MFSK changed the measured carrier slew");
        }
    }
    auto tuned = radio;
    tuned.receive_tuned_rf_error_hz = 100.;
    require(guarded(tuned).carrier_error_hz < 101., "Auto ignored external receiver tuning");
    auto diffuse = radio;
    diffuse.spread = "aurora-worst";
    diffuse.fhss = {.mode = FhssMode::eu, .dwell_ms = 400};
    require(guarded(diffuse).profile.tone_spacing_hz() == 125., "Broad Doppler lost its wider MFSK grid");
    auto limited = radio;
    limited.path_loss_db = 202.;
    guarded(limited);
    limited.fhss = {.mode = FhssMode::list, .dwell_ms = 400,
                    .shifts_hz = {449.97e6, 449.98e6, 449.99e6, 450.e6}};
    const auto over = plan_link(limited, utc);
    require(over.fits && over.profile.coded_mfsk && over.margin_db >= limited.reserve_db &&
            over.profile.fhss == limited.fhss && over.preferred_rate_note.find("No viable") != std::string::npos,
            "Auto allowed a reference that misses reserve to veto the custom dwell");
    limited.path_loss_db = 201.;
    require(guarded(limited).profile.fhss == limited.fhss, "Auto lost a valid custom RF list");
    radio.carrier_hz = radio.shift_hz + 1550.;
    const auto clipped = plan_link(radio, utc);
    require(!clipped.profile.coded_mfsk && clipped.preferred_rate_note.find("passband") != std::string::npos,
            "Auto silently recentered an explicit carrier outside the MFSK passband");
    radio.carrier_hz = radio.shift_hz + 1850.;
    guarded(radio);
    radio.carrier_hz.reset();
    radio.shift_hz = 500.e6;
    const auto extended_search = plan_link(radio, utc);
    require(extended_search.fits && extended_search.profile.coded_mfsk && extended_search.carrier_error_hz > 500. &&
            extended_search.search.spread_bins * Profile::mfsk_bin_hz >= extended_search.carrier_error_hz &&
            extended_search.profile.receive_audio_center_hz() == 1900. && extended_search.search.mfsk_windows() == 6 &&
            extended_search.minimum_capture_audio_hz >= 250. && extended_search.maximum_capture_audio_hz <= 3500. &&
            extended_search.margin_db >= radio.reserve_db,
            "Auto failed to cover the full extended MFSK interval inside the guarded passband");
    // At 1 ppm, 593.75 MHz plus the independent audio clock is just
    // outside even the expanded search. Never clip the declared error.
    radio.shift_hz = 593.75e6;
    require(!plan_link(radio, utc).profile.coded_mfsk,
            "Auto silently truncated an excessive carrier offset to the widest MFSK window");
}

void check_coded_mfsk_wire(const datapump::Crypto& key) {
    constexpr std::uint64_t ordinal = 0x3141592653589793ULL;
    constexpr std::uint16_t payload = 0x16d;
    Profile profile{.copies = 1, .cells_per_tone = 1, .waveform = Waveform::mid_15_62,
                    .coded_mfsk = true};
    profile.validate();
    require(profile.position_pool == PositionPool::hf_wide_352 && !profile.wide_if_capture && !profile.hopping &&
            profile.tone_samples() == 1280 && profile.fsk_rate_hz() == 6.25 &&
            profile.acquisition_step_samples() == 128 && profile.tone_count() == symbols,
            "Coded Matrix MFSK did not retain its 6.25-symbol/s 8 kHz profile");

    std::uint16_t compact_mask{};
    const auto compact = make_mfsk_code(profile, key, ordinal, compact_mask);
    const auto expanded = make_schedule(profile, key, ordinal);
    require(compact_mask == expanded.word_mask && compact.tones.size() == expanded.tones.size() &&
            compact.tones.size() == symbols && compact.labels.size() == symbols,
            "Compact coded MFSK schedule differs in size or whitening from its expanded schedule");

    std::array<std::array<unsigned, 32>, symbols> label_counts{};
    std::array<std::array<bool, 32>, symbols> seen_positions{};
    std::array<std::array<std::uint8_t, 32>, symbols> position_maps{};
    for (std::size_t symbol = 0; symbol < symbols; ++symbol) {
        for (std::size_t word = 0; word < words; ++word) {
            require(compact.labels[symbol][word] < 32,
                    "Coded MFSK label escaped its 5-bit alphabet");
            ++label_counts[symbol][compact.labels[symbol][word]];
        }
        for (std::size_t label = 0; label < 32; ++label) {
            require(label_counts[symbol][label] == words / 32,
                    "Coded MFSK did not use every keyed label equally across the 10-bit alphabet");
        }
    }
    for (std::size_t slot = 0; slot < compact.tones.size(); ++slot) {
        const auto& placement = compact.tones[slot];
        const auto& tone = expanded.tones[slot];
        require(placement.symbol == tone.symbol && placement.offset == profile.tone_offset(slot, ordinal),
                "Compact MFSK placement lost its symbol order or exact 1280-sample offset");
        for (std::size_t label = 0; label < 32; ++label) {
            require(placement.position[label] < 32,
                    "Compact MFSK position map escaped its 32-position alphabet");
            seen_positions[slot][placement.position[label]] = true;
            position_maps[slot][label] = placement.position[label];
        }
        for (std::size_t word = 0; word < words; ++word) {
            const auto label = compact.labels[placement.symbol][word];
            const auto expected = (tone.position[word] - profile.position_begin()) / profile.position_stride();
            require(placement.position[label] == expected,
                    "Compact MFSK placement disagrees with the expanded per-word keyed tone");
        }
        require(std::ranges::all_of(seen_positions[slot], [](bool value) { return value; }),
                "Coded MFSK did not independently permute the full physical tone alphabet");
    }
    for (std::size_t a = 0; a < symbols; ++a) {
        for (std::size_t b = a + 1; b < symbols; ++b)
            require(position_maps[a] != position_maps[b], "Coded MFSK reused a keyed physical-position permutation");
    }

    unsigned minimum_distance = symbols + 1;
    for (unsigned left = 0; left < words; ++left) {
        for (unsigned right = left + 1; right < words; ++right) {
            unsigned distance = 0;
            for (unsigned symbol = 0; symbol < symbols; ++symbol)
                distance += compact.labels[symbol][left] != compact.labels[symbol][right];
            minimum_distance = std::min(minimum_distance, distance);
        }
    }
    require(minimum_distance >= 16,
            "Coded MFSK 1,024-word code has insufficient interword symbol distance");

    auto uncoded = profile;
    uncoded.coded_mfsk = false;
    const auto ordinary = make_schedule(uncoded, key, ordinal);
    require(fingerprint(profile, expanded).fnv64 != fingerprint(uncoded, ordinary).fnv64 &&
            (compact.labels != make_mfsk_code(profile, key, ordinal + 1, compact_mask).labels),
            "Coded MFSK wire signature collided with ordinary or adjacent-ordinal scheduling");

    const auto iq = modulate(profile, expanded, payload);
    require(iq.size() == profile.word_samples(ordinal) && 1280 % cell_samples == 256,
            "Coded MFSK IQ did not span complete 1280-sample symbols");
    const auto word = static_cast<std::uint16_t>((payload & 0x03ffU) ^ expanded.word_mask);
    const auto next = make_schedule(profile, key, ordinal + 1);
    const bool diverse_phases = std::ranges::any_of(expanded.tones, [&](const Tone& tone) {
        return tone.phase_quarters != expanded.tones.front().phase_quarters;
    });
    bool next_ordinal_changes_phases = false;
    for (std::size_t slot = 0; slot < expanded.tones.size(); ++slot)
        next_ordinal_changes_phases |= next.tones[slot].phase_quarters != expanded.tones[slot].phase_quarters;
    require(same_schedule(expanded, make_schedule(profile, key, ordinal)) && diverse_phases &&
            next_ordinal_changes_phases,
            "Coded MFSK did not derive repeatable, per-tone keyed phases");
    for (std::size_t slot = 0; slot < symbols; ++slot) {
        for (std::size_t local = 0; local < profile.tone_samples(); ++local) {
            const auto expected = expected_baseband(profile, expanded, word, slot, local, profile.iq_rate());
            require(std::abs(std::complex<double>(iq[slot * 1280 + local]) - expected) < 1.e-5,
                    "Coded MFSK IQ disagreed with keyed phase and shaped transition reference");
        }
    }

    auto guarded = profile;
    guarded.fhss = Fhss{.mode = FhssMode::list, .dwell_ms = 4000,
                        .shifts_hz = {0., 10'000., 20'000., 30'000., 40'000., 50'000.}};
    guarded.validate();
    std::uint16_t guarded_mask{};
    const auto guarded_code = make_mfsk_code(guarded, key, ordinal, guarded_mask);
    const auto guarded_expanded = make_schedule(guarded, key, ordinal);
    require(guarded.guarded_hops() && guarded_mask == guarded_expanded.word_mask &&
            guarded_code.tones.size() == symbols && guarded.max_word_samples() <= (std::size_t{1} << 25),
            "Coded MFSK did not fit its ordinary guarded FHSS calendar and waveform bound");
    bool saw_guard = false;
    for (std::size_t slot = 0; slot < guarded_code.tones.size(); ++slot) {
        const auto& placement = guarded_code.tones[slot];
        require(placement.offset == guarded.tone_offset(slot, ordinal),
                "Guarded MFSK compact schedule changed an FHSS physical word offset");
        const auto& expanded_tone = guarded_expanded.tones[slot];
        for (std::size_t word_index = 0; word_index < words; ++word_index) {
            const auto label = guarded_code.labels[placement.symbol][word_index];
            const auto expected = (expanded_tone.position[word_index] - guarded.position_begin()) /
                guarded.position_stride();
            require(placement.position[label] == expected,
                    "Guarded compact MFSK code differs from expanded FHSS tone placement");
        }
        if (slot) {
            const auto delta = placement.offset - guarded_code.tones[slot - 1].offset;
            require(delta >= guarded.tone_samples(), "Guarded MFSK placements overlap");
            saw_guard |= delta > guarded.tone_samples();
        }
    }
    require(saw_guard, "Guarded MFSK schedule did not retain quiet space between FHSS dwells");

    auto wide = profile;
    wide.waveform = Waveform::wide_125;
    wide.validate();
    require(wide.tone_samples() == 1280 && wide.fsk_rate_hz() == 6.25 && wide.position_count() == 16,
            "Coded MFSK wide-125 profile lost its valid 16-tone alphabet");

    std::array<std::uint64_t, 8> signatures{};
    constexpr std::array<unsigned, 8> look_counts{1, 2, 4, 10, 20, 40, 80, 160};
    for (std::size_t variant = 0; variant < look_counts.size(); ++variant) {
        auto rate = profile;
        rate.mfsk_looks = look_counts[variant];
        rate.validate();
        const auto duration = std::size_t(look_counts[variant]) * Profile::mfsk_look_samples;
        require(rate.tone_samples() == duration && rate.fsk_rate_hz() == 8000. / duration &&
                rate.tone_count() == symbols && rate.word_samples(ordinal) == symbols * duration &&
                rate.acquisition_step_samples() <= duration / 4 &&
                duration % rate.acquisition_step_samples() == 0,
                "Coded MFSK did not derive symbol cadence and word duration from its look count");

        std::uint16_t rate_mask{};
        const auto rate_code = make_mfsk_code(rate, key, ordinal, rate_mask);
        const auto rate_schedule = make_schedule(rate, key, ordinal);
        require(rate_code.tones.size() == symbols && rate_schedule.tones.size() == symbols &&
                rate_code.labels.size() == symbols && rate_mask == rate_schedule.word_mask,
                "Coded MFSK changed its 32 keyed equations when symbol cadence changed");
        if (look_counts[variant] != 10)
            require(rate_code.labels != compact.labels || rate_mask != expanded.word_mask,
                    "Coded MFSK cadence was omitted from the keyed schedule domain");
        signatures[variant] = fingerprint(rate, rate_schedule).fnv64;

        const auto modulated = modulate(rate, rate_schedule, payload);
        const auto masked_word = static_cast<std::uint16_t>((payload & 0x03ffU) ^ rate_schedule.word_mask);
        require(modulated.size() == rate.word_samples(ordinal),
                "Coded MFSK modulation did not match its selected symbol cadence");
        for (std::size_t slot = 0; slot < rate_schedule.tones.size(); ++slot) {
            for (std::size_t local = 0; local < duration; ++local) {
                const auto expected = expected_baseband(rate, rate_schedule, masked_word, slot, local, rate.iq_rate());
                require(std::abs(std::complex<double>(modulated[slot * duration + local]) - expected) < 1.e-5,
                        "Coded MFSK lost continuous phase at a look or symbol boundary");
            }
        }

        if (look_counts[variant] == 1 || look_counts[variant] == 4) {
            auto hopped = rate;
            hopped.fhss = Fhss{.mode = FhssMode::list, .dwell_ms = 400,
                .shifts_hz = {0., 10'000., 20'000., 30'000., 40'000., 50'000.}};
            hopped.validate();
            constexpr std::uint64_t hopped_ordinal = 12345;  // Several RF dwells per word.
            std::uint16_t hopped_mask{};
            const auto hopped_code = make_mfsk_code(hopped, key, hopped_ordinal, hopped_mask);
            require(hopped.guarded_hops() && hopped_mask == make_schedule(hopped, key, hopped_ordinal).word_mask,
                    "Short-symbol MFSK lost its public RF dwell calendar");
            bool saw_guarded_transition = false;
            for (std::size_t slot = 0; slot < hopped_code.tones.size(); ++slot) {
                require(hopped_code.tones[slot].offset == hopped.tone_offset(slot, hopped_ordinal),
                        "Short-symbol MFSK changed an RF dwell's physical tone offset");
                if (slot) {
                    const auto elapsed = hopped_code.tones[slot].offset - hopped_code.tones[slot - 1].offset;
                    require(elapsed >= hopped.tone_samples(),
                            "Short-symbol MFSK overlapped a guarded RF transition");
                    saw_guarded_transition |= elapsed > hopped.tone_samples();
                }
            }
            require(saw_guarded_transition, "Short-symbol MFSK filled physical RF dwell guards with DATA");
        }
    }
    for (std::size_t a = 0; a < signatures.size(); ++a)
        for (std::size_t b = a + 1; b < signatures.size(); ++b)
            require(signatures[a] != signatures[b],
                    "Coded MFSK wire scheduling did not distinguish two symbol cadences");
    for (const unsigned invalid_looks : {0u, 3u, 5u, 161u}) {
        auto invalid = profile;
        invalid.mfsk_looks = invalid_looks;
        try { invalid.validate(); }
        catch (const std::invalid_argument&) { continue; }
        throw std::runtime_error("Coded MFSK accepted an unsupported number of coherent FFT looks");
    }
}

void check_denser_mfsk_wire(const datapump::Crypto& key) {
    const Profile p{.copies = 2, .waveform = Waveform::mid_15_31, .coded_mfsk = true, .mfsk_looks = 1};
    p.validate();
    require(p.position_count() == 64 && p.tone_spacing_hz() == 31.25 &&
            p.mfsk_base_look_samples() == 256 && p.mfsk_frequency_bin_hz() == 15.625 &&
            p.fsk_rate_hz() == 31.25 && p.tone_samples() == 256,
            "Denser MFSK did not retain its orthogonal 32 ms alphabet");
    auto hopping = p;
    hopping.fhss = {.mode = FhssMode::list, .dwell_ms = 1000, .shifts_hz = {1e6, 2e6, 3e6, 4e6}};
    bool rejected = false;
    try { hopping.validate(); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "64-position MFSK enabled an unsupported hopping predictor");
    std::uint16_t mask{};
    const auto compact = make_mfsk_code(p, key, 17, mask);
    const auto expanded = make_schedule(p, key, 17);
    for (std::size_t slot = 0; slot < compact.tones.size(); ++slot) {
        const auto& placement = compact.tones[slot];
        std::array<bool, 64> used{};
        for (unsigned label = 0; label < 64; ++label) {
            require(placement.position[label] < 64, "Denser MFSK position escaped its bounded alphabet");
            used[placement.position[label]] = true;
        }
        require(std::ranges::all_of(used, [](bool x) { return x; }), "Denser MFSK lost a physical position");
        std::array<unsigned, 64> counts{};
        for (unsigned word = 0; word < words; ++word) {
            const auto label = compact.labels[placement.symbol][word];
            require(label < 64 && p.position_begin() + p.position_stride() * placement.position[label] ==
                    expanded.tones[slot].position[word], "Denser MFSK compact and expanded schedules disagree");
            ++counts[label];
        }
        require(std::ranges::all_of(counts, [](unsigned n) { return n == words / 64; }),
                "Denser MFSK did not use its full balanced physical alphabet");
    }
    LinkInputs in{.transmit_dbm = 46.020599913279625, .path_loss_db = 196.020599913279625,
        .noise_dbm_hz = -174., .reserve_db = 13., .shift_hz = 145950000.,
        .shift_oscillator = "ic-7100", .spread = "hf-best", .carrier_slew_hz_per_second = 1.};
    in.allow_dense_mfsk = true;
    const auto plan = plan_link(in, {.address_mode = AddressMode::utc});
    auto wide_only = in;
    wide_only.allow_dense_mfsk = false;
    const auto control = plan_link(wide_only, {.address_mode = AddressMode::utc});
    require(plan.fits && plan.profile.coded_mfsk && plan.profile.tone_spacing_hz() == 31.25 &&
            plan.profile.mfsk_interleave_depth() == 3 && plan.profile.copies == 32 &&
            control.fits && control.margin_db >= in.reserve_db && plan.word_seconds < control.word_seconds &&
            plan.word_seconds <= 327.68 && plan.margin_db >= 13. && plan.estimated_receiver_work <= 1.,
            "Auto did not admit the shorter qualified dense MFSK calendar");
    auto overhead = in;
    overhead.path_loss_db = 189.;
    overhead.carrier_hz = 145965000.;
    overhead.shift_hz = *overhead.carrier_hz - grid_center_hz;
    overhead.nominal_rf_shift_hz = overhead.shift_hz;
    // Widening the blind history makes the four-copy dense calendar
    // less competitive. Keep both points on the original reserve curve.
    const auto guarded = plan_link(overhead, {.address_mode = AddressMode::utc});
    require(guarded.fits && guarded.profile.coded_mfsk && guarded.word_seconds <= 24.576 &&
            guarded.margin_db >= overhead.reserve_db && guarded.estimated_receiver_work <= 1.,
            "Auto failed to meet the satellite reserve after charging for interleaving");
    // Under the same path assumptions the second point uses a denser
    // alphabet and twice the symbol rate while covering all seven
    // interleaved layouts. Adaptive keyed turns absorb the former time
    // saving, so it remains within the same pass-time bound.
    overhead.path_loss_db = 188.77;
    const auto faster = plan_link(overhead, {.address_mode = AddressMode::utc});
    require(faster.fits && faster.profile.tone_spacing_hz() == 62.5 &&
            faster.profile.fsk_rate_hz() == 15.625 && faster.profile.mfsk_looks == 4 &&
            faster.profile.mfsk_interleave_depth() == 7 && faster.word_seconds <= guarded.word_seconds + 1.e-9 &&
            faster.profile.copies == 12 && faster.word_seconds <= 24.576001 &&
            faster.margin_db >= overhead.reserve_db && faster.estimated_receiver_work <= 1.,
            "Auto missed the higher-rate interleaved satellite DATA calendar");
    auto broad = in;
    broad.shift_hz = 435110000.;
    const auto uhf = plan_link(broad, {.address_mode = AddressMode::utc});
    require(uhf.profile.coded_mfsk && uhf.profile.tone_spacing_hz() == 62.5 &&
            uhf.search.carrier_radius_hz >= 435. && uhf.profile.mfsk_base_look_samples() == 128,
            "Auto clipped a UHF carrier search to obtain a denser alphabet");
    broad = in;
    broad.spread = "aurora-worst";
    const auto aurora = plan_link(broad, {.address_mode = AddressMode::utc});
    require(aurora.profile.tone_spacing_hz() >= 110. || !aurora.fits,
            "Auto narrowed below the declared diffuse Doppler width");
}

// A five-word blind page spreads every 50-bit short message across one
// physical interleave group and lets reception start after an unknown prefix.
// Auto should not choose a narrower group when the five-word quote fits with
// the same airtime, DATA energy, receiver work and link reserve.
struct ConsoleSurvey {
    unsigned viable{}, pages{}, opportunities{}, missed{};
};

void check_console_interleave_case(std::string_view spread, double loss, ConsoleSurvey& count, bool example) {
    using namespace datapump::matrix;
    constexpr Profile utc{.address_mode = AddressMode::utc};
    LinkInputs input{.transmit_dbm = 40., .path_loss_db = loss, .noise_dbm_hz = -174.,
        .reserve_db = 3., .shift_hz = 14.074e6, .baseband_oscillator = "crystal",
        .shift_oscillator = "ic-7100", .spread = spread};
    const auto automatic = plan_link(input, utc);
    input.mfsk_min_depth = 5;
    const auto page = plan_link(input, utc);
    const auto depth = automatic.profile.mfsk_interleave_depth();
    const bool protected_page = automatic.fits && depth >= 5;
    count.viable += automatic.fits;
    count.pages += protected_page;
    const bool opportunity = page.fits && page.profile.mfsk_interleave_depth() >= 5 &&
        page.estimated_receiver_work <= 1. && (!automatic.fits ||
        (page.word_seconds <= automatic.word_seconds + 1.e-9 &&
         page.tx_joules_per_bit <= automatic.tx_joules_per_bit + 1.e-9));
    count.opportunities += opportunity;
    count.missed += opportunity && !protected_page;
    if (example || !protected_page) {
        std::cout << spread << " loss=" << loss << " depth=" << depth << " word=" << automatic.word_seconds
                  << " margin=" << automatic.margin_db << " work=" << automatic.estimated_receiver_work;
        if (page.fits)
            std::cout << " page=" << page.word_seconds << " page_work=" << page.estimated_receiver_work;
        else
            std::cout << " page=unavailable";
        std::cout << " opportunity=" << opportunity << std::endl;
    }
    if (protected_page) require(automatic.profile.utc_opening_period() <= max_automatic_utc_opening_period,
        "Auto selected a compatibility-only UTC launch period");
    // The 5.120 s one-copy word at 193 dB needs a 2.560 s launch
    // interval. The next qualified 2.048 s calendar takes 6.144 s.
    if (example) require(protected_page && automatic.margin_db >= input.reserve_db &&
        automatic.word_seconds <= (spread == "hf-best" ? 6.144001 : 1.024001),
        "Auto missed a full Console page at the qualified airtime and reserve");
}

void check_hf_auto_bands() {
    constexpr Profile utc{.address_mode = AddressMode::utc};
    unsigned viable = 0, rejected = 0;
    for (double dial : {3.573e6, 7.074e6, 10.136e6, 14.074e6, 18.100e6,
                        21.074e6, 24.915e6, 28.074e6, 29.999e6})
        for (auto spread : {"hf-best", "hf-midlatitude-moderate", "hf-moderate", "hf-worst"})
            for (double loss = 140.; loss <= 225.; ++loss) {
                const LinkInputs in{.transmit_dbm = 40., .path_loss_db = loss, .noise_dbm_hz = -174.,
                    .reserve_db = 3., .shift_hz = dial, .baseband_oscillator = "crystal",
                    .shift_oscillator = "ic-7100", .spread = spread};
                const auto quote = plan_link(in, utc);
                if (!quote.fits) {
                    ++rejected;
                    continue;
                }
                const auto& p = quote.profile;
                ++viable;
                if (p.mfsk_group(5, 0).depth != 5 || quote.margin_db < in.reserve_db ||
                    !p.mfsk_clock_grid_fits(quote.search.clock_trial_ppm) ||
                    p.utc_opening_period() > max_automatic_utc_opening_period) {
                    std::cerr << "HF dial " << dial << " Hz " << spread << " loss=" << loss << '\n';
                    throw std::runtime_error("A viable HF page lost interleaving, clock coverage, reserve or launch cadence");
                }
            }
    std::cout << "HF full pages=" << viable << " rejected=" << rejected << std::endl;
    require(viable >= 2950 && viable + rejected == 3096, "HF survey lost viable plans");
}

void check_console_interleave_sweep(bool full) {
    ConsoleSurvey count;
    if (full) {
        for (const auto spread : {"hf-best", "hf-midlatitude-moderate", "hf-moderate", "hf-worst"}) {
            const auto previous = count.pages;
            for (double loss = 140.; loss <= 212.; loss += 1.)
                check_console_interleave_case(spread, loss, count, false);
            std::cout << spread << " pages=" << count.pages - previous << "/73" << std::endl;
        }
        std::cout << "Console HF interleave census " << count.pages << " pages, " << count.viable
                  << " viable, " << count.opportunities << " equal or lower cost, " << count.missed
                  << " missed" << std::endl;
        require(count.viable == 292 && count.pages >= (sizeof(std::size_t) >= 8 ? 292u : 291u),
                "HF Auto lost a viable full-page plan");
        if constexpr (sizeof(std::size_t) >= 8) check_hf_auto_bands();
    } else {
        check_console_interleave_case("hf-moderate", 180., count, true);
        check_console_interleave_case("hf-midlatitude-moderate", 185., count, true);
        check_console_interleave_case("hf-best", 193., count, true);
    }
    require(!count.missed, "Auto passed over an equal-cost five-word Console plan");
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--console-interleave-census") {
        check_console_interleave_sweep(true);
        return 0;
    }
    check_message_codec();
    check_private_message_codec();
    check_xz_integrity();
    using datapump::matrix::PositionPool;
    auto wide_positive = Profile{};
    wide_positive.nominal_shift_hz = 20;
    wide_positive.epoch = 1700000000ULL;

    auto wide_negative = Profile{};
    wide_negative.nominal_shift_hz = -30;
    wide_negative.epoch = 0x0102030405060708ULL;
    wide_negative.copies = 4;

    auto guarded_positive = Profile{};
    guarded_positive.position_pool = PositionPool::hf_guarded_128;
    guarded_positive.nominal_shift_hz = 10;
    guarded_positive.epoch = 2026120801ULL;

    auto guarded_negative = Profile{};
    guarded_negative.position_pool = PositionPool::hf_guarded_128;
    guarded_negative.nominal_shift_hz = -20;
    guarded_negative.epoch = 0x0203040506070809ULL;
    guarded_negative.copies = 4;

    auto hopping_positive = Profile{};
    hopping_positive.hopping = true;
    hopping_positive.nominal_shift_hz = 20;
    hopping_positive.epoch = 0x1020304050607080ULL;

    auto hopping_negative = Profile{};
    hopping_negative.hopping = true;
    hopping_negative.nominal_shift_hz = -30;
    hopping_negative.epoch = 0x8070605040302010ULL;
    hopping_negative.copies = 4;

    auto microwave = hopping_negative;
    microwave.rf_shift_hz = 5'800'000'000.;
    microwave.fec_channel = 10;
    auto named = microwave;
    named.fec_channel = FecChannel::parse("field");

    const std::array<VectorCase, 8> vectors{{
        {"microwave FEC field", named, 0x123456789abcdef0ULL, 0x025, 0x933e75deU, 0x87878905c3ac809eULL, 0x019e,
         {0, 1, 7, 16, 31, 127}, {244, 71, 80, 103, 319, 62}, {26, 30, 13, 15, 22, 25}, {2, 2, 3, 0, 1, 0}},
        {"microwave FEC 10", microwave, 0x123456789abcdef0ULL, 0x025, 0x63c63fd2U, 0x2977f3cb85bbd352ULL, 0x013b,
         {0, 1, 7, 16, 31, 127}, {157, 41, 236, 44, 251, 195}, {14, 18, 9, 27, 1, 13}, {0, 1, 3, 0, 0, 2}},
        {"wide-positive", wide_positive, 7, 0x16d, 0xd36e33baU, 0x576273f46f4d669aULL, 0x00a7, {0, 1, 7, 16, 31, 63}, {77, 342, 137, 200, 54, 170}, {30, 8, 11, 28, 29, 2}, {2, 1, 2, 1, 2, 2}},
        {"wide-negative", wide_negative, 0x1122334455667788ULL, 0x025, 0xd0e57a53U, 0xa04f12aba2315b13ULL, 0x00a3, {0, 1, 7, 16, 31, 127}, {201, 290, 17, 302, 283, 190}, {13, 7, 31, 21, 11, 20}, {2, 3, 0, 2, 1, 3}},
        {"guarded-positive", guarded_positive, 42, 0x16d, 0xeaa90803U, 0x43e3725ee47de0e3ULL, 0x02a9, {0, 1, 7, 16, 31, 63}, {289, 284, 238, 242, 224, 283}, {17, 4, 5, 1, 13, 29}, {0, 2, 0, 1, 3, 3}},
        {"guarded-negative", guarded_negative, 0x8877665544332211ULL, 0x025, 0x1e9ee930U, 0x23c1c3ad2afae330ULL, 0x001c, {0, 1, 7, 16, 31, 127}, {224, 259, 183, 201, 203, 272}, {31, 0, 18, 21, 18, 10}, {1, 2, 0, 3, 1, 2}},
        {"hop-positive", hopping_positive, 23, 0x16d, 0xf5b5b6f1U, 0xd6881087c6398591ULL, 0x015c, {0, 1, 7, 16, 31, 63}, {36, 45, 243, 162, 301, 166}, {28, 15, 6, 27, 23, 15}, {3, 2, 0, 0, 1, 3}},
        {"hop-negative", hopping_negative, 0x123456789abcdef0ULL, 0x025, 0xb9f8b8a1U, 0xf9af1b12b5602841ULL, 0x0285, {0, 1, 7, 16, 31, 127}, {126, 290, 303, 291, 100, 227}, {25, 28, 4, 23, 14, 31}, {2, 3, 0, 0, 1, 3}}
    }};

    const auto key = test_key();
    for (const auto& test : vectors) {
        test.profile.validate();
        check_vector(test, key);
    }
    check_utc_addressing(key);
    check_utc_opening(key);
    check_utc_uniform_cadence(key);
    check_utc_compatible_periods(key);
    check_long_tone_visits(key);
    check_waveform_profiles(key);
    check_coded_interleaved_boundary(key);
    check_channel_address(key);
    check_named_channels(key);
    check_wide_capture_waveform(key);
    check_sub9_waveform(key);
    check_fhss_planning();
    check_eme_observer();
    check_observer_presets();
    check_fhss(key);
    check_coded_mfsk_wire(key);
    check_denser_mfsk_wire(key);
    check_guarded_mfsk_aperture();
    check_low_band_auto();
    check_preferred_rates();
    check_console_interleave_sweep(false);
    std::cout << "Matrix experimental wire vectors passed\n";
}
