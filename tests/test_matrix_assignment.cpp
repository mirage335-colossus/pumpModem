#include "matrix/assignment.hpp"
#include "matrix/carrier_correction.hpp"
#include "matrix/carrier_trajectory.hpp"
#include "matrix/coherent.hpp"
#include "matrix/energy_search.hpp"
#include "matrix/fractional.hpp"
#include "matrix/long_power.hpp"
#include "matrix/keyed_placement_tail.hpp"
#include "matrix/scoring.hpp"
#include "matrix/vulkan_placement.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {
using namespace datapump::matrix;
using namespace datapump::matrix::detail;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

void keyed_placement_tail_measures_conditional_consistency() {
    constexpr unsigned positions = 16;
    std::array<float, positions> one_supported{};
    one_supported[0] = 1.f;

    KeyedPlacementTail coherent;
    for (unsigned row = 0; row < 32; ++row)
        require(coherent.add(one_supported, 0), "Matrix tail rejected finite placement marks");
    const double coherent_evidence = coherent.negative_log_bound();
    const double exact_coherent = 32.0 * std::log(double(positions));
    require(coherent.rows() == 32 && coherent_evidence > exact_coherent - 1e-9 &&
            coherent_evidence <= exact_coherent,
            "Matrix tail did not approach the exact all-rows placement probability conservatively");

    KeyedPlacementTail sparse;
    constexpr std::array<float, positions> flat_zero{};
    for (unsigned row = 0; row < 32; ++row)
        require(sparse.add(row < 6 ? std::span<const float>(one_supported)
                                  : std::span<const float>(flat_zero), 0),
                "Matrix tail rejected finite sparse placement marks");
    const double sparse_evidence = sparse.negative_log_bound();
    require(sparse.rows() == 32 && sparse_evidence > 0.0 &&
            sparse_evidence < coherent_evidence &&
            sparse_evidence <= 6.0 * std::log(double(positions)),
            "Matrix tail gave sparse support the same evidence as a coherent word");

    // Six rare coincidences can outrank support across the whole word when
    // comparing standardized scores from different physical hypotheses.
    constexpr unsigned tones = 32;
    constexpr double narrow_mean = tones / 128.0;
    constexpr double broad_mean = tones / 4.0;
    const double sparse_z = (6 - narrow_mean) / std::sqrt(narrow_mean * (1 - 1 / 128.0));
    const double full_z = (tones - broad_mean) / std::sqrt(broad_mean * (1 - 1 / 4.0));
    std::array<float, 128> narrow{}, broad{};
    narrow[0] = 1.f;
    std::fill_n(broad.begin(), 32, 0.125f);
    KeyedPlacementTail accidental, consistent;
    for (unsigned row = 0; row < tones; ++row) {
        require(accidental.add(narrow, row < 6 ? 0 : 1) && consistent.add(broad, 0),
                "Matrix tail rejected the cross-hypothesis fixture");
    }
    require(sparse_z > full_z && accidental.negative_log_bound() < 30.0 &&
            consistent.negative_log_bound() > 30.0,
            "Matrix tail missed a placement-supported candidate behind a higher score");

    KeyedPlacementTail flat;
    constexpr std::array<float, 4> tied{3.f, 3.f, 3.f, 3.f};
    for (unsigned row = 0; row < 32; ++row)
        require(flat.add(tied, row % tied.size()), "Matrix tail rejected tied finite marks");
    require(flat.negative_log_bound() == 0.0,
            "Matrix tail assigned evidence to arbitrary flat placement rows");

    // For two rows with two positions and marks {0,1}, selecting both 1s has
    // exact null probability 1/4. The Chernoff result must not claim a smaller
    // probability than this exhaustive count permits.
    constexpr std::array<float, 2> binary{1.f, 0.f};
    KeyedPlacementTail enumerated;
    require(enumerated.add(binary, 0) && enumerated.add(binary, 0),
            "Matrix tail rejected the exact-count fixture");
    require(enumerated.negative_log_bound() > std::log(4.0) - 1e-9 &&
            enumerated.negative_log_bound() <= std::log(4.0),
            "Matrix tail contradicted the exactly enumerated placement probability");

    constexpr std::array<float, 2> invalid{-1.f, 1.f};
    KeyedPlacementTail rejected;
    require(!rejected.add(invalid, 1) && rejected.negative_log_bound() == 0.0,
            "Matrix tail used invalid detector evidence");
}

template <class Value>
bool same_bits(const Value& left, const Value& right) {
    return std::memcmp(&left, &right, sizeof(Value)) == 0;
}

void rolling_carrier_maxima_match_complete_position_scan() {
    constexpr auto mask = projection_bins - 1;
    constexpr std::array profiles{
        Profile{},
        Profile{.position_pool = PositionPool::hf_guarded_128},
        Profile{.position_pool = PositionPool::hf_full_rolling, .waveform = Waveform::mid_15},
        Profile{.position_pool = PositionPool::hf_full_rolling, .waveform = Waveform::mid_15_31},
        Profile{.position_pool = PositionPool::hf_full_rolling, .waveform = Waveform::mid_15_62},
        Profile{.position_pool = PositionPool::hf_full_rolling, .waveform = Waveform::wide_125},
        Profile{.position_pool = PositionPool::hf_wide_offset, .waveform = Waveform::wide_125}
    };
    std::array<float, projection_bins> power, actual;
    std::mt19937 random(91372);
    for (auto& value : power) value = float(int(random() % 16385) - 8192) / 4096.f;
    power[0] = -0.f;
    power.back() = 8.f;
    for (const auto& profile : profiles) {
        for (const int shift : {-511, -1, 0, 1, 511}) {
            const auto first = unsigned(2 * (first_bin + int(profile.position_begin())) + shift) & mask;
            for (const unsigned width : {1u, 17u, 65u, 129u, 512u, projection_bins}) {
                const auto maxima = std::span(actual).first(width);
                require(rolling_carrier_pool_maxima(power, profile, first, maxima),
                        "Matrix rejected finite rolling carrier powers");
                for (unsigned j = 0; j < width; ++j) {
                    float reference = 0.f;
                    for (std::size_t position = 0; position < profile.position_count(); ++position)
                        reference = std::max(reference,
                            power[(first + j + position * 2 * profile.position_stride()) & mask]);
                    require(same_bits(reference, maxima[j]), "Matrix changed a rolling carrier upper bound");
                }
            }
        }
    }
    for (const auto bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        power.back() = bad;
        require(!rolling_carrier_pool_maxima(power, profiles.back(), 2, std::span(actual).first(1)),
                "Matrix accepted nonfinite powers outside the requested carrier range");
    }
    power.fill(-0.f);
    require(rolling_carrier_pool_maxima(power, profiles.front(), mask, actual) &&
            std::ranges::all_of(actual, [](float value) { return same_bits(value, 0.f); }),
            "Matrix changed the positive-zero floor of the rolling carrier bound");
}

void grouped_carrier_corrections_match_scalar_power() {
    constexpr Profile profile{.copies = 1, .cells_per_tone = 12800,
        .position_pool = PositionPool::hf_wide_offset, .waveform = Waveform::mid_15_31, .wide_if_capture = true};
    constexpr unsigned sections = 5;
    constexpr auto rows = profile.tone_count() * sections;
    constexpr auto row_stride = profile.tone_count() * projection_bins;
    constexpr int first_tone = 2 * (first_bin + int(profile.position_begin()));
    constexpr unsigned mask = projection_bins - 1;
    std::array<CarrierTrajectoryPath, carrier_correction_group + 3> paths;
    for (unsigned i = 0; i < paths.size(); ++i) {
        auto& path = paths[i];
        // Start near the end of the circular row to exercise wrapping in
        // both output bands and rotated input sections. One band is full.
        path.first_shift = -first_tone - 7 + int(i);
        path.last_shift = path.first_shift + int(i == 4 ? projection_bins - 1 : 23 + i);
        for (std::size_t row = 0; row < rows; ++row)
            path.offsets.push_back(int((11 * i + 37 * row) % projection_bins) - 511);
    }
    std::mt19937 random(318762);
    std::vector<float> physical(rows * projection_bins), adaptive(physical.size());
    for (auto* plane : {&physical, &adaptive})
        for (auto& value : *plane) value = float(int(random() % 10000) - 3000) / 4379.f;
    std::vector<float> energy(paths.size() * row_stride), spread(energy.size());
    const auto tail = std::span(paths).subspan(carrier_correction_group);
    constexpr float cap = 8.f;
    correct_adaptive_carrier_group(profile, sections,
        std::span<const CarrierTrajectoryPath, carrier_correction_group>(paths.begin(), carrier_correction_group),
        physical, adaptive, std::span(energy).first(carrier_correction_group * row_stride),
        std::span(spread).first(carrier_correction_group * row_stride), cap);
    correct_adaptive_carrier_group(profile, sections, std::span<const CarrierTrajectoryPath>(tail),
        physical, adaptive, std::span(energy).last(tail.size() * row_stride),
        std::span(spread).last(tail.size() * row_stride), cap);

    for (unsigned i = 0; i < paths.size(); ++i) {
        const auto& path = paths[i];
        const auto begin = unsigned(first_tone + path.first_shift) & mask;
        const auto width = 2 * (profile.position_extent() - 1) + path.last_shift - path.first_shift + 1;
        for (unsigned tone = 0; tone < profile.tone_count(); ++tone) {
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                std::array expected{1.f, 1.f};
                if (((bin - begin) & mask) < width) {
                    for (unsigned section = 0; section < sections; ++section) {
                        const auto row = tone * sections + section;
                        const auto offset = row * projection_bins + ((bin + unsigned(path.offsets[row])) & mask);
                        expected[0] += physical[offset];
                        expected[1] += adaptive[offset];
                    }
                    for (auto& value : expected) value = std::clamp(value, 0.f, cap);
                }
                const auto offset = i * row_stride + tone * projection_bins + bin;
                require(same_bits(energy[offset], expected[0]) && same_bits(spread[offset], expected[1]),
                        "Matrix grouped carrier correction changed the bit pattern of a scalar power");
            }
        }
    }

    Search search;
    search.wide_offset_section_bins.resize(rows, 1);
    search.carrier_radius_hz = 3000.f;
    search.long_carrier_wander_hz = 3000.f;
    const WorkspaceUse use{.workers = 3, .scoring_adapters = 1};
    const WorkspaceCarrier carrier{3 * carrier_correction_group, 5400, rows};
    const WorkspaceCarrier small_bank{paths.size(), 5400, rows};
    const auto grouped = estimate_workspace_bytes(profile, search, use, carrier);
    const auto small = estimate_workspace_bytes(profile, search, use, small_bank);
    search.compute = Compute::gpu;
    const auto ungrouped = estimate_workspace_bytes(profile, search, use, carrier);
    require(grouped == ungrouped + use.workers * 2 * carrier_correction_group * row_stride * sizeof(float) &&
            small == estimate_workspace_bytes(profile, search, use, small_bank),
            "Matrix workspace did not charge the full peak of grouped carrier scratch");
    search.compute = Compute::automatic;
    require(fit_workspace_bytes(profile, search, use, grouped, carrier) == grouped &&
            search.grouped_carrier_corrections,
            "Matrix disabled grouped carrier correction within its workspace allowance");
    require(fit_workspace_bytes(profile, search, use, ungrouped, carrier) == ungrouped &&
            !search.grouped_carrier_corrections &&
            !group_carrier_corrections(profile, search, carrier.paths, carrier.rows),
            "Matrix did not retain the scalar carrier route at its previous workspace limit");
    search.grouped_carrier_corrections = true;
    const auto required = fit_workspace_bytes(profile, search, use, ungrouped - 1, carrier);
    require(required > ungrouped - 1 && !search.grouped_carrier_corrections,
            "Matrix carrier fallback admitted a case below the scalar workspace requirement");
}

void rolling_power_checkpoints_match_across_batches() {
    constexpr auto checkpoint = LongPower::checkpoint_samples;
    constexpr auto sample_count = 2 * LongPower::maximum_batch_samples + 271;
    constexpr std::uint64_t origin = 37;
    std::vector<Sample> samples(sample_count);
    std::mt19937 random(47117);
    std::normal_distribution<float> noise;
    for (auto& sample : samples) sample = {noise(random), noise(random)};

    LongPower serial(sample_count), parallel(sample_count);
    serial.reset(origin);
    parallel.reset(origin);
    EnergySearch one_worker(Compute::cpu, 1), four_workers(Compute::cpu, 4);
    std::size_t serial_cells = 0;
    auto input = std::span<const Sample>(samples);
    while (!input.empty()) {
        const auto part = input.first(std::min<std::size_t>(2491, input.size()));
        serial_cells += serial.push(part, one_worker);
        input = input.subspan(part.size());
    }
    // Start with a partial cell and a partial checkpoint. Subsequent full
    // checkpoints are ready together, with another partial cell at the end.
    constexpr auto first = 2 * cell_samples + 73;
    auto parallel_cells = parallel.push(std::span(samples).first(first), four_workers);
    parallel_cells += parallel.push(std::span(samples).subspan(first), four_workers);
    require(serial_cells == parallel_cells && serial_cells == sample_count / cell_samples,
            "Matrix parallel rolling projection changed the complete cell count");
    std::array<float, projection_bins> expected, actual;
    constexpr auto checkpoints = sample_count / checkpoint;
    for (unsigned i = 0; i < checkpoints; ++i) {
        const auto sample = origin + i * checkpoint;
        for (const auto length : {1u, unsigned(checkpoints - i)}) {
            serial.row(sample, length * LongPower::cells_per_checkpoint, expected);
            parallel.row(sample, length * LongPower::cells_per_checkpoint, actual);
            require(same_bits(expected, actual), "Matrix parallel rolling projection changed checkpoint power");
        }
    }
}

void rolling_history_uses_the_supplied_workspace() {
    constexpr auto history_samples = 3 * LongPower::checkpoint_samples;
    constexpr auto bytes = 4 * projection_bins * sizeof(std::uint32_t);
    bool refused = false;
    try {
        LongPower history(history_samples, false, 1, std::nullopt, false, bytes - 1);
    } catch (const std::exception& error) {
        refused = std::string_view(error.what()).find("DSP workspace") != std::string_view::npos;
    }
    require(refused, "Matrix rolling history ignored its workspace by one byte");
    LongPower history(history_samples, false, 1, std::nullopt, false, bytes);
    require(history.buffered_samples() == 0, "Matrix workspace admission changed initial rolling state");
}

void gpu_rolling_projection_assembles_fragmented_checkpoints() {
    constexpr std::size_t checkpoint = LongPower::checkpoint_samples;
    constexpr auto cells = LongPower::cells_per_checkpoint;
    constexpr std::uint64_t origin = 37;
    std::vector<Sample> samples(3 * checkpoint + checkpoint / 2);
    std::mt19937 random(87901);
    std::normal_distribution<float> noise;
    for (auto& sample : samples) sample = {noise(random), noise(random)};

    LongPower host(samples.size()), gpu(samples.size(), true);
    host.reset(origin);
    gpu.reset(origin);
    EnergySearch workers(Compute::cpu, 1);
    host.push(samples, workers);

    auto source = std::span<const Sample>(samples);
    std::size_t submitted = 0;
    bool declined_batch = false;
    const LongPower::BatchProjector project = [&](std::span<const Sample> input,
                                                 std::span<std::uint32_t> increments) {
        const auto count = input.size() / checkpoint;
        require(count && input.size() % checkpoint == 0 && increments.size() == count * projection_bins,
                "Matrix GPU rolling projection received an incomplete checkpoint");
        require(input.size() <= source.size() - submitted &&
                    std::ranges::equal(input, source.subspan(submitted, input.size())),
                "Matrix GPU rolling projection changed the order of fragmented IQ");
        constexpr auto guarded_sample = 2 * checkpoint;
        const bool use_reference = !declined_batch && submitted <= guarded_sample &&
            submitted + input.size() > guarded_sample;
        submitted += input.size();
        if (use_reference) {
            declined_batch = true;
            std::ranges::fill(increments, 0xfeedfaceu);
            return false;
        }
        for (std::size_t i = 0; i < count; ++i) {
            host.reference_checkpoint(input.subspan(i * checkpoint).first<checkpoint>(),
                                      increments.subspan(i * projection_bins).first<projection_bins>(), {});
        }
        return true;
    };

    std::array<float, projection_bins> expected, actual;
    const auto require_pending_invisible = [&](std::uint64_t next_checkpoint) {
        try {
            gpu.row(next_checkpoint, cells, actual);
        } catch (const std::out_of_range&) {
            return;
        }
        require(false, "Matrix GPU rolling projection published a pending checkpoint");
    };
    std::size_t consumed = 0;
    const std::array<std::size_t, 6> fragments{1, checkpoint / 2, checkpoint / 2 - 2,
                                               checkpoint + 1, checkpoint + 37, checkpoint / 2 - 37};
    for (const auto fragment : fragments) {
        const auto completed_before = consumed / checkpoint;
        const auto projected = gpu.push(source.subspan(consumed, fragment), workers, {}, project);
        consumed += fragment;
        const auto completed = consumed / checkpoint;
        require(projected == (completed - completed_before) * cells && submitted == completed * checkpoint &&
                    gpu.buffered_samples() == consumed % checkpoint,
                "Matrix GPU rolling projection did not submit each completed checkpoint immediately");
        require_pending_invisible(origin + submitted);
    }
    require(consumed == source.size() && declined_batch,
            "Matrix GPU rolling fixture omitted its final tail or CPU fallback");
    for (unsigned i = 0; i < 3; ++i) {
        const auto first = origin + i * checkpoint;
        const auto length = (3 - i) * cells;
        host.row(first, length, expected);
        gpu.row(first, length, actual);
        require(same_bits(expected, actual),
                "Matrix rolling checkpoint differs from CPU power after fragmented GPU or fallback processing");
    }

    const auto new_origin = origin + consumed + 73;
    host.reset(new_origin);
    gpu.reset(new_origin);
    source = std::span<const Sample>(samples).subspan(checkpoint, checkpoint);
    submitted = 0;
    require(gpu.buffered_samples() == 0 && gpu.push(source.first(checkpoint - 1), workers, {}, project) == 0 &&
                submitted == 0,
            "Matrix GPU rolling projection reused pending IQ after a gap");
    require_pending_invisible(new_origin);
    require(gpu.push(source.last(1), workers, {}, project) == cells && gpu.buffered_samples() == 0,
            "Matrix GPU rolling projection did not complete the first new checkpoint after a gap");
    host.push(source, workers);
    host.row(new_origin, cells, expected);
    gpu.row(new_origin, cells, actual);
    require(same_bits(expected, actual), "Matrix GPU rolling projection mixed samples across a gap");
}

// Complex rows with ordinary noise, strong bins beyond the radial clip and
// exact zeros, so every branch of the clip gain appears at keyed positions.
std::vector<Sample> noisy_rows(std::size_t rows, std::mt19937_64& random) {
    std::normal_distribution<float> noise(0.f, 1.f);
    std::uniform_int_distribution<unsigned> kind(0, 15);
    std::vector<Sample> spectra(rows * projection_bins);
    for (auto& value : spectra) {
        const auto drawn = kind(random);
        const float scale = drawn == 0 ? 40.f : drawn == 1 ? 0.f : drawn == 2 ? 2.f : .7f;
        value = {noise(random) * scale, noise(random) * scale};
    }
    return spectra;
}

std::vector<Tone> keyed_tones(std::size_t count, std::mt19937_64& random) {
    std::uniform_int_distribution<unsigned> position(0, grid_positions - 1), quarter(0, 3);
    std::vector<Tone> tones(count);
    for (auto& tone : tones) {
        for (auto& value : tone.position) value = static_cast<std::uint16_t>(position(random));
        tone.phase_quarters = static_cast<std::uint8_t>(quarter(random));
    }
    // Reach both ends of the grid on every word of one tone.
    std::ranges::fill(tones.front().position, std::uint16_t(0));
    std::ranges::fill(tones.back().position, std::uint16_t(grid_positions - 1));
    return tones;
}

void coherent_shift_runs_match_host_scores() {
    std::mt19937_64 random(0x4d6174726978ull);
    unsigned compared = 0;
    const auto compare = [&](std::span<const Sample> spectra, const ClippedRows& clipped,
            const Hypothesis& first, std::span<const Tone> tones, std::size_t length,
            unsigned cells, unsigned hop, float norm) {
        std::vector<CoherentMaximum> batched(length);
        require(score_coherent_shifts(clipped, first, tones, cells * cell_samples, hop, norm, batched),
                "Matrix shift-batched coherent scoring declined a supported run");
        for (std::size_t lane = 0; lane < length; ++lane) {
            auto hypothesis = first;
            hypothesis.shift += int(lane);
            const auto host = score_coherent(spectra, hypothesis, tones,
                cells * cell_samples, {0, 0, hop}, {}, {}, nullptr, norm);
            require(same_bits(host.score, batched[lane].score) &&
                    host.word == batched[lane].word && host.window == batched[lane].window &&
                    same_bits(host.matrix_support_upper, batched[lane].matrix_support_upper) &&
                    host.matrix_scored == batched[lane].matrix_scored,
                    "Matrix shift-batched coherent score differs from the host score");
            ++compared;
        }
    };
    for (const unsigned count : {2u, 3u, 5u, 8u, 17u, 32u, 61u}) {
        for (const unsigned stride : {1u, 3u}) {
            const std::uint32_t first_row = 2;
            const auto rows = first_row + (count - 1) * stride + 1;
            const auto spectra = noisy_rows(rows, random);
            std::vector<float> real(spectra.size()), imag(spectra.size());
            for (std::size_t row = 0; row < rows; ++row)
                clip_coherent_row(std::span(spectra).subspan(row * projection_bins, projection_bins),
                                  real.data() + row * projection_bins, imag.data() + row * projection_bins);
            const auto tones = keyed_tones(count, random);
            // Shift windows inside the search, around both wrap points of the
            // rotated rows, and at the ends of the admitted shift range.
            for (const int first_shift : {-31, -2, 0, 150, 331, 345, -512, 481, 500}) {
                for (const std::size_t length : {std::size_t(3), std::size_t(8), std::size_t(13), std::size_t(32)}) {
                    for (const unsigned cells : {1u, 2u, 3u}) {
                        for (const unsigned hop : {0u, 2u}) {
                            for (const float norm : {0.f, .24f}) {
                                const Hypothesis first{first_row, 0, first_shift, stride};
                                compare(spectra, {real, imag}, first, tones, length, cells, hop, norm);
                            }
                        }
                    }
                }
            }
        }
    }
    // Long schedules with a complete tree, a one-tone shortfall, and a suffix
    // that combines several unequal left children before its final rung.
    for (const unsigned count : {1057u, 2047u, 2048u}) {
        const auto spectra = noisy_rows(count, random);
        std::vector<float> real(spectra.size()), imag(spectra.size());
        for (std::size_t row = 0; row < count; ++row)
            clip_coherent_row(std::span(spectra).subspan(row * projection_bins, projection_bins),
                              real.data() + row * projection_bins, imag.data() + row * projection_bins);
        compare(spectra, {real, imag}, {0, 0, -13, 1}, keyed_tones(count, random), 21, 1, 0, .24f);
    }
    require(compared > 10000, "Matrix coherent exactness comparison covered too few hypotheses");

    // Outside the route: too few lanes, too many, or an unsupported hop.
    const auto spectra = noisy_rows(4, random);
    std::vector<float> real(spectra.size()), imag(spectra.size());
    const auto tones = keyed_tones(4, random);
    std::vector<CoherentMaximum> output(coherent_shift_limit + 1);
    const Hypothesis first{0, 0, 0, 1};
    require(!score_coherent_shifts({real, imag}, first, tones, cell_samples, 0, 0, std::span(output).first(2)) &&
            !score_coherent_shifts({real, imag}, first, tones, cell_samples, 0, 0, output) &&
            !score_coherent_shifts({real, imag}, first, tones, cell_samples, 4, 0, std::span(output).first(8)),
            "Matrix shift-batched coherent scoring accepted a run outside its route");
}

void energy_shift_runs_match_host_scores() {
    std::mt19937_64 random(0x456e65726779ull);
    std::uniform_real_distribution<float> power(0.f, 8.f);
    std::uniform_int_distribution<std::uint32_t> position(0, grid_positions - 1);
    unsigned compared = 0;
    for (const unsigned count : {1u, 2u, 7u, 32u, 64u}) {
        for (const unsigned stride : {1u, 4u}) {
            const unsigned addresses = 3;
            const std::uint32_t starts = 3;
            const auto rows = starts + (count - 1) * stride;
            std::vector<float> energy(std::size_t(rows) * projection_bins);
            for (auto& value : energy) value = power(random);
            std::vector<std::uint32_t> maps(std::size_t(addresses) * count * words);
            for (auto& value : maps) value = position(random);
            std::fill_n(maps.begin(), words, 0u);
            std::fill_n(maps.end() - words, words, grid_positions - 1);
            for (const int radius : {1, 5, 15, 16, 40}) {
                for (const int centre : {0, -200, 330, 340, -490, 480}) {
                    std::vector<Hypothesis> hypotheses;
                    for (std::uint32_t start = 0; start < starts; ++start)
                        for (unsigned address = 0; address < addresses; ++address)
                            for (int shift = centre - radius; shift <= centre + radius; ++shift)
                                if (std::abs(shift) <= int(projection_bins / 2))
                                    hypotheses.push_back({start, address * count, shift, stride});
                    const ScoreBatch batch{energy, maps, hypotheses, count, {}, {}};
                    const auto runs = shift_runs(hypotheses);
                    std::vector<Maximum> batched(hypotheses.size());
                    std::size_t covered = 0;
                    for (const auto run : runs) {
                        require(run.first == covered && run.count >= 1 && run.count <= 32,
                                "Matrix shift runs do not partition their hypotheses in order");
                        covered += run.count;
                        score_cpu_shifts(batch, std::span(hypotheses).subspan(run.first, run.count),
                                         std::span(batched).subspan(run.first, run.count));
                    }
                    require(covered == hypotheses.size(), "Matrix shift runs omitted a hypothesis");
                    for (std::size_t index = 0; index < hypotheses.size(); ++index) {
                        const auto host = score_cpu(batch, hypotheses[index]);
                        require(same_bits(host.score, batched[index].score) && host.word == batched[index].word &&
                                same_bits(host.mean, batched[index].mean) &&
                                same_bits(host.deviation, batched[index].deviation),
                                "Matrix shift-batched energy score differs from the host score");
                        ++compared;
                    }
                }
            }
        }
    }
    require(compared > 10000, "Matrix energy exactness comparison covered too few hypotheses");

    // A run broken by a different start, address, stride or shift step is
    // scored hypothesis by hypothesis with the same results.
    std::vector<float> energy(4 * projection_bins);
    for (auto& value : energy) value = power(random);
    std::vector<std::uint32_t> maps(2 * 2 * words);
    for (auto& value : maps) value = position(random);
    const std::vector<Hypothesis> mixed{{0, 0, -1, 1}, {0, 0, 0, 1}, {0, 0, 2, 1}, {1, 0, 3, 1},
                                        {1, 2, 4, 1}, {1, 2, 5, 2}, {1, 2, 6, 2}, {1, 2, 7, 2}};
    const ScoreBatch batch{energy, maps, mixed, 2, {}, {}};
    const auto runs = shift_runs(mixed);
    require(runs.size() == 5 && runs[0].count == 2 && runs[4].count == 3,
            "Matrix shift runs joined hypotheses that do not share their rows and maps");
    std::vector<Maximum> whole(mixed.size());
    score_cpu_shifts(batch, mixed, whole);
    for (std::size_t index = 0; index < mixed.size(); ++index)
        require(same_bits(score_cpu(batch, mixed[index]), whole[index]),
                "Matrix energy scoring of a broken run differs from the host score");
}

void shared_rolling_band_matches_shifted_rows() {
    constexpr unsigned tones = 8, paths = 2;
    std::vector<float> shared(tones * projection_bins);
    std::vector<float> dense(paths * shared.size());
    std::vector<std::uint32_t> offsets(paths * tones);
    std::vector<std::uint32_t> maps(tones * words);
    std::mt19937 random(0x4d415458u);
    for (auto& value : shared) value = float(random() % 512) / 64.f;
    for (auto& value : maps) value = std::uint32_t(random() % grid_positions);
    for (unsigned path = 0; path < paths; ++path) {
        for (unsigned tone = 0; tone < tones; ++tone) {
            constexpr std::array<int, tones> steps{0, 1, -1, 11, -12, 511, -512, 378};
            const int signed_shift = steps[tone] + 331 * int(path);
            offsets[path * tones + tone] = unsigned(signed_shift) & (projection_bins - 1);
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                const auto shifted = (bin + unsigned(signed_shift)) & (projection_bins - 1);
                dense[(path * tones + tone) * projection_bins + bin] = shared[tone * projection_bins + shifted];
            }
        }
    }
    std::vector<Hypothesis> shifted, ordinary;
    for (unsigned path = 0; path < paths; ++path) {
        const auto first = -512 + 9 * int(path);
        for (int bin = first; bin < first + 9; ++bin) {
            shifted.push_back({0, 0, bin, 1, path * tones});
            ordinary.push_back({path * tones, 0, bin, 1});
        }
    }
    const ScoreBatch compact{shared, maps, shifted, tones, {}, {}, offsets};
    const ScoreBatch reference{dense, maps, ordinary, tones};
    const auto runs = shift_runs(shifted);
    require(runs.size() == paths, "Matrix combined shift runs from different rolling trajectories");
    std::vector<Maximum> results(shifted.size());
    for (const auto run : runs)
        score_cpu_shifts(compact, std::span(shifted).subspan(run.first, run.count),
                         std::span(results).subspan(run.first, run.count));
    for (std::size_t i = 0; i < results.size(); ++i) {
        const auto expected = score_cpu(reference, ordinary[i]);
        require(same_bits(expected, score_cpu(compact, shifted[i])) && same_bits(expected, results[i]),
                "Matrix shared rolling rows changed the exact trajectory score");
    }
}

void clock_aperture_matches_scalar_interpolation() {
    std::mt19937_64 random(0x4d6174726978436cull);
    const auto source = noisy_rows(2, random);
    std::array<Sample, cell_samples> samples;
    std::array<std::complex<double>, cell_samples> precise;
    constexpr std::uint64_t origin = 17;
    for (const auto ppm : {0., -100., 100., -350., 350., -900., 900.}) {
        const double scale = 1. / (1. + ppm * 1.e-6);
        for (const std::size_t offset : {0u, 23u, 511u, 1908u}) {
            sample_bandlimited_clock(source, origin, offset, scale, std::span(samples));
            sample_bandlimited_clock(source, origin, offset, scale, std::span(precise));
            for (std::size_t i = 0; i < samples.size(); ++i) {
                const auto expected = sample_bandlimited(source, origin + (offset + i) * scale);
                require(same_bits(precise[i], expected) && same_bits(samples[i], Sample(expected)),
                        "Matrix clock-aperture batch differs from scalar interpolation");
            }
        }
    }
}


// One job whose units take fixed time on a host lane, with a stand-in device
// that takes fixed time for each dispatch tile and unit. Both sleep, so other
// load on the machine delays them alike.
struct Bench {
    explicit Bench(std::uint32_t units, assignment::Kind kind = assignment::Kind::energy)
        : scored(units), kind(kind) {}

    assignment::Job job() {
        assignment::Job job;
        job.kind = kind;
        job.units = std::uint32_t(scored.size());
        job.host = host;
        job.devices = devices;
        job.score = [this](std::uint32_t unit) {
            stop_once();
            if (stop_pending.exchange(false)) quota_stop_now();
            quota_wait();
            // A device that shares the host's power or memory slows its lanes.
            const int running = ++host_active + device_active.load();
            // Lanes beyond a quota spend it, and a spent quota stops them all.
            // The lane that spends it stops with its unit in hand, so the
            // stop falls inside the round that the count moves in.
            if (quota_lanes && host_active.load() > quota_lanes && ++overrun % quota_burst == 0) {
                quota_stop_now();
                quota_wait();
            }
            std::this_thread::sleep_for((device_active.load() ? host_unit * interference : host_unit) * crowding(running));
            --host_active;
            scored[unit].fetch_add(1);
            by_host.fetch_add(1);
        };
        job.session = [this](unsigned device, const assignment::Claim& claim, std::string& error) {
            ++sessions;
            // The host part of a range overlaps the device's run of the next
            // one, so a range is finished one claim later. A session that
            // fails leaves that range unfinished.
            assignment::Units landing{};
            const auto land = [&] {
                for (auto unit = landing.first; unit < landing.first + landing.count; ++unit) scored[unit].fetch_add(1);
                by_device[device].fetch_add(landing.count);
                landing = {};
            };
            for (std::uint32_t tile = 0;; ++tile) {
                const auto taken = claim(capacity);
                if (!taken.count) {
                    // Nothing overlaps the host's part of the last range.
                    if (device_finish.count()) std::this_thread::sleep_for(device_finish * landing.count);
                    land();
                    return true;
                }
                largest_tile = std::max(largest_tile, taken.count);
                if (fail_device == int(device) && tile == fail_tile) {
                    error = "stand-in device failure";
                    return false;
                }
                stop_once();
                quota_wait();
                const int running = ++device_active + host_active.load();
                // A session's uploads fall inside its first tile.
                if (!tile && device_session.count()) std::this_thread::sleep_for(device_session);
                const int slow = stall_every && ++tiles_run % stall_every == 0 ? stall : 1;
                if (throttles && ((slow > 1 && count_stalls) || throttle_always)) ++*throttles;
                // The lane finishes the range before while the device runs this one.
                std::this_thread::sleep_for(std::max<std::chrono::microseconds>(
                    (device_tile + device_unit * taken.count) * crowding(running) * slow,
                    device_finish * landing.count));
                --device_active;
                land();
                landing = taken;
            }
        };
        if (audited) {
            job.audit_slots = 8;
            job.reference = [this](std::uint32_t, std::uint32_t) { ++references; };
            job.agrees = [this](std::uint32_t, std::uint32_t) { return agree; };
        }
        return job;
    }
    void clear() {
        for (auto& count : scored) count = 0;
        for (auto& count : by_device) count = 0;
        by_host = 0;
        sessions = 0;
        largest_tile = 0;
    }
    bool each_once() const {
        return std::ranges::all_of(scored, [](const auto& count) { return count.load() == 1; });
    }
    std::uint32_t device_units() const { return by_device[0] + by_device[1]; }

    std::vector<std::atomic<std::uint32_t>> scored;
    assignment::Kind kind;
    std::array<std::atomic<std::uint32_t>, 2> by_device{};
    std::atomic<std::uint32_t> by_host{0}, sessions{0}, references{0};
    std::atomic<int> device_active{0}, host_active{0};
    int interference = 1;
    // Processors the lanes share. More running lanes than this slow each
    // other in proportion, the coordinating lane included. Zero is no limit.
    int cores = 0;
    int crowding(int running) const { return cores && running > cores ? (running + cores - 1) / cores : 1; }
    std::uint32_t largest_tile = 0;
    // A pause of the whole host stops each lane once, whatever it was
    // doing. Each paused round has its own positive number; zero is none.
    std::atomic<int> pause_round{0};
    std::chrono::milliseconds pause{120};
    void stop_once() const {
        static thread_local int stopped_in = 0;
        const int round = pause_round.load();
        if (!round || stopped_in == round) return;
        stopped_in = round;
        std::this_thread::sleep_for(pause);
    }
    // A processor time quota. Each host unit begun while more than
    // quota_lanes host lanes score counts against it, and every quota_burst
    // such units stop the host for quota_stop: a lane that begins a unit or
    // a tile before the stop ends waits for its end. Zero is no quota.
    int quota_lanes = 0;
    std::uint32_t quota_burst = 300;
    std::chrono::milliseconds quota_stop{30};
    std::atomic<std::uint32_t> overrun{0};
    std::atomic<int> quota_stops{0};
    std::atomic<std::chrono::steady_clock::rep> stopped_until{0};
    // Set to stop the host at the next unit a host lane begins.
    std::atomic<bool> stop_pending{false};
    void quota_stop_now() {
        stopped_until = (std::chrono::steady_clock::now() + quota_stop).time_since_epoch().count();
        ++quota_stops;
        if (throttles) ++*throttles;
    }
    void quota_wait() const {
        const std::chrono::steady_clock::time_point until{std::chrono::steady_clock::duration(stopped_until.load())};
        if (std::chrono::steady_clock::now() < until) std::this_thread::sleep_until(until);
    }
    // Every stall_every-th tile takes stall times as long. Zero never stalls.
    std::uint32_t stall_every = 0;
    int stall = 4;
    // Counts a stalled tile, or every tile, as a stop for a spent quota.
    std::atomic<std::uint64_t>* throttles = nullptr;
    bool throttle_always = false, count_stalls = true;
    std::atomic<std::uint32_t> tiles_run{0};
    std::chrono::microseconds host_unit{200}, device_unit{10}, device_tile{300}, device_session{0};
    // Host time per unit that the coordinating lane spends on a range after
    // the device returned it.
    std::chrono::microseconds device_finish{0};
    std::uint32_t capacity = 64, devices = 1, fail_tile = 0;
    int fail_device = -1;
    bool host = true, audited = false, agree = true;
};

assignment::Report run(assignment::Ledger& ledger, assignment::Knowledge& knowledge,
                       std::span<const assignment::Job> jobs, unsigned lanes, unsigned devices,
                       const std::function<void(assignment::Round&)>& prepare = {},
                       const std::function<double(const assignment::Report&)>& finalize = {}) {
    assignment::Round round(ledger, knowledge, jobs, lanes, devices, {});
    if (prepare) prepare(round);
    {
        std::vector<std::jthread> helpers;
        for (unsigned lane = 1; lane < round.lanes(); ++lane) helpers.emplace_back([&round, lane] { round.lane(lane); });
        round.lane(0);
    }
    return round.finish(finalize);
}

void assignment_claims_and_costs() {
    using namespace assignment;
    // Both ends of a queue hand out every unit exactly once.
    Queue queue;
    queue.reset(20000);
    std::vector<std::atomic<std::uint32_t>> taken(20000);
    {
        std::vector<std::jthread> workers;
        for (unsigned worker = 0; worker < 6; ++worker)
            workers.emplace_back([&, worker] {
                for (;;) {
                    const auto units = worker % 2 ? queue.take_back(1 + worker) : queue.take_front(7 * (worker + 1));
                    if (!units.count) return;
                    for (auto unit = units.first; unit < units.first + units.count; ++unit) taken[unit].fetch_add(1);
                }
            });
    }
    require(queue.remaining() == 0 && std::ranges::all_of(taken, [](const auto& count) { return count.load() == 1; }),
            "Matrix assignment queue lost or repeated a unit");

    // Tiles of differing size separate the fixed and per-unit cost.
    WorkCost cost;
    for (const double units : {8., 64., 16., 128., 32., 96.}) cost.observe(units, .002 + 25e-6 * units);
    require(std::abs(cost.fixed() - .002) < 1e-6 && std::abs(cost.unit() - 25e-6) < 1e-8,
            "Matrix assignment cost fit lost its fixed or unit cost");
    WorkCost equal;
    for (int i = 0; i < 5; ++i) equal.observe(64., .0036);
    require(equal.fixed() == 0. && std::abs(equal.seconds(64.) - .0036) < 1e-9,
            "Matrix assignment cost fit of equal tiles does not reproduce them");
    // A record of small tiles of one size is not resolved: its ratio charges
    // the dispatch to every unit of a larger tile. One tile four times as
    // large resolves it. Equal tiles of the size a device is really given
    // decide for that size.
    DeviceCost small;
    for (int i = 0; i < 9; ++i) small.tile.observe(4., 670e-6);
    require(small.unresolved() && small.separating_units() == 16. && small.tile.unit() > 150e-6,
            "Matrix assignment took a record of one small tile size as resolved");
    small.tile.observe(small.separating_units(), 670e-6 + 12. * 11e-6);
    require(!small.unresolved() && small.tile.unit() < 20e-6 && small.tile.fixed() > 500e-6,
            "Matrix assignment did not resolve a record of small tiles with one larger tile");
    DeviceCost nearly;
    for (int i = 0; i < 9; ++i) nearly.tile.observe(12. + (i & 1), 700e-6);
    require(nearly.unresolved() && nearly.separating_units() >= 48.,
            "Matrix assignment took small tiles of nearly one size as resolved");
    DeviceCost whole;
    for (int i = 0; i < 9; ++i) whole.tile.observe(195., .0025);
    require(!whole.unresolved() && !DeviceCost{}.unresolved(),
            "Matrix assignment measures a device again for equal tiles of its whole share");
    // Small tiles of one size after a resolved record keep the dispatch cost
    // that it found. Their ratio alone would charge it to their units again.
    for (int i = 0; i < 60; ++i) small.tile.observe(4., 670e-6);
    require(!small.unresolved() && small.tile.unit() < 20e-6 && small.tile.fixed() > 500e-6 &&
            std::abs(small.tile.seconds(4.) - 670e-6) < 5e-6,
            "Matrix assignment forgot a dispatch cost when its tiles became one size");
    for (int i = 0; i < 60; ++i) small.tile.observe(4., 400e-6);
    require(small.tile.fixed() <= 400e-6 && small.tile.unit() > 0. && std::abs(small.tile.seconds(4.) - 400e-6) < 5e-6,
            "Matrix assignment kept a dispatch cost that its tiles no longer leave room for");
    // A stalled tile, a tile that spanned a pause of the host and then an
    // ordinary small tile, which looks quick against the estimate the two
    // raised: three surprises in a row and no changed device. The record
    // keeps its history.
    assignment::WorkCost tail;
    for (unsigned tile = 0; tile < 30; ++tile) tail.observe(tile % 5 ? 64. : 16., tile % 5 ? 620e-6 : 380e-6);
    tail.observe(64., 7.5e-3);
    tail.observe(47., 30e-3);
    tail.observe(7., 335e-6);
    require(tail.weight() > 8. && tail.separated(),
            "Matrix assignment took surprises in both directions for a changed device");
    // Tiles of the record's own size that run at a quarter of their
    // estimate three times over still mark a changed device.
    assignment::WorkCost changed;
    for (unsigned tile = 0; tile < 30; ++tile) changed.observe(64., 620e-6);
    for (unsigned tile = 0; tile < 3; ++tile) changed.observe(64., 150e-6);
    require(changed.weight() < 2. && std::abs(changed.seconds(64.) - 150e-6) < 5e-6,
            "Matrix assignment kept the record of a device that had changed");
    // Time that does not grow with size is a cost of the dispatch, and a
    // larger tile is expected to take little longer. Time that grows faster
    // than in proportion leaves no dispatch cost.
    WorkCost flat;
    flat.observe(4., .00300);
    flat.observe(16., .00299);
    require(flat.fixed() > .0025 && flat.unit() > 0. && flat.seconds(256.) < .004,
            "Matrix assignment cost fit charged a flat dispatch cost to each unit");
    WorkCost steep;
    steep.observe(4., .0004);
    steep.observe(16., .0020);
    require(steep.fixed() == 0. && steep.seconds(16.) > .0018 && steep.seconds(16.) < .0021,
            "Matrix assignment cost fit gave a negative dispatch cost");
    // A device measured again lets the new tiles outweigh its history.
    WorkCost stale;
    for (const double units : {4., 16., 4., 16., 4., 16., 4., 16.}) stale.observe(units, .001 + 400e-6 * units);
    stale.fade(.25);
    stale.observe(4., .001 + 10e-6 * 4.);
    stale.observe(16., .001 + 10e-6 * 16.);
    require(stale.unit() < 200e-6, "Matrix assignment cost fit kept a stale estimate after a new measurement");
    // One stalled session start does not change the estimate, and a real
    // increase is adopted after three sessions.
    DeviceCost starts;
    starts.session_overhead(.002);
    starts.session_overhead(.040);
    require(starts.overhead_known && starts.overhead == .002, "Matrix assignment trusted one stalled session start");
    starts.session_overhead(.0025);
    starts.session_overhead(.006);
    require(starts.overhead == .0025, "Matrix assignment session overhead is not the smallest of the last three");
    starts.session_overhead(.006);
    starts.session_overhead(.007);
    require(starts.overhead == .006, "Matrix assignment did not adopt a lasting change in session overhead");
    // Rounds are averaged by their time. Nine rounds five times faster than
    // the host lanes do not outweigh a tenth that took twenty times as long.
    DeviceCost worth;
    for (int i = 0; i < 9; ++i) worth.shared_round(5., false);
    require(std::abs(worth.gain - 5.) < 1e-9, "Matrix assignment lost a steady device gain");
    worth.shared_round(.05, false);
    require(worth.gain < 1., "Matrix assignment let quick rounds hide a stalled one");
    worth.shared_round(5., true);
    require(worth.gain < 1., "Matrix assignment forgave a long stall after one trial");
    worth.shared_round(5., true);
    require(worth.gain > 1., "Matrix assignment never forgave one stall");
    // A stall that the rounds on record have repaid changes nothing. The
    // same round again is a changed device, whatever the record.
    DeviceCost repaid;
    for (int i = 0; i < 40; ++i) repaid.shared_round(6.5, false);
    repaid.shared_round(.22, false);
    require(repaid.gain > 2., "Matrix assignment left a device for one stall that its record had repaid");
    repaid.shared_round(6.5, false);
    repaid.shared_round(.22, false);
    require(repaid.gain > 1., "Matrix assignment took two stalls apart for a changed device");
    repaid.shared_round(.22, false);
    require(repaid.gain < 1., "Matrix assignment kept a device through two losing rounds in a row");
    // Stalls that keep coming outweigh any record.
    DeviceCost recurring;
    for (int i = 0; i < 40; ++i) recurring.shared_round(6.5, false);
    int endured = 0;
    for (; endured < 40 && recurring.gain > 1.; ++endured) {
        recurring.shared_round(.1, false);
        for (int i = 0; i < 2 && recurring.gain > 1.; ++i) recurring.shared_round(6.5, false);
    }
    require(endured >= 2 && endured <= 4, "Matrix assignment did not bound the stalls a steady record pays for");
    // Lateness counts tiles that outlast their estimate, each by at most
    // the estimate, and an early tile as punctual.
    DeviceCost punctual, erratic;
    for (int i = 0; i < 32; ++i) {
        punctual.tile_ran(.004, i % 2 ? .0041 : .0030);
        erratic.tile_ran(.004, i % 2 ? .400 : .004);
    }
    require(punctual.late < .03 && erratic.late > .4 && erratic.late < .6,
            "Matrix assignment mismeasured how late a device's tiles run");
    // A share is split only where the host lanes could have used the time a
    // late tile holds, and one more dispatch costs less than that.
    require(!assignment::holds_back(punctual.late, .005, .1, .0001) &&
            assignment::holds_back(erratic.late, .005, .3, .0001) &&
            !assignment::holds_back(erratic.late, .005, .3, .003) &&
            !assignment::holds_back(erratic.late, .005, .01, .0001),
            "Matrix assignment split or kept a device's share against its measured lateness");
    // A changed device replaces the old history after three tiles.
    for (int i = 0; i < 3; ++i) cost.observe(64., .020);
    require(std::abs(cost.seconds(64.) - .020) < 1e-9, "Matrix assignment cost kept a superseded device speed");
    // One stalled tile counts as twice its estimate, however long it took.
    WorkCost steady;
    for (int i = 0; i < 8; ++i) steady.observe(64., .004);
    steady.observe(64., .6);
    require(steady.seconds(64.) > .004 && steady.seconds(64.) < .006,
            "Matrix assignment cost over-reacted to one stalled tile");
    steady.observe(64., .004);
    steady.observe(64., .6);
    require(steady.seconds(64.) < .007, "Matrix assignment cost over-reacted to two stalled tiles apart");

    // The device and the other processors finish together.
    const double units = equal_finish_units(1., .001, .1, .0005);
    require(std::abs(units - 600.) < 1e-9 && std::abs((.1 + .0005 * units) - (1. - .001 * units)) < 1e-12,
            "Matrix assignment equal-finish split is wrong");
    require(equal_finish_units(.05, .001, .1, .0005) < 0.,
            "Matrix assignment kept a device whose fixed cost exceeds the remaining work");
}

void assignment_rounds_share_work() {
    using namespace assignment;
    // Host lanes alone score every unit of every job once.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({1});
        Bench narrow(300), wide(300), coherent(120, Kind::coherent);
        narrow.host_unit = wide.host_unit = std::chrono::microseconds(20);
        coherent.host_unit = std::chrono::microseconds(60);
        const std::array jobs{narrow.job(), wide.job(), coherent.job()};
        const auto report = run(ledger, knowledge, jobs, 4, 0);
        require(narrow.each_once() && wide.each_once() && coherent.each_once() &&
                report.jobs[0].host_units == 300 && report.jobs[2].host_units == 120 &&
                knowledge.host_unit_seconds[0] > 0. && knowledge.host_unit_seconds[1] > knowledge.host_unit_seconds[0],
                "Matrix host-only assignment round is incomplete");
    }
    // A device well ahead of one lane takes most of the work, the host
    // lanes take the rest, and no unit is scored twice.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({2});
        Bench bench(800);
        std::uint32_t last = 0;
        for (int round = 0; round < 6; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once() && report.jobs[0].host_units + report.jobs[0].device[0].units == 800,
                    "Matrix shared assignment round lost or repeated a unit");
            last = report.jobs[0].device[0].units;
        }
        require(last > 400 && knowledge.device[0][0].tile.known() &&
                ledger.advantage[0][0] > 2.,
                "Matrix assignment did not move work to a faster device");
    }
    // A device far behind one lane is measured, then left out, then probed
    // at a growing interval. The rounds stay close to host-only time.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({3});
        Bench bench(1200);
        bench.host_unit = std::chrono::microseconds(40);
        bench.device_unit = std::chrono::microseconds(300);
        std::uint32_t device_units = 0, sessions = 0;
        for (int round = 0; round < 40; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round with a slow device lost or repeated a unit");
            if (round) {
                device_units += report.jobs[0].device[0].units;
                sessions += report.jobs[0].device[0].sessions;
            }
        }
        // Each measuring session takes three small tiles and no more.
        require(sessions >= 2 && sessions <= 5 && device_units <= sessions * (2 * minimum_tile + measure_tile) &&
                knowledge.device[0][0].probe_interval > probe_interval_minimum,
                "Matrix assignment did not bound its use of a slow device");
    }
    // A device whose sessions start with a costly upload, and whose units
    // are cheap, is judged at the size it would be given. Its small first
    // tiles must not make the upload look like a cost of every unit.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({11});
        Bench bench(600);
        bench.device_session = std::chrono::microseconds(5000);
        std::uint32_t late_units = 0;
        for (int round = 0; round < 10; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round with a costly session start lost or repeated a unit");
            if (round >= 6) late_units += report.jobs[0].device[0].units;
        }
        const auto& cost = knowledge.device[0][0];
        require(late_units > 4 * 600 * 2 / 5 && cost.overhead_known && cost.overhead > .0025 && cost.overhead < .012 &&
                cost.tile.unit() < 100e-6,
                "Matrix assignment mistook a session's upload for the cost of each unit");
    }
    // A device whose every dispatch is costly and whose units are nearly
    // free takes the same time for a small tile as for a smaller one. That
    // must read as a cost of the dispatch, which a large tile repays.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({13});
        Bench bench(600);
        bench.device_tile = std::chrono::microseconds(3000);
        bench.device_unit = std::chrono::microseconds(2);
        bench.capacity = 1024;
        std::uint32_t late_units = 0, late_tiles = 0, late_sessions = 0;
        for (int round = 0; round < 10; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round with a costly dispatch lost or repeated a unit");
            if (round >= 6) {
                late_units += report.jobs[0].device[0].units;
                late_tiles += report.jobs[0].device[0].tiles;
                late_sessions += report.jobs[0].device[0].sessions;
            }
        }
        const auto& cost = knowledge.device[0][0];
        require(late_units > 4 * 600 / 2 && cost.tile.fixed() > .002 && cost.tile.unit() < 50e-6,
                "Matrix assignment charged a device's dispatch cost to each unit");
        // Such a device takes its share in one dispatch where a second
        // would cost more than a late tile.
        require(late_sessions && late_tiles <= late_sessions + 2,
                "Matrix assignment split a costly dispatch into several tiles");
    }
    // A device whose tiles often outlast their estimate holds part of its
    // share back, so the host lanes take what a late tile would strand.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({17});
        Bench bench(600);
        bench.device_tile = std::chrono::microseconds(100);
        bench.capacity = 1024;
        // A session here is a large tile and the job's last few units. With
        // every second tile late, the same one of the two would be late in
        // every round, and a tile that is always slow is not erratic.
        bench.stall_every = 3;
        std::uint32_t late_tiles = 0, late_sessions = 0;
        for (int round = 0; round < 24; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round with an erratic device lost or repeated a unit");
            if (round >= 16) {
                late_tiles += report.jobs[0].device[0].tiles;
                late_sessions += report.jobs[0].device[0].sessions;
            }
        }
        // Its lateness is measured even where each session is one tile.
        require(knowledge.device[0][0].late > .15 && late_sessions && late_tiles >= late_sessions,
                "Matrix assignment did not measure how late an erratic device runs");
    }
    // A processor quota that stops every lane now and then is not the
    // device's doing. The device keeps sharing through such pauses, and
    // its tiles are not taken to have run late. The stand-in can stop only
    // lanes that are scoring. This round has no lane that stands aside.
    {
        Ledger ledger;
        ledger.processors = 8;
        auto& knowledge = ledger.find({21});
        Bench bench(600);
        bench.capacity = 1024;
        bench.device_unit = std::chrono::microseconds(100);
        unsigned shared = 0;
        double paused = 0.;
        for (int round = 0; round < 40; ++round) {
            bench.clear();
            bench.pause_round = round >= 8 && round % 4 == 0 ? 1000 + round : 0;
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 2, 1);
            require(bench.each_once(), "Matrix assignment round on a paused host lost or repeated a unit");
            if (round < 8) continue;
            shared += report.jobs[0].device[0].sessions != 0;
            paused += report.paused_seconds;
        }
        const auto& cost = knowledge.device[0][0];
        require(shared >= 30 && paused > .5 && cost.gain > 1. && cost.late < .1 &&
                cost.probe_interval == assignment::probe_interval_minimum,
                "Matrix assignment blamed a device for pauses of the whole host");
    }
    // A quota does not stop a lane that stands aside or waits, and its
    // short waits go on through a pause. It says nothing while another
    // lane scores, so the pause is still seen with more lanes than work.
    {
        Ledger ledger;
        ledger.processors = 8;
        auto& knowledge = ledger.find({26});
        Bench bench(600);
        bench.capacity = 1024;
        bench.device_unit = std::chrono::microseconds(100);
        unsigned shared = 0;
        double paused = 0.;
        for (int round = 0; round < 40; ++round) {
            bench.clear();
            bench.pause_round = round >= 8 && round % 4 == 0 ? 3000 + round : 0;
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round on a paused host with idle lanes lost or repeated a unit");
            if (round < 8) continue;
            shared += report.jobs[0].device[0].sessions != 0;
            paused += report.paused_seconds;
        }
        const auto& cost = knowledge.device[0][0];
        require(shared >= 30 && paused > .5 && cost.gain > 1. &&
                cost.probe_interval == assignment::probe_interval_minimum,
                "Matrix assignment let waiting lanes hide a pause of the scoring lanes");
    }
    // A stop for a spent quota can fall where only the device's coordinating
    // lane was at work, and no host lane's units show it. The kernel counts
    // it, and a round with such a stop judges no device. Without the count
    // the same tiles are stalls of the device, as tested further below.
    {
        static std::atomic<std::uint64_t> stops{0};
        Ledger ledger;
        ledger.throttles = +[]() -> std::optional<std::uint64_t> { return stops.load(); };
        auto& knowledge = ledger.find({27});
        Bench bench(600);
        bench.capacity = 1024;
        bench.throttles = &stops;
        unsigned shared = 0, unjudged = 0;
        for (int round = 0; round < 48; ++round) {
            if (round == 8) {
                bench.tiles_run = 0;
                bench.stall_every = 5;
                bench.stall = 30;
            }
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round on a throttled host lost or repeated a unit");
            require(report.quota_observed, "Matrix lost available quota contention telemetry");
            if (round < 8) continue;
            shared += report.jobs[0].device[0].sessions != 0;
            unjudged += report.unjudged;
        }
        require(shared >= 38 && unjudged >= 4 && knowledge.device[0][0].gain > 1. &&
                knowledge.device[0][0].probe_interval == assignment::probe_interval_minimum,
                "Matrix assignment blamed a device for stops the kernel counted against the host");
        // A host that is stopped in every round still judges every fourth,
        // so a device that stalls in every round is found out.
        Ledger always;
        always.throttles = ledger.throttles;
        auto& stalling = always.find({28});
        bench.throttle_always = true;
        bench.stall_every = 0;
        shared = 0;
        for (int round = 0; round < 40; ++round) {
            if (round == 8) bench.stall_every = 1;
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(always, stalling, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round on an always throttled host lost or repeated a unit");
            if (round >= 20) shared += report.jobs[0].device[0].sessions != 0;
        }
        require(shared <= 8 && stalling.device[0][0].gain < 1.,
                "Matrix assignment never judged a device on a host that is stopped in every round");
    }
    // One long stall ends the sharing. Trials that gain bring it back at an
    // unchanged interval, and only a trial that itself loses lengthens it.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({29});
        Bench bench(600);
        bench.capacity = 1024;
        bench.stall = 150;
        unsigned shared = 0;
        for (int round = 0; round < 64; ++round) {
            bench.tiles_run = 0;
            bench.stall_every = round == 20 ? 1 : 0;
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round after one stall lost or repeated a unit");
            if (round >= 40) shared += report.jobs[0].device[0].sessions != 0;
        }
        require(shared >= 18 && knowledge.device[0][0].gain > 1.,
                "Matrix assignment kept a device out long after one stall that its trials had repaid");
    }
    // A stall that a steady record has repaid changes nothing. The device
    // shares the very next rounds at its measured cost.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({41});
        Bench bench(600);
        bench.capacity = 1024;
        bench.stall = 40;
        unsigned shared = 0, device = 0;
        double stalled = 0.;
        for (int round = 0; round < 40; ++round) {
            bench.tiles_run = 0;
            bench.stall_every = round == 30 ? 1 : 0;
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round after a repaid stall lost or repeated a unit");
            if (round == 30) stalled = report.seconds;
            if (round > 30 && round <= 36) {
                shared += report.jobs[0].device[0].sessions != 0;
                device += report.jobs[0].device[0].units;
            }
        }
        require(stalled > .06 && shared == 6 && device > 6 * 300 && knowledge.device[0][0].gain > 1. &&
                knowledge.device[0][0].probe_interval == assignment::probe_interval_minimum,
                "Matrix assignment left a device out for one stall that its record had repaid");
    }
    // A session's host work on a range overlaps the device's run of the
    // next. The last range has none after it, so its host work is a cost of
    // its units. A device sized without that cost takes too much, and the
    // host lanes then wait for its coordinating lane.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({30});
        Bench bench(600);
        bench.capacity = 1024;
        bench.device_finish = std::chrono::microseconds(40);
        std::uint32_t device = 0, all = 0;
        for (int round = 0; round < 30; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round with host finishing lost or repeated a unit");
            if (round >= 14) {
                device += bench.device_units();
                all += 600;
            }
        }
        const double finish = knowledge.device[0][0].finish;
        require(finish > 25e-6 && finish < 90e-6 && device < .78 * all && device > .3 * all,
                "Matrix assignment sized a device without the host work that ends its session");
    }
    // Lanes that only share too few processors take turns, and one of them
    // is always finishing something. That is not a pause, and a device that
    // lengthens such a round is still judged by all of it.
    {
        Ledger ledger;
        ledger.processors = 2;
        auto& knowledge = ledger.find({23});
        Bench bench(600);
        bench.cores = 1;
        double paused = 0., whole = 0.;
        for (int round = 0; round < 12; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            paused += report.paused_seconds;
            whole += report.seconds;
        }
        // Other load on the machine may stop this test for a moment.
        require(paused < .05 * whole, "Matrix assignment took lanes sharing a processor for a paused host");
        // With no processor left over for a host lane, silence among the
        // host lanes may be the coordinating lane at work. Nothing is judged.
        Ledger narrow;
        narrow.processors = 1;
        auto& single = narrow.find({24});
        paused = 0.;
        for (int round = 0; round < 12; ++round) {
            bench.clear();
            bench.pause_round = round >= 8 ? 2000 + round : 0;
            const std::array jobs{bench.job()};
            paused += run(narrow, single, jobs, 2, 1).paused_seconds;
        }
        bench.pause_round = 0;
        require(paused == 0., "Matrix assignment judged pauses on a host with one processor");
    }
    // While a device initializes, fewer lanes run than afterwards. A
    // host-only baseline from those rounds still gives the time of a
    // host-only round with every lane, where lanes that outnumber the
    // processors take turns. A device worth less than twice the host is
    // otherwise judged against half of the host's real time and left out.
    {
        Ledger ledger;
        ledger.processors = 2;
        auto& knowledge = ledger.find({25});
        Bench bench(256);
        bench.cores = 2;
        bench.capacity = 256;
        bench.host_unit = std::chrono::microseconds(400);
        bench.device_unit = std::chrono::microseconds(100);
        for (int round = 0; round < 3; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            run(ledger, knowledge, jobs, 1, 0);
            require(bench.each_once(), "Matrix assignment round with one lane lost or repeated a unit");
        }
        unsigned shared = 0;
        for (int round = 0; round < 16; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round after a narrow baseline lost or repeated a unit");
            if (round >= 6) shared += report.jobs[0].device[0].units != 0;
        }
        require(shared >= 9 && knowledge.device[0][0].gain > 1.15,
                "Matrix assignment judged a device against a baseline measured with fewer lanes");
    }
    // A device that is fast in most rounds and stalls in some for longer
    // than those rounds saved is tried less and less often.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({18});
        Bench bench(600);
        bench.capacity = 1024;
        unsigned stalled = 0, shared = 0;
        for (int round = 0; round < 68; ++round) {
            if (round == 8) {
                bench.tiles_run = 0;
                bench.stall_every = 5;
                bench.stall = 60;
            }
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round with a stalling device lost or repeated a unit");
            if (round < 8) continue;
            stalled += report.seconds > .2;
            shared += report.jobs[0].device[0].sessions != 0;
        }
        // Each stall costs twice what the four rounds before it saved.
        // Sharing every round would meet twelve.
        require(stalled >= 1 && stalled <= 6 && shared > stalled &&
                knowledge.device[0][0].probe_interval > assignment::probe_interval_minimum,
                "Matrix assignment kept sharing with a device whose stalls outweigh its gain");
    }
    // Stalls that the rounds between them repay several times over leave
    // the device sharing. Leaving it at each stall would give up most of
    // what it returns.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({42});
        Bench bench(600);
        bench.capacity = 1024;
        unsigned stalled = 0, shared = 0;
        for (int round = 0; round < 68; ++round) {
            if (round == 8) {
                bench.tiles_run = 0;
                bench.stall_every = 10;
                bench.stall = 30;
            }
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round with a briefly stalling device lost or repeated a unit");
            if (round < 8) continue;
            stalled += report.seconds > .06;
            shared += report.jobs[0].device[0].sessions != 0;
        }
        require(stalled >= 5 && shared >= 56 && knowledge.device[0][0].gain > 1.,
                "Matrix assignment left a device whose stalls cost less than it returned between them");
    }
    // When that upload alone outlasts the round, the device is left out
    // once a warmed session has measured it and one more has confirmed it.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({12});
        Bench bench(600);
        bench.device_session = std::chrono::microseconds(80000);
        std::uint32_t late_sessions = 0;
        for (int round = 0; round < 28; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round with a long session start lost or repeated a unit");
            if (round >= 4) late_sessions += bench.sessions;
        }
        const auto& cost = knowledge.device[0][0];
        require(late_sessions == 1 && cost.overhead_count == 2 && cost.overhead > .04,
                "Matrix assignment kept a device whose session start outlasts the round");
    }
    // A device that outpaces one lane, yet slows the other lanes by more
    // than it returns, is left out and tried again at a growing interval.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({10});
        Bench bench(900);
        bench.device_unit = std::chrono::microseconds(150);
        bench.interference = 2;
        std::uint32_t late_sessions = 0;
        for (int round = 0; round < 40; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round with an interfering device lost or repeated a unit");
            if (round >= 16) late_sessions += bench.sessions;
        }
        const auto& cost = knowledge.device[0][0];
        require(cost.gain > 0. && cost.gain < 1. && late_sessions <= 4 && cost.probe_interval > probe_interval_minimum &&
                knowledge.solo_unit_seconds[0] > 0.,
                "Matrix assignment kept a device whose sessions slowed the whole round");
    }
    // With twice as many lanes as processors, the device's coordinating
    // lane shares its processor with host lanes and the device waits. Host
    // lanes then stand aside during its sessions, as far as rounds shorten.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({14});
        Bench bench(900);
        bench.cores = 2;
        double early = 0., late = 0.;
        std::uint32_t late_yielding = 0;
        for (int round = 0; round < 60; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round on a crowded host lost or repeated a unit");
            if (round >= 2 && round < 8) early += report.seconds;
            if (round >= 54) {
                late += report.seconds;
                late_yielding += report.yielding;
            }
        }
        require(knowledge.yield.level >= 4 && late_yielding >= 6 && late < .8 * early && ledger.yield_level == knowledge.yield.level,
                "Matrix assignment left a device's coordinating lane crowded by host lanes");
        // A new shape starts from the share found for the last one.
        auto& next = ledger.find({15});
        bench.clear();
        const std::array jobs{bench.job()};
        run(ledger, next, jobs, 4, 1);
        require(next.yield.level == knowledge.yield.level,
                "Matrix assignment did not carry the standing-aside share to a new shape");
    }
    // A processor time quota stops every lane once the running lanes have
    // spent it. Rounds without a stop run a little slower with lanes aside,
    // so the shares are compared by whole rounds and the stops count.
    {
        static std::atomic<std::uint64_t> stops{0};
        Ledger ledger;
        ledger.throttles = +[]() -> std::optional<std::uint64_t> { return stops.load(); };
        auto& knowledge = ledger.find({43});
        Bench bench(900);
        bench.host_unit = std::chrono::microseconds(400);
        bench.device_unit = std::chrono::microseconds(5);
        bench.quota_lanes = 4;
        bench.throttles = &stops;
        int early_stops = 0, late_stops = 0;
        for (int round = 0; round < 130; ++round) {
            bench.clear();
            const int before = bench.quota_stops.load();
            const std::array jobs{bench.job()};
            run(ledger, knowledge, jobs, 8, 1);
            require(bench.each_once(), "Matrix assignment round under a quota lost or repeated a unit");
            const int stopped = bench.quota_stops.load() - before;
            if (round >= 2 && round < 32) early_stops += stopped;
            if (round >= 100) late_stops += stopped;
        }
        require(early_stops >= 6 && 4 * late_stops <= early_stops && knowledge.yield.level >= 3 &&
                ledger.yield_level == knowledge.yield.level,
                "Matrix assignment kept lanes running that spent a processor quota");
    }
    // A tile that runs late now and then slows one round, and such a round
    // says little of the share in use. The longer comparison goes on past
    // it, and the share that spends no quota is still adopted.
    {
        static std::atomic<std::uint64_t> stops{0};
        Ledger ledger;
        ledger.throttles = +[]() -> std::optional<std::uint64_t> { return stops.load(); };
        auto& knowledge = ledger.find({46});
        Bench bench(900);
        bench.host_unit = std::chrono::microseconds(400);
        bench.device_unit = std::chrono::microseconds(5);
        bench.quota_lanes = 4;
        bench.throttles = &stops;
        bench.stall_every = 11;
        bench.stall = 12;
        bench.count_stalls = false;
        int late_stops = 0;
        for (int round = 0; round < 150; ++round) {
            bench.clear();
            const int before = bench.quota_stops.load();
            const std::array jobs{bench.job()};
            run(ledger, knowledge, jobs, 8, 1);
            require(bench.each_once(), "Matrix assignment round with late tiles under a quota lost or repeated a unit");
            if (round >= 120) late_stops += bench.quota_stops.load() - before;
        }
        require(knowledge.yield.level >= 3 && ledger.yield_level == knowledge.yield.level && late_stops <= 2,
                "Matrix assignment gave up a share for one slow round among many");
    }
    // A tile that spanned a quota stop ran long for no reason of the device.
    // Host lanes show a stop only while they score. Where none does, the
    // kernel's count tells, and the tile is not timed.
    {
        static std::atomic<std::uint64_t> stops{0};
        Ledger ledger;
        ledger.throttles = +[]() -> std::optional<std::uint64_t> { return stops.load(); };
        auto& knowledge = ledger.find({47});
        Bench bench(640);
        bench.host = false;
        bench.throttles = &stops;
        bench.stall_every = 5;
        bench.stall = 12;
        for (int round = 0; round < 30; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round on a device alone lost or repeated a unit");
        }
        const auto& cost = knowledge.device[0][0];
        require(cost.tile.known() && cost.tile.seconds(64.) < 2e-3 && cost.late < .15,
                "Matrix assignment timed tiles that spanned a quota stop");
    }
    // Stops that come whatever the lanes do are no reason to stand aside.
    // A share that only slows the rounds is tried for a bounded number of
    // them and is not adopted.
    {
        static std::atomic<std::uint64_t> stops{0};
        Ledger ledger;
        ledger.throttles = +[]() -> std::optional<std::uint64_t> { return stops.load(); };
        auto& knowledge = ledger.find({44});
        Bench bench(900);
        bench.device_unit = std::chrono::microseconds(5);
        bench.throttles = &stops;
        std::uint32_t aside = 0;
        for (int round = 0; round < 180; ++round) {
            bench.clear();
            bench.stop_pending = round >= 3 && round % 4 == 3;
            const std::array jobs{bench.job()};
            aside += run(ledger, knowledge, jobs, 8, 1).yielding != 0;
            require(bench.each_once(), "Matrix assignment round with regular stops lost or repeated a unit");
        }
        require(knowledge.yield.level == 0 && ledger.yield_level == 0 && aside >= 1 && aside <= 60,
                "Matrix assignment stood lanes aside for stops that they do not cause");
    }
    // A session that the round's end cut after one small timed tile leaves a
    // record of that size alone. By its ratio the second device gains little
    // on the coherent job. It takes the energy job first, and the first
    // device has finished the coherent job before it returns, so nothing
    // ever corrects the record. Measured again with a larger tile, it takes
    // its part of the job.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({45});
        Bench energy(1536), coherent(512, Kind::coherent);
        energy.host_unit = std::chrono::microseconds(150);
        energy.device_tile = std::chrono::microseconds(50);
        coherent.host_unit = std::chrono::microseconds(1000);
        coherent.device_tile = std::chrono::microseconds(600);
        energy.capacity = coherent.capacity = 195;
        energy.devices = coherent.devices = 3;
        const auto round = [&](unsigned devices) {
            energy.clear();
            coherent.clear();
            const std::array jobs{energy.job(), coherent.job()};
            const auto report = run(ledger, knowledge, jobs, 8, devices);
            require(energy.each_once() && coherent.each_once(),
                    "Matrix assignment round with an unresolved record lost or repeated a unit");
            return report;
        };
        round(0);
        const auto record = [](DeviceCost& cost, double fixed, std::initializer_list<double> sizes) {
            cost = {};
            for (const double units : sizes) cost.tile.observe(units, fixed + 10e-6 * units);
            cost.session_overhead(0.);
            cost.warmed = true;
        };
        const auto kind = std::size_t(Kind::coherent);
        for (unsigned device = 0; device < 2; ++device) record(knowledge.device[device][0], 50e-6, {4., 16., 195., 100.});
        record(knowledge.device[0][kind], 600e-6, {4., 16., 195., 100.});
        record(knowledge.device[1][kind], 600e-6, {4., 4., 4., 4., 4., 4.});
        require(knowledge.device[1][kind].unresolved(), "Matrix assignment stand-in record is not of one small size");
        std::uint32_t late = 0;
        for (int index = 0; index < 8; ++index) {
            const auto report = round(2);
            if (index >= 4) late += report.jobs[1].device[1].units;
        }
        require(!knowledge.device[1][kind].unresolved() && knowledge.device[1][kind].tile.unit() < 60e-6 && late >= 4 * 64,
                "Matrix assignment left a device out of a job for its record of small tiles");
    }
    // Where the processor count is known, lanes stand aside from the first
    // shared round, so that those still running fit the processors. A
    // second device changes that count, and the share starts again.
    {
        Ledger ledger;
        ledger.processors = 2;
        auto& knowledge = ledger.find({19});
        Bench bench(900);
        bench.cores = 2;
        bench.devices = 3;
        unsigned first = 0, with_two = 0;
        for (int round = 0; round < 6; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, round < 4 ? 1 : 2);
            require(bench.each_once(), "Matrix assignment round with a known processor count lost or repeated a unit");
            if (round == 1) first = report.yielding;
            if (round == 5) with_two = report.yielding;
        }
        require(first == 2 && with_two == 2 && knowledge.yield.devices == 2 && knowledge.yield.level == 8,
                "Matrix assignment did not fit the running lanes to the known processors");
        // With a processor for every lane nothing stands aside.
        Ledger roomy;
        roomy.processors = 8;
        auto& spacious = roomy.find({20});
        bench.clear();
        const std::array jobs{bench.job()};
        run(roomy, spacious, jobs, 4, 1);
        bench.clear();
        const std::array again{bench.job()};
        require(run(roomy, spacious, again, 4, 1).yielding == 0 && spacious.yield.level == 0,
                "Matrix assignment stood lanes aside on a host with a processor for each");
    }
    // Two devices gain far more on coherent units than on energy units and
    // both begin there. The one that finishes first then finds the other
    // still in its coherent session. That session's rate is no measure of
    // how soon the energy work will be done, so the first device opens an
    // energy job instead of leaving both to the other.
    {
        Ledger ledger;
        ledger.processors = 2;
        auto& knowledge = ledger.find({22});
        Bench narrow(384), wide(384), coherent(384, Kind::coherent);
        for (auto* bench : {&narrow, &wide, &coherent}) {
            bench->devices = 3;
            bench->capacity = 128;
            // A session costs more than the energy work would take at the
            // rate of a coherent session.
            bench->device_session = std::chrono::microseconds(2000);
            bench->device_tile = std::chrono::microseconds(100);
        }
        narrow.host_unit = wide.host_unit = std::chrono::microseconds(150);
        narrow.device_unit = wide.device_unit = std::chrono::microseconds(20);
        coherent.host_unit = std::chrono::microseconds(1500);
        coherent.device_unit = std::chrono::microseconds(12);
        unsigned both = 0, counted = 0;
        for (int round = 0; round < 36; ++round) {
            for (auto* bench : {&narrow, &wide, &coherent}) bench->clear();
            const std::array jobs{narrow.job(), wide.job(), coherent.job()};
            run(ledger, knowledge, jobs, 4, 2);
            require(narrow.each_once() && wide.each_once() && coherent.each_once(),
                    "Matrix assignment round with two devices and three jobs lost or repeated a unit");
            if (round < 16) continue;
            const std::uint32_t first = narrow.by_device[0] + wide.by_device[0];
            const std::uint32_t second = narrow.by_device[1] + wide.by_device[1];
            ++counted;
            both += 4 * std::min(first, second) >= first + second;
        }
        require(4 * both >= 3 * counted, "Matrix assignment left the energy jobs to one of two devices");
    }
    // With a processor for every lane, standing aside only removes host
    // work, and the comparison leaves every lane scoring.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({16});
        Bench bench(900);
        std::uint32_t yielding_rounds = 0;
        for (int round = 0; round < 60; ++round) {
            bench.clear();
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once(), "Matrix assignment round on a roomy host lost or repeated a unit");
            yielding_rounds += report.yielding != 0;
        }
        require(knowledge.yield.level == 0 && yielding_rounds && yielding_rounds <= 12,
                "Matrix assignment kept host lanes aside where they had processors of their own");
    }
    // Each device follows its own measured advantage across two kinds.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({4});
        Bench energy(600), coherent(300, Kind::coherent);
        energy.host_unit = std::chrono::microseconds(60);
        coherent.host_unit = std::chrono::microseconds(400);
        coherent.device_unit = std::chrono::microseconds(10);
        energy.device_unit = std::chrono::microseconds(30);
        energy.devices = coherent.devices = 3;
        std::array<std::uint32_t, 2> coherent_units{};
        for (int round = 0; round < 8; ++round) {
            energy.clear();
            coherent.clear();
            const std::array jobs{energy.job(), coherent.job()};
            run(ledger, knowledge, jobs, 6, 2);
            require(energy.each_once() && coherent.each_once(),
                    "Matrix assignment round with two devices lost or repeated a unit");
            for (unsigned device = 0; device < 2 && round >= 2; ++device)
                coherent_units[device] += coherent.by_device[device];
        }
        require(coherent_units[0] + coherent_units[1] > 4 * 150 && coherent_units[0] && coherent_units[1],
                "Matrix assignment did not send the coherent job to both devices first");
    }
}

void assignment_rounds_survive_failures() {
    using namespace assignment;
    // A failed tile returns to the host lanes and the device rests.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({5});
        Bench bench(400);
        // The first round measures the host lanes alone.
        std::array jobs{bench.job()};
        auto report = run(ledger, knowledge, jobs, 4, 1);
        require(bench.each_once() && bench.sessions == 0 && knowledge.solo_unit_seconds[0] > 0.,
                "Matrix assignment skipped its host-only baseline round");
        bench.clear();
        bench.fail_device = 0;
        jobs = {bench.job()};
        report = run(ledger, knowledge, jobs, 4, 1);
        require(bench.each_once() && !report.jobs[0].failed && ledger.health[0][0].rest == rest_rounds_minimum &&
                ledger.health[0][0].status == "stand-in device failure" && report.jobs[0].device[0].units == 0 &&
                report.jobs[0].host_units == 400,
                "Matrix assignment did not recover a failed device tile on the host");
        bench.fail_device = -1;
        for (std::uint32_t round = 0; round < rest_rounds_minimum; ++round) {
            bench.clear();
            jobs = {bench.job()};
            report = run(ledger, knowledge, jobs, 4, 1);
            require(bench.each_once() && bench.sessions == 0, "Matrix assignment used a resting device");
        }
        bench.clear();
        jobs = {bench.job()};
        report = run(ledger, knowledge, jobs, 4, 1);
        require(bench.each_once() && bench.sessions > 0 && ledger.health[0][0].status.empty(),
                "Matrix assignment never retried a rested device");
    }
    // Device-only work is finished by another device, or reported.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({6});
        Bench bench(300);
        bench.host = false;
        bench.devices = 3;
        bench.fail_device = 0;
        bench.fail_tile = 1;
        std::array jobs{bench.job()};
        auto report = run(ledger, knowledge, jobs, 4, 2);
        require(bench.each_once() && !report.jobs[0].failed && bench.by_host == 0 && bench.by_device[1] > 0,
                "Matrix device-only work was not finished by the surviving device");
        bench.clear();
        bench.devices = 1;
        bench.fail_tile = 2;
        jobs = {bench.job()};
        report = run(ledger, knowledge, jobs, 4, 1);
        require(report.jobs[0].failed && bench.by_host == 0 && !report.jobs[0].error.empty(),
                "Matrix device-only work reported success after its device failed");
        Bench absent(50);
        absent.host = false;
        jobs = {absent.job()};
        report = run(ledger, knowledge, jobs, 3, 0);
        require(report.jobs[0].failed, "Matrix device-only work without a device did not report failure");
    }
    // Audited units are scored by the host as well. A disagreement withdraws
    // every result of that device and bars it from the kind.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({7});
        Bench bench(600);
        bench.audited = true;
        std::array jobs{bench.job()};
        auto report = run(ledger, knowledge, jobs, 4, 1);
        bench.clear();
        jobs = {bench.job()};
        report = run(ledger, knowledge, jobs, 4, 1);
        const auto owed = knowledge.device[0][0].audits_owed;
        require(bench.each_once() && bench.references >= 2 && owed < first_use_audits && report.repair.empty(),
                "Matrix assignment skipped its first-use device audit");
        for (int round = 0; round < 64 && knowledge.device[0][0].audits_owed; ++round) {
            bench.clear();
            jobs = {bench.job()};
            report = run(ledger, knowledge, jobs, 4, 1);
        }
        std::uint32_t sessions = 0;
        const std::uint32_t before = bench.references;
        for (int round = 0; round < 3; ++round) {
            bench.clear();
            jobs = {bench.job()};
            report = run(ledger, knowledge, jobs, 4, 1);
            sessions += bench.sessions;
        }
        require(knowledge.device[0][0].audits_owed == 0 && sessions && bench.references == before + sessions,
                "Matrix assignment did not keep one audited unit in each session");
        bench.clear();
        bench.agree = false;
        jobs = {bench.job()};
        const auto gain_before_audit = knowledge.device[0][0].gain;
        report = run(ledger, knowledge, jobs, 4, 1);
        require(!ledger.health[0][0].usable && report.repair.size() == report.jobs[0].device[0].units &&
                !report.repair.empty(), "Matrix assignment kept device results that failed their audit");
        require(knowledge.device[0][0].gain == gain_before_audit,
                "Matrix assignment learned a sharing gain from withdrawn results");
        bench.clear();
        jobs = {bench.job()};
        report = run(ledger, knowledge, jobs, 4, 1);
        require(bench.each_once() && bench.sessions == 0, "Matrix assignment used a device barred by its audit");
    }
    // Lanes waiting on a device tile take optional work, and an idle device
    // runs its side task.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({8});
        Bench bench(256);
        bench.host = false;
        bench.device_unit = std::chrono::microseconds(40);
        std::atomic<std::uint32_t> background{0}, side{0};
        std::array jobs{bench.job()};
        auto report = run(ledger, knowledge, jobs, 4, 1, [&](Round& round) {
            round.background(64, [&](std::uint32_t) {
                std::this_thread::sleep_for(std::chrono::microseconds(50));
                ++background;
            });
            round.idle_device([&] { ++side; });
        });
        require(bench.each_once() && background > 0 && report.background_units == background && side == 0,
                "Matrix assignment left waiting lanes without their optional work");
        Bench host_only(64);
        host_only.devices = 0;
        jobs = {host_only.job()};
        report = run(ledger, knowledge, jobs, 4, 1, [&](Round& round) { round.idle_device([&] { ++side; }); });
        require(host_only.each_once() && side == 1, "Matrix assignment did not run the idle device task");
    }
    // A host failure ends the round instead of leaving lanes waiting.
    {
        Ledger ledger;
        auto& knowledge = ledger.find({9});
        Bench bench(200);
        auto job = bench.job();
        job.score = [](std::uint32_t unit) { if (unit == 150) throw std::runtime_error("host failure"); };
        const std::array jobs{job};
        assignment::Round round(ledger, knowledge, jobs, 3, 1, {});
        std::atomic<int> thrown{0};
        {
            std::vector<std::jthread> helpers;
            for (unsigned lane = 0; lane < round.lanes(); ++lane)
                helpers.emplace_back([&round, &thrown, lane] {
                    try { round.lane(lane); } catch (const std::exception&) { ++thrown; }
                });
        }
        require(thrown == 1, "Matrix assignment did not stop a round after a host failure");
    }
}

void post_dispatch_service_cost_reverses_optional_device_gain() {
    using namespace assignment;
    struct Outcome {
        Report report;
        double gain = 0.;
        double host_unit = 0.;
        double device_unit = 0.;
        double callback_device_unit = 0.;
        double callback_input_seconds = 0.;
        std::uint32_t audit_count = 0;
    };

    const auto execute = [](bool confirmation) {
        Ledger ledger;
        ledger.processors = 2;
        auto& knowledge = ledger.find({74});
        knowledge.host_unit_seconds[0] = 500e-6;
        knowledge.solo_unit_seconds[0] = 500e-6;
        knowledge.device_share = 1.;
        auto& device = knowledge.device[0][0];
        device.tile.observe(4., 20e-6);
        device.tile.observe(16., 80e-6);
        device.gain = 1.;
        device.record = 4;
        device.overhead_known = true;
        device.overhead_count = 3;
        device.overhead = 0.;

        Bench bench(300);
        bench.host_unit = std::chrono::microseconds(500);
        bench.device_unit = std::chrono::microseconds(5);
        bench.device_tile = std::chrono::microseconds(20);
        bench.capacity = 32;
        bench.audited = true;
        const std::array jobs{bench.job()};
        double callback_input_seconds = 0.;
        double callback_device_unit = 0.;
        std::uint32_t audit_count = 0;
        const auto finalize = [&](const Report& report) {
            callback_input_seconds = report.seconds;
            callback_device_unit = knowledge.device[0][0].tile.unit();
            audit_count = report.audited;
            return confirmation ? .5 : 0.;
        };
        const auto report = run(ledger, knowledge, jobs, 2, 1, {}, confirmation
            ? std::function<double(const Report&)>(finalize)
            : std::function<double(const Report&)>{});
        return Outcome{report, knowledge.device[0][0].gain, knowledge.host_unit_seconds[0],
                       knowledge.device[0][0].tile.unit(), callback_device_unit, callback_input_seconds, audit_count};
    };

    const auto raw = execute(false);
    const auto confirmed = execute(true);
    require(raw.report.jobs[0].device[0].units > 0 && raw.gain > 1.,
            "Matrix optional device did not show a whole-round gain before confirmation cost");
    require(confirmed.report.jobs[0].device[0].units > 0 && confirmed.gain < 1.,
            "Matrix optional device gain ignored required post-dispatch confirmation time");
    require(confirmed.report.audited > 0 && confirmed.audit_count == confirmed.report.audited &&
            confirmed.callback_input_seconds == confirmed.report.seconds,
            "Matrix confirmation did not follow audit checks or changed raw round timing");
    require(raw.report.completion_seconds >= raw.report.seconds &&
            confirmed.report.completion_seconds >= confirmed.report.seconds && !raw.report.quota_observed,
            "Matrix scoring completion or quota telemetry reported an unobserved interval");
    const auto& job = confirmed.report.jobs[0];
    require(job.host_units > 0 && confirmed.host_unit == job.host_lane_seconds / job.host_units,
            "Matrix confirmation time contaminated host per-unit calibration");
    require(confirmed.device_unit > 0. && confirmed.device_unit == confirmed.callback_device_unit,
            "Matrix confirmation time contaminated device tile calibration");
}

void narrower_scoring_shape_reuses_measured_host_estimates() {
    using namespace assignment;
    Ledger ledger;
    auto& wider = ledger.find({64, 1, 2, 32, 21, 0});
    wider.host_unit_seconds = {.002, .003};
    wider.solo_unit_seconds = {.001, .0015};
    wider.solo_unit_recent[0][0] = .001;
    wider.solo_unit_recent[1][0] = .0015;
    wider.device[0][0].tile.observe(16, .001);
    wider.device_share = .75;

    auto& tail = ledger.find({64, 1, 2, 16, 21, 0});
    require(tail.host_unit_seconds == wider.host_unit_seconds && tail.solo_unit_seconds == wider.solo_unit_seconds &&
            tail.solo_unit_recent[0][0] == 0 && !tail.device[0][0].tile.known(),
            "Matrix shorter tile did not inherit provisional host estimates");
    tail.solo_unit_seconds[0] = .004; // An estimate without a measurement cannot seed later shapes.
    tail.device_share = .75;
    const auto& shorter = ledger.find({64, 1, 2, 12, 21, 0});
    require(shorter.solo_unit_seconds == wider.solo_unit_seconds,
            "Matrix shorter tile borrowed a previously borrowed baseline");
    const auto& changed = ledger.find({64, 1, 2, 8, 21, 1});
    const auto& larger = ledger.find({64, 1, 2, 48, 21, 0});
    require(changed.solo_unit_seconds[0] == 0 && larger.solo_unit_seconds[0] == 0,
            "Matrix borrowed host timings across a changed scoring geometry");
    const std::array jobs{Job{.units = 1, .score = [](std::uint32_t) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }}};
    const auto measured = run(ledger, tail, jobs, 1, 0);
    const auto& revisited = ledger.find({64, 1, 2, 16, 21, 0});
    require(revisited.solo_unit_seconds[0] == measured.jobs[0].host_lane_seconds &&
            revisited.solo_unit_recent[0][0] > 0,
            "Matrix local calibration did not replace a provisional estimate");
}

void mandatory_job_preserves_optional_calibration() {
    using namespace assignment;
    Ledger ledger;
    ledger.processors = 1;
    auto& knowledge = ledger.find({15});
    const auto kind = std::size_t(Kind::coherent);
    Bench energy(32), coherent(32, Kind::coherent);
    const auto score = [&] {
        energy.clear();
        coherent.clear();
        std::array jobs{energy.job(), coherent.job()};
        jobs[0].host = false;
        return run(ledger, knowledge, jobs, 1, 1);
    };
    const auto baseline = score();
    require(baseline.jobs[0].device[0].units == 32 && baseline.jobs[1].host_units == 32 &&
            knowledge.solo_unit_seconds[kind] > 0. && knowledge.rounds_since_solo == 0,
            "Matrix skipped host calibration beside required device work");
    const auto probe = score();
    require(probe.jobs[1].device[0].units > 0 && coherent.each_once(),
            "Matrix could not try an optional device after a mixed calibration");
    // A resolved tile model uses the normal sharing route. Discovery-only
    // probes never update shared-round gain, even in the broken policy.
    auto& cost = knowledge.device[0][kind];
    cost = {};
    const auto fast_unit = knowledge.solo_unit_seconds[kind] / 50.;
    for (const double units : {4., 16., 32., 64.})
        cost.tile.observe(units, (units + 1.) * fast_unit);
    cost.session_overhead(0.);
    cost.warmed = true;
    const auto shared = score();
    require(shared.jobs[1].device[0].units > 0 && coherent.each_once() && cost.gain == 0.,
            "Matrix charged required device work against an optional scoring route");
    knowledge.device_share = 0.;
    knowledge.rounds_since_solo = knowledge.solo_interval;
    const auto refresh = score();
    require(refresh.jobs[1].host_units == 32 && knowledge.rounds_since_solo == 0,
            "Matrix left optional scoring stuck in host calibration");
}

void late_device_only_failure_restores_both_ranges() {
    using namespace assignment;
    for (const bool survivor_fails : {false, true}) {
        Ledger ledger;
        auto& knowledge = ledger.find({6});
        std::atomic<bool> first_device_ready{false}, survivor_closed{false};
        std::array<unsigned, 2> sessions{};
        std::array<unsigned, 3> scored{};
        std::array<unsigned, 3> compared{};
        Units first_claim, second_claim;
        const std::array jobs{Job{
            .kind = Kind::coherent,
            .units = 3,
            .host = false,
            .devices = 3,
            .session = [&](unsigned device, const Claim& claim, std::string& error) {
                auto& opened = sessions[device];
                ++opened;
                if (device == 0) {
                    first_claim = claim(1);
                    second_claim = claim(1);
                    first_device_ready.store(true, std::memory_order_release);
                    first_device_ready.notify_one();
                    survivor_closed.wait(false, std::memory_order_acquire);
                    error = "late scoring failure";
                    return false;
                }
                auto range = claim(1);
                if (opened == 2 && survivor_fails) {
                    error = "survivor scoring failure";
                    return false;
                }
                while (range.count) {
                    ++scored[range.first];
                    range = claim(1);
                }
                return true;
            },
            .audit_slots = 8,
            .audit_device_only = true,
            .reference = [](std::uint32_t, std::uint32_t) {},
            .agrees = [&](std::uint32_t unit, std::uint32_t) {
                ++compared[unit];
                return true;
            },
        }};
        Round round(ledger, knowledge, jobs, 2, 2, {});
        std::jthread first([&] { round.lane(0); });
        first_device_ready.wait(false, std::memory_order_acquire);
        round.lane(1);
        survivor_closed.store(true, std::memory_order_release);
        survivor_closed.notify_one();
        first.join();
        const auto report = round.finish();
        require(first_claim.first == 0 && first_claim.count == 1 &&
                second_claim.first == 1 && second_claim.count == 1,
                "Matrix late-device fixture did not leave two ranges in flight");
        const auto& work = report.jobs[0];
        require(sessions == std::array{1u, 2u} && work.host_units == 0 && work.device[0].units == 0,
                "Matrix late-device recovery did not retry exclusively on the survivor");
        if (survivor_fails)
            require(work.failed && work.error == "late scoring failure" && work.device[1].units == 1 &&
                        compared == std::array{0u, 0u, 1u} && report.audited == 1,
                    "Matrix late-device recovery hid an unrecoverable failure");
        else
            require(!work.failed && scored == std::array{1u, 1u, 1u} && work.device[1].units == 3 &&
                        compared == std::array{1u, 1u, 1u} && report.audited == 3,
                    "Matrix late-device recovery lost or repeated a range or its audit");
    }
}

void required_coherent_audits_preserve_device_ownership() {
    using namespace assignment;
    Ledger ledger;
    auto& knowledge = ledger.find({6});
    auto& cost = knowledge.device[0][std::size_t(Kind::coherent)];
    auto& health = ledger.health[0][std::size_t(Kind::coherent)];
    constexpr std::uint32_t units = 8;
    std::array<std::uint32_t, units> results{}, reference{};
    unsigned host_primary = 0;
    bool disagree = false;
    const std::array jobs{Job{
        .kind = Kind::coherent,
        .units = units,
        .host = false,
        .devices = 1,
        .score = [&](std::uint32_t) { ++host_primary; },
        .session = [&](unsigned, const Claim& claim, std::string&) {
            for (auto range = claim(2); range.count; range = claim(2))
                for (auto unit = range.first; unit < range.first + range.count; ++unit)
                    results[unit] = unit + 2u + unsigned(disagree);
            return true;
        },
        .audit_slots = units,
        .audit_device_only = true,
        .reference = [&](std::uint32_t unit, std::uint32_t slot) { reference[slot] = unit + 2; },
        .agrees = [&](std::uint32_t unit, std::uint32_t slot) { return results[unit] == reference[slot]; },
    }};
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        const auto report = run(ledger, knowledge, jobs, 1, 1);
        require(!report.jobs[0].failed && report.jobs[0].device[0].units == units &&
                    !host_primary && report.jobs[0].host_units == 0 && report.audited == units &&
                    report.disagreed == 0 && report.repair.empty(),
                "Matrix required coherent scoring skipped its first-use audit or assigned principal work to CPU");
    }
    require(cost.audits_owed == 0, "Matrix required coherent scoring did not finish its first-use audits");
    health.rest = 1;
    const auto resting = run(ledger, knowledge, jobs, 1, 1);
    require(resting.jobs[0].failed && resting.jobs[0].device[0].sessions == 0 && health.rest == 0 && !host_primary,
            "Matrix required coherent scoring used a device before its recovery interval elapsed");
    const auto recurring = run(ledger, knowledge, jobs, 1, 1);
    require(recurring.audited == 1 && recurring.repair.empty(),
            "Matrix required coherent scoring omitted its recurring audit");
    disagree = true;
    const auto rejected = run(ledger, knowledge, jobs, 1, 1);
    require(rejected.audited == 1 && rejected.disagreed == 1 && rejected.repair.size() == units &&
                !health.usable && !host_primary,
            "Matrix required coherent scoring retained results of a device that failed its numeric audit");
    const auto retired = run(ledger, knowledge, jobs, 1, 1);
    require(retired.jobs[0].failed && retired.jobs[0].device[0].sessions == 0 && !host_primary,
            "Matrix required coherent scoring retried the quarantined device");
}

void failed_device_audits_only_count_committed_results() {
    using namespace assignment;
    constexpr unsigned units = 16, device_claims = 5, landed = device_claims - 2;
    for (const bool withdraw : {false, true}) {
        Ledger ledger;
        auto& knowledge = ledger.find({6});
        knowledge.host_unit_seconds[0] = knowledge.solo_unit_seconds[0] = .05;
        unsigned comparisons = 0, references = 0;
        std::array<unsigned, units> peaks{}, audit_units{}, device_audit{}, host_audit{};
        audit_units.fill(units);
        const auto host = [&](unsigned unit) { peaks[unit] = unit + 1; };
        const std::array jobs{Job{
            .kind = Kind::energy,
            .units = units,
            .devices = 1,
            .score = host,
            .session = [&](unsigned, const Claim& claim, std::string& error) {
                // Three claims land. The final two can publish partial
                // results before a device error returns them to the host.
                for (unsigned slot = 0; slot < device_claims; ++slot) {
                    const auto range = claim(1);
                    require(range.count == 1 && audit_units[slot] == range.first,
                            "Matrix audit retention was not announced before a device claim");
                    const auto unit = range.first;
                    const auto result = unit + 1 + (unit >= landed || (withdraw && unit == 1) ? 10u : 0u);
                    device_audit[slot] = result;
                    peaks[unit] = result;
                }
                error = "partially completed scoring";
                return false;
            },
            .audit_slots = units,
            .retain_audit = [&](unsigned, std::uint32_t unit, std::uint32_t slot) noexcept {
                audit_units[slot] = unit;
            },
            .reference = [&](std::uint32_t unit, std::uint32_t slot) {
                ++references;
                host_audit[slot] = unit + 1;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            },
            .agrees = [&](std::uint32_t unit, std::uint32_t slot) {
                ++comparisons;
                require(unit < landed && audit_units[slot] == unit,
                        "Matrix audited a provisional device range using its host replacement");
                return device_audit[slot] == host_audit[slot];
            },
        }};
        const auto report = run(ledger, knowledge, jobs, 1, 1, {}, [&](const Report& scored) {
            for (const auto [job, unit] : scored.repair) host(unit);
            return 0.;
        });
        for (unsigned unit = 0; unit < units; ++unit)
            require(peaks[unit] == unit + 1, "Matrix kept an incorrect peak after a device returned its work");
        require(references == device_claims && comparisons == landed && report.audited == landed &&
                report.disagreed == unsigned(withdraw) && report.repair.size() == (withdraw ? landed : 0u) &&
                report.jobs[0].host_units == units - landed && report.jobs[0].device[0].units == landed &&
                report.jobs[0].audit_lane_seconds >= .004 && ledger.health[0][0].usable != withdraw &&
                knowledge.device[0][0].audits_owed == first_use_audits - landed + unsigned(withdraw),
                "Matrix did not preserve audit snapshots or repair every withdrawn result");
    }
}

void busy_device_preserves_host_service_and_calibration() {
    using namespace assignment;
    Ledger ledger;
    auto& knowledge = ledger.find({6});
    knowledge.solo_unit_seconds[0] = 1e-3;
    auto& cost = knowledge.device[0][0];
    const auto probe_interval = cost.probe_interval;
    ledger.health[0][0].status = "receipt from a previous session";
    bool busy = true;
    bool empty_dispatch = false;
    unsigned attempts = 0;
    std::array<unsigned, 8> scored{};
    const std::array jobs{Job{
        .kind = Kind::energy,
        .units = scored.size(),
        .devices = 1,
        .score = [&](std::uint32_t unit) { ++scored[unit]; },
        .session = [&](unsigned, const Claim& claim, std::string&) -> std::optional<bool> {
            ++attempts;
            if (busy) return std::nullopt;
            if (empty_dispatch) return true;
            for (auto range = claim(8); range.count; range = claim(8))
                for (auto unit = range.first; unit < range.first + range.count; ++unit) ++scored[unit];
            return true;
        },
    }};
    auto report = run(ledger, knowledge, jobs, 1, 1);
    const auto each_once = [&] { return std::ranges::all_of(scored, [](unsigned count) { return count == 1; }); };
    require(attempts == 1 && each_once() && report.jobs[0].host_units == scored.size() &&
            report.gpu_busy_sessions == 1 &&
            report.jobs[0].device[0].sessions == 0 && !cost.warmed && cost.probe_interval == probe_interval &&
            !ledger.health[0][0].rest && ledger.health[0][0].status == "receipt from a previous session",
            "Matrix did not count a busy adapter separately from dispatched work");
    busy = false;
    empty_dispatch = true;
    scored.fill(0);
    report = run(ledger, knowledge, jobs, 1, 1);
    require(attempts == 2 && each_once() && report.gpu_busy_sessions == 0 &&
            report.jobs[0].device[0].sessions == 0 && !cost.warmed,
            "Matrix counted an empty successful adapter session as contention");
    empty_dispatch = false;
    scored.fill(0);
    report = run(ledger, knowledge, jobs, 1, 1);
    require(attempts == 3 && each_once() && report.jobs[0].device[0].units == scored.size() && cost.warmed,
            "Matrix did not reuse a formerly busy adapter when it returned");
}

// Lanes wait each in their own place, so a wake for all of them does not pass
// them through one mutex. No waiting lane may depend on a lane that is busy.
void lanes_wake_from_their_own_places() {
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;
    const auto never = [] { return false; };
    const std::chrono::microseconds long_wait{20'000'000};
    const auto settle = [](const std::atomic<unsigned>& count, unsigned wanted) {
        const auto deadline = Clock::now() + 10s;
        while (count.load() != wanted && Clock::now() < deadline) std::this_thread::sleep_for(200us);
        return count.load() == wanted;
    };
    // One wake reaches every waiting lane, although a third of the lanes
    // never wait and would have been the ones to pass it on.
    {
        constexpr std::size_t lanes = 96;
        Parking parking(lanes);
        std::atomic<unsigned> parked{0}, returned{0};
        std::vector<std::jthread> waiting;
        for (std::size_t lane = 0; lane < lanes; ++lane) {
            if (lane % 3 == 0) continue;
            waiting.emplace_back([&, lane] {
                ++parked;
                parking.wait(lane, long_wait, never);
                ++returned;
            });
        }
        require(settle(parked, 64), "Matrix parking test lanes did not start");
        std::this_thread::sleep_for(20ms);
        parking.wake_all();
        require(settle(returned, 64), "Matrix parking left a waiting lane asleep behind a busy one");
    }
    // A wake from a lane number leaves the lanes below it waiting.
    {
        Parking parking(16);
        std::atomic<unsigned> parked{0}, low{0}, high{0};
        std::vector<std::jthread> waiting;
        for (std::size_t lane = 0; lane < 16; ++lane)
            waiting.emplace_back([&, lane] {
                ++parked;
                parking.wait(lane, long_wait, never);
                ++(lane < 9 ? low : high);
            });
        require(settle(parked, 16), "Matrix parking test lanes did not start");
        std::this_thread::sleep_for(20ms);
        parking.wake_all(9);
        require(settle(high, 7), "Matrix parking did not wake the lanes from a given number");
        std::this_thread::sleep_for(20ms);
        require(low == 0, "Matrix parking woke lanes below the number it was given");
        parking.wake_all();
        require(settle(low, 9), "Matrix parking did not wake the remaining lanes");
    }
    // One wake takes one waiting lane, a second takes another, and a wake
    // with no lane waiting says so.
    {
        Parking parking(8);
        std::atomic<unsigned> parked{0}, returned{0};
        require(!parking.wake_one(0, 8), "Matrix parking reported a wake with no lane waiting");
        std::vector<std::jthread> waiting;
        for (std::size_t lane = 2; lane < 6; ++lane)
            waiting.emplace_back([&, lane] {
                ++parked;
                parking.wait(lane, long_wait, never);
                ++returned;
            });
        require(settle(parked, 4), "Matrix parking test lanes did not start");
        std::this_thread::sleep_for(20ms);
        require(!parking.wake_one(0, 2) && !parking.wake_one(6, 8),
                "Matrix parking woke a lane outside the range it was given");
        require(parking.wake_one(0, 8) && parking.wake_one(0, 8), "Matrix parking found no waiting lane");
        require(settle(returned, 2), "Matrix parking gave two wakes to one lane");
        std::this_thread::sleep_for(20ms);
        require(returned == 2, "Matrix parking woke more lanes than it was asked to");
        require(parking.wake_one(0, 8) && parking.wake_one(0, 8) && settle(returned, 4),
                "Matrix parking did not wake the last waiting lanes");
        require(!parking.wake_one(0, 8), "Matrix parking reported a wake after every lane had returned");
    }
    // A wake that comes before the lane waits is kept for it, and a change
    // of the awaited state needs no wake at all.
    {
        Parking parking(4);
        parking.wake_all();
        auto started = Clock::now();
        parking.wait(1, long_wait, never);
        require(Clock::now() - started < 5s, "Matrix parking lost a wake that came before the wait");
        started = Clock::now();
        parking.wait(1, std::chrono::microseconds(30'000), never);
        require(Clock::now() - started >= 20ms, "Matrix parking returned from a wait that nothing ended");
        started = Clock::now();
        parking.wait(2, long_wait, [] { return true; });
        require(Clock::now() - started < 5s, "Matrix parking slept through a change made before the wait");
    }
    // Many wakes in a row, each of which every lane must see. The lanes
    // loop between waiting and running as those of a round do.
    {
        constexpr unsigned lanes = 24, waves = 400;
        Parking parking(lanes);
        std::atomic<unsigned> wave{0}, seen{0};
        std::atomic<bool> done{false};
        std::vector<std::jthread> looping;
        for (unsigned lane = 0; lane < lanes; ++lane)
            looping.emplace_back([&, lane] {
                unsigned mine = 0;
                while (!done.load()) {
                    parking.wait(lane, long_wait, never);
                    const auto now = wave.load();
                    if (now != mine) {
                        mine = now;
                        ++seen;
                    }
                }
            });
        bool every = true;
        for (unsigned k = 1; k <= waves && every; ++k) {
            seen = 0;
            wave = k;
            parking.wake_all();
            every = settle(seen, lanes);
        }
        done = true;
        parking.wake_all();
        require(every, "Matrix parking lost a wake among many in a row");
    }
}

// The worker pool starts its lanes as a tree. Every job runs once whatever
// the batch size, a full batch has every lane running at the same time, and a
// failed or nested batch leaves the pool usable.
void pool_starts_every_lane() {
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;
    constexpr unsigned lanes = 24;
    EnergySearch pool(Compute::cpu, lanes);
    for (const std::size_t count : {std::size_t(0), std::size_t(1), std::size_t(2), std::size_t(5), std::size_t(lanes),
                                    std::size_t(lanes + 1), std::size_t(1000)}) {
        std::vector<std::atomic<int>> ran(count);
        pool.parallel(count, {}, [&](std::size_t job) { ran[job].fetch_add(1); });
        for (const auto& once : ran) require(once.load() == 1, "Matrix worker pool did not run every job once");
    }
    {
        std::atomic<unsigned> running{0};
        std::atomic<bool> together{false};
        pool.parallel(lanes, {}, [&](std::size_t) {
            ++running;
            const auto deadline = Clock::now() + 10s;
            while (running.load() < lanes && Clock::now() < deadline) std::this_thread::sleep_for(100us);
            if (running.load() == lanes) together = true;
        });
        require(together, "Matrix worker pool did not start every lane for a full batch");
    }
    {
        // Small batches in a row, as the stages of an assignment send them.
        std::atomic<std::uint64_t> sum{0};
        for (unsigned batch = 0; batch < 2000; ++batch)
            pool.parallel(1 + batch % 7, {}, [&](std::size_t job) { sum.fetch_add(job + 1); });
        std::uint64_t expected = 0;
        for (unsigned batch = 0; batch < 2000; ++batch) expected += (1 + batch % 7) * (2 + batch % 7) / 2;
        require(sum == expected, "Matrix worker pool lost or repeated a job among small batches");
    }
    {
        bool nested = false, failed = false;
        try {
            pool.parallel(4, {}, [&](std::size_t) { pool.parallel(2, {}, [](std::size_t) {}); });
        } catch (const std::exception&) {
            nested = true;
        }
        try {
            pool.parallel(64, {}, [](std::size_t job) { if (job == 17) throw std::runtime_error("job failure"); });
        } catch (const std::runtime_error&) {
            failed = true;
        }
        std::atomic<unsigned> after{0};
        pool.parallel(100, {}, [&](std::size_t) { ++after; });
        require(nested, "Matrix worker pool accepted a batch inside a batch");
        require(failed, "Matrix worker pool hid a job's failure");
        require(after == 100, "Matrix worker pool did not recover after a failed batch");
        std::stop_source stop;
        stop.request_stop();
        bool cancelled = false;
        try {
            pool.parallel(8, stop.get_token(), [](std::size_t) {});
        } catch (const std::exception&) {
            cancelled = true;
        }
        require(cancelled, "Matrix worker pool ran a cancelled batch");
    }
}

// A lane with nothing left to take leaves its round. It does not wait for
// the round's end, where it would only be one more lane to wake.
void idle_lanes_leave_their_round() {
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;
    const auto timed = [](assignment::Round& round) {
        std::vector<double> left(round.lanes());
        const auto started = Clock::now();
        {
            std::vector<std::jthread> lanes;
            for (unsigned lane = 0; lane < round.lanes(); ++lane)
                lanes.emplace_back([&, lane] {
                    round.lane(lane);
                    left[lane] = std::chrono::duration<double>(Clock::now() - started).count();
                });
        }
        return left;
    };
    // Host work alone: two long units and eight lanes.
    {
        assignment::Ledger ledger;
        auto& knowledge = ledger.find({61});
        Bench bench(2);
        bench.host_unit = 60ms;
        bench.devices = 0;
        const std::array jobs{bench.job()};
        assignment::Round round(ledger, knowledge, jobs, 8, 0, {});
        const auto left = timed(round);
        const auto report = round.finish();
        require(std::count_if(left.begin(), left.end(), [](double at) { return at < .03; }) >= 5 &&
                report.seconds >= .055 && bench.by_host == 2,
                "Matrix assignment kept lanes without work waiting for the end of a host round");
    }
    // Work that only a device scores. One host lane stays, because its
    // waits are what shows a pause of the whole host.
    {
        assignment::Ledger ledger;
        auto& knowledge = ledger.find({62});
        Bench bench(256);
        bench.host = false;
        bench.device_unit = 300us;
        bench.device_tile = 1ms;
        const std::array jobs{bench.job()};
        assignment::Round round(ledger, knowledge, jobs, 8, 1, {});
        const auto left = timed(round);
        const auto report = round.finish();
        const double end = *std::max_element(left.begin(), left.end());
        require(end >= .05 && left[1] >= .5 * end &&
                std::count_if(left.begin() + 2, left.end(), [&](double at) { return at < .5 * end; }) >= 5 &&
                bench.by_device[0] == 256 && report.jobs[0].error.empty(),
                "Matrix assignment kept lanes waiting on work that only a device scores");
    }
}

// A unit is not divisible among lanes. A job's last units go to the device
// when it finishes them within the time one lane needs for one.
void last_units_go_to_the_faster_finisher() {
    using namespace std::chrono_literals;
    // The host lanes are busy with long units of their own when the device
    // comes back for the last few of the shared job. Divided among sixteen
    // lanes those few look finished at once, and the device used to leave
    // them for lanes that were not free.
    {
        assignment::Ledger ledger;
        auto& knowledge = ledger.find({71});
        Bench own(15), shared(53, assignment::Kind::coherent);
        own.host_unit = 12ms;
        own.devices = 0;
        shared.host_unit = 6ms;
        shared.device_unit = 20us;
        shared.device_tile = 600us;
        shared.capacity = 16;
        unsigned by_host = 0;
        double seconds = 0.;
        for (unsigned round = 0; round < 40; ++round) {
            own.clear();
            shared.clear();
            const std::array jobs{own.job(), shared.job()};
            const auto report = run(ledger, knowledge, jobs, 16, 1);
            require(own.each_once() && shared.each_once(), "Matrix assignment did not score every unit once");
            if (round >= 30) {
                by_host += shared.by_host;
                seconds += report.seconds;
            }
        }
        require(by_host <= 10 && seconds < 10 * .0165,
                "Matrix assignment left a job's last units to lanes that could not finish them sooner");
    }
    // The host lanes come free shortly before the device's tile is due. A
    // lane that began a unit then would hold the round for a whole unit's
    // time, and the device takes the rest in a fraction of it.
    const auto tail = [](unsigned shape, int stall_every, std::uint32_t& by_host, double& seconds) {
        assignment::Ledger ledger;
        auto& knowledge = ledger.find({shape});
        Bench bench(64, assignment::Kind::coherent);
        bench.host_unit = 14ms;
        bench.device_unit = 80us;
        bench.device_tile = 4ms;
        bench.capacity = 16;
        for (unsigned round = 0; round < 36; ++round) {
            bench.clear();
            bench.stall_every = round >= 26 ? stall_every : 0;
            bench.tiles_run = 0;
            const std::array jobs{bench.job()};
            const auto report = run(ledger, knowledge, jobs, 9, 1);
            require(bench.each_once(), "Matrix assignment did not score every unit once");
            if (round >= 26) {
                by_host += bench.by_host;
                seconds += report.seconds;
            }
        }
    };
    {
        // Eight lanes take a unit each at once. The device's third tile is
        // due about 15.8 ms into the round, and the lanes are free at 14.
        std::uint32_t by_host = 0;
        double seconds = 0.;
        tail(72, 0, by_host, seconds);
        require(by_host <= 10 * 8 + 12 && seconds < 10 * .026,
                "Matrix assignment began units that a device in session would have finished sooner");
    }
    {
        // The tile the lanes wait for is late by several times its length.
        // The round cannot end before it returns. Whether the device then
        // takes the rest or leaves it, the lanes lose no more than one
        // unit's time beyond that.
        std::uint32_t by_host = 0;
        double seconds = 0.;
        tail(73, 3, by_host, seconds);
        require(seconds < 10 * .062, "Matrix assignment lost more than a unit's time to a late device");
    }
}

void concurrent_cases_rotate_equivalent_vulkan_adapters() {
    std::vector<MatrixVulkanAdapter> adapters{
        {.index = 0, .name = "matching discrete", .local_bytes = 16},
        {.index = 1, .name = "matching discrete", .local_bytes = 16},
        {.index = 2, .name = "matching discrete", .local_bytes = 16},
        {.index = 3, .name = "different discrete", .local_bytes = 16},
        {.index = 4, .name = "matching discrete", .integrated = true, .local_bytes = 16},
    };
    const auto verify_order = [&](unsigned case_index, const std::array<unsigned, 5>& expected) {
        auto order = adapters;
        rotate_vulkan_adapters(order, case_index);
        require(std::ranges::equal(order, expected, {}, &MatrixVulkanAdapter::index),
                "Matrix suite did not rotate adapters within equivalent hardware");
    };
    verify_order(0, {0, 1, 2, 3, 4});
    verify_order(1, {1, 2, 0, 3, 4});
    verify_order(2, {2, 0, 1, 3, 4});
    verify_order(3, {0, 1, 2, 3, 4});
}

} // namespace

int main() {
    try {
        keyed_placement_tail_measures_conditional_consistency();
        concurrent_cases_rotate_equivalent_vulkan_adapters();
        lanes_wake_from_their_own_places();
        last_units_go_to_the_faster_finisher();
        pool_starts_every_lane();
        idle_lanes_leave_their_round();
        assignment_claims_and_costs();
        assignment_rounds_share_work();
        assignment_rounds_survive_failures();
        post_dispatch_service_cost_reverses_optional_device_gain();
        narrower_scoring_shape_reuses_measured_host_estimates();
        mandatory_job_preserves_optional_calibration();
        late_device_only_failure_restores_both_ranges();
        required_coherent_audits_preserve_device_ownership();
        failed_device_audits_only_count_committed_results();
        busy_device_preserves_host_service_and_calibration();
        energy_shift_runs_match_host_scores();
        shared_rolling_band_matches_shifted_rows();
        coherent_shift_runs_match_host_scores();
        clock_aperture_matches_scalar_interpolation();
        rolling_carrier_maxima_match_complete_position_scan();
        grouped_carrier_corrections_match_scalar_power();
        rolling_power_checkpoints_match_across_batches();
        rolling_history_uses_the_supplied_workspace();
        gpu_rolling_projection_assembles_fragmented_checkpoints();
        std::cout << "Matrix assignment tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
