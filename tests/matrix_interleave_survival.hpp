#pragma once

#include "matrix/tone_observation.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

// Count intact physical tone intervals, independently of the detector, S/N,
// or any coding gain. Losing even one sample charges the whole tone.
inline void check_interleave_survival() {
    using namespace datapump::matrix;
    const Profile p{.copies = 40, .waveform = Waveform::mid_15_62, .coded_mfsk = true, .mfsk_looks = 1};
    const auto tones = p.tone_count();
    if (tones != 1280 || p.iq_rate() != 8000 || p.tone_samples() != 128 || p.mfsk_interleave_depth() != 7)
        throw std::runtime_error("RS-44 interruption check lost its 20.48 second word geometry");

    // Worst intact tones for arbitrary sample-aligned blackouts. The
    // previous round-chunk interleaver guaranteed 928 at depth four
    // through 20 s and 736 at depth seven through 60 s.
    struct Fade { std::size_t seconds; std::array<std::size_t, 7> intact; };
    constexpr std::array fades{
        Fade{ 5, {966, 1122, 1174, 1200, 1216, 1226, 1234}},
        Fade{10, {654,  966, 1070, 1122, 1154, 1174, 1189}},
        Fade{20, { 29,  654,  862,  966, 1029, 1070, 1100}},
        Fade{30, {  0,  341,  654,  810,  904,  966, 1011}},
        Fade{60, {  0,    0,   29,  341,  529,  654,  743}},
    };
    for (std::size_t length = 1; length <= 28; ++length) {
        const std::vector<std::uint16_t> payloads(length, 173);
        std::vector<std::size_t> owner(length * tones, length);
        std::array<std::size_t, 28> depths{};
        std::size_t first = 0, end = 0;
        for (std::size_t word = 0; word < length; ++word) {
            // Derive the group boundaries independently of the scheduler.
            if (word == end) {
                first = word;
                const auto left = length - first;
                end += left >= 14 ? 7 : left > 7 ? left / 2 : left;
            }
            const auto depth = depths[word] = end - first;
            const auto group = detail::interleaved_group(p, payloads, word);
            if (group.has_value() != (length > 1) ||
                (group && (group->first != first || group->depth != depth)))
                throw std::runtime_error("Unbalanced interleaver group or unprotected tail word");
            for (std::size_t i = 0; i < tones; ++i) {
                const auto pos = group ? first * tones + p.mfsk_interleaved_tone(word - first, i, group->depth)
                                       : word * tones + i;
                if (pos >= owner.size() || owner[pos] != length)
                    throw std::runtime_error("Interleaved tone placement is not a permutation");
                owner[pos] = word;
            }
        }
        for (const auto& fade : fades) {
            // For each first touched tone, starting on its last sample
            // reaches farthest. Sliding that span by one tone tests the
            // worst alignment for every word, including both block edges.
            const auto span = 1 + (fade.seconds * p.iq_rate() + p.tone_samples() - 2) / p.tone_samples();
            std::array<std::size_t, 28> lost{}, worst{};
            for (std::size_t i = 0; i < owner.size(); ++i) {
                if (i >= span) --lost[owner[i - span]];
                const auto word = owner[i];
                worst[word] = std::max(worst[word], ++lost[word]);
            }
            for (std::size_t word = 0; word < length; ++word) {
                const auto expected = fade.intact[depths[word] - 1];
                const auto intact = tones - worst[word];
                if (intact != expected)
                    throw std::runtime_error("Blackout " + std::to_string(fade.seconds) + " s, word " +
                        std::to_string(word + 1) + " of " + std::to_string(length) + " retained " +
                        std::to_string(intact) + " whole tones, expected " + std::to_string(expected));
            }
        }
    }
}
