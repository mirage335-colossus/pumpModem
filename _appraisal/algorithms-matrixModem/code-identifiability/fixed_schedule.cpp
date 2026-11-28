// Use the research prototype's actual schedule, without copying its generator.
#define main sub9_monte_carlo_main
#include "../sub9-fsk-rate/coherent_block_mc.cpp"
#undef main

#include <cassert>
#include <set>
#include <string_view>
#include <utility>

constexpr int tones_per_hop = 2;

static std::vector<int> retained_tones(int tone_count, int first_erased, int lost) {
    std::vector<int> keep;
    for (int tone = 0; tone < tone_count; ++tone) {
        const int hop = tone / tones_per_hop;
        if (hop < first_erased || hop >= first_erased + lost) keep.push_back(tone);
    }
    return keep;
}

static int distinct_messages(const Keyed& schedule, const std::vector<int>& keep) {
    std::set<std::vector<uint8_t>> seen;
    for (int msg = 0; msg < NMSG; ++msg) {
        std::vector<uint8_t> labels;
        for (int t : keep) {
            labels.push_back(schedule.pos[msg * schedule.nt + t]);
        }
        seen.insert(std::move(labels));
    }
    return static_cast<int>(seen.size());
}

static void report_distances(const Keyed& schedule, int hops) {
    int min_distance = hops, min_span = hops;
    for (int left = 0; left < NMSG; ++left) {
        for (int right = left + 1; right < NMSG; ++right) {
            int distance = 0, first = hops, last = -1;
            for (int hop = 0; hop < hops; ++hop) {
                const int a = left * schedule.nt + 2 * hop;
                const int b = right * schedule.nt + 2 * hop;
                if (schedule.pos[a] != schedule.pos[b] || schedule.pos[a + 1] != schedule.pos[b + 1]) {
                    ++distance;
                    first = std::min(first, hop);
                    last = hop;
                }
            }
            min_distance = std::min(min_distance, distance);
            min_span = std::min(min_span, distance == 0 ? 0 : last - first + 1);
        }
    }
    std::printf("  minimum differing hops / minimum containing span: %d / %d\n", min_distance, min_span);
}

static bool check_short_hop_schedules() {
    bool all_distinct = true;
    for (int copies : {1, 2}) {
        const Format format{'x', "HF injective labels", 0, 1, 256, copies};
        const int hops = NSYM * copies / tones_per_hop;
        std::printf("L=%d: %d tones, %d two-tone hops, %.2f s\n",
                    copies, NSYM * copies, hops, hops * 0.4);
        for (unsigned seed = 1; seed <= 4; ++seed) {
            const Keyed schedule(format, seed, false);
            const int distinct = distinct_messages(schedule, retained_tones(schedule.nt, 0, 0));
            std::printf("seed %u: %d of %d distinct 10-bit words\n", seed, distinct, NMSG);
            report_distances(schedule, hops);
            all_distinct &= distinct == NMSG;
        }
    }
    return all_distinct;
}

int main(int argc, char** argv) {
    const Format format{'x', "P16 L2", 3, 8, 16, 2};
    constexpr int hops = 32;
    if (argc == 2 && std::string_view(argv[1]) == "--short-hop-checks") {
        return check_short_hop_schedules() ? 0 : 1;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--interleaving-example") {
        constexpr int first_erased = 8, lost = 16;
        const Keyed schedule(format, 2, false);
        assert(schedule.nt == hops * tones_per_hop);
        const int distinct = distinct_messages(
            schedule, retained_tones(schedule.nt, first_erased, lost));
        if (distinct != NMSG) {
            std::fprintf(stderr, "Interleaving example retained only %d distinct words\n", distinct);
            return 1;
        }
        std::printf("# distinct_words=%d\nslot,hop,symbol,erased\n", distinct);
        for (int tone = 0; tone < schedule.nt; ++tone) {
            const int hop = tone / tones_per_hop;
            const bool erased = hop >= first_erased && hop < first_erased + lost;
            std::printf("%d,%d,%d,%d\n", tone, hop, schedule.symof[tone], int(erased));
        }
        return 0;
    }
    if (argc != 1) return 2;
    for (unsigned seed = 1; seed <= 4; ++seed) {
        const Keyed schedule(format, seed, false);
        assert(schedule.nt == hops * tones_per_hop);
        std::printf("seed %u: distinct 10-bit messages\n", seed);
        for (int lost : {0, 16, 28, 31}) {
            int lowest = NMSG, highest = 0;
            const int starts = lost == 0 ? 1 : hops - lost + 1;
            for (int start = 0; start < starts; ++start) {
                int count = distinct_messages(schedule, retained_tones(schedule.nt, start, lost));
                lowest = std::min(lowest, count);
                highest = std::max(highest, count);
            }
            std::printf("  %2d consecutive hops erased: %d..%d\n", lost, lowest, highest);
        }
        std::vector<int> first, second;
        for (int t = 0; t < schedule.nt; ++t) {
            if (schedule.symof[t] == 0) first.push_back(t);
            if (schedule.symof[t] == 1) second.push_back(t);
        }
        assert(first.size() == 2 && second.size() == 2);
        std::printf("  two tones from one / two symbols: %d / %d\n",
                    distinct_messages(schedule, first),
                    distinct_messages(schedule, {first.front(), second.front()}));
        report_distances(schedule, hops);
    }
}
