#include "word-search-check.hpp"

#include "blind-data-search.hpp"
#include "word-search.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace matrix_detector_mockup {
namespace {

constexpr std::size_t words = 1024;
constexpr std::size_t tones = 64;
constexpr std::size_t bins = 1024;
constexpr std::size_t rows_per_tone = 4;
constexpr std::size_t mask_bits = 32;
constexpr std::array<std::size_t, 17> tied_words{
    0, 31, 32, 33, 63, 64, 127, 128, 255, 256, 511, 512, 767, 768, 991, 992, 1023,
};

struct Fixture {
    std::size_t starts;
    int minimum_shift;
    int maximum_shift;
    std::vector<BlindPowerRow> power;
    std::vector<BlindToneMap> maps;

    Fixture(std::size_t start_count, std::size_t map_count, int minimum, int maximum)
        : starts(start_count), minimum_shift(minimum), maximum_shift(maximum),
          power(starts + (tones - 1) * rows_per_tone), maps(map_count) {}

    BlindWordBatch batch() const {
        return {power, maps, starts, minimum_shift, maximum_shift};
    }

    std::size_t shift_count() const {
        return static_cast<std::size_t>(maximum_shift - minimum_shift + 1);
    }

    std::size_t task_count() const {
        return starts * maps.size() * shift_count();
    }

    std::size_t index(std::size_t start, std::size_t map, int shift) const {
        return (start * maps.size() + map) * shift_count() + static_cast<std::size_t>(shift - minimum_shift);
    }
};

void set_bit(BlindWordMaximum& maximum, std::size_t word) {
    maximum.ties[word / mask_bits] |= std::uint32_t{1} << (word % mask_bits);
}

bool check(bool condition, const char* message) {
    if (!condition) std::fprintf(stderr, "Matrix word search: %s\n", message);
    return condition;
}

Fixture plateaus() {
    Fixture result(4, 2, -3, 4);
    for (std::size_t tone = 0; tone < tones; ++tone) {
        auto& first_map = result.maps[0].bins[tone];
        auto& second_map = result.maps[1].bins[tone];
        first_map.fill(400);
        second_map.fill(222);
        for (auto word : tied_words) {
            first_map[word] = 0;
            second_map[word] = 511;
        }
        first_map[33] = 1;
        first_map[34] = 2;
        // The small terms are half an ULP at 8.0. The production tone order
        // rounds away each term individually, while reassociation breaks the tie.
        auto& exact = result.power[tone * rows_per_tone].capped;
        exact[0] = tone == 0 ? 8.f : 0x1p-21f;
        exact[2] = tone == 0 ? 8.f : 0.f;
        exact[4] = tone == 0 ? std::nextafter(8.f, 0.f) : 0.f;
        // Start 1 deliberately keeps a plateau over every word.
        result.power[2 + tone * rows_per_tone].capped[0] = 7.f;
        result.power[3 + tone * rows_per_tone].capped[1023] = 6.f;
    }
    return result;
}

Fixture varied_scores(std::size_t starts = 7, std::size_t maps = 3, int minimum = -11, int maximum = 13) {
    Fixture result(starts, maps, minimum, maximum);
    for (std::size_t ordinal = 0; ordinal < result.maps.size(); ++ordinal) {
        for (std::size_t tone = 0; tone < tones; ++tone) {
            for (std::size_t word = 0; word < words; ++word) {
                result.maps[ordinal].bins[tone][word] =
                    static_cast<std::uint16_t>((word * 29 + (word / 64) * 19 + tone * 37 + ordinal * 211) % (bins / 2));
            }
        }
    }
    std::uint32_t state = 0xe0f42033U;
    for (auto& row : result.power) {
        for (auto& value : row.capped) {
            state = state * 1664525U + 1013904223U;
            value = static_cast<float>(state >> 22) * 0x1p-7f;
        }
    }
    return result;
}

std::vector<BlindWordMaximum> reference(const Fixture& fixture) {
    std::vector<BlindWordMaximum> expected(fixture.task_count());
    for (std::size_t start = 0; start < fixture.starts; ++start) {
        for (std::size_t ordinal = 0; ordinal < fixture.maps.size(); ++ordinal) {
            for (int shift = fixture.minimum_shift; shift <= fixture.maximum_shift; ++shift) {
                auto& best = expected[fixture.index(start, ordinal, shift)];
                best.capped = -std::numeric_limits<float>::infinity();
                for (std::size_t word = 0; word < words; ++word) {
                    float total = 0.f;
                    for (std::size_t tone = 0; tone < tones; ++tone) {
                        const int bin = 2 * fixture.maps[ordinal].bins[tone][word] + shift;
                        const auto wrapped = static_cast<std::size_t>(bin + static_cast<int>(bins)) % bins;
                        total += fixture.power[start + tone * rows_per_tone].capped[wrapped];
                    }
                    if (total > best.capped) best = BlindWordMaximum{.capped = total};
                    if (total == best.capped) set_bit(best, word);
                }
            }
        }
    }
    return expected;
}

bool check_plateau_reference(const Fixture& fixture, std::span<const BlindWordMaximum> expected) {
    BlindWordMaximum selected{.capped = 8.f};
    for (auto word : tied_words) set_bit(selected, word);
    auto matches = [&](std::size_t start, std::size_t map, int shift, float capped,
                       const std::array<std::uint32_t, 32>& ties) {
        const auto& actual = expected[fixture.index(start, map, shift)];
        return actual.capped == capped && actual.ties == ties;
    };
    std::array<std::uint32_t, 32> all;
    all.fill(std::numeric_limits<std::uint32_t>::max());
    BlindWordMaximum negative = selected;
    negative.ties[33 / mask_bits] &= ~(std::uint32_t{1} << (33 % mask_bits));
    return check(matches(0, 0, 0, 8.f, selected.ties), "reference rejected the rounding-sensitive plateau")
        && check(matches(1, 0, 0, 0.f, all), "reference rejected the full zero plateau")
        && check(matches(2, 1, 2, 7.f * tones, selected.ties), "reference missed positive bin wrap")
        && check(matches(3, 0, -1, 6.f * tones, negative.ties), "reference missed negative bin wrap");
}

bool equal(const char* route, std::span<const BlindWordMaximum> expected, std::span<const BlindWordMaximum> actual) {
    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (expected[i].capped == actual[i].capped && expected[i].ties == actual[i].ties) continue;
        std::fprintf(stderr, "Matrix word search %s task %zu: expected max %.9g, got %.9g%s\n",
                     route, i, expected[i].capped, actual[i].capped,
                     expected[i].ties == actual[i].ties ? "" : " with a different tie mask");
        return false;
    }
    return true;
}

bool gpu_range(BlindWordGpu& gpu, const BlindWordBatch& batch, std::size_t first,
               std::span<BlindWordMaximum> actual) {
    std::string error;
    if (!gpu.score(batch, first, actual, error)) return check(false, error.c_str());
    return true;
}

bool expect_payload(const BlindWordGpuIo& measured, std::size_t starts, std::size_t tasks, std::size_t map_bytes) {
    const auto row_bytes = (starts + (tones - 1) * std::min(starts, rows_per_tone)) * bins * sizeof(float);
    const auto result_bytes = tasks * sizeof(BlindWordMaximum);
    if (measured.row_bytes == row_bytes && measured.map_bytes == map_bytes && measured.result_bytes == result_bytes)
        return true;
    std::fprintf(stderr, "Matrix Vulkan payload rows/maps/results expected %zu/%zu/%zu, measured %" PRIu64
                         "/%" PRIu64 "/%" PRIu64 " bytes\n",
                 row_bytes, map_bytes, result_bytes, measured.row_bytes, measured.map_bytes, measured.result_bytes);
    return false;
}

bool exercise_gpu_inputs(BlindWordGpu& gpu, const Fixture& fixture, std::span<const BlindWordMaximum> expected) {
    const auto bank = std::make_shared<const BlindToneBank>(fixture.maps);
    auto resident = fixture.batch();
    resident.maps = bank->maps();
    resident.map_bank = bank;
    const auto first = fixture.index(1, 1, fixture.minimum_shift + 2);
    const auto check_range = [&](const BlindWordBatch& batch, std::size_t starts, std::size_t map_bytes) {
        const auto end = fixture.index(starts, fixture.maps.size() - 1, fixture.maximum_shift - 2) + 1;
        std::vector<BlindWordMaximum> actual(end - first);
        return gpu_range(gpu, batch, first, actual)
            && equal("Vulkan compact range", expected.subspan(first, actual.size()), actual)
            && expect_payload(gpu.last_io(), starts, actual.size(), map_bytes);
    };
    const auto map_bytes = resident.maps.size_bytes();
    // Exercise every row stride and a full-width stride with a start prefix
    // omitted. The ranges begin and end partway through frequency lists.
    for (std::size_t starts = 1; starts <= 5; ++starts) {
        // The untagged test always stages maps, independently of buffer growth.
        if (!check_range(fixture.batch(), starts, map_bytes)) return false;
    }
    if (!check_range(resident, 5, map_bytes) || !check_range(resident, 5, 0)) return false;

    // The same map memory can be used without a residency promise. A subsequent
    // tagged call must restore the association before it reuses the buffer.
    auto untagged = resident;
    untagged.map_bank.reset();
    if (!check_range(untagged, 5, map_bytes) || !check_range(resident, 5, map_bytes)) return false;
    auto foreign = fixture.batch();
    foreign.map_bank = bank;
    if (!check_range(foreign, 5, map_bytes) || !check_range(resident, 5, map_bytes)) return false;

    const auto check_bank = [&](const BlindWordBatch& batch, std::size_t upload_bytes) {
        std::array<BlindWordMaximum, 12> expected_prefix{}, actual_prefix{};
        score_blind_words_cpu(batch, 1, expected_prefix);
        return gpu_range(gpu, batch, 1, actual_prefix)
            && equal("Vulkan map upload", expected_prefix, actual_prefix)
            && expect_payload(gpu.last_io(), 1, actual_prefix.size(), upload_bytes);
    };
    auto shortened = resident;
    shortened.maps = resident.maps.first(resident.maps.size() - 1);
    if (!check_bank(shortened, shortened.maps.size_bytes()) || !check_range(resident, 5, map_bytes)) return false;

    // A changed bank of the same size needs a fresh upload on the existing
    // allocation. Growing capacity also invalidates the previous bank.
    auto changed = fixture.maps;
    std::swap(changed.front(), changed.back());
    auto replacement = resident;
    replacement.map_bank = std::make_shared<const BlindToneBank>(changed);
    replacement.maps = replacement.map_bank->maps();
    if (!check_bank(replacement, map_bytes) || !check_bank(replacement, 0)) return false;

    // Different bank objects can share one lifetime owner. Matching only
    // the shared_ptr control block would mistake the second map for a hit.
    struct BankPair { BlindToneBank original, revised; };
    const auto shared_owner = std::make_shared<const BankPair>(
        BankPair{BlindToneBank(fixture.maps), BlindToneBank(changed)});
    for (const auto* entry : {&shared_owner->original, &shared_owner->revised}) {
        replacement.map_bank = std::shared_ptr<const BlindToneBank>(shared_owner, entry);
        replacement.maps = entry->maps();
        if (!check_bank(replacement, map_bytes) || !check_bank(replacement, 0)) return false;
    }

    changed.push_back(changed.front());
    replacement.map_bank = std::make_shared<const BlindToneBank>(std::move(changed));
    replacement.maps = replacement.map_bank->maps();
    if (!check_bank(replacement, replacement.maps.size_bytes()) || !check_bank(replacement, 0)) return false;
    return check_range(resident, 5, map_bytes) && check_range(resident, 5, 0);
}

bool exercise_refinement(const Fixture& fixture, std::span<const BlindWordMaximum> expected) {
    const auto task = fixture.index(0, 0, 0);
    auto shortlist = expected[task];
    shortlist.capped = 7.999f;
    set_bit(shortlist, 34); // Within one host float ULP of the plateau.
    refine_blind_word_maximum(fixture.batch(), task, shortlist);
    return equal("host shortlist refinement", expected.subspan(task, 1), std::span(&shortlist, 1));
}

bool exercise(const Fixture& fixture, std::span<const BlindWordMaximum> expected, BlindWordGpu* gpu) {
    const auto batch = fixture.batch();
    std::vector<BlindWordMaximum> actual(expected.size());
    score_blind_words_cpu(batch, 0, actual);
    if (!equal("CPU", expected, actual)) return false;

    actual.assign(expected.size(), {});
    auto result = std::span(actual);
    std::size_t offset = 0;
    for (const auto chunk : {1u, 17u, 13u, 31u}) {
        const auto count = std::min<std::size_t>(chunk, result.size() - offset);
        score_blind_words_cpu(batch, offset, result.subspan(offset, count));
        offset += count;
    }
    score_blind_words_cpu(batch, offset, result.subspan(offset));
    if (!equal("CPU partial ranges", expected, actual)) return false;
    if (!gpu) return true;

    actual.assign(expected.size(), {});
    if (!gpu_range(*gpu, batch, 0, actual)) return false;
    if (!equal("GPU", expected, actual)) return false;

    actual.assign(expected.size(), {});
    result = actual;
    // Nonzero GPU offsets cross CFO, ordinal, and timing boundaries. CPU and
    // GPU slices are checked against one independent ordered reference.
    score_blind_words_cpu(batch, 0, result.first(1));
    const auto split = result.size() / 2 + 1;
    if (!gpu_range(*gpu, batch, 1, result.subspan(1, split - 1))) return false;
    score_blind_words_cpu(batch, split, result.subspan(split, result.size() - split - 1));
    if (!gpu_range(*gpu, batch, result.size() - 1, result.last(1))) return false;
    return equal("mixed CPU/GPU ranges", expected, actual);
}

bool exercise_routes(const Fixture& fixture, std::span<const BlindWordMaximum> expected, bool has_gpu) {
    const auto batch = fixture.batch();
    std::vector<BlindWordMaximum> actual(expected.size());
    const auto check_route = [&](BlindCompute mode, const char* name) {
        BlindWordSearch search(mode, nullptr);
        if (!search.failure().empty()) return check(false, search.failure().c_str());
        std::fill(actual.begin(), actual.end(), BlindWordMaximum{.capped = -1.f});
        if (!search.score(batch, actual)) return check(false, search.failure().c_str());
        return equal(name, expected, actual);
    };
    if (!check_route(BlindCompute::Cpu, "forced CPU")) return false;
    if (!check_route(BlindCompute::Automatic, "automatic")) return false;
    if (has_gpu) return check_route(BlindCompute::Vulkan, "forced GPU");

    BlindWordSearch forced(BlindCompute::Vulkan, nullptr);
    return check(!forced.score(batch, actual), "forced GPU silently scored on the CPU")
        && check(!forced.failure().empty(), "forced GPU failure lacked a reason");
}

} // namespace

int check_word_search(bool require_gpu) {
    std::string diagnostic;
    const auto gpu = make_blind_word_gpu(diagnostic);
    const auto plateaus_fixture = plateaus();
    const auto expected = reference(plateaus_fixture);
    if (!check_plateau_reference(plateaus_fixture, expected)
        || !exercise_refinement(plateaus_fixture, expected)
        || !exercise(plateaus_fixture, expected, gpu.get())
        || !exercise_routes(plateaus_fixture, expected, gpu != nullptr)) return 1;
    const auto varied_fixture = varied_scores();
    const auto varied_expected = reference(varied_fixture);
    if (!exercise(varied_fixture, varied_expected, gpu.get())) return 1;

    if (gpu) {
        if (!exercise_gpu_inputs(*gpu, varied_fixture, varied_expected)) return 1;
        std::printf("Matrix word search CPU and GPU parity passed on %s\n", gpu->device_name().c_str());
        return 0;
    }
    if (!check(!diagnostic.empty(), "unavailable GPU reported without a reason")) return 1;
    std::printf("Matrix word search CPU parity passed. GPU unavailable: %s\n", diagnostic.c_str());
    return require_gpu ? 1 : 0;
}

int measure_word_search_bandwidth(std::optional<bool> route) {
    using Clock = std::chrono::steady_clock;
    std::string diagnostic;
    const auto gpu = make_blind_word_gpu(diagnostic);
    if (!gpu) {
        check(false, diagnostic.c_str());
        return 1;
    }
    // Match the wide coarse group in the complete receiver check. Pseudo-random
    // tone maps deliberately avoid the correlated addresses of the parity test.
    constexpr std::size_t starts = 16, maps = 32, calls = 3;
    auto fixture = varied_scores(starts, maps, -6, 6);
    std::uint32_t random = 0x197f3771U;
    for (auto& map : fixture.maps) {
        for (auto& tone : map.bins) {
            for (auto& bin : tone) {
                random = random * 1664525U + 1013904223U;
                bin = static_cast<std::uint16_t>(random >> 23);
            }
        }
    }
    const auto bank = std::make_shared<const BlindToneBank>(std::move(fixture.maps));
    auto staged = fixture.batch();
    staged.maps = bank->maps();
    auto resident = staged;
    resident.map_bank = bank;
    const auto map_bytes = staged.maps.size_bytes();
    const auto tasks = starts * maps * fixture.shift_count();
    std::vector<BlindWordMaximum> expected(tasks), actual(tasks);
    score_blind_words_cpu(staged, 0, expected);

    const auto cold_start = Clock::now();
    if (!gpu_range(*gpu, resident, 0, actual)) return 1;
    const auto cold_wall = std::chrono::duration<double>(Clock::now() - cold_start).count();
    const auto cold = gpu->last_io();
    if (!expect_payload(cold, starts, tasks, map_bytes) || !equal("cold Vulkan", expected, actual)) return 1;
    std::printf("Matrix bandwidth GPU %s, starts=%zu maps=%zu shifts=%zu tasks=%zu\n",
                gpu->device_name().c_str(), starts, maps, fixture.shift_count(), tasks);
    std::printf("Vulkan memory %s\n", gpu->memory_placement().c_str());
    std::printf("First score including buffer allocation wall=%.6fs row-write=%" PRIu64 " map-write=%" PRIu64
                " result-read=%" PRIu64 " logical bytes\n", cold_wall, cold.row_bytes, cold.map_bytes, cold.result_bytes);

    // The matched ABBA branches use a per-arm tagged prime. The single-route
    // runs issue the same two tagged warmup scores before 18 measured scores
    // so an external traffic counter can compare whole process totals.
    constexpr std::array order{false, true, true, false};
    if (route && !gpu_range(*gpu, resident, 0, actual)) return 1;
    for (unsigned block = 1; block <= 3; ++block) {
        const auto arms = route ? order.size() / 2 : order.size();
        for (std::size_t arm = 0; arm < arms; ++arm) {
            if (!route && !gpu_range(*gpu, resident, 0, actual)) return 1;
            const auto use_resident = route.value_or(order[arm]);
            const auto& batch = use_resident ? resident : staged;
            double wall = 0., command = 0.;
            unsigned timed_commands = 0;
            BlindWordGpuIo total;
            for (std::size_t call = 0; call < calls; ++call) {
                const auto started = Clock::now();
                if (!gpu_range(*gpu, batch, 0, actual)) return 1;
                wall += std::chrono::duration<double>(Clock::now() - started).count();
                const auto io = gpu->last_io();
                if (const auto elapsed = gpu->last_device_command_seconds()) {
                    command += *elapsed;
                    ++timed_commands;
                }
                if (!expect_payload(io, starts, tasks, use_resident ? 0 : map_bytes)
                    || !equal("timed Vulkan", expected, actual)) return 1;
                total.row_bytes += io.row_bytes;
                total.map_bytes += io.map_bytes;
                total.result_bytes += io.result_bytes;
                total.upload_seconds += io.upload_seconds;
                total.readback_seconds += io.readback_seconds;
                total.refine_seconds += io.refine_seconds;
            }
            std::printf("block=%u route=%s calls=%zu wall=%.6fs upload=%.6fs readback=%.6fs refine=%.6fs "
                        "command=%.6fs (%u timed) row-write=%" PRIu64 " map-write=%" PRIu64 " result-read=%" PRIu64
                        " logical bytes\n", block, use_resident ? "resident" : "upload", calls, wall,
                        total.upload_seconds, total.readback_seconds, total.refine_seconds, command, timed_commands,
                        total.row_bytes, total.map_bytes, total.result_bytes);
        }
    }
    return 0;
}

} // namespace matrix_detector_mockup
