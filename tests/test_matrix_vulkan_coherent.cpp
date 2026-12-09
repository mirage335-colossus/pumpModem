#include "matrix/coherent.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace datapump::matrix;
using namespace datapump::matrix::detail;

constexpr unsigned target_word = 17;
constexpr unsigned coherent_decoy = 47;
constexpr unsigned tied_word = 91;
constexpr float error_norm = .02f;
constexpr std::array<Sample, 4> quarter_turn{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

void check_hops(DeviceScorer& scorer, unsigned count, bool tie, bool flat) {
    constexpr unsigned first_row = 1;
    constexpr unsigned row_stride = 2;
    constexpr int shift = -1;
    const Hypothesis hypothesis{first_row, count, shift, row_stride};
    std::vector<Sample> rows((first_row + count * row_stride) * projection_bins);
    std::vector<Tone> tones(count);
    std::vector<std::uint32_t> positions(2 * count * words);
    std::vector<std::uint32_t> phases(2 * count);

    for (unsigned slot = 0; slot < count; ++slot) {
        auto& tone = tones[slot];
        const auto phase = (3 * slot + 1) % quarter_turn.size();
        tone.phase_quarters = static_cast<std::uint8_t>(phase);
        phases[count + slot] = tone.phase_quarters;
        tone.position.fill(120);
        tone.position[target_word] = 171;
        tone.position[coherent_decoy] = 178;
        if (tie) tone.position[tied_word] = tone.position[target_word];
        std::copy(tone.position.begin(), tone.position.end(), positions.begin() + (count + slot) * words);

        if (flat) continue;
        const auto place = [&](unsigned word, Sample corrected) {
            const auto bin = unsigned(2 * (first_bin + tone.position[word]) + shift) & (projection_bins - 1);
            const auto row = first_row + slot * row_stride;
            // Undo the keyed quarter turn and the odd half-bin phase flip
            // that both scorers will apply inside this two-tone hop.
            rows[row * projection_bins + bin] = corrected * quarter_turn[(phase + slot % 2) % 4];
        };
        const bool singleton = slot == 8;
        const float amplitude = count == 8 ? 2.3f : singleton ? 2.75f : 2.f;
        place(target_word, amplitude * quarter_turn[(slot / 2) % 4]);
        if (!singleton) place(coherent_decoy, {2.1f, 0.f});
    }

    const auto reference = score_coherent(rows, hypothesis, tones, cell_samples, {0., 0., 2},
                                          {}, {}, nullptr, error_norm);
    if (flat) {
        require(reference.window == 0 && reference.matrix_scored == 0,
                "Flat fixture did not produce a degenerate coherent trial");
    } else {
        require(reference.word == target_word && reference.window == 2 && reference.matrix_scored == 1,
                "CPU fixture did not select the intended hop-local word");
        if (count == 8 && !tie) {
            const auto crossing = score_coherent(rows, hypothesis, tones, cell_samples);
            require(crossing.word == coherent_decoy && crossing.window > 2,
                    "Fixture does not distinguish hop-local and cross-hop scoring");
        }
    }

    CoherentMaximum result;
    DeviceScore work;
    std::string error;
    const CoherentScoreBatch batch{rows, positions, phases, std::span(&hypothesis, 1),
                                   count, 1, {}, error_norm, 2};
    if (!scorer.score_coherent(batch, std::span(&result, 1), work, error))
        throw std::runtime_error("Vulkan coherent dispatch failed: " + error);
    std::cout << "tones=" << count << " tie=" << tie << " flat=" << flat
              << " CPU=" << reference.word << '/' << reference.window << '/' << reference.score
              << " Vulkan=" << result.word << '/' << result.window << '/' << result.score << '\n';
    require(work.result_bytes == sizeof(CoherentMaximum), "Vulkan did not record a coherent result transfer");
    require(result.word == reference.word && result.window == reference.window &&
            std::abs(result.score - reference.score) < .002f,
            "Vulkan hop-local word, window or score differed from CPU");
    require(result.matrix_scored == reference.matrix_scored &&
            std::abs(result.matrix_support_upper - reference.matrix_support_upper) < .002f &&
            (flat || result.matrix_support_upper >= reference.score),
            "Vulkan hop-local bounded-score metadata differed from CPU");
}
} // namespace

int main(int argc, char** argv) {
    try {
        std::string error;
        unsigned index = 0;
        if (argc == 3 && std::string_view(argv[1]) == "--device-index") {
            const std::string_view argument(argv[2]);
            const auto parsed = std::from_chars(argument.begin(), argument.end(), index);
            require(parsed.ec == std::errc{} && parsed.ptr == argument.end(), "Invalid Vulkan device index");
        } else {
            require(argc == 1, "Usage: test_matrix_vulkan_coherent [--device-index N]");
            const auto devices = matrix_vulkan_adapters(error);
            if (devices.empty()) throw std::runtime_error("No physical Matrix Vulkan adapter: " + error);
            index = devices.front().index;
        }
        const auto scorer = make_device_scorer(error, index);
        if (!scorer) throw std::runtime_error("Cannot open selected Vulkan adapter: " + error);

        check_hops(*scorer, 8, false, false);
        check_hops(*scorer, 9, false, false);
        check_hops(*scorer, 8, true, false);
        check_hops(*scorer, 9, false, true);
        std::cout << "Matrix hop-local Vulkan parity passed on " << scorer->name() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
