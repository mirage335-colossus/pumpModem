#include "datapump/crypto.hpp"
#include "datapump/compression.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/matrix/modem.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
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
    check_compact_text({'t'}, {0x17f});
    check_compact_text({'t', ' '}, {0x10f});
    check_compact_text({'t', ' ', ' '}, {0x101});
    check_compact_text({'t', 'e', 'n'}, {0x11b}); // Exactly ten bits, ending in ones.
    check_compact_text({'A'}, {0x3e8, 0x0ff});
    check_compact_text({'t', 0xff}, {0x17f, 0x3ff}); // A complete all-one escape followed by padding.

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
    require(full_words.size() == (13 * full_text.size() + 9) / 10 &&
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

    const std::array<std::uint16_t, 1> mixed_padding{0x17e};
    require_error([&] { (void)decode_message(MessageKind::text, mixed_padding); }, "mixed text padding was accepted");
    const std::array<std::uint16_t, 2> extra_word{0x11b, 0x3ff};
    require_error([&] { (void)decode_message(MessageKind::text, extra_word); }, "an entire word was mistaken for text padding");
    const std::array<std::uint16_t, 2> noncanonical{0x3ee, 0x27f}; // Escaped 't' followed by seven ones.
    require_error([&] { (void)decode_message(MessageKind::text, noncanonical); }, "noncanonical escaped byte was accepted");
    const std::array<std::uint16_t, 1> incomplete_escape{0x3e8};
    require_error([&] { (void)decode_message(MessageKind::text, incomplete_escape); }, "truncated literal was accepted");
    const std::array<std::uint16_t, 1> only_ones{0x3ff};
    require_error([&] { (void)decode_message(MessageKind::text, only_ones); }, "a word without complete tokens was accepted");
    const datapump::Bytes padded_exact_bits{0, 1, 0, 1};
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

void check_vector(const VectorCase& test, const datapump::Crypto& key) {
    const auto schedule = make_schedule(test.profile, key, test.ordinal);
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

void check_utc_addressing(const datapump::Crypto& key) {
    using namespace std::chrono_literals;
    constexpr auto unix_time = UtcTime{std::chrono::milliseconds{1'800'000'000'000LL}};
    constexpr std::uint64_t aligned_address = 1'406'250'000;
    require(utc_slot_duration == 1280ms && utc_address_time(aligned_address) == unix_time &&
            utc_address_at_or_after(unix_time - 1ns) == aligned_address &&
            utc_address_at_or_after(unix_time) == aligned_address &&
            utc_address_at_or_after(unix_time + 1ns) == aligned_address + 1,
            "Matrix UTC grid did not round transmission times up to an exact slot");

    const auto late_capture = utc_candidate_addresses(unix_time + 6s, unix_time + 6s);
    const auto early_capture = utc_candidate_addresses(unix_time - 6s, unix_time - 6s);
    require(late_capture.first == aligned_address && late_capture.count == 10 &&
            early_capture.first == aligned_address - 9 && early_capture.count == 10,
            "Matrix UTC search excluded an exact clock limit");
    const auto outside = utc_candidate_addresses(unix_time + 6s + 1ns, unix_time + 6s + 1ns);
    require(outside.first == aligned_address + 1, "Matrix UTC search widened its declared clock limit");
    const auto first_range = utc_candidate_addresses(UtcTime{}, UtcTime{});
    const auto last_range = utc_candidate_addresses(UtcTime::max(), UtcTime::max());
    const auto last_address = static_cast<std::uint64_t>(UtcTime::max().time_since_epoch() / utc_slot_duration);
    require(first_range.first == 0 && first_range.count == 5 &&
            last_range.first + last_range.count - 1 == last_address &&
            utc_address_time(last_range.first) >= UtcTime::max() - 6s &&
            utc_address_time(last_range.first - 1) < UtcTime::max() - 6s,
            "Matrix UTC search did not clamp to the representable time range");

    const auto rejects = [](auto&& operation) {
        try { operation(); } catch (const std::exception&) { return true; }
        return false;
    };
    require(rejects([&] { (void)utc_address_at_or_after(UtcTime{} - 1ns); }) &&
            rejects([&] { (void)utc_address_at_or_after(UtcTime::max()); }) &&
            rejects([&] { (void)utc_address_time(last_address + 1); }) &&
            rejects([&] { (void)utc_candidate_addresses(unix_time + 1ns, unix_time); }) &&
            rejects([&] { (void)utc_candidate_addresses(unix_time, unix_time + 25s); }),
            "Matrix accepted an invalid UTC time or candidate range");

    Profile profile;
    require(profile.address_step() == 1, "Matrix explicit ordinal calendar changed its step");
    profile.address_mode = AddressMode::utc;
    profile.epoch = 0x1020304050607080ULL;
    profile.nominal_shift_hz = -30;
    require(profile.address_step() == 8, "Matrix UTC step does not match flat word duration");
    auto held = profile;
    held.cells_per_tone = 3;
    require(held.address_step() == 24, "Matrix UTC step does not include held cells");
    profile.hopping = true;
    require(profile.address_step() == 10, "Matrix UTC step does not include hopping guard time");
    const auto address = utc_address_at_or_after(unix_time + 1ns);
    const VectorCase utc_vector{"UTC hopping", profile, address, 0x16d, 0xf47eff96U, 0x907e3ab4b597e856ULL,
        0x00e3, {0, 1, 7, 16, 31, 63}, {31, 11, 306, 221, 262, 254}, {6, 19, 21, 1, 9, 22}, {1, 0, 2, 2, 3, 1}};
    check_vector(utc_vector, key);
    require(make_schedule(profile, key, address + profile.address_step()).word_mask == 0x01b0,
            "Matrix UTC payload mask did not advance with the next DATA block");
    auto alternate = profile;
    alternate.address_mode = AddressMode::ordinal;
    require(make_schedule(alternate, key, address).word_mask == 0x03a3,
            "Matrix UTC and explicit ordinal masks share an address domain");
    alternate = profile;
    alternate.copies = 4;
    require(make_schedule(alternate, key, address).word_mask == 0x0383,
            "Matrix UTC payload mask did not distinguish waveform geometry");
}

void check_waveform_profiles(const datapump::Crypto& key) {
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
        std::chrono::nanoseconds slot;
        std::size_t positions;
    };
    const std::array<Geometry, 3> geometries{{
        {{"31.25 Hz UTC", utc_profile(Waveform::fast_31), 1'757'812'501, 0x16d,
          0x5bcb59c7U, 0x4ca57595711cada7ULL, 0x0142, {0, 1, 7, 16, 31, 63},
          {187, 154, 178, 159, 205, 205}, {31, 17, 1, 2, 24, 0}, {0, 0, 2, 0, 3, 0}},
         16000, 31.25, 31.25, 1024ms, 64},
        {{"62.5 Hz UTC", utc_profile(Waveform::fast_62), 3'515'625'001, 0x16d,
          0xbd653f58U, 0xad452896c40be998ULL, 0x0301, {0, 1, 7, 16, 31, 63},
          {181, 164, 167, 179, 170, 161}, {27, 5, 1, 10, 7, 12}, {2, 1, 1, 0, 2, 2}},
         32000, 62.5, 62.5, 512ms, 32},
        {{"125 Hz spacing UTC", utc_profile(Waveform::wide_125), 878'906'251, 0x16d,
          0x4b8c701bU, 0x1f1b1210f7fe779bULL, 0x009a, {0, 1, 7, 16, 31, 63},
          {112, 144, 128, 120, 176, 184}, {6, 5, 20, 14, 31, 23}, {1, 3, 1, 3, 1, 0}},
         8000, 15.625, 125., 2048ms, 16},
    }};
    for (const auto& geometry : geometries) {
        const auto& test = geometry.wire;
        const auto& profile = test.profile;
        require(profile.iq_rate() == geometry.iq_rate && profile.fsk_rate_hz() == geometry.rate &&
                profile.tone_spacing_hz() == geometry.spacing && profile.utc_slot() == geometry.slot &&
                profile.position_count() == geometry.positions && profile.address_step() == 2 &&
                parse_waveform(waveform_id(profile.waveform)) == profile.waveform,
                "Matrix waveform profile has inconsistent sample, spacing or calendar geometry");
        require(utc_address_at_or_after(unix_time + 1ns, profile.utc_slot()) == test.ordinal,
                "Matrix waveform did not select the expected UTC tick");
        const auto start = utc_address_time(test.ordinal, profile.utc_slot());
        const auto late = utc_candidate_addresses(start + 6s, start + 6s, profile.utc_slot());
        const auto early = utc_candidate_addresses(start - 6s, start - 6s, profile.utc_slot());
        require(late.first == test.ordinal && early.first + early.count - 1 == test.ordinal,
                "Matrix waveform discarded a start on the declared UTC search boundary");
        if (profile.waveform == Waveform::fast_62)
            require(late.count > 16 && late.count <= max_utc_candidates,
                    "Matrix short waveform did not widen its UTC address menu");

        check_vector(test, key);
        const auto schedule = make_schedule(profile, key, test.ordinal);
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
        constexpr auto tau = 2 * std::numbers::pi_v<double>;
        for (std::size_t i = 0; i < test.selected_tone_indices.size(); ++i) {
            const auto first = test.selected_tone_indices[i] * frames_per_tone;
            const auto baseband = (int(test.expected_positions[i]) + first_bin) * double(geometry.iq_rate) / cell_samples;
            for (const auto local : {std::size_t{0}, frames_per_tone / 3, frames_per_tone - 1}) {
                const double cycles = ((grid_center_hz + profile.nominal_shift_hz) * double(first + local) +
                                      baseband * double(local)) / audio_rate;
                const double intended = std::cos(tau * (cycles + test.expected_phases[i] / 4.));
                require(std::abs(pcm[first + local] - intended) < 1.e-6,
                        "Matrix waveform PCM did not contain the scheduled physical tone");
            }
        }
    }
}

} // namespace

int main() {
    check_message_codec();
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

    const std::array<VectorCase, 6> vectors{{
        {"wide-positive", wide_positive, 7, 0x16d, 0x28a15bf0U, 0xa8d49abb51a5a790ULL, 0x00bc, {0, 1, 7, 16, 31, 63}, {59, 277, 230, 253, 82, 23}, {13, 6, 27, 30, 0, 2}, {1, 2, 2, 2, 1, 0}},
        {"wide-negative", wide_negative, 0x1122334455667788ULL, 0x025, 0xa8ffdc6eU, 0xa519403d8ce42c2eULL, 0x034d, {0, 1, 7, 16, 31, 127}, {195, 335, 177, 224, 8, 128}, {7, 22, 27, 12, 1, 26}, {2, 1, 2, 0, 1, 2}},
        {"guarded-positive", guarded_positive, 42, 0x16d, 0x6852046dU, 0xcf9bef5ce7d1270dULL, 0x00cb, {0, 1, 7, 16, 31, 63}, {223, 186, 281, 220, 229, 244}, {4, 31, 11, 24, 13, 12}, {0, 1, 1, 0, 1, 1}},
        {"guarded-negative", guarded_negative, 0x8877665544332211ULL, 0x025, 0x82f73dc6U, 0xa5c214bb520ecc86ULL, 0x0260, {0, 1, 7, 16, 31, 127}, {287, 256, 185, 237, 233, 253}, {11, 15, 15, 3, 19, 17}, {3, 0, 2, 0, 3, 2}},
        {"hop-positive", hopping_positive, 23, 0x16d, 0x1dc04addU, 0x2befda402634e03dULL, 0x0313, {0, 1, 7, 16, 31, 63}, {104, 120, 95, 30, 307, 45}, {30, 4, 17, 27, 19, 8}, {2, 1, 3, 1, 2, 2}},
        {"hop-negative", hopping_negative, 0x123456789abcdef0ULL, 0x025, 0xaaaa6e59U, 0x394afdd7505c1ef9ULL, 0x004e, {0, 1, 7, 16, 31, 127}, {113, 38, 43, 297, 229, 31}, {9, 10, 26, 17, 19, 3}, {1, 1, 1, 1, 3, 1}}
    }};

    const auto key = test_key();
    for (const auto& test : vectors) {
        test.profile.validate();
        check_vector(test, key);
    }
    check_utc_addressing(key);
    check_waveform_profiles(key);
    std::cout << "Matrix experimental wire vectors passed\n";
}
