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

    // Exact minima by depth, from a lone word through a full group. A
    // 20 s blackout used to spare only 29 tones in any leftover word.
    // Balancing 8 as 4+4 guarantees 928 in both halves, and splitting
    // 13 as 6+7 guarantees 1,056 in the first six and 1,088 in the rest.
    struct Fade { std::size_t seconds; std::array<std::size_t, 7> intact; };
    constexpr std::array fades{
        Fade{ 5, {966, 1094, 1158, 1158, 1190, 1216, 1216}},
        Fade{10, {654,  960, 1056, 1102, 1120, 1152, 1184}},
        Fade{20, { 29,  640,  832,  928,  992, 1056, 1088}},
        Fade{30, {  0,  320,  620,  768,  896,  928,  992}},
        Fade{60, {  0,    0,   25,  320,  512,  640,  736}},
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
