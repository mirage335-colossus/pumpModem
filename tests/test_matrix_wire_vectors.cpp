#include "datapump/crypto.hpp"
#include "datapump/matrix/modem.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using namespace datapump::matrix;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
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
        require(tone.position[coded_word] >= test.profile.position_begin() &&
                tone.position[coded_word] < test.profile.position_begin() + test.profile.position_count(),
                std::string(test.name) + " selected tone escaped the configured position pool");
    }
}

} // namespace

int main() {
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
    std::cout << "Matrix experimental wire vectors passed\n";
}
