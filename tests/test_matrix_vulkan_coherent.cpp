#include "datapump/crypto.hpp"
#include "datapump/matrix/receiver.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/carrier.hpp"
#include "matrix/coherent.hpp"
#include "matrix/interference.hpp"
#include "matrix/long_power.hpp"
#include "matrix/projection_device.hpp"
#include "matrix/simulation_interference.hpp"
#include "matrix_interference_composite.hpp"
#include "matrix_interference_center.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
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

void check_shared_rolling_energy(DeviceScorer& scorer) {
    constexpr unsigned tones = 4;
    const std::array<std::uint32_t, 2 * tones> offsets{0, 1, 1023, 6, 1023, 2047, 512, 511};
    const std::array<Hypothesis, 4> shifted{{{0, 0, -511, 1, 0}, {0, 0, -510, 1, tones},
                                              {tones, 0, 1, 1, 0}, {tones, 0, 2, 1, tones}}};
    std::vector<float> rows(2 * tones * projection_bins, 1.f);
    std::vector<std::uint32_t> maps(tones * words);
    std::mt19937 rng(6431);
    for (auto& row : std::span(rows).first(tones * projection_bins))
        row = float(rng() % 512) / 64.f;
    for (auto& bin : maps) bin = std::uint32_t(rng() % grid_positions);

    // The second set of constant rows forces the full CPU tie refinement.
    auto stamp = std::make_shared<RollingPowerStamp>();
    ScoreBatch batch{rows, maps, shifted, tones, {}, {}, offsets, stamp};
    std::array<Maximum, shifted.size()> result{};
    DeviceScore work;
    std::string error;
    const auto score = [&](std::size_t row_bytes) {
        if (!scorer.score(batch, result, work, error))
            throw std::runtime_error("Matrix shared rolling device energy failed: " + error);
        require(work.row_bytes == row_bytes, "Matrix shared rolling device row residency was incorrect");
        for (std::size_t i = 0; i < result.size(); ++i) {
            const auto host = score_cpu(batch, shifted[i]);
            require(result[i].word == host.word && result[i].score == host.score &&
                    std::abs(result[i].mean - host.mean) < .002f &&
                    std::abs(result[i].deviation - host.deviation) < .002f,
                    "Matrix shared rolling device energy differed from the CPU reference");
        }
    };
    const auto upload = rows.size() * sizeof(float) + offsets.size() * sizeof(std::uint32_t);
    score(upload);
    score(0);
    // Ordinary input uses the same buffer and must invalidate the stamp.
    auto ordinary = batch;
    ordinary.bin_offsets = {};
    ordinary.rolling_power.reset();
    require(scorer.score(ordinary, result, work, error), "Matrix ordinary energy overwrite failed");
    score(upload);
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

namespace {
void check_long_projection(unsigned index, bool tensor) {
    constexpr auto checkpoint = LongPower::checkpoint_samples;
    constexpr auto cells = LongPower::cells_per_checkpoint;
    constexpr auto checkpoint_count = LongPower::maximum_batch_samples / checkpoint;
    static_assert(checkpoint_count == 16);
    // Convert the signed modular differences using LongPower's Q12 scale.
    constexpr float quantum = 1.f / (4096 * cells);
    constexpr int blocker_bin = -155, weak_bin = 47;
    constexpr unsigned weak_fft_bin = 2 * weak_bin;
    constexpr unsigned reference_bin = weak_fft_bin + 10;
    constexpr std::uint64_t origin = 37;

    std::vector<Sample> capture(checkpoint_count * checkpoint);
    std::mt19937 random(47117);
    std::normal_distribution<float> gaussian;
    const auto tone = [](int bin, std::size_t sample) {
        const double phase = 2 * std::numbers::pi * bin * double(sample % cell_samples) / cell_samples;
        return Sample{float(std::cos(phase)), float(std::sin(phase))};
    };
    // Silence, ordinary noise, high and subfloor power, then a weak tone
    // beside a moderate on-grid blocker. Alternate the blocker phase between
    // cells so the checkpoint cannot pass on one convenient cancellation.
    for (std::size_t i = checkpoint; i < capture.size(); ++i) {
        const auto block = i / checkpoint;
        auto sample = Sample{gaussian(random), gaussian(random)};
        if (block == 2) sample *= 1.e8f;
        if (block == 3) sample *= 1.e-16f;
        if (block >= 4) {
            const float sign = i / cell_samples % 2 ? -1.f : 1.f;
            sample += 3.f * sign * tone(blocker_bin, i) + .12f * tone(weak_bin, i);
        }
        capture[i] = sample;
    }

    EnergySearch workers(Compute::cpu, 1);
    LongPower cpu(capture.size());
    cpu.reset(origin);
    std::size_t projected = 0;
    auto remaining = std::span<const Sample>(capture);
    while (!remaining.empty()) {
        const auto part = remaining.first(std::min<std::size_t>(2491, remaining.size()));
        projected += cpu.push(part, workers);
        remaining = remaining.subspan(part.size());
    }
    require(projected == checkpoint_count * cells, "CPU reference omitted complete long-power cells");
    std::array<float, projection_bins> cpu_blocker;
    cpu.row(origin + 4 * checkpoint, (checkpoint_count - 4) * cells, cpu_blocker);
    require(cpu_blocker[weak_fft_bin] - cpu_blocker[reference_bin] > .5f,
            "CPU reference did not retain the fixture's accumulated weak tone");

    std::string error;
    const auto device = make_projection_device(error, index);
    if (!device) throw std::runtime_error("Cannot open physical Vulkan long projection: " + error);
    std::string route;
    const std::string_view expected_route = tensor ? "Vulkan long Tensor Core FFT" : "Vulkan long rolling FFT";
    const auto dispatch = [&](std::span<const Sample> input, std::span<std::uint32_t> result) {
        bool requires_reference = true;
        if (!device->project_long(input, result, tensor, route, error, &requires_reference))
            throw std::runtime_error(std::string(expected_route) + " did not execute: " + error);
        require(!requires_reference && route.find(expected_route) != std::string::npos,
                "Long-power fixture executed a different backend");
    };
    std::vector<std::uint32_t> increments(checkpoint_count * projection_bins);
    bool requires_reference = true;
    require(!device->project_long(std::span(capture).first(checkpoint - 1),
                                  std::span(increments).first(projection_bins), tensor, route, error,
                                  &requires_reference) && !requires_reference && !error.empty() && route.empty(),
            "Vulkan long projection misclassified a partial checkpoint");
    dispatch(capture, increments);

    // The guard must leave even the first good checkpoint uncommitted when
    // the second contains a high-dynamic-range interferer. The next valid
    // call below verifies that the previous guard does not leave stale state.
    constexpr std::uint32_t untouched = 0xfeedfaceu;
    std::vector<Sample> concentrated(capture.begin(), capture.begin() + 2 * checkpoint);
    for (std::size_t i = checkpoint; i < concentrated.size(); ++i)
        concentrated[i] += 128.f * tone(blocker_bin, i);
    std::vector<std::uint32_t> guarded(2 * projection_bins, untouched);
    require(!device->project_long(concentrated, guarded, tensor, route, error, &requires_reference) &&
            requires_reference && !error.empty() && route.empty(),
            "Vulkan long projection did not request CPU projection for a severe blocker");
    require(std::ranges::all_of(guarded, [=](std::uint32_t value) { return value == untouched; }),
            "Vulkan long projection changed its output while requesting a CPU reference");

    std::vector<std::uint32_t> split(increments.size());
    std::size_t first = 0;
    for (const std::size_t count : {1, 3, 8, 4}) {
        dispatch(std::span(capture).subspan(first * checkpoint, count * checkpoint),
                 std::span(split).subspan(first * projection_bins, count * projection_bins));
        first += count;
    }
    require(first == checkpoint_count, "Fixture did not replay every long checkpoint");
    std::int64_t fragmented_delta = 0;
    std::size_t fragmentation_index = 0;
    for (std::size_t i = 0; i < split.size(); ++i) {
        const std::int64_t signed_delta = std::bit_cast<std::int32_t>(split[i] - increments[i]);
        if (std::abs(signed_delta) > fragmented_delta) {
            fragmented_delta = std::abs(signed_delta);
            fragmentation_index = i;
        }
    }
    // VkFFT plans for smaller batches may choose different arithmetic.
    // The Tensor shader performs the same workgroup FFT at either size.
    if (fragmented_delta > (tensor ? 0 : 4)) {
        throw std::runtime_error("Full and split Vulkan checkpoint differ at checkpoint " +
            std::to_string(fragmentation_index / projection_bins) + " bin " +
            std::to_string(fragmentation_index % projection_bins) + " by " + std::to_string(fragmented_delta));
    }
    const auto check_floor_bin = [&](unsigned checkpoint_index, unsigned bin, std::int32_t expected) {
        const auto index = checkpoint_index * projection_bins + bin;
        const auto full_delta = std::bit_cast<std::int32_t>(increments[index]);
        const auto split_delta = std::bit_cast<std::int32_t>(split[index]);
        if (full_delta != expected || split_delta != expected) {
            throw std::runtime_error("Vulkan floor normalization differs at checkpoint " +
                std::to_string(checkpoint_index) + " bin " + std::to_string(bin) + " CPU " +
                std::to_string(expected) + " full " + std::to_string(full_delta) + " split " +
                std::to_string(split_delta));
        }
    };
    // The floor is a divisor, so small nonzero input can still leave a
    // quantized checkpoint difference. At this scale, reconstructing Q12
    // differences around one from the CPU's normalized float row is exact.
    std::array<float, projection_bins> subfloor;
    cpu.row(origin + 3 * checkpoint, cells, subfloor);
    unsigned nonzero_subfloor = 0;
    for (unsigned bin = 0; bin < projection_bins; ++bin) {
        check_floor_bin(0, bin, 0);
        const auto expected = static_cast<std::int32_t>(std::lround((subfloor[bin] - 1.f) / quantum));
        nonzero_subfloor += expected != 0;
        check_floor_bin(3, bin, expected);
    }
    require(nonzero_subfloor > 0, "Subfloor fixture did not retain any CPU checkpoint differences");

    const auto gpu_power = [&](std::size_t start, std::size_t count, unsigned bin) {
        std::uint32_t sum = 0;
        for (auto block = start; block < start + count; ++block)
            sum += increments[block * projection_bins + bin];
        return std::clamp(1.f + float(std::bit_cast<std::int32_t>(sum)) * (quantum / count), 0.f, 8.f);
    };
    const auto max_error = [&](std::size_t start, std::size_t count) {
        std::array<float, projection_bins> expected;
        cpu.row(origin + start * checkpoint, count * cells, expected);
        float maximum = 0.f;
        for (unsigned bin = 0; bin < projection_bins; ++bin)
            maximum = std::max(maximum, std::abs(expected[bin] - gpu_power(start, count, bin)));
        return maximum;
    };
    float ordinary_error = 0.f, blocker_error = 0.f;
    for (std::size_t block = 0; block < checkpoint_count; ++block) {
        auto& maximum = block < 4 ? ordinary_error : blocker_error;
        maximum = std::max(maximum, max_error(block, 1));
    }
    const float accumulated_error = max_error(4, checkpoint_count - 4);
    const float weak_support = gpu_power(4, checkpoint_count - 4, weak_fft_bin) -
                               gpu_power(4, checkpoint_count - 4, reference_bin);
    std::cout << route << " checkpoints=" << checkpoint_count << " ordinary_error=" << ordinary_error
              << " blocker_error=" << blocker_error << " accumulated_error=" << accumulated_error
              << " fragmented_delta=" << fragmented_delta << " weak_support=" << weak_support
              << " nonzero_subfloor_bins=" << nonzero_subfloor << " severe_blocker=cpu_reference\n";
    require(ordinary_error <= (tensor ? 32 : 2) * quantum &&
            blocker_error <= (tensor ? 128 : 4) * quantum &&
            accumulated_error <= (tensor ? 64 : 4) * quantum,
            "Vulkan long checkpoint power diverged from CPU beyond the fixture tolerance");
    require(weak_support > .5f, "Vulkan long projection lost the fixture's accumulated weak tone");
}

void check_long_diffuse_projection(unsigned index) {
    constexpr auto checkpoint = LongPower::checkpoint_samples;
    constexpr auto count = 5u;
    constexpr std::uint32_t untouched = 0xfeedfaceu;
    struct Fixture { double width_hz; Profile profile; };
    const std::array fixtures{
        Fixture{0., {}},
        Fixture{.5, {}},
        Fixture{.5, {.position_pool = PositionPool::hf_guarded_128}},
        Fixture{6., {.waveform = Waveform::mid_15_62}},
        Fixture{55., {.waveform = Waveform::wide_125}},
    };
    const auto tone = [](std::size_t sample) {
        const auto phase = 2. * std::numbers::pi * 7. * double(sample % cell_samples) / cell_samples;
        return Sample{float(std::cos(phase)), float(std::sin(phase))};
    };
    std::vector<Sample> capture(count * checkpoint);
    std::mt19937 random(11691);
    std::normal_distribution<float> gaussian;
    for (std::size_t i = checkpoint; i < capture.size(); ++i) {
        const Sample noise{gaussian(random), gaussian(random)};
        switch (i / checkpoint) {
        case 2: capture[i] = 1.e8f * noise; break;
        case 3: capture[i] = 1.e-16f * noise; break;
        case 4: capture[i] = noise + .08f * tone(i); break;
        default: capture[i] = noise; break;
        }
    }
    std::string error;
    const auto device = make_projection_device(error, index);
    if (!device) throw std::runtime_error("Cannot open Vulkan diffuse projection: " + error);
    std::string route;
    bool requires_reference = false;
    for (const auto& [width_hz, profile] : fixtures) {
        const LongDiffuse diffuse(profile, width_hz);
        const auto plan = diffuse.device_plan();
        const LongPower cpu(capture.size(), true, 1, diffuse);
        std::vector<std::uint32_t> reference(count * projection_bins);
        for (unsigned i = 0; i < count; ++i) {
            cpu.reference_checkpoint(
                std::span<const Sample, checkpoint>(capture.data() + i * checkpoint, checkpoint),
                std::span<std::uint32_t, projection_bins>(reference.data() + i * projection_bins, projection_bins), {});
        }
        std::vector<std::uint32_t> actual(reference.size(), untouched);
        const auto dispatch = [&](unsigned first, unsigned size) {
            if (!device->project_long(std::span(capture).subspan(first * checkpoint, size * checkpoint),
                    std::span(actual).subspan(first * projection_bins, size * projection_bins),
                    false, route, error, &requires_reference, &plan)) {
                throw std::runtime_error("Vulkan diffuse projection failed at width " +
                    std::to_string(width_hz) + ": " + error);
            }
            require(!requires_reference && route.find("Vulkan long diffuse FFT") != std::string::npos,
                "Diffuse fixture did not execute the requested device FFT");
        };
        const auto check_reference = [&] {
            std::int64_t maximum = 0;
            for (std::size_t i = 0; i < actual.size(); ++i) {
                const std::int64_t delta = std::bit_cast<std::int32_t>(actual[i] - reference[i]);
                maximum = std::max(maximum, std::abs(delta));
                if (std::abs(delta) > 4)
                    throw std::runtime_error("Vulkan diffuse Q12 error at width " + std::to_string(width_hz) +
                        " Hz, checkpoint " + std::to_string(i / projection_bins) + ", bin " +
                        std::to_string(i % projection_bins) + ": " + std::to_string(delta));
            }
            return maximum;
        };
        dispatch(0, count);
        const auto whole_error = check_reference();
        std::ranges::fill(actual, untouched);
        dispatch(0, 1);
        dispatch(1, 3);
        dispatch(4, 1);
        const auto split_error = check_reference();
        require(!device->project_long(std::span(capture).first(checkpoint - 1),
                    std::span(actual).first(projection_bins), false, route, error, &requires_reference, &plan) &&
                !requires_reference && !error.empty() && route.empty(),
            "Vulkan diffuse projection accepted an incomplete checkpoint");

        // The first checkpoint is valid. A finite impulse whose spectral
        // power overflows, and a separate sharp blocker, must leave both
        // output checkpoints untouched for CPU reference projection.
        std::vector<Sample> guarded(capture.begin(), capture.begin() + 2 * checkpoint);
        guarded[checkpoint + 91] = Sample{0x1p70f};
        std::vector<std::uint32_t> uncommitted(2 * projection_bins, untouched);
        const auto check_guard = [&] {
            require(!device->project_long(guarded, uncommitted, false, route, error, &requires_reference, &plan) &&
                    requires_reference && !error.empty() && route.empty(),
                "Vulkan diffuse projection did not request reference projection for an exceptional spectrum");
            require(std::ranges::all_of(uncommitted, [=](std::uint32_t value) { return value == untouched; }),
                "Vulkan diffuse projection committed a partial batch before its conditioning check");
        };
        check_guard();
        for (std::size_t i = checkpoint; i < guarded.size(); ++i)
            guarded[i] = 128.f * tone(i) + 1.e-3f * capture[i];
        check_guard();
        dispatch(0, count);
        check_reference();
        std::cout << route << " width_hz=" << width_hz << " look_cells=" << plan.config.cells_per_look
                  << " reference_count=" << plan.reference_count << " checkpoints=" << count
                  << " whole_q12_error=" << whole_error << " split_q12_error=" << split_error << '\n';
    }
}

void check_long_diffuse_receiver_projection() {
    constexpr auto checkpoint = LongPower::checkpoint_samples;
    constexpr std::size_t count = 16;
    const Profile profile{.copies = 1, .cells_per_tone = long_tone_holds.front()};
    Search search;
    search.workers = 2;
    search.vulkan_adapter_limit = 1;
    search.projection_compute = StageCompute::accelerator;
    search.long_diffuse_projection = true;
    search.long_diffuse_doppler_hz = .5f;
    search.carrier_radius_hz = .003f;
    search.spread = false;
    search.keep_detector = false;
    const auto key = datapump::Crypto::amateur();
    Receiver receiver(profile, key, search);
    std::vector<Sample> capture(count * checkpoint);
    std::mt19937 random(41911);
    std::normal_distribution<float> gaussian;
    for (auto& sample : capture) sample = {gaussian(random), gaussian(random)};
    const auto first = std::span(capture).first(checkpoint - 973);
    require(receiver.push(first).empty() && receiver.processing().gpu_assignments() == 0,
            "The long diffuse receiver counted an incomplete checkpoint");
    require(receiver.push(std::span(capture).subspan(first.size())).empty(),
            "The receiver published DATA before the full long-hold search aperture");
    const auto work = receiver.processing();
    require(work.received == capture.size() && !work.rolling_pending_samples && !work.input_gaps &&
                !work.host_projection_assignments && !work.rolling_projection_reference_batches &&
                work.gpu_assignments() > 0 && work.projection_vulkan.assignments > 0 &&
                work.projection_vulkan.units == count * LongPower::cells_per_checkpoint,
            "The receiver did not count every eligible long diffuse checkpoint as Vulkan projection");
    std::string error;
    const auto devices = matrix_vulkan_adapters(error);
    require(std::ranges::any_of(work.adapters, [&](const auto& adapter) {
        return adapter.projection.assignments && adapter.projection.units == work.projection_vulkan.units &&
            std::ranges::find(devices, adapter.uuid, &MatrixVulkanAdapter::uuid) != devices.end();
    }), "The long diffuse receiver omitted the physical adapter receipt");
    std::cout << work.projection_route << " receiver_assignments=" << work.projection_vulkan.assignments
              << " receiver_cells=" << work.projection_vulkan.units << '\n';
}
void check_mfsk_projection(unsigned index) {
    for (const unsigned bins : {256u, 512u}) {
    std::string error, device_name;
    auto device = make_projection_device(error,index);
    require(bool(device),"Cannot open MFSK projection adapter: " + error);
    datapump::modem::detail::search_fft::FloatPlan fft(bins);
    std::mt19937 random(49173);
    std::normal_distribution<float> gaussian;
    double maximum_error=0.;
    for (const auto count : {1u,37u,64u,125u,1024u,1031u}) {
        std::vector<Sample> input(count*bins);
        for (unsigned row=0; row<count; ++row)
            for (unsigned i=0; i<bins/2; ++i) {
                const float scale=row%3==0 ? 100.f : 1.f;
                input[row*bins+i]={gaussian(random)*scale,gaussian(random)*scale};
            }
        auto expected=input;
        for (unsigned row=0; row<count; ++row)
            datapump::modem::detail::search_fft::fft(std::span(expected).subspan(row*bins,bins),false,fft);
        require(device->project(input,device_name,error,bins),"MFSK device projection failed: " + error);
        float peak=1.f,error_max=0.f;
        for (std::size_t i=0; i<input.size(); ++i) {
            peak=std::max(peak,std::abs(expected[i]));
            error_max=std::max(error_max,std::abs(input[i]-expected[i]));
        }
        maximum_error=std::max(maximum_error,double(error_max/peak));
        require(error_max/peak<.00001f,"MFSK Vulkan FFT differs from native projection");
    }
    std::cout<<"MFSK FFT bins="<<bins<<" device="<<device_name<<" max_relative_error="<<maximum_error<<'\n';
    }
}

void check_mfsk_receiver_projection() {
    const auto key=datapump::Crypto::amateur();
    std::string discovery_error;
    const auto devices=matrix_vulkan_adapters(discovery_error);
    struct Case { bool hopping, helper, whistle, storm=false; unsigned mixed_looks=0; };
    constexpr Case cases[]{{false,false,false}, {false,true,false}, {true,false,false},
                           {true,true,false}, {false,false,true}, {false,false,true,true},
                           {false,false,true,false,40}, {false,false,true,false,320}};
    for (const auto [hopping,helper,whistle,storm,mixed_looks] : cases) {
        Profile p{.copies=4,.waveform=Waveform::mid_15_62,.coded_mfsk=true,.mfsk_looks=10};
        if (mixed_looks) p.mfsk_looks=mixed_looks;
        if (mixed_looks>Profile::mfsk_regular_looks) {
            p.copies=1;
            p.mfsk_page_search=true;
            p.mfsk_blind_limit=2;
        }
        if (hopping) {
            p.rf_shift_hz=14e6;
            configure_fhss(p,Fhss{.mode=FhssMode::fcc,.dwell_ms=400});
        }
        Search cpu_search{.ordinal_count=1,.quiet_slots=1,.carrier_radius_hz=0,.workers=2,
            .compute=Compute::cpu,.keep_detector=false,.spread=whistle,.spread_bins=1,.configured_start=true};
        if (whistle)
            require(LineGuard::eligible(p,cpu_search) && !cpu_search.mfsk_coherent_symbol &&
                    cpu_search.spread && cpu_search.spread_bins==1,
                    "Whistle projection must exercise guarded MFSK energy history");
        require(LongToneGuard::eligible(p,cpu_search)==bool(mixed_looks),
                "Wrong routing for guarded long MFSK projection");
        auto device_search=cpu_search;
        device_search.compute=Compute::automatic;
        device_search.projection_compute=StageCompute::accelerator;
        Receiver cpu(p,key,cpu_search), gpu(p,key,device_search);
        auto iq=modulate(p,make_schedule(p,key,0),173);
        if (helper) {
            const CarrierSettings settings{.data_watts=.002,.helper_watts=40.,.callsign="K1TEST"};
            const CarrierWaveform carrier(p,settings,0,iq.size());
            for (std::size_t i=0; i<iq.size(); ++i)iq[i]+=Sample(carrier.sample(double(i)));
        }
        const auto data_samples=iq.size();
        iq.resize(data_samples+p.word_samples(p.address_step()));
        std::mt19937 random(hopping?711u:701u);
        std::normal_distribution<float> normal;
        if (whistle) {
            // The single sweep and the crossing sweeps with crashes
            // continue through physical quiet at C/N0 of 23 dB-Hz.
            double power=0.;
            for (const auto z : std::span(iq).first(data_samples)) power+=std::norm(z);
            power/=data_samples;
            const float sigma=float(std::sqrt(.5*power*p.iq_rate_hz()*std::pow(10.,-2.3)));
            if (storm) {
                using namespace hf_trials::composite_trials;
                const auto noise=background(Scene::storm,iq.size(),p.iq_rate_hz(),p.tone_spacing_hz(),0x6ce4a1);
                double energy=0.;
                for (const auto z : std::span(noise).first(data_samples)) energy+=std::norm(z);
                const float scale=float(std::sqrt(1000.*power*data_samples/energy));
                for (std::size_t i=0;i<iq.size();++i)
                    iq[i]+=Sample{normal(random)*sigma,normal(random)*sigma}+scale*noise[i];
            } else {
                const float rms=float(std::sqrt(power));
                const SimulationInterferenceSource source(
                    mixed_looks ? SimulationInterference{InterferenceKind::mixed,30.} :
                                 SimulationInterference{InterferenceKind::whistle,10.},
                    0x7d1803,p.iq_rate_hz(),p.tone_spacing_hz());
                for (std::size_t i=0;i<iq.size();++i)
                    iq[i]+=Sample{normal(random)*sigma,normal(random)*sigma}+rms*Sample(source.sample(i));
            }
        } else {
            for (auto& z : iq)z+=Sample{normal(random)*.1f,normal(random)*.1f};
        }
        std::vector<Receipt> expected, actual;
        for (std::size_t first=0; first<iq.size(); first+=8192) {
            const auto part=std::span<const Sample>(iq).subspan(first,std::min<std::size_t>(8192,iq.size()-first));
            const auto a=cpu.push(part), b=gpu.push(part);
            expected.insert(expected.end(),a.begin(),a.end());
            actual.insert(actual.end(),b.begin(),b.end());
        }
        require(expected.size()==2&&actual.size()==expected.size(),"MFSK device receiver omitted DATA or scored quiet");
        if (whistle)
            require(expected.front().decision==Decision::data && expected.front().payload==173 &&
                    expected.back().decision==Decision::complete && expected.back().scored_through>=iq.size(),
                    "Guarded MFSK reference missed the word or closed before the end of physical quiet");
        for (std::size_t i=0; i<expected.size(); ++i)
            require(actual[i].decision==expected[i].decision && actual[i].payload==expected[i].payload &&
                    actual[i].scored_through==expected[i].scored_through &&
                    std::abs(actual[i].score-expected[i].score)<.001f,
                    "MFSK device receiver changed DATA, quiet, score or completion timing");
        const auto work=gpu.processing();
        require(work.projection_vulkan.assignments>0 && work.projection_vulkan.units==work.projection.units &&
                !work.input_gaps && work.received==iq.size() &&
                std::ranges::any_of(work.adapters,[&](const auto& adapter) {
                    const auto physical=std::ranges::find(devices,adapter.uuid,&MatrixVulkanAdapter::uuid);
                    return adapter.projection.assignments>0 && work.device_uuid==adapter.uuid &&
                        physical!=devices.end() && work.device_pci_address==physical->pci;
                }),
                "MFSK receiver did not report actual device projection assignments");
        std::cout<<"MFSK receiver hopping="<<hopping<<" helper="<<helper<<" whistle="<<whistle
                 <<" storm="<<storm<<" mixed_looks="<<mixed_looks<<" units="<<work.projection_vulkan.units
                 <<" assignments="<<work.projection_vulkan.assignments<<" device="<<work.projection_device<<'\n';
    }
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::string error;
        std::optional<unsigned> index;
        enum class Check { coherent, long_fft, long_tensor, long_diffuse, mfsk } check = Check::coherent;
        for (int i = 1; i < argc; ++i) {
            const std::string_view option(argv[i]);
            if (option == "--device-index" && !index && i + 1 < argc) {
                const std::string_view argument(argv[++i]);
                unsigned parsed_index = 0;
                const auto parsed = std::from_chars(argument.begin(), argument.end(), parsed_index);
                require(parsed.ec == std::errc{} && parsed.ptr == argument.end(), "Invalid Vulkan device index");
                index = parsed_index;
            } else if ((option == "--long-fft" || option == "--long-tensor") && check == Check::coherent) {
                check = option == "--long-fft" ? Check::long_fft : Check::long_tensor;
            } else if (option == "--mfsk" && check == Check::coherent) {
                check=Check::mfsk;
            } else if (option == "--long-diffuse" && check == Check::coherent) {
                check = Check::long_diffuse;
            } else {
                throw std::runtime_error("Usage: test_matrix_vulkan_coherent [--device-index N] "
                    "[--long-fft | --long-tensor | --long-diffuse | --mfsk]");
            }
        }
        if (!index) {
            const auto devices = matrix_vulkan_adapters(error);
            if (devices.empty()) throw std::runtime_error("No physical Matrix Vulkan adapter: " + error);
            index = devices.front().index;
        }
        if (check == Check::mfsk) {
            check_mfsk_projection(*index);
            check_mfsk_receiver_projection();
            hf_trials::center_hold_checks(true);
            return 0;
        }
        if (check == Check::long_diffuse) {
            check_long_diffuse_projection(*index);
            check_long_diffuse_receiver_projection();
            return 0;
        }
        if (check != Check::coherent) {
            check_long_projection(*index, check == Check::long_tensor);
            return 0;
        }
        const auto scorer = make_device_scorer(error, index);
        if (!scorer) throw std::runtime_error("Cannot open selected Vulkan adapter: " + error);

        check_hops(*scorer, 8, false, false);
        check_hops(*scorer, 9, false, false);
        check_hops(*scorer, 8, true, false);
        check_hops(*scorer, 9, false, true);
        check_near_flat_confirmation(*scorer);
        check_energy(*scorer);
        check_shared_rolling_energy(*scorer);
        check_cached_geometry(*scorer);
        check_banked(*scorer);
        std::cout << "Matrix hop-local and energy Vulkan parity passed on " << scorer->name() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
