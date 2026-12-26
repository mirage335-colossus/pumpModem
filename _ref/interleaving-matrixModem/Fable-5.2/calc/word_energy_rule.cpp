// THEORETICAL CALCULATION (research material; not modem code).
//
// Question: for a receiver that sums per-tone energies over one coded word
// and picks the largest of 1,024 candidate words, how does the probability of
// losing the word depend on WHICH tones were lost or attenuated?
//
// Model and assumptions (all idealised):
//   * One word = N tones. Each tone carries the signal in one of P positions.
//   * Per tone and position the receiver has E = |sqrt(a_i*g) + n|^2, where n is
//     complex Gaussian noise of unit variance, g is the per-tone signal-to-noise
//     ratio Es/N0 with no loss, and a_i in [0,1] is the fraction of that tone's
//     power that arrived (a_i = 0 is a lost tone: noise only, at the usual level).
//   * The loss is constant over the interval one energy value is integrated over.
//   * Word statistic = plain sum of the N energies at the candidate's positions
//     (equal gain; the receiver does not know the a_i).
//   * Random codebook: every wrong word selects positions independently.
//   * Timing, frequency and drift are known. No interference. No fading inside a
//     tone. The noise level is known and the same in every tone.
//   * Semi-analytic part additionally neglects the chance (1/P per tone) that a
//     wrong word shares the true position, and treats wrong words as independent.
//     The Monte Carlo part does neither and is used to check both.
//
// Under these assumptions the true word's statistic is Gamma(N + K, 1) with
// K ~ Poisson(Lambda), Lambda = g * sum(a_i): it depends on the loss pattern only
// through the total received signal energy over N0. Wrong words are Gamma(N, 1).
//
// Build:  g++ -O2 -std=c++17 -fopenmp word_energy_rule.cpp -o word_energy_rule
// Run:    ./word_energy_rule > word_energy_rule.out.txt

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>
#include <omp.h>

typedef long double ld;
static const int WORDS = 1024;

// Regularised upper incomplete gamma Q(a, x), accurate in the far tail.
static ld gammq(ld a, ld x) {
    if (x <= 0) return 1;
    const ld lead = expl(-x + a * logl(x) - lgammal(a));
    if (x < a + 1) {
        ld ap = a, sum = 1 / a, del = sum;
        for (int i = 0; i < 200000; ++i) {
            ap += 1; del *= x / ap; sum += del;
            if (fabsl(del) < fabsl(sum) * 1e-19L) break;
        }
        return 1 - sum * lead;
    }
    const ld tiny = 1e-4000L;
    ld b = x + 1 - a, c = 1 / tiny, d = 1 / b, h = d;
    for (int i = 1; i < 200000; ++i) {
        const ld an = -ld(i) * (i - a);
        b += 2; d = an * d + b; if (fabsl(d) < tiny) d = tiny;
        c = b + an / c; if (fabsl(c) < tiny) c = tiny;
        d = 1 / d; const ld del = d * c; h *= del;
        if (fabsl(del - 1) < 1e-19L) break;
    }
    return lead * h;
}

// Admission threshold t: a quiet block (noise only) is admitted with probability
// alpha when the largest of WORDS Gamma(n,1) statistics exceeds t.
static ld admission_threshold(ld n, ld alpha) {
    const ld target = -expm1l(log1pl(-alpha) / WORDS); // per-word tail
    ld lo = n, hi = n + 60 * sqrtl(n) + 200;
    for (int i = 0; i < 200; ++i) {
        const ld mid = (lo + hi) / 2;
        (gammq(n, mid) > target ? lo : hi) = mid;
    }
    return (lo + hi) / 2;
}

// Probability that the true word is NOT delivered: its statistic must exceed the
// admission threshold and every wrong word. nc tones carry the true statistic,
// nw tones each wrong statistic (nc == nw unless stated), lambda = total Es/N0.
static ld failure(ld nc, ld nw, ld lambda, ld threshold) {
    const ld mu = nc + lambda, sigma = sqrtl(nc + 2 * lambda);
    const ld s0 = std::max<ld>(1e-9L, mu - 14 * sigma), s1 = mu + 14 * sigma;
    const int points = 4000;
    const int k0 = lambda > 0 ? std::max<long>(0, lroundl(lambda - 14 * sqrtl(lambda) - 20)) : 0;
    const int k1 = lambda > 0 ? int(lroundl(lambda + 14 * sqrtl(lambda) + 40)) : 0;
    std::vector<ld> logw(k1 - k0 + 1), lg(k1 - k0 + 1);
    for (int k = k0; k <= k1; ++k) {
        logw[k - k0] = lambda > 0 ? -lambda + k * logl(lambda) - lgammal(k + 1.L) : 0;
        lg[k - k0] = lgammal(nc + k);
    }
    ld success = 0;
    const ld h = (s1 - s0) / points;
    for (int j = 0; j <= points; ++j) {
        const ld s = s0 + j * h, ls = logl(s);
        if (s <= threshold) continue;
        ld f = 0;
        for (int k = k0; k <= k1; ++k) f += expl(logw[k - k0] + (nc + k - 1) * ls - s - lg[k - k0]);
        const ld q = gammq(nw, s);
        const ld all_wrong_below = q < 1 ? expl((WORDS - 1) * log1pl(-q)) : 0;
        success += (j == 0 || j == points ? 0.5L : 1.L) * f * all_wrong_below;
    }
    return 1 - success * h;
}

static ld required_lambda_db(ld nc, ld nw, ld threshold, ld target) {
    ld lo = -10, hi = 45;
    for (int i = 0; i < 45; ++i) {
        const ld mid = (lo + hi) / 2;
        (failure(nc, nw, powl(10, mid / 10), threshold) > target ? lo : hi) = mid;
    }
    return (lo + hi) / 2;
}

// Direct Monte Carlo with an explicit random codebook, shared energy table,
// coincident positions and the admission threshold.
static double monte_carlo(int n, int positions, const std::vector<double>& tone_snr, double threshold,
                          int trials, std::uint64_t seed) {
    std::mt19937_64 book(seed);
    std::vector<std::uint8_t> pos(std::size_t(WORDS) * n);
    for (auto& p : pos) p = std::uint8_t(book() % positions);
    long failures = 0;
#pragma omp parallel reduction(+ : failures)
    {
        std::mt19937_64 rng(seed * 7919 + 104729 * (omp_get_thread_num() + 1));
        std::exponential_distribution<double> noise(1.);
        std::normal_distribution<double> gauss(0., std::sqrt(.5));
        std::vector<double> energy(std::size_t(n) * positions);
#pragma omp for schedule(static)
        for (int t = 0; t < trials; ++t) {
            for (auto& e : energy) e = noise(rng);
            for (int i = 0; i < n; ++i) {
                const double re = std::sqrt(tone_snr[i]) + gauss(rng), im = gauss(rng);
                energy[std::size_t(i) * positions + pos[i]] = re * re + im * im; // word 0 is sent
            }
            double truth = 0;
            for (int i = 0; i < n; ++i) truth += energy[std::size_t(i) * positions + pos[i]];
            bool lost = truth <= threshold;
            for (int w = 1; w < WORDS && !lost; ++w) {
                const std::uint8_t* row = &pos[std::size_t(w) * n];
                double sum = 0;
                for (int i = 0; i < n; ++i) sum += energy[std::size_t(i) * positions + row[i]];
                lost = sum >= truth;
            }
            failures += lost;
        }
    }
    return double(failures) / trials;
}

int main() {
    const ld alpha = 1e-4L; // quiet false-admission budget per block
    std::printf("THEORETICAL CALCULATION: equal-gain energy summation over one coded word\n");
    std::printf("1,024 candidate words, random codebook, known timing and frequency, quiet false admission %.0Le per block.\n", alpha);
    std::printf("Lambda = total received signal energy of the word over N0 (sum over tones of a_i * Es/N0).\n\n");

    const std::vector<int> tones{32, 64, 96, 320, 640, 1280, 3200};

    std::printf("Table 1. Total received word energy needed, by number of tones N (no loss, or any loss pattern: see Table 2)\n");
    std::printf("%6s %12s %12s %12s %14s %14s %16s\n", "N", "fail 0.5", "fail 1e-2", "fail 1e-3", "per tone 1e-2", "per tone 1e-3", "0.5 -> 1e-3 span");
    std::vector<ld> need2(tones.size()), need3(tones.size()), thr(tones.size());
#pragma omp parallel for schedule(dynamic)
    for (std::size_t i = 0; i < tones.size(); ++i) {
        thr[i] = admission_threshold(tones[i], alpha);
        need2[i] = required_lambda_db(tones[i], tones[i], thr[i], 1e-2L);
        need3[i] = required_lambda_db(tones[i], tones[i], thr[i], 1e-3L);
    }
    std::vector<ld> need50(tones.size());
#pragma omp parallel for schedule(dynamic)
    for (std::size_t i = 0; i < tones.size(); ++i) need50[i] = required_lambda_db(tones[i], tones[i], thr[i], 0.5L);
    for (std::size_t i = 0; i < tones.size(); ++i)
        std::printf("%6d %9.2Lf dB %9.2Lf dB %9.2Lf dB %11.2Lf dB %11.2Lf dB %13.2Lf dB\n", tones[i], need50[i], need2[i],
                    need3[i], need2[i] - 10 * log10l(tones[i]), need3[i] - 10 * log10l(tones[i]), need3[i] - need50[i]);
    std::printf("(per tone = Lambda/N, the Es/N0 of each tone when nothing is lost.)\n\n");

    std::printf("Table 2. Failure probability against shortfall below the 1e-3 requirement\n");
    std::printf("%6s", "N");
    const std::vector<ld> shortfall{0, 0.5L, 1, 1.5L, 2, 3, 4, 6};
    for (auto s : shortfall) std::printf("  -%3.1Lf dB", s);
    std::printf("\n");
    for (std::size_t i : {std::size_t(1), std::size_t(2), std::size_t(3), std::size_t(5)}) {
        std::printf("%6d", tones[i]);
        for (auto s : shortfall) std::printf(" %8.4Lf", failure(tones[i], tones[i], powl(10, (need3[i] - s) / 10), thr[i]));
        std::printf("\n");
    }
    std::printf("\n");

    std::printf("Table 3. Monte Carlo check that only the total received energy matters (explicit codebook, 32 positions,\n");
    std::printf("coincident positions and shared energies included). Every row has the same Lambda.\n");
    for (const int n : {64, 320}) {
        const std::size_t idx = n == 64 ? 1 : 3;
        const ld lambda_db = required_lambda_db(n, n, thr[idx], 0.05L);
        const double lambda = double(powl(10, lambda_db / 10));
        const int trials = n == 64 ? 200000 : 40000;
        std::printf("N = %d, Lambda = %.2Lf dB, semi-analytic failure %.4Lf, %d trials per row\n", n, lambda_db,
                    failure(n, n, lambda, thr[idx]), trials);
        struct Profile { const char* name; std::vector<double> a; };
        std::vector<Profile> profiles;
        profiles.push_back({"uniform: every tone at the same level", std::vector<double>(n, 1.)});
        auto block = [&](int keep_of, const char* name) {
            std::vector<double> a(n, 0.);
            for (int i = 0; i < n / keep_of; ++i) a[i] = 1.;
            profiles.push_back({name, a});
        };
        block(2, "first half present, second half lost");
        block(4, "first quarter present, three quarters lost");
        block(8, "first eighth present, seven eighths lost");
        {
            std::vector<double> a(n);
            for (int i = 0; i < n; ++i) a[i] = i % 2 ? 0. : 1.;
            profiles.push_back({"every other tone lost", a});
            for (int i = 0; i < n; ++i) a[i] = double(i + 1) / n;
            profiles.push_back({"linear ramp from near zero to full", a});
            for (int i = 0; i < n; ++i) a[i] = i < n / 2 ? 1. : .1;
            profiles.push_back({"half at full level, half 10 dB down", a});
        }
        for (const auto& p : profiles) {
            double sum = 0;
            for (double v : p.a) sum += v;
            std::vector<double> snr(n);
            for (int i = 0; i < n; ++i) snr[i] = p.a[i] * lambda / sum; // same total energy
            const double f = monte_carlo(n, 32, snr, double(thr[idx]), trials, 20261226);
            std::printf("  %-44s failure %.4f +- %.4f\n", p.name, f, 2 * std::sqrt(f * (1 - f) / trials));
        }
    }
    std::printf("(+- is two standard errors. Rows agree when they differ by less than about that much.)\n\n");

    std::printf("Table 4. Cost of losing a fraction p of a word's tones, in dB of extra transmitted energy for failure 1e-3\n");
    std::printf("unknown = the receiver sums all N tones (lost ones add noise); known = it sums only the surviving tones.\n");
    std::printf("%6s %6s %12s %12s %12s\n", "N", "p", "unknown", "known", "difference");
    struct Row { int n; ld p; ld known; };
    std::vector<Row> rows;
    for (const int n : {64, 320, 1280})
        for (const ld p : {0.25L, 0.5L, 0.75L, 0.9L}) rows.push_back({n, p, 0});
#pragma omp parallel for schedule(dynamic)
    for (std::size_t r = 0; r < rows.size(); ++r) {
        const ld kept = rows[r].n * (1 - rows[r].p);
        const ld t_all = admission_threshold(rows[r].n, alpha), t_kept = admission_threshold(kept, alpha);
        const ld base = required_lambda_db(rows[r].n, rows[r].n, t_all, 1e-3L);
        const ld with_side = required_lambda_db(kept, kept, t_kept, 1e-3L);
        rows[r].known = -10 * log10l(1 - rows[r].p) + with_side - base;
    }
    for (const auto& r : rows)
        std::printf("%6d %6.2Lf %9.2Lf dB %9.2Lf dB %9.2Lf dB\n", r.n, r.p, -10 * log10l(1 - r.p), r.known,
                    -10 * log10l(1 - r.p) - r.known);
    std::printf("\n");

    std::printf("Table 5. A loss that covers only part of one coherently integrated interval\n");
    std::printf("q = fraction of the interval during which the signal was present.\n");
    std::printf("%6s %26s %30s\n", "q", "coherent over the interval", "energy summed over short looks");
    for (const double q : {0.9, 0.75, 0.5, 0.25, 0.1})
        std::printf("%6.2f %23.2f dB %27.2f dB\n", q, -20 * std::log10(q), -10 * std::log10(q));
    std::printf("(coherent: the amplitude sum falls as q, so the energy falls as q squared.)\n");
    return 0;
}
