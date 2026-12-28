// Time-domain and passband-shape statistics of the archived recordings.
// usage: background_shape <audio file>...
// Per recording: 1 ms mean power in 300-2700 Hz (complex envelope), against
// what Gaussian noise of the same bandwidth gives; the share of milliseconds
// far above the running median; how fast the level moves; and the shape of
// the median spectrum (ripple and slope seen by a 2 kHz aperture).
#include "capture_io.hpp"
#include <random>
using namespace cap;
struct Stats { double vd, p99, p999, top, over10, step1s, range10s; };
static std::vector<cd> band(const std::vector<float>& x, double rate, double lo, double hi) {
    // One-sided band extraction by overlap-discard in the transform domain.
    const std::size_t n = 1 << 15, keep = n / 2, pad = n / 4;
    std::vector<cd> out(x.size());
    for (std::size_t at = 0; at < x.size(); at += keep) {
        std::vector<cd> z(n);
        for (std::size_t i = 0; i < n; ++i) { const long j = long(at + i) - long(pad); if (j >= 0 && std::size_t(j) < x.size()) z[i] = x[std::size_t(j)]; }
        fft(z);
        for (std::size_t k = 0; k < n; ++k) { const double hz = double(k) * rate / double(n);
            const double edge = 40; double g = 0;
            if (hz > lo - edge && hz < hi + edge) g = .5 * (std::tanh((hz - lo) / edge * 3) + 1) * .5 * (std::tanh((hi - hz) / edge * 3) + 1);
            z[k] *= 2 * g; }
        fft(z, true);
        for (std::size_t i = 0; i < keep && at + i < x.size(); ++i) out[at + i] = z[pad + i] / double(n);
    }
    return out;
}
static Stats study(const std::vector<cd>& z, double rate) {
    const std::size_t ms = std::size_t(rate * .001);
    double r1 = 0, r2 = 0; for (auto v : z) { r1 += std::abs(v); r2 += std::norm(v); }
    std::vector<double> p; for (std::size_t i = 0; i + ms <= z.size(); i += ms) { double s = 0; for (std::size_t j = 0; j < ms; ++j) s += std::norm(z[i + j]); p.push_back(s / double(ms)); }
    std::vector<double> ratio, sec;
    for (std::size_t i = 0; i + 1000 <= p.size(); i += 1000) { std::vector<double> w(p.begin() + long(i), p.begin() + long(i) + 1000); const double m = quantile(w, .5); sec.push_back(m); for (double v : w) ratio.push_back(v / std::max(m, 1e-9)); }
    std::vector<double> steps, range;
    for (std::size_t i = 1; i < sec.size(); ++i) steps.push_back(std::abs(db(sec[i] / sec[i - 1])));
    for (std::size_t i = 0; i + 10 <= sec.size(); i += 10) range.push_back(db(*std::max_element(sec.begin() + long(i), sec.begin() + long(i) + 10) / *std::min_element(sec.begin() + long(i), sec.begin() + long(i) + 10)));
    const double over = double(std::count_if(ratio.begin(), ratio.end(), [](double v) { return v > 10; })) / double(ratio.size());
    return {20 * std::log10(std::sqrt(r2 / double(z.size())) / (r1 / double(z.size()))), db(quantile(ratio, .99)), db(quantile(ratio, .999)), db(quantile(ratio, 1)), over, quantile(steps, .9), quantile(range, .5)};
}
int main(int argc, char** argv) {
    std::printf("recording\tseconds\tVd_dB\t1ms_p99_dB\t1ms_p99.9_dB\t1ms_max_dB\tshare_of_ms_10dB_over_median\t1s_level_step_p90_dB\t10s_level_range_median_dB\tspectrum_p10_p90_span_dB\tspectrum_max_over_median_dB\n");
    const auto show = [](const std::string& name, const Audio& a) {
        const auto s = study(band(a.x, a.rate, 300, 2700), a.rate);
        // Median (over time) spectrum in 31.25 Hz cells, 64 ms Hann windows.
        const std::size_t len = std::size_t(a.rate * .064); std::size_t n = 1; while (n < 2 * len) n <<= 1;
        const double bin = a.rate / double(n);
        std::vector<std::vector<double>> cells(77);
        for (std::size_t at = 0; at + len <= a.x.size(); at += 4 * len) { std::vector<cd> f(n); for (std::size_t i = 0; i < len; ++i) f[i] = a.x[at + i] * (.5 - .5 * std::cos(2 * pi * double(i) / double(len))); fft(f);
            for (std::size_t c = 0; c < cells.size(); ++c) cells[c].push_back(std::norm(f[std::size_t((300 + 31.25 * double(c)) / bin)])); }
        std::vector<double> m; for (auto& c : cells) m.push_back(db(quantile(c, .5)));
        std::printf("%s\t%.0f\t%.2f\t%.1f\t%.1f\t%.1f\t%.5f\t%.1f\t%.1f\t%.1f\t%.1f\n", name.c_str(), double(a.x.size()) / a.rate, s.vd, s.p99, s.p999, s.top, s.over10, s.step1s, s.range10s,
                    quantile(m, .9) - quantile(m, .1), quantile(m, 1) - quantile(m, .5));
        std::fflush(stdout);
    };
    Audio g; g.rate = 12000; std::mt19937_64 r(1); std::normal_distribution<float> q(0, 1000); g.x.resize(12000 * 300); for (auto& v : g.x) v = q(r);
    show("(Gaussian reference, 12 kHz)", g);
    for (int i = 1; i < argc; ++i) try { std::string s = argv[i]; if (auto c = s.find('@'); c != std::string::npos) s.resize(c); const auto cut = s.find("measurements/"); show(s.substr(cut == std::string::npos ? 0 : cut + 13), read(s)); } catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); }
}
