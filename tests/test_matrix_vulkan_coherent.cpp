#include "matrix/coherent.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <span>
#include <string>
#include <string_view>
#include <vector>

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

// Energy sessions rescore each tile on the host while the device runs the
// next one. Ranges of uneven size, a tie and a failing claim check that every
// hypothesis still gets the host's exact maximum.
void check_energy(DeviceScorer& scorer) {
    // One piece while a cost is unmeasured or a range is small, then the
    // square root of the overlapping time over a submission, up to the limit.
    require(overlap_pieces(3000, 0, 4e-7, 5e-5) == 1 && overlap_pieces(3000, 3e-7, 0, 5e-5) == 1 &&
            overlap_pieces(3000, 3e-7, 4e-7, 0) == 1 && overlap_pieces(100, 3e-7, 4e-7, 5e-5) == 1 &&
            overlap_pieces(1600, 2.5e-7, 4e-7, 5e-5) == 3 && overlap_pieces(1600, 4e-7, 2.5e-7, 5e-5) == 3 &&
            overlap_pieces(800, 2.5e-7, 4e-7, 5e-5) == 2 &&
            overlap_pieces(1'000'000, 2.5e-7, 4e-7, 5e-5) == overlap_piece_limit &&
            overlap_pieces(3, 1., 1., 1e-6) == 3,
            "Matrix overlap piece count is wrong");
    constexpr unsigned tones = 12, schedules = 3;
    constexpr std::size_t count = 2600;
    std::uint32_t state = 0x9e3779b9u;
    const auto next = [&] {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return state;
    };
    std::vector<Hypothesis> hypotheses(count);
    std::uint32_t last_row = 0;
    for (std::size_t i = 0; i < count; ++i) {
        auto& hypothesis = hypotheses[i];
        hypothesis.first_row = next() % 9;
        hypothesis.first_tone = (next() % schedules) * tones;
        hypothesis.shift = std::int32_t(next() % 7) - 3;
        hypothesis.row_stride = 1 + next() % 3;
        last_row = std::max(last_row, hypothesis.first_row + (tones - 1) * hypothesis.row_stride);
    }
    std::vector<float> rows((last_row + 1) * std::size_t(projection_bins));
    for (auto& value : rows) value = float(next() % 4096) / 64.f;
    std::vector<std::uint32_t> positions(std::size_t(schedules) * tones * words);
    for (auto& position : positions) position = next() % 512;
    // Two words of the last schedule read the same bins and tie.
    for (unsigned tone = 0; tone < tones; ++tone) {
        const auto base = (std::size_t(schedules - 1) * tones + tone) * words;
        positions[base + tied_word] = positions[base + target_word];
    }
    const ScoreBatch batch{rows, positions, hypotheses, tones};
    std::vector<Maximum> expected(count);
    for (std::size_t i = 0; i < count; ++i) expected[i] = score_cpu(batch, hypotheses[i]);

    const auto compare = [&](std::span<const Maximum> output, std::size_t limit, std::string_view what) {
        for (std::size_t i = 0; i < limit; ++i)
            require(output[i].score == expected[i].score && output[i].word == expected[i].word &&
                    std::abs(output[i].mean - expected[i].mean) <= 1e-3f * std::max(1.f, std::abs(expected[i].mean)) &&
                    std::abs(output[i].deviation - expected[i].deviation) <=
                        1e-2f * std::max(1.f, expected[i].deviation), what);
    };
    DeviceScore receipt;
    std::string error;
    std::vector<Maximum> output(count);
    if (!scorer.score(batch, output, receipt, error)) throw std::runtime_error("Matrix Vulkan energy batch failed: " + error);
    compare(output, count, "Matrix Vulkan energy batch differs from the host");

    // Uneven ranges, among them single hypotheses and one above any tile.
    constexpr std::array<std::size_t, 7> sizes{1, 190, 3, 700, 64, 1, 5000};
    std::ranges::fill(output, Maximum{});
    std::size_t cursor = 0, claims = 0;
    require(scorer.score(batch, output, receipt, error, [&](std::size_t capacity) {
        const HypothesisRange range{cursor, std::min({sizes[claims++ % sizes.size()], capacity, count - cursor})};
        cursor += range.count;
        return range;
    }) && cursor == count, "Matrix Vulkan energy session did not score its claims");
    compare(output, count, "Matrix Vulkan energy session differs from the host");

    // A claim that fails ends the session. Ranges before the last two are final.
    std::ranges::fill(output, Maximum{});
    cursor = 0; claims = 0;
    std::array<std::size_t, 3> starts{};
    const bool finished = scorer.score(batch, output, receipt, error, [&](std::size_t capacity) -> HypothesisRange {
        if (claims == starts.size()) throw std::runtime_error("stand-in claim failure");
        starts[claims++] = cursor;
        const HypothesisRange range{cursor, std::min<std::size_t>({150, capacity, count - cursor})};
        cursor += range.count;
        return range;
    });
    require(!finished && !error.empty(), "Matrix Vulkan energy session hid a failed claim");
    compare(output, starts[1], "Matrix Vulkan energy session lost a finished range");
    // The scorer is usable again after the failure.
    std::ranges::fill(output, Maximum{});
    require(scorer.score(batch, output, receipt, error) && error.empty(), "Matrix Vulkan energy batch failed after a failure");
    compare(output, count, "Matrix Vulkan energy batch differs from the host after a failure");
}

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
        check_energy(*scorer);
        std::cout << "Matrix hop-local and energy Vulkan parity passed on " << scorer->name() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
