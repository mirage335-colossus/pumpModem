#include "matrix/coherent.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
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

void check_near_flat_confirmation(DeviceScorer& scorer) {
    constexpr unsigned count = 64;
    constexpr unsigned target = 17;
    constexpr float cutoff = 20.f;
    constexpr unsigned ordinary_position = 120;
    constexpr unsigned target_position = 171;
    const auto run = [&](unsigned tone_count, bool expect_support, bool cancelling = false) {
        const float amplitude = cancelling ? 3.f : (expect_support ? 2.f : .25f);
        const float target_amplitude = amplitude +
            2.f * (std::nextafter(amplitude, std::numeric_limits<float>::infinity()) - amplitude);
        const auto bin = [](unsigned position) {
            return static_cast<unsigned>(2 * (first_bin + int(position))) & (projection_bins - 1);
        };
        const Hypothesis hypothesis{0, 0, 0, 1};
        std::vector<Sample> rows(std::size_t(tone_count) * projection_bins);
        std::vector<Tone> tones(tone_count);
        std::vector<std::uint32_t> positions(std::size_t(tone_count) * words, ordinary_position);
        std::vector<std::uint32_t> phases(tone_count, 0);
        for (unsigned slot = 0; slot < tone_count; ++slot) {
            tones[slot].position.fill(ordinary_position);
            if (slot + 1 == tone_count) tones[slot].position[target] = target_position;
            const auto map = positions.begin() + std::size_t(slot) * words;
            std::copy(tones[slot].position.begin(), tones[slot].position.end(), map);
            const float value = cancelling && slot >= count && (slot & 1u) ? -amplitude : amplitude;
            rows[std::size_t(slot) * projection_bins + bin(ordinary_position)] = {value, 0};
            if (slot + 1 == tone_count)
                rows[std::size_t(slot) * projection_bins + bin(target_position)] =
                    {cancelling ? -2.7f : target_amplitude, 0};
        }

        const auto reference = score_coherent(rows, hypothesis, tones, cell_samples);
        if (expect_support)
            require(reference.score > cutoff && reference.score > 31.f && reference.score < 33.f,
                    "Near-flat CPU fixture did not produce its expected high coherent score");
        const CoherentScoreBatch batch{rows, positions, phases, std::span(&hypothesis, 1),
                                       tone_count, 1, {}, 0.f, 0, cutoff};
        CoherentMaximum result;
        DeviceScore work;
        std::string error;
        if (!scorer.score_coherent(batch, std::span(&result, 1), work, error))
            throw std::runtime_error("Vulkan near-flat coherent dispatch failed: " + error);
        if (expect_support) {
            require(result.confirm_on_host || result.score >= cutoff,
                    "Near-flat high-support GPU result has neither a host-confirmation guard nor a cutoff score");
        } else {
            require(!result.confirm_on_host,
                    "Low-support flat control unnecessarily requested host confirmation");
        }
        std::cout << "near-flat tones=" << tone_count << " CPU=" << reference.score
                  << " Vulkan=" << result.score << " confirm=" << result.confirm_on_host << '\n';
    };

    run(count, true);
    run(8, false);
    run(2048, true, true);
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

void check_banked(DeviceScorer& scorer) {
    // The packed maps alone need 64 MiB. Both scorers must bank them.
    constexpr unsigned tones = 2048, schedules = 16;
    constexpr std::array<Hypothesis, 4> hypotheses{
        {{0, 15 * tones, 0}, {0, 0, -1}, {0, 14 * tones, -1}, {0, tones, 0}}};
    std::vector<std::uint32_t> positions(std::size_t(schedules) * tones * words);
    std::vector<std::uint32_t> phases(schedules * tones);
    std::vector<float> powers(std::size_t(tones) * projection_bins);
    std::vector<Sample> complex_rows(powers.size());
    for (unsigned schedule = 0; schedule < schedules; ++schedule) {
        const auto word = 9 + 5 * schedule;
        const auto position = 180 + schedule;
        const auto bin = 2 * (first_bin + position);
        for (unsigned tone = 0; tone < tones; ++tone) {
            const auto base = (std::size_t(schedule) * tones + tone) * words;
            std::fill_n(positions.begin() + base, words, 110 + schedule);
            positions[base + word] = position;
            const auto first = std::size_t(tone) * projection_bins;
            powers[first + bin] = 2.f + .125f * schedule;
            powers[first + bin - 1] = powers[first + bin] + .0625f;
            const float amplitude = std::sqrt(powers[first + bin]);
            complex_rows[first + bin] = {amplitude, 0};
            complex_rows[first + bin - 1] = {tone % 2 ? -amplitude : amplitude, 0};
        }
    }
    const auto stamp = std::make_shared<MapBankStamp>();
    const ScoreBatch energy{powers, positions, hypotheses, tones, phases, stamp};
    const CoherentScoreBatch coherent{complex_rows, positions, phases, hypotheses, tones, 1, stamp, 0.f, 2};
    DeviceScore work;
    std::string error;
    std::size_t cursor = 0;
    const auto claims = [&](std::size_t) {
        return cursor < hypotheses.size() ? HypothesisRange{cursor++, 1} : HypothesisRange{};
    };
    std::array<Maximum, hypotheses.size()> energy_results;
    require(scorer.score(energy, energy_results, work, error, claims),
            "Matrix Vulkan could not score the banked energy session");
    require(work.row_bytes == energy.rows.size_bytes(),
            "Banked energy ranges repeated their projection upload");
    const auto check_energy_results = [&] {
        for (std::size_t i = 0; i < hypotheses.size(); ++i) {
            const auto expected = score_cpu(energy, hypotheses[i]);
            require(energy_results[i].word == expected.word && energy_results[i].score == expected.score,
                    "Banked Vulkan energy range differs from the host");
        }
    };
    check_energy_results();

    // A second session sees changed rows even at the same source address.
    const auto changed_bin = 2 * (first_bin + 180 + 15);
    powers[changed_bin] += 1.f;
    cursor = 0;
    require(scorer.score(energy, energy_results, work, error, claims) &&
            work.row_bytes == energy.rows.size_bytes(), "Vulkan reused projections across score calls");
    check_energy_results();

    std::array<CoherentMaximum, hypotheses.size()> coherent_results;
    cursor = 0;
    require(scorer.score_coherent(coherent, coherent_results, work, error, claims),
            "Matrix Vulkan could not score the banked coherent session");
    require(work.row_bytes == coherent.rows.size_bytes() &&
            work.result_bytes == sizeof(CoherentMaximum) * hypotheses.size(),
            "Banked coherent ranges repeated their projection upload or lost results");
    std::vector<Tone> schedule(tones);
    for (std::size_t i = 0; i < hypotheses.size(); ++i) {
        for (unsigned tone = 0; tone < tones; ++tone) {
            const auto first = std::size_t(hypotheses[i].first_tone + tone) * words;
            std::copy_n(positions.begin() + first, words, schedule[tone].position.begin());
        }
        const auto expected = score_coherent(complex_rows, hypotheses[i], schedule, cell_samples, {0., 0., 2});
        require(coherent_results[i].word == expected.word && coherent_results[i].window == expected.window &&
                std::abs(coherent_results[i].score - expected.score) < .01f,
                "Banked Vulkan coherent range differs from the host");
    }
}

void check_cached_geometry(DeviceScorer& scorer) {
    std::vector<float> powers(2 * projection_bins, 1.f);
    const std::vector<Sample> complex_rows(powers.size(), Sample{1.f, 0.f});
    const std::vector<std::uint32_t> positions(2 * words, 400);
    constexpr std::array<std::uint32_t, 2> phases{};
    constexpr std::array<Hypothesis, 1> hypotheses{{{0, 0, 0}}};
    const auto stamp = std::make_shared<MapBankStamp>();
    const ScoreBatch energy{powers, positions, hypotheses, 2, phases, stamp};
    const CoherentScoreBatch coherent{complex_rows, positions, phases, hypotheses, 2, 1, stamp};
    std::array<Maximum, 1> energy_result;
    std::array<CoherentMaximum, 1> coherent_result;
    DeviceScore work;
    std::string error;

    // The adapter can obtain an empty claim after waiting for another session.
    // There is then no work to validate or stage.
    const auto empty = [](std::size_t) { return HypothesisRange{}; };
    require(scorer.score_coherent(coherent, coherent_result, work, error, empty) &&
            !work.row_bytes && !work.map_bytes && !work.result_bytes,
            "An empty coherent claim touched the input tables");
    require(scorer.score(energy, energy_result, work, error),
            "The energy scorer rejected an otherwise valid map");
    require(!scorer.score_coherent(coherent, coherent_result, work, error) &&
            error.find("public tone grid") != std::string::npos,
            "The coherent scorer accepted an energy-only resident map");
    powers.front() = std::numeric_limits<float>::quiet_NaN();
    require(scorer.score(energy, energy_result, work, error, empty) &&
            !work.row_bytes && !work.map_bytes && !work.result_bytes,
            "An empty energy claim touched the input tables");
    require(!scorer.score(energy, energy_result, work, error),
            "The energy scorer admitted an invalid input without a claim");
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
        check_near_flat_confirmation(*scorer);
        check_energy(*scorer);
        check_cached_geometry(*scorer);
        check_banked(*scorer);
        std::cout << "Matrix hop-local and energy Vulkan parity passed on " << scorer->name() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
