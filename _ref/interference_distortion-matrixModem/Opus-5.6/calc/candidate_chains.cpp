// Idealised comparison of conditioning families ahead of, or inside, a
// summed-energy MFSK detector. Theoretical: no modem code, known timing and
// frequency, white Gaussian background unless an interferer is named.
//
// Signal: N tones, each held for K looks of 128 samples at 8 kHz, on a fresh
// random position out of 32 spaced 62.5 Hz. Statistic: each tone's look
// energies are summed, the row of 32 is centred on its mean, the wanted
// positions are added, and the total is divided by the root of the summed
// row variances: the form used by the modem's coded MFSK scorer.
// "Needed" is the C/N0 at which that score reaches 9, found by bisection on
// the same noise. Table entries are needed C/N0 minus that of chain 0 with
// no interferer (dB), median over trials. ">" means not reached at +36 dB.
//
// Chains
//  raw      128-sample untapered looks, nothing else
//  unit     each look first scaled to unit total energy, as the modem does
//  zclip    robust row scale (median, quartile spread across positions) and
//           each tone energy limited to +/-4 of those units
//  taper+z  the same with Hann looks of 256 samples, half overlapped
//  whiten   512-sample frames; each bin divided by its own mean magnitude
//           over the previous 2 s (the past-only form of the field filter)
//  gate     1024-sample Hann frames in the INTERFERER'S frame; a bin whose
//           median power over the previous 8 s exceeds 3 times the median
//           over frequency is zeroed with one neighbour each side
//  gate+z   gate, then zclip
//  all      sample limiter at 3.5 times the running rms-equivalent of the
//           median envelope, then gate, then taper+z
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <numbers>
#include <random>
#include <string>
#include <thread>
#include <vector>
using C = std::complex<float>;
using V = std::vector<C>;
constexpr double pi = std::numbers::pi;
constexpr int P = 32, L = 128;
struct Fft { std::size_t n; std::vector<C> w; std::vector<unsigned> rev;
    explicit Fft(std::size_t m) : n(m), w(m / 2), rev(m) { for (std::size_t k = 0; k < n / 2; ++k) w[k] = C(std::polar(1., -2 * pi * double(k) / double(n))); for (std::size_t i = 1, j = 0; i < n; ++i) { std::size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; rev[i] = unsigned(j); } }
    void run(C* a, bool inv = false) const { for (std::size_t i = 0; i < n; ++i) if (i < rev[i]) std::swap(a[i], a[rev[i]]); for (std::size_t len = 2; len <= n; len <<= 1) { const std::size_t h = len / 2, s = n / len; for (std::size_t i = 0; i < n; i += len) for (std::size_t k = 0; k < h; ++k) { const C t = inv ? std::conj(w[k * s]) : w[k * s]; const C u = a[i + k], q = a[i + k + h]; const C v(q.real() * t.real() - q.imag() * t.imag(), q.real() * t.imag() + q.imag() * t.real()); a[i + k] = u + v; a[i + k + h] = u - v; } } } };
static const Fft F128(128), F256(256), F512(512), F1024(1024);

static void mix(V& x, double slide) { if (!slide) return; for (std::size_t i = 0; i < x.size(); ++i) { const double t = double(i) / 8000.; x[i] *= C(std::polar(1., 2 * pi * std::fmod(.5 * slide * t * t, 1.))); } }
static float med(std::vector<float>& v) { auto m = v.begin() + long(v.size() / 2); std::nth_element(v.begin(), m, v.end()); return *m; }

static V whiten(const V& x) {
    const int n = 512, hop = 128, mem = 124; const long M = long(x.size()) / hop + 4; std::vector<float> w(n); for (int i = 0; i < n; ++i) w[std::size_t(i)] = float(.5 - .5 * std::cos(2 * pi * i / n));
    std::vector<V> S(static_cast<std::size_t>(M), V(n)); V y(x.size()); std::vector<float> sum(n);
    for (long m = 0; m < M; ++m) { auto& s = S[std::size_t(m)]; const long at = (m - 3) * hop; for (int i = 0; i < n; ++i) { const long j = at + i; s[std::size_t(i)] = j >= 0 && j < long(x.size()) ? x[std::size_t(j)] * w[std::size_t(i)] : C{}; } F512.run(s.data());
        if (m >= 4) for (int k = 0; k < n; ++k) sum[std::size_t(k)] += std::abs(S[std::size_t(m - 4)][std::size_t(k)]);
        if (m >= 4 + mem) for (int k = 0; k < n; ++k) sum[std::size_t(k)] -= std::abs(S[std::size_t(m - 4 - mem)][std::size_t(k)]);
        const long cnt = std::min<long>(mem, m - 3); V f = s; const float unit = float(std::sqrt(.375 * n * pi / 4));
        for (int k = 0; k < n; ++k) f[std::size_t(k)] *= cnt > 8 ? unit / std::max(.4f * unit, sum[std::size_t(k)] / float(cnt)) : 1.f;
        F512.run(f.data(), true); for (int i = 0; i < n; ++i) { const long j = at + i; if (j >= 0 && j < long(x.size())) y[std::size_t(j)] += f[std::size_t(i)] * (w[std::size_t(i)] / (1.5f * n)); } }
    return y;
}
static V gate(const V& in, double slide) {
    V x = in; mix(x, -slide); const int n = 1024, hop = 256, mem = 250; const long M = long(x.size()) / hop + 4; std::vector<float> w(n); for (int i = 0; i < n; ++i) w[std::size_t(i)] = float(.5 - .5 * std::cos(2 * pi * i / n));
    std::vector<std::vector<float>> pw(static_cast<std::size_t>(M), std::vector<float>(n)); std::vector<char> cut(n); V y(x.size());
    for (long m = 0; m < M; ++m) { V f(n); const long at = (m - 3) * hop; for (int i = 0; i < n; ++i) { const long j = at + i; if (j >= 0 && j < long(x.size())) f[std::size_t(i)] = x[std::size_t(j)] * w[std::size_t(i)]; } F1024.run(f.data()); for (int k = 0; k < n; ++k) pw[std::size_t(m)][std::size_t(k)] = std::norm(f[std::size_t(k)]);
        if (m >= 16 && m % 16 == 0) { // refresh the mask every 0.5 s from every 4th past frame
            std::vector<float> b(n); for (int k = 0; k < n; ++k) { std::vector<float> v; for (long q = m - 4; q >= 3 && q > m - 4 - mem; q -= 4) v.push_back(pw[std::size_t(q)][std::size_t(k)]); b[std::size_t(k)] = v.empty() ? 0.f : med(v); }
            auto c = b; const float floor = med(c); std::vector<char> hit(n); for (int k = 0; k < n; ++k) hit[std::size_t(k)] = b[std::size_t(k)] > 3 * floor; for (int k = 0; k < n; ++k) cut[std::size_t(k)] = hit[std::size_t(k)] || hit[std::size_t((k + 1) & 1023)] || hit[std::size_t((k - 1) & 1023)]; }
        for (int k = 0; k < n; ++k) if (cut[std::size_t(k)]) f[std::size_t(k)] = {};
        F1024.run(f.data(), true); for (int i = 0; i < n; ++i) { const long j = at + i; if (j >= 0 && j < long(x.size())) y[std::size_t(j)] += f[std::size_t(i)] * (w[std::size_t(i)] / (1.5f * n)); } }
    mix(y, slide); return y;
}
static V limiter(const V& x) { V y = x; for (std::size_t at = 0; at < x.size(); at += 4000) { const auto e = std::min(x.size(), at + 4000); std::vector<float> a; for (auto i = at; i < e; i += 3) a.push_back(std::abs(x[i])); const float top = 3.5f * med(a) / 1.1774f; for (auto i = at; i < e; ++i) { const float v = std::abs(x[i]); if (v > top) y[i] *= top / v; } } return y; }

static double score(const V& x, const std::vector<int>& pos, int K, bool taper, bool clip, bool unit = false) {
    const int T = K * L; double total = 0, var = 0; static thread_local std::vector<float> hann; if (hann.empty()) for (int i = 0; i < 256; ++i) hann.push_back(float(.5 - .5 * std::cos(2 * pi * (i + .5) / 256)));
    for (std::size_t t = 0; t < pos.size(); ++t) { float row[P]{};
        if (!taper || K < 2) for (int j = 0; j < K; ++j) { C a[128]; std::copy_n(x.begin() + long(t) * T + j * L, L, a); if (unit) { float e = 0; for (auto v : a) e += std::norm(v); e = std::sqrt(128 / std::max(e, 1e-20f)); for (auto& v : a) v *= e; } F128.run(a); for (int p = 0; p < P; ++p) row[p] += std::norm(a[(p - 16) & 127]); }
        else for (int j = 0; j + 2 <= K; ++j) { C a[256]; for (int i = 0; i < 256; ++i) a[i] = x[t * std::size_t(T) + std::size_t(j * L + i)] * hann[std::size_t(i)]; F256.run(a); for (int p = 0; p < P; ++p) row[p] += std::norm(a[(2 * (p - 16)) & 255]); }
        if (clip) { float s[P]; std::copy_n(row, P, s); std::sort(s, s + P); const float m = s[P / 2], u = std::max((s[24] - s[8]) / 1.349f, 1e-9f); for (float& r : row) r = std::clamp((r - m) / u, -4.f, 4.f); }
        double m = 0, q = 0; for (float r : row) { m += r; q += double(r) * r; } m /= P; total += row[pos[t]] - m; var += std::max(0., q / P - m * m); }
    return var > 0 ? total / std::sqrt(var) : 0;
}
struct Jam { std::string name; std::function<void(V&, unsigned)> add; double slide = 0; };
static void line(V& x, double cn0, double hz, double width, unsigned seed, double duty_on = 0, double duty_period = 0) { std::mt19937_64 r(seed); std::normal_distribution<double> q; const double a = std::sqrt(std::pow(10., cn0 / 10) / 8000); double ph = double(seed % 628) / 100; const double s = std::sqrt(2 * pi * width / 8000); for (std::size_t i = 0; i < x.size(); ++i) { if (!duty_period || std::fmod(double(i) / 8000, duty_period) < duty_on) x[i] += C(std::polar(a, ph)); ph = std::fmod(ph + 2 * pi * hz / 8000 + (width ? s * q(r) : 0), 2 * pi); } }
static void pulses(V& x, double per_second, double db, double ms, unsigned seed) { std::mt19937_64 r(seed); std::normal_distribution<float> q; std::exponential_distribution<double> gap(per_second); const int n = int(ms * 8); for (double t = gap(r); t * 8000 + n < double(x.size()); t += gap(r)) { const float a = float(std::sqrt(std::pow(10., db / 10) / 2) * std::exp(.7 * q(r))); for (int i = 0; i < n; ++i) x[std::size_t(t * 8000) + std::size_t(i)] += C(q(r), q(r)) * a; } }

int main(int argc, char** argv) {
    const int trials = argc > 1 ? std::atoi(argv[1]) : 5; const unsigned threads = argc > 2 ? unsigned(std::atoi(argv[2])) : 6;
    std::vector<Jam> jams{{"none", [](V&, unsigned) {}}};
    for (double c : {27., 37., 57., 77.}) jams.push_back({"clean line " + std::to_string(int(c)) + " dB-Hz, off the bin centre", [c](V& x, unsigned s) { line(x, c, -411, 0, s); }});
    jams.push_back({"line 37, 25 Hz wide", [](V& x, unsigned s) { line(x, 37, -411, 25, s); }});
    jams.push_back({"line 57, 25 Hz wide", [](V& x, unsigned s) { line(x, 57, -411, 25, s); }});
    jams.push_back({"line 37 sliding 16 Hz/s, 25 Hz wide", [](V& x, unsigned s) { V z(x.size()); line(z, 37, -490, 25, s); mix(z, 16); for (std::size_t i = 0; i < x.size(); ++i) x[i] += z[i]; }, 16});
    jams.push_back({"8 clean lines of 37, 120 Hz apart", [](V& x, unsigned s) { for (int k = 0; k < 8; ++k) line(x, 37, -431 + 120 * k, 0, s + unsigned(k)); }});
    jams.push_back({"line 47 keyed 0.6 s on, 1.4 s period", [](V& x, unsigned s) { line(x, 47, 203, 0, s, .6, 1.4); }});
    jams.push_back({"1 ms pulses, 10/s, +20 dB", [](V& x, unsigned s) { pulses(x, 10, 20, 1, s); }});
    jams.push_back({"1 ms pulses, 10/s, +40 dB", [](V& x, unsigned s) { pulses(x, 10, 40, 1, s); }});
    jams.push_back({"pulses +30 dB and a clean line 47", [](V& x, unsigned s) { pulses(x, 10, 30, 1, s); line(x, 47, -411, 0, s); }});
    struct Prof { int K, N; const char* n; }; const std::vector<Prof> profs{{4, 512, "64 ms tones x 512"}, {20, 192, "320 ms tones x 192"}, {80, 96, "1.28 s tones x 96"}, {625, 32, "10 s tones x 32"}};
    const char* chain[] = {"raw", "unit", "zclip", "taper+z", "whiten", "gate", "gate+z", "all"};
    if (argc > 3 && std::string(argv[3]) == "holds") { // clean noise: does a chain delete the wanted tone?
        std::printf("Clean noise, score by signal level, one trial (9 = cutoff used here; the best possible score is sqrt(31 N))\n");
        for (std::size_t q = 1; q < profs.size(); ++q) { const auto& pr = profs[q]; const std::vector<double> levels{8, 11, 14, 17, 20, 26, 32, 40}; const int show[] = {0, 3, 4, 5, 7}; std::vector<double> got(levels.size() * 5); std::atomic<int> next{0};
            std::mt19937_64 r(77); std::normal_distribution<float> g(0, std::sqrt(.5f)); const std::size_t n = std::size_t(pr.K) * L * std::size_t(pr.N), lead = 72000; V noise(n + lead); for (auto& v : noise) v = {g(r), g(r)}; std::vector<int> pos(static_cast<std::size_t>(pr.N)); for (int& v : pos) v = int(r() % P);
            const auto work = [&] { for (int t; (t = next++) < int(got.size());) { const int c = show[t % 5]; const float a = float(std::pow(10., levels[std::size_t(t / 5)] / 20) / std::sqrt(8000.)); V x = noise; for (std::size_t i = 0; i < n; ++i) x[lead + i] += C(std::polar(double(a), 2 * pi * (pos[i / (std::size_t(pr.K) * L)] - 16) * double(i % 128) / 128)); if (c == 7) x = limiter(x); if (c >= 5) x = gate(x, 0); if (c == 4) x = whiten(x); x.erase(x.begin(), x.begin() + long(lead)); got[std::size_t(t)] = score(x, pos, pr.K, c == 3 || c == 7, c == 3 || c == 7); } };
            { std::vector<std::jthread> pool; for (unsigned i = 0; i < threads; ++i) pool.emplace_back(work); }
            std::printf("\n%s\n%-12s", pr.n, "C/N0 dB-Hz"); for (int c : show) std::printf("%9s", chain[c]); std::printf("\n"); for (std::size_t l = 0; l < levels.size(); ++l) { std::printf("%-12.0f", levels[l]); for (int c = 0; c < 5; ++c) std::printf("%9.1f", got[l * 5 + std::size_t(c)]); std::printf("\n"); } }
        return 0; }
    const int only = argc > 3 ? std::atoi(argv[3]) : -1; // one tone length per process
    for (const auto& pr : profs) { if (only >= 0 && &pr != &profs[std::size_t(only)]) continue;
        const bool longest = pr.K > 100; std::printf("\n%s (word %.1f s)\n%-44s", pr.n, pr.K * pr.N * .016, "interferer"); for (auto c : chain) std::printf("%9s", c); std::printf("\n"); double base = 0;
        for (std::size_t q = 0; q < jams.size(); ++q) { if (longest && q != 0 && q != 2) continue; const auto& jam = jams[q]; const int T = longest ? std::min(trials, 2) : trials; std::vector<double> need(std::size_t(8 * T), 1e9); std::atomic<int> next{0};
            const auto work = [&] { for (int t; (t = next++) < T;) { std::mt19937_64 r(77 + unsigned(t)); std::normal_distribution<float> g(0, std::sqrt(.5f)); const std::size_t n = std::size_t(pr.K) * L * std::size_t(pr.N), lead = 72000; V noise(n + lead); for (auto& v : noise) v = {g(r), g(r)}; jam.add(noise, 100 + unsigned(t)); std::vector<int> pos(static_cast<std::size_t>(pr.N)); for (int& p : pos) p = int(r() % P);
                V sig(n + lead); for (std::size_t i = 0; i < n; ++i) sig[lead + i] = C(std::polar(1. / std::sqrt(8000.), 2 * pi * (pos[i / (std::size_t(pr.K) * L)] - 16) * double(i % 128) / 128));
                for (int c = 0; c < 8; ++c) { const auto ok = [&](double cn0) { V x = noise; const float a = float(std::pow(10., cn0 / 20)); for (std::size_t i = lead; i < x.size(); ++i) x[i] += sig[i] * a; if (c == 7) x = limiter(x); if (c >= 5) x = gate(x, jam.slide); if (c == 4) x = whiten(x); x.erase(x.begin(), x.begin() + long(lead)); return score(x, pos, pr.K, c == 3 || c == 7, c == 2 || c == 3 || c >= 6, c == 1) >= 9; };
                    double lo = 4, hi = 48; if (!ok(hi)) continue; while (hi - lo > .3) { const double m = .5 * (lo + hi); (ok(m) ? hi : lo) = m; } need[std::size_t(c * T + t)] = hi; } } };
            std::vector<std::jthread> pool; for (unsigned i = 0; i < threads; ++i) pool.emplace_back(work); pool.clear();
            std::printf("%-44s", jam.name.c_str()); for (int c = 0; c < 8; ++c) { std::vector<double> v(need.begin() + c * T, need.begin() + (c + 1) * T); std::nth_element(v.begin(), v.begin() + T / 2, v.end()); const double m = v[std::size_t(T / 2)]; if (!q && !c) base = m; if (m > 1e8) std::printf("%9s", ">"); else std::printf("%9.1f", m - base); } if (!q) std::printf("   (raw needs %.1f dB-Hz)", base); std::printf("\n"); std::fflush(stdout); }
    }
}
