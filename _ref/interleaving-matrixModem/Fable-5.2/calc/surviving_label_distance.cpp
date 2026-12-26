// THEORETICAL CALCULATION. Not a measurement and not the modem's receiver.
//
// Question. The energy rule (word_energy_rule.cpp) says that a word decided
// by adding tone energies depends on a loss pattern only through the energy
// that arrived. That statement treats every wrong word as reading noise. A
// real wrong word shares some labels with the true word, and what separates
// the two is only the energy in the labels where they differ. When a loss
// leaves few of a word's tones, how much of the surviving energy still
// separates the true word from its nearest rival, and how often does a rival
// agree with the true word on every surviving tone, so that no signal power
// can tell them apart?
//
// Model of the code, after src/matrix/modem.cpp at commit 9896a34f
// (make_addressed_schedule, compact coded MFSK branch):
//   - a word is 10 bits; there are 1,024 candidate words;
//   - there are 32 labels; label j is b keyed XOR equations of the ten bits
//     (b = 5 for 32 tone positions, b = 6 for 64), the b rows drawn at random
//     and redrawn until linearly independent, plus a keyed mask;
//   - each label is sent L times ("copies"); all copies of a label carry the
//     same label value (the receiver adds them before the word search);
//   - the 32*L tones of the word are placed by one keyed shuffle.
// Two words agree on label j exactly when their difference lies in the null
// space of that label's b-by-10 matrix, which holds 2^(10-b) - 1 nonzero
// differences: 31 rivals per label for b = 5, 15 for b = 6.
//
// Model of the loss. A share p of the word's 32*L tones is lost and the rest
// arrive at full strength. Which tones survive is a uniformly random subset.
// Because the order of tones is a keyed shuffle, this describes any loss that
// does not depend on the key: a contiguous part of the word, or an equal share
// of every stripe of a striped group. A loss aligned with the labels would be
// worse and is not modelled.
//
// Outputs, per cell:
//   labels left  mean number of the 32 labels with at least one tone left;
//   ambiguous    probability that some rival agrees with the true word on
//                every surviving tone (failure at any signal power);
//   separation   the share of the surviving signal energy that lies in labels
//                where the true word and its nearest rival differ, as a loss in
//                dB (0 dB = all of it). Median, 90th and 99th percentile over
//                codes and loss patterns; "amb" where the percentile is an
//                ambiguous case.
// The separation figure is geometry, not an error probability. It bounds how
// much less energy than the rule assumes is working against the nearest
// rival. Where the admission threshold, not the nearest rival, limits the
// word, the effect on failure is smaller.
//
// Build: g++ -O2 -std=c++17 -fopenmp surviving_label_distance.cpp -o surviving_label_distance
// Run:   ./surviving_label_distance > surviving_label_distance.out.txt
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

static inline std::uint64_t mix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
struct Rng {
    std::uint64_t s;
    std::uint64_t next() { return s = mix(s); }
    unsigned below(unsigned n) { return unsigned((next() >> 11) % n); }
};

// Null space of b independent 10-bit rows: returns its 10-b basis vectors.
static int null_basis(std::array<std::uint16_t, 10> rows, int b, std::array<std::uint16_t, 10>& basis) {
    int pivot_col[10];
    int rank = 0;
    for (int col = 9; col >= 0 && rank < b; --col) {
        int pick = -1;
        for (int r = rank; r < b; ++r)
            if (rows[r] >> col & 1) { pick = r; break; }
        if (pick < 0) continue;
        std::swap(rows[rank], rows[pick]);
        for (int r = 0; r < b; ++r)
            if (r != rank && (rows[r] >> col & 1)) rows[r] ^= rows[rank];
        pivot_col[rank++] = col;
    }
    int count = 0;
    for (int col = 9; col >= 0; --col) {
        bool is_pivot = false;
        for (int r = 0; r < rank; ++r) is_pivot |= pivot_col[r] == col;
        if (is_pivot) continue;
        std::uint16_t v = std::uint16_t(1u << col);
        for (int r = 0; r < rank; ++r)
            if (rows[r] >> col & 1) v |= std::uint16_t(1u << pivot_col[r]);
        basis[count++] = v;
    }
    return count;
}

static bool independent(std::array<std::uint16_t, 10>& reduced, std::uint16_t row) {
    for (int bit = 9; bit >= 0; --bit) {
        if (!(row >> bit & 1)) continue;
        if (reduced[bit]) row ^= reduced[bit];
        else { reduced[bit] = row; return true; }
    }
    return false;
}

int main() {
    const int trials = 200000;
    const int bits[] = {5, 6};
    const int copies[] = {1, 2, 3, 4, 10, 40};
    const double lost[] = {0.0, 0.5, 0.75, 0.9, 0.95};
    std::printf("THEORETICAL. Assumptions are stated in surviving_label_distance.cpp.\n"
                "32 labels of b independent keyed XOR equations of ten bits; L copies share a label;\n"
                "a uniformly random subset of the 32*L tones survives. %d trials per row, each with a new code and a new loss.\n\n",
                trials);
    std::printf("%5s %6s %6s %6s %6s %7s %10s   %s\n", "bits", "copies", "tones", "lost", "left", "labels", "ambiguous",
                "separation loss, dB: median  90%   99%   99.9%");
    for (int b : bits)
        for (int L : copies) {
            const int n = 32 * L;
            for (double p : lost) {
                const int m = std::max(1, int(std::lround((1. - p) * n)));
                std::vector<float> loss(trials);
                long ambiguous = 0;
                double labels_left = 0;
#pragma omp parallel for reduction(+ : ambiguous, labels_left) schedule(static)
                for (int t = 0; t < trials; ++t) {
                    Rng rng{mix(std::uint64_t(b) * 1000003u + std::uint64_t(L) * 10007u + std::uint64_t(m) * 101u) ^ mix(std::uint64_t(t) + 12345u)};
                    // Surviving tones per label: m of n slots without replacement.
                    std::array<int, 32> left{};
                    std::vector<int> slot(n);
                    for (int i = 0; i < n; ++i) slot[i] = i;
                    for (int i = 0; i < m; ++i) {
                        const int j = i + int(rng.below(unsigned(n - i)));
                        std::swap(slot[i], slot[j]);
                        ++left[slot[i] % 32];
                    }
                    std::array<int, 1024> shared{};
                    int present = 0;
                    for (int label = 0; label < 32; ++label) {
                        std::array<std::uint16_t, 10> rows{}, reduced{}, basis{};
                        for (int r = 0; r < b; ++r) {
                            std::uint16_t row;
                            do row = std::uint16_t(rng.next() & 0x3ffu);
                            while (!independent(reduced, row));
                            rows[r] = row;
                        }
                        if (!left[label]) continue;
                        ++present;
                        const int dim = null_basis(rows, b, basis);
                        for (int code = 1; code < (1 << dim); ++code) {
                            std::uint16_t d = 0;
                            for (int k = 0; k < dim; ++k)
                                if (code >> k & 1) d ^= basis[k];
                            shared[d] += left[label];
                        }
                    }
                    const int worst = *std::max_element(shared.begin() + 1, shared.end());
                    labels_left += present;
                    if (worst >= m) {
                        ++ambiguous;
                        loss[t] = 1e9f;
                    } else {
                        loss[t] = float(-10. * std::log10(1. - double(worst) / m));
                    }
                }
                std::sort(loss.begin(), loss.end());
                const auto show = [&](double q) {
                    const float v = loss[std::min<std::size_t>(trials - 1, std::size_t(q * trials))];
                    if (v > 1e8f) std::printf("   amb");
                    else std::printf(" %5.2f", v);
                };
                std::printf("%5d %6d %6d %5.0f%% %6d %7.1f %10.2e   ", b, L, n, 100. * p, m, labels_left / trials,
                            double(ambiguous) / trials);
                show(0.5); show(0.9); show(0.99); show(0.999);
                std::printf("\n");
            }
            std::printf("\n");
        }
    return 0;
}
