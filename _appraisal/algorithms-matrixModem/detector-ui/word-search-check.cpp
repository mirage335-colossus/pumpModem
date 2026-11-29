#include "word-search-check.hpp"

#include "blind-data-search.hpp"
#include "word-search.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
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

Fixture varied_scores() {
    Fixture result(7, 3, -11, 13);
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
    if (!exercise(varied_fixture, reference(varied_fixture), gpu.get())) return 1;

    if (gpu) {
        std::printf("Matrix word search CPU and GPU parity passed on %s\n", gpu->device_name().c_str());
        return 0;
    }
    if (!check(!diagnostic.empty(), "unavailable GPU reported without a reason")) return 1;
    std::printf("Matrix word search CPU parity passed. GPU unavailable: %s\n", diagnostic.c_str());
    return require_gpu ? 1 : 0;
}

} // namespace matrix_detector_mockup
