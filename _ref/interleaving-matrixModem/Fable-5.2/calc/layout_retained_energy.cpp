// THEORETICAL CALCULATION (research material; not modem code).
//
// Question: for a message of W ten-bit words, how much of each word's tone
// energy survives an interruption, under three ways of laying the words out in
// time? By word_energy_rule.cpp a word needs a fixed received energy whatever
// the loss pattern, so the margin a message needs against an interruption is
// set by its worst word:  margin = -10 log10(smallest retained fraction).
//
// Layouts compared:
//   one    every word occupies its own contiguous interval (interleave depth 1)
//   seven  the repository's present rule: words striped tone by tone in groups
//          of at most seven adjacent words, the last two groups balanced
//          (Profile::mfsk_group, mfsk_visit, mfsk_rotation and
//          mfsk_interleaved_tone of include/datapump/matrix/modem.hpp at commit
//          9896a34f, copied here as arithmetic)
//   whole  HYPOTHETICAL: one stripe group spanning the whole message, each
//          stripe carrying one tone of every word in a mixed order. For up to
//          seven words this is the present rule; beyond seven it is a model of
//          "every word spread evenly over the whole message", not a proposal
//          for a wire format.
//
// Geometry only: a tone slot is lost or kept as a whole; a partly covered slot
// counts as lost; lost slots carry no signal. Nothing here is a decoding
// probability, and acquisition, timing and quiet detection are not modelled.
//
// Build:  g++ -O2 -std=c++17 -fopenmp layout_retained_energy.cpp -o layout_retained_energy
// Run:    ./layout_retained_energy > layout_retained_energy.out.txt

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

static const int symbols = 32;

// --- copied arithmetic of the present layout (depth at most seven) -----------
static unsigned mfsk_visit(unsigned depth, unsigned visit, unsigned lane) {
    if (!lane && depth == 7) return symbols - 1 - visit;
    const unsigned stride = lane ? 6 + (depth - 1) * (depth - 2) / 2 + lane : depth;
    return visit == symbols - 1 ? visit : stride * visit % (symbols - 1);
}
static unsigned mfsk_rotation(std::uint32_t stripe, unsigned depth) {
    std::uint32_t x = (stripe + 1u) * 0x9e3779b9u;
    x = (x ^ (x >> 16)) * 0x85ebca6bu;
    return (x ^ (x >> 13)) % depth;
}
static std::size_t present_place(std::size_t lane, std::size_t tone, unsigned depth) {
    if (depth == 1) return tone;
    const unsigned visit = unsigned(tone % symbols);
    const std::size_t stripe = tone - visit + mfsk_visit(depth, visit, unsigned(lane));
    return stripe * depth + (lane + mfsk_rotation(std::uint32_t(stripe), depth)) % depth;
}
struct Group { std::size_t first; unsigned depth; };
static Group mfsk_group(std::size_t data_words, std::size_t word, unsigned d) {
    if (d == 1) return {word, 1};
    if (data_words <= d) return {0, unsigned(data_words)};
    const unsigned tail = unsigned(data_words % d);
    const std::size_t start = data_words - tail - d;
    if (!tail || word < start) return {word - word % d, d};
    const unsigned left = d == 2 ? 2u : (d + tail) / 2;
    if (word < start + left) return {start, left};
    return {start + left, d + tail - left};
}
// --- hypothetical stripe for more than seven lanes ---------------------------
static std::size_t model_place(std::size_t lane, std::size_t tone, unsigned depth) {
    return tone * depth + (lane + mfsk_rotation(std::uint32_t(tone), depth)) % depth;
}
// Plain round robin without any mixing, to show resonance with a periodic gate.
static std::size_t plain_place(std::size_t lane, std::size_t tone, unsigned depth) { return tone * depth + lane; }

enum class Layout { one, seven, whole, plain };

// owner[slot] = word whose tone occupies that slot.
static std::vector<int> build(std::size_t words, std::size_t tones, Layout layout) {
    std::vector<int> owner(words * tones, -1);
    const unsigned cap = layout == Layout::one ? 1u : layout == Layout::seven ? 7u : unsigned(words);
    for (std::size_t w = 0; w < words; ++w) {
        const Group g = mfsk_group(words, w, cap);
        for (std::size_t i = 0; i < tones; ++i) {
            const std::size_t lane = w - g.first;
            const std::size_t at = layout == Layout::plain ? plain_place(lane, i, g.depth)
                                 : g.depth <= 7 ? present_place(lane, i, g.depth) : model_place(lane, i, g.depth);
            const std::size_t slot = g.first * tones + at;
            assert(slot < owner.size() && owner[slot] < 0);
            owner[slot] = int(w);
        }
    }
    for (int o : owner) assert(o >= 0);
    return owner;
}

// Largest number of one word's tones inside any run of `run` consecutive slots.
static std::size_t worst_run_loss(const std::vector<int>& owner, std::size_t words, std::size_t run) {
    if (run >= owner.size()) return owner.size() / words;
    std::vector<std::size_t> inside(words, 0);
    std::size_t worst = 0;
    for (std::size_t s = 0; s < owner.size(); ++s) {
        worst = std::max(worst, ++inside[owner[s]]);
        if (s + 1 >= run) --inside[owner[s + 1 - run]];
    }
    return worst;
}

static std::string margin(double retained) {
    if (retained <= 0) return "   none";
    char text[32];
    std::snprintf(text, sizeof text, "%7.2f", -10 * std::log10(retained));
    return text;
}

int main() {
    std::printf("THEORETICAL CALCULATION: retained tone energy of the worst word under an interruption\n");
    std::printf("Geometry only. A partly covered tone slot counts as lost. 'none' = a word keeps no tone, so no margin is enough.\n\n");

    // ---- Table A: reproduce the repository's documented placement bound -----
    std::printf("Table A. Check against docs/matrix-modem.md (cross-word interleaving): minimum intact tones of 1,280\n");
    std::printf("per word, 40 copies, 16 ms tones, worst blackout alignment, one group of 1 to 7 words.\n");
    std::printf("%9s", "blackout");
    for (int d = 1; d <= 7; ++d) std::printf(" %7d", d);
    std::printf("\n");
    const double documented[5][7] = {{966, 1122, 1174, 1200, 1216, 1226, 1234}, {654, 966, 1070, 1122, 1154, 1174, 1189},
                                     {29, 654, 862, 966, 1029, 1070, 1100},     {0, 341, 654, 810, 904, 966, 1011},
                                     {0, 0, 29, 341, 529, 654, 743}};
    const double seconds[5] = {5, 10, 20, 30, 60};
    bool all_match = true;
    for (int b = 0; b < 5; ++b) {
        std::printf("%7.0f s", seconds[b]);
        const double ratio = seconds[b] / 0.016;
        const std::size_t run = std::size_t(std::floor(ratio)) + (ratio == std::floor(ratio) ? 1 : 2);
        for (int d = 1; d <= 7; ++d) {
            const auto owner = build(d, 1280, Layout::seven);
            const std::size_t lost = std::min<std::size_t>(1280, worst_run_loss(owner, d, run));
            std::printf(" %7zu", 1280 - lost);
            all_match = all_match && double(1280 - lost) == documented[b][d - 1];
        }
        std::printf("\n");
    }
    std::printf("Every entry equals the documented table: %s\n\n", all_match ? "yes" : "NO");

    const std::size_t tones = 96; // three copies of 32 labels, as on 26 December 2026
    const std::vector<std::size_t> lengths{1, 2, 4, 7, 8, 13, 16, 28, 64, 128};
    const std::vector<double> fractions{0.05, 0.10, 0.25, 0.50, 0.75, 0.90};
    const std::vector<std::pair<Layout, const char*>> layouts{{Layout::one, "one    (each word contiguous)"},
                                                              {Layout::seven, "seven  (present rule, groups of at most 7)"},
                                                              {Layout::whole, "whole  (hypothetical, one group = the message)"}};

    std::printf("Table B. Margin (dB) the worst word needs after ONE contiguous loss of a fraction f of the message,\n");
    std::printf("at the worst position. %zu tones per word. 'ideal' = -10 log10(1 - f), the energy the message lost.\n", tones);
    for (const auto& [layout, name] : layouts) {
        std::printf("layout %s\n%7s", name, "words");
        for (double f : fractions) std::printf("  f=%4.2f", f);
        std::printf("\n");
        for (std::size_t w : lengths) {
            const auto owner = build(w, tones, layout);
            std::printf("%7zu", w);
            for (double f : fractions) {
                const std::size_t run = std::size_t(std::llround(f * double(w * tones)));
                std::printf(" %s", margin(1. - double(worst_run_loss(owner, w, run)) / double(tones)).c_str());
            }
            std::printf("\n");
        }
    }
    std::printf("%7s", "ideal");
    for (double f : fractions) std::printf(" %7.2f", -10 * std::log10(1 - f));
    std::printf("\n\n");

    std::printf("Table C. Largest single contiguous loss, as a fraction of the message, that a margin of M dB covers\n");
    std::printf("(every word keeps at least 10^(-M/10) of its tones at every position of the loss).\n");
    const std::vector<double> margins{1, 3, 6, 10, 13};
    for (const auto& [layout, name] : layouts) {
        std::printf("layout %s\n%7s", name, "words");
        for (double m : margins) std::printf("  M=%4.0f", m);
        std::printf("\n");
        for (std::size_t w : lengths) {
            const auto owner = build(w, tones, layout);
            std::printf("%7zu", w);
            for (double m : margins) {
                const double need = std::pow(10., -m / 10) * double(tones);
                std::size_t lo = 0, hi = w * tones; // lo passes, hi fails
                while (hi - lo > 1) {
                    const std::size_t mid = (lo + hi) / 2;
                    (double(tones - worst_run_loss(owner, w, mid)) >= need - 1e-9 ? lo : hi) = mid;
                }
                std::printf(" %7.3f", double(lo) / double(w * tones));
            }
            std::printf("\n");
        }
    }
    std::printf("%7s", "ideal");
    for (double m : margins) std::printf(" %7.3f", 1 - std::pow(10., -m / 10));
    std::printf("\n\n");

    std::printf("Table D. The 26 December 2026 RS-44 message: 4 words of 122.88 s, 96 tones of 1.28 s each (384 slots).\n");
    std::printf("Tones kept per word, and the margin that loss uses, if the start of the message is missed.\n");
    struct Case { const char* name; std::size_t lost; };
    for (const Case c : {Case{"first 48.736 s missed (New Mexico replay)", 39}, Case{"first word missed, 122.88 s (New York replay)", 96},
                         Case{"first half missed, 245.76 s", 192}, Case{"first three quarters missed, 368.64 s", 288}}) {
        std::printf("%s\n", c.name);
        for (const auto& [layout, name] : std::vector<std::pair<Layout, const char*>>{
                 {Layout::one, "one (as transmitted that day)"}, {Layout::whole, "whole (four-word group; the present rule gives this)"}}) {
            const auto owner = build(4, tones, layout);
            std::size_t kept[4] = {0, 0, 0, 0};
            for (std::size_t s = c.lost; s < owner.size(); ++s) ++kept[owner[s]];
            std::printf("  %-52s kept %2zu %2zu %2zu %2zu   margin used", name, kept[0], kept[1], kept[2], kept[3]);
            for (std::size_t k : kept) std::printf(" %s", margin(double(k) / double(tones)).c_str());
            std::printf(" dB\n");
        }
    }
    std::printf("\n");

    std::printf("Table E. Periodic gate: signal off for `off` seconds in every `period` seconds, worst phase.\n");
    std::printf("Margin (dB) the worst word needs; 'average' = -10 log10(on time / period), the energy lost on average.\n");
    struct Gate { const char* name; double period, off, tone; std::size_t tones; };
    const std::vector<Gate> gates{{"2 s on, 5 s off (TO-108 report), 16 ms tones, 1,280 per word", 7., 5., 0.016, 1280},
                                  {"7 s on, 3 s off, 16 ms tones, 1,280 per word", 10., 3., 0.016, 1280},
                                  {"3 s on, 1 s off, 16 ms tones, 1,280 per word", 4., 1., 0.016, 1280},
                                  {"40 s on, 20 s off, 1.28 s tones, 96 per word", 60., 20., 1.28, 96},
                                  {"7 s on, 3 s off, 1.28 s tones, 96 per word", 10., 3., 1.28, 96},
                                  {"gate period = one stripe of 4 words (5.12 s), half off, 1.28 s tones, 96 per word", 5.12, 2.56, 1.28, 96},
                                  {"gate period = one stripe of 16 words (20.48 s), half off, 1.28 s tones, 96 per word", 20.48, 10.24, 1.28, 96}};
    const std::vector<std::pair<Layout, const char*>> gate_layouts{
        {Layout::one, "one"}, {Layout::seven, "seven"}, {Layout::whole, "whole"}, {Layout::plain, "plain round robin (no mixing)"}};
    for (const auto& g : gates) {
        std::printf("%s; average %.2f dB\n", g.name, -10 * std::log10((g.period - g.off) / g.period));
        std::printf("%32s", "words:");
        for (std::size_t w : {std::size_t(1), std::size_t(4), std::size_t(16), std::size_t(64)}) std::printf(" %7zu", w);
        std::printf("\n");
        for (const auto& [layout, name] : gate_layouts) {
            std::printf("%32s", name);
            for (std::size_t w : {std::size_t(1), std::size_t(4), std::size_t(16), std::size_t(64)}) {
                const auto owner = build(w, g.tones, layout);
                double worst = 1;
                const int phases = 400;
                for (int p = 0; p < phases; ++p) {
                    const double phase = g.period * p / phases;
                    std::vector<std::size_t> kept(w, 0);
                    for (std::size_t s = 0; s < owner.size(); ++s) {
                        // Slot [a, b) is lost when it overlaps an off interval [phase + m*period, ... + off).
                        const double a = s * g.tone, b = a + g.tone;
                        const double m = std::floor((b - phase) / g.period);
                        bool lost = false;
                        for (double k = m - 1; k <= m + 1; ++k) {
                            const double start = phase + k * g.period;
                            lost = lost || (a < start + g.off - 1e-12 && b > start + 1e-12);
                        }
                        kept[owner[s]] += !lost;
                    }
                    for (std::size_t k : kept) worst = std::min(worst, double(k) / double(g.tones));
                }
                std::printf(" %s", margin(worst).c_str());
            }
            std::printf("\n");
        }
    }
    return 0;
}
