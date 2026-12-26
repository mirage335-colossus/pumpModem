// THEORETICAL CALCULATION (research material; not modem code).
//
// Question: when the path switches at random between a clear and an obstructed
// state, how often does a whole message arrive, as a function of
//   * how many clear/obstructed cycles fit into the message,
//   * the share of time obstructed and how deep the obstruction is,
//   * the margin in dB, and
//   * the layout: every word contiguous ("one"), the present groups of at most
//     seven words ("seven"), every word spread evenly over the whole message
//     ("whole", hypothetical), and an outer erasure code over whole words that
//     recovers the message from any k of n words (maximum distance separable,
//     hypothetical), combined with "one" or "seven"?
//
// Model and assumptions (all idealised):
//   * Two-state process, exponential durations, stationary start. In the
//     obstructed state the signal power is multiplied by `depth` (0 = lost).
//   * A word is received when the average power factor over the time its tones
//     occupy is at least 10^(-m/10), m being the margin its energy allows
//     (word_energy_rule.cpp: only the retained energy matters). The threshold is
//     hard; a real word error curve falls from 0.5 to 1e-3 over about 2.2 to 2.9 dB.
//   * Spreading inside a span is perfectly even (continuous time).
//   * Equal airtime and equal transmitted energy for every scheme. An outer code
//     of rate R sends k/R words in the same time, so each word has R times the
//     energy and its margin is M + 10 log10(R).
//   * Acquisition, timing and the detection of the end of the message are ideal.
//
// Build:  g++ -O2 -std=c++17 -fopenmp outage_span.cpp -o outage_span
// Run:    ./outage_span > outage_span.out.txt

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include <omp.h>

struct Group { std::size_t first; unsigned depth; };
static Group mfsk_group(std::size_t data_words, std::size_t word, unsigned d) { // present rule, copied
    if (d == 1) return {word, 1};
    if (data_words <= d) return {0, unsigned(data_words)};
    const unsigned tail = unsigned(data_words % d);
    const std::size_t start = data_words - tail - d;
    if (!tail || word < start) return {word - word % d, d};
    const unsigned left = d == 2 ? 2u : (d + tail) / 2;
    if (word < start + left) return {start, left};
    return {start + left, d + tail - left};
}

struct Scheme { const char* name; unsigned cap; double rate; }; // cap 0 = whole message

// Clear time in [0, t) for a realisation given as sorted switch instants.
struct Path {
    std::vector<double> edge; // edge[0] = 0, state alternates, starts clear when first_clear
    bool first_clear;
    std::vector<double> clear_before; // clear time before each edge
    double clear(double t) const {
        const std::size_t i = std::upper_bound(edge.begin(), edge.end(), t) - edge.begin() - 1;
        const bool is_clear = (i % 2 == 0) == first_clear;
        return clear_before[i] + (is_clear ? t - edge[i] : 0.);
    }
};

int main() {
    const std::vector<Scheme> schemes{{"one", 1, 1.},          {"seven", 7, 1.},        {"whole", 0, 1.},
                                      {"one+code 1/2", 1, .5}, {"seven+code 1/2", 7, .5}, {"one+code 3/4", 1, .75},
                                      {"seven+code 3/4", 7, .75}};
    const int trials = 40000;
    std::printf("THEORETICAL CALCULATION: probability that a whole message arrives through random obstruction\n");
    std::printf("Two-state path, exponential durations, hard energy threshold per word, ideal acquisition. %d trials per cell\n", trials);
    std::printf("(two standard errors at most 0.005). 'cycles' = mean number of clear+obstructed cycles during the message.\n");
    std::printf("'limit' = the most any layout or code can deliver with this margin: the probability that the message as a\n");
    std::printf("whole kept at least 10^(-M/10) of its energy.\n\n");

    for (const std::size_t info_words : {std::size_t(12), std::size_t(48)}) {
        for (const double depth_db : {300., 10.}) {
            const double depth = depth_db > 200 ? 0. : std::pow(10., -depth_db / 10);
            std::printf("Message of %zu information words; obstructed state %s\n", info_words,
                        depth_db > 200 ? "loses the signal entirely" : "attenuates by 10 dB");
            std::printf("%6s %7s %8s", "M dB", "share", "cycles");
            for (const auto& s : schemes) std::printf(" %15s", s.name);
            std::printf(" %8s\n", "limit");
            for (const double margin_db : {3., 6., 13.})
                for (const double share : {0.2, 0.5})
                    for (const double cycles : {0.3, 1., 3., 10., 30., 100.}) {
                        const double mean_bad = share / cycles, mean_clear = (1 - share) / cycles;
                        std::vector<long> delivered(schemes.size() + 1, 0);
#pragma omp parallel
                        {
                            std::vector<long> local(schemes.size() + 1, 0);
                            std::mt19937_64 rng(977 * (omp_get_thread_num() + 1) + 20261226);
                            std::uniform_real_distribution<double> uniform(0., 1.);
                            std::exponential_distribution<double> unit(1.);
#pragma omp for schedule(static)
                            for (int t = 0; t < trials; ++t) {
                                Path path;
                                path.first_clear = uniform(rng) >= share;
                                path.edge.push_back(0.);
                                path.clear_before.push_back(0.);
                                bool clear = path.first_clear;
                                double at = 0., clear_time = 0.;
                                while (at < 1.) {
                                    const double span = unit(rng) * (clear ? mean_clear : mean_bad);
                                    if (clear) clear_time += std::min(span, 1. - at);
                                    at += span;
                                    clear = !clear;
                                    path.edge.push_back(std::min(at, 1.));
                                    path.clear_before.push_back(clear_time);
                                }
                                auto factor = [&](double a, double b) { // mean power factor over [a, b)
                                    const double c = path.clear(b) - path.clear(a);
                                    return (c + depth * (b - a - c)) / (b - a);
                                };
                                for (std::size_t s = 0; s < schemes.size(); ++s) {
                                    const std::size_t sent = std::size_t(std::llround(double(info_words) / schemes[s].rate));
                                    const double need = std::pow(10., -(margin_db + 10 * std::log10(schemes[s].rate)) / 10);
                                    std::size_t good = 0;
                                    for (std::size_t w = 0; w < sent; ++w) {
                                        const Group g = mfsk_group(sent, w, schemes[s].cap ? schemes[s].cap : unsigned(sent));
                                        good += factor(double(g.first) / sent, double(g.first + g.depth) / sent) >= need - 1e-12;
                                    }
                                    local[s] += good >= (schemes[s].rate < 1. ? info_words : sent);
                                }
                                local[schemes.size()] += factor(0., 1.) >= std::pow(10., -margin_db / 10) - 1e-12;
                            }
#pragma omp critical
                            for (std::size_t s = 0; s < local.size(); ++s) delivered[s] += local[s];
                        }
                        std::printf("%6.0f %7.2f %8.1f", margin_db, share, cycles);
                        for (std::size_t s = 0; s < schemes.size(); ++s) std::printf(" %15.3f", double(delivered[s]) / trials);
                        std::printf(" %8.3f\n", double(delivered[schemes.size()]) / trials);
                    }
            std::printf("\n");
        }
    }
    return 0;
}
