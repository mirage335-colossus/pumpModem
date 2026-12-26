// Theoretical calculation (research material; not modem code).
//
// How far can the worst word of a message fall below its fair share of the
// received energy when the loss is scattered at the scale of single tones, and
// each word's tones are placed evenly but in a pseudo-random order?
//
// Model. A message of W words, N tones per word, is sent in N stripes. Each
// stripe holds one tone of every word, in an order drawn independently per
// stripe and unknown to whatever causes the loss. A loss pattern removes some
// of the W slots of each stripe. If stripe s keeps a share p_s of its slots,
// a given word keeps its tone in that stripe with probability p_s,
// independently between stripes. The number of tones X a word keeps is a sum
// of N independent Bernoulli(p_s) variables with mean f*N, where f is the
// share of the whole message that arrived.
//
// Bound used. Among all such sums with the same mean, the binomial (all p_s
// equal to f) has the largest lower-tail probability P(X <= c) for
// c <= f*N - 1 (W. Hoeffding, "On the distribution of the number of successes
// in independent trials", Ann. Math. Statist. 27 (1956) 713-721). A loss that
// removes the same share of every stripe is therefore the worst case for this
// layout among all patterns that do not depend on the placement, and the
// binomial tail bounds every other such pattern. The words of one stripe are
// not independent, so the probability that ANY of the W words falls to c or
// below is bounded by W * P(X <= c) (union bound).
//
// Output. For each N, W and retained share f: the largest count c* such that
// W * P(Binomial(N, f) <= c*) <= eps, and the shortfall 10 log10(f*N / (c*+1))
// of the worst word against its fair share. With probability at least 1 - eps
// every word keeps more than c* tones, that is at least c*+1.
// "none" means even c = 0 (a word left with nothing) is more likely than eps.
//
// Assumptions that matter:
//  * equal energy per surviving tone, total loss of the others (on/off loss);
//  * the per-stripe orders are independent of the loss and of each other;
//  * a loss much longer than a stripe removes whole stripes and costs every
//    word the same share exactly (no shortfall); a loss much shorter than a
//    tone attenuates every tone alike (no shortfall). This table is for the
//    scale in between, which is where it is largest.
// It does not cover a loss that is chosen with knowledge of the placement:
// such a loss can remove one word's tones entirely while taking only 1/W of
// the message, and no placement prevents that.
//
// Build: g++ -O2 -std=c++17 scattered_loss_shortfall.cpp -o scattered_loss_shortfall

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <vector>

// log of the binomial probability mass
static double log_pmf(int n, int k, double p) {
    return std::lgamma(n + 1.) - std::lgamma(k + 1.) - std::lgamma(n - k + 1.) + k * std::log(p) + (n - k) * std::log1p(-p);
}

// Largest c with words * P(X <= c) <= eps; -1 if P(X = 0) already exceeds it.
static int guaranteed(int n, double p, int words, double eps) {
    double cdf = 0.;
    int best = -1;
    for (int c = 0; c <= n; ++c) {
        cdf += std::exp(log_pmf(n, c, p));
        if (words * cdf <= eps) best = c; else break;
    }
    return best;
}

int main() {
    const int tones[] = {32, 64, 96, 320, 640, 1280, 3200};
    const int words[] = {2, 4, 16, 64, 128};
    const struct { double f; const char* name; } shares[] = {
        {0.794328, "1 dB of loss (79.4 % arrives)"},
        {0.501187, "3 dB of loss (50.1 % arrives)"},
        {0.251189, "6 dB of loss (25.1 % arrives)"},
        {0.1, "10 dB of loss (10 % arrives)"},
        {0.0501187, "13 dB of loss (5.0 % arrives)"}};
    std::printf("Worst-word shortfall under a scattered loss, evenly striped message with independent pseudo-random order per stripe\n");
    std::printf("THEORETICAL. Assumptions are stated in scattered_loss_shortfall.cpp. Bound: binomial lower tail (Hoeffding 1956) with a union bound over words.\n");
    for (double eps : {1e-3, 1e-2}) {
        std::printf("\n=== Every word keeps at least the stated share with probability >= %.3f ===\n", 1. - eps);
        for (const auto& s : shares) {
            std::printf("\n%s. Entries: shortfall of the worst word in dB (tones kept, of the fair share f*N)\n", s.name);
            std::printf("%-16s", "tones per word");
            for (int w : words) std::printf(" %14d words", w);
            std::printf("\n");
            for (int n : tones) {
                std::printf("%-16d", n);
                for (int w : words) {
                    const int c = guaranteed(n, s.f, w, eps);
                    if (c < 0) std::printf(" %20s", "none");
                    else std::printf("   %5.2f (%4d/%6.1f)", 10. * std::log10(s.f * n / (c + 1.)), c + 1, s.f * n);
                }
                std::printf("\n");
            }
        }
    }
    std::printf("\nRule of thumb from the normal approximation: the worst of W words falls about z*sqrt((1-f)/(f*N)) below its share as a fraction,\n");
    std::printf("with z near 3.9 to 4.5 for W = 4 to 128 at 1e-3. The shortfall depends on f*N, the number of tones a word has left.\n");
    std::printf("\nTones a word must have left (f*N) for a worst-word shortfall of at most 1 dB and 0.5 dB at 1e-3:\n");
    for (int w : words) {
        for (double target : {1.0, 0.5}) {
            // Search the smallest mean at f = 0.25 (the result depends weakly on f through 1 - f).
            for (double f : {0.5, 0.1}) {
                int need = -1;
                for (int n = 8; n <= 400000; n = n < 2000 ? n + 1 : int(n * 1.01) + 1) {
                    const int c = guaranteed(n, f, w, 1e-3);
                    if (c >= 0 && 10. * std::log10(f * n / (c + 1.)) <= target) { need = n; break; }
                }
                std::printf("  %3d words, shortfall <= %.1f dB, f = %.2f: N >= %6d tones per word (%7.0f left)\n", w, target, f, need, need * f);
            }
        }
    }
    // ---- Second table: a few parity words across the message ----------------------------
    // W information words plus P parity words of an erasure-correcting code over words, sent in
    // the same airtime and energy: each word has N*W/(W+P) tones. A word "fails" when it keeps
    // fewer than theta tones. The message survives when at most P words fail. Word failures are
    // taken as independent (within one stripe they are negatively dependent, so this is an
    // approximation, not a bound). For each case: the largest theta the design supports with
    // failure probability <= 1e-3, and the shortfall 10 log10(f*N/theta) measured against the
    // uncoded word of N tones, so the cost of the parity airtime is included.
    std::printf("\n=== A few parity words across the message, equal airtime and energy (independence approximation) ===\n");
    std::printf("Entries: shortfall in dB against the fair share of an uncoded word of N tones; the parity airtime is charged.\n");
    const int parities[] = {0, 1, 2, 4, 8, 16};
    for (const auto& s : shares) {
        if (s.f > 0.6 || s.f < 0.09) continue;
        std::printf("\n%s\n%-34s", s.name, "tones per uncoded word, words");
        for (int par : parities) std::printf(" %9d parity", par);
        std::printf("\n");
        for (int n : {96, 320, 1280}) {
            for (int w : {4, 16, 64}) {
                std::printf("%6d tones, %3d words            ", n, w);
                for (int par : parities) {
                    const int total = w + par, each = n * w / total;
                    int best = -1;
                    double cdf = 0.;                       // P(X < theta) accumulated as theta grows
                    for (int theta = 1; theta <= each; ++theta) {
                        cdf += std::exp(log_pmf(each, theta - 1, s.f));
                        // P(more than par of total words fail), each failing with probability cdf
                        double ok = cdf > 0. ? 0. : 1.;   // no word can fail when the tail underflows to zero
                        for (int k = 0; cdf > 0. && k <= par; ++k)
                            ok += std::exp(std::lgamma(total + 1.) - std::lgamma(k + 1.) - std::lgamma(total - k + 1.) +
                                           k * std::log(cdf) + (total - k) * std::log1p(-cdf));
                        if (1. - ok <= 1e-3) best = theta; else break;
                    }
                    if (best < 0) std::printf(" %16s", "none");
                    else std::printf(" %10.2f      ", 10. * std::log10(s.f * n / best));
                }
                std::printf("\n");
            }
        }
    }
    return 0;
}
