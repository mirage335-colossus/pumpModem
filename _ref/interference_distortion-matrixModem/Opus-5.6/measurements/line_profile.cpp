// Shape and strength of one line in one recording, in the RF frame.
// usage: line_profile <audio>@<dial.tsv> <line Hz> <utc begin> <utc end>
// 1. Mean spectrum around the line at several transform lengths, against
//    the median floor 200-900 Hz away on both sides.
// 2. Power within +/-w Hz of the line less the floor, as C/N0.
// 3. Peak bin over median bin, the display measure, at each length.
// 4. Envelope and frequency statistics of the line in +/-60 Hz.
#include "capture_io.hpp"
using namespace cap;
int main(int argc, char** argv) {
    std::string spec = argv[1], dial_path = spec.substr(spec.find('@') + 1);
    spec.resize(spec.find('@'));
    const double line = std::atof(argv[2]), from = std::atof(argv[3]), to = std::atof(argv[4]);
    (void)argc;
    const auto audio = read(spec);
    const auto dl = dials(dial_path);
    auto packets = dial_path;
    packets.replace(packets.find("-dial"), 5, "");
    const bool ad = spec.ends_with("adpcm");
    const double t0 = origin(packets, ad, ad ? .17 : .1), rate = audio.rate;
    // Mix so that the line's RF frequency lands at zero, phase continuous.
    std::vector<cd> z(audio.x.size());
    double phase = 0;
    std::size_t di = 0;
    for (std::size_t i = 0; i < z.size(); ++i) {
        const double u = t0 + double(i) / rate;
        while (di + 1 < dl.size() && dl[di + 1].utc <= u) ++di;
        z[i] = double(audio.x[i]) * std::polar(1., -phase);
        phase = std::fmod(phase + 2 * pi * (line - dl[di].hz) / rate, 2 * pi);
    }
    const auto a = std::size_t(std::max(0., (from - t0) * rate)), b = std::min(z.size(), std::size_t((to - t0) * rate));
    std::printf("%s line %.0f Hz, %.0f s\n", spec.substr(spec.rfind('/') + 1).c_str(), line, double(b - a) / rate);
    for (double T : {.016, .032, .064, .128, .5, 1.}) {
        const std::size_t len = std::size_t(rate * T);
        std::size_t n = 1; while (n < 2 * len) n <<= 1;
        const double bin = rate / double(n);
        std::vector<double> mean(n), w(len); double w2 = 0;
        for (std::size_t i = 0; i < len; ++i) { w[i] = .5 - .5 * std::cos(2 * pi * (double(i) + .5) / double(len)); w2 += w[i] * w[i]; }
        std::vector<double> crest; std::size_t rows = 0;
        for (std::size_t at = a; at + len <= b; at += len, ++rows) {
            std::vector<cd> f(n);
            for (std::size_t i = 0; i < len; ++i) f[i] = z[at + i] * w[i];
            fft(f);
            std::vector<double> near; double peak = 0;
            for (std::size_t k = 0; k < n; ++k) {
                const double hz = (k < n / 2 ? double(k) : double(k) - double(n)) * bin;
                const double p = std::norm(f[k]);
                mean[k] += p;
                if (std::abs(hz) < 900) { if (k % 2 == 0) near.push_back(p); if (std::abs(hz) < 40) peak = std::max(peak, p); }
            }
            crest.push_back(peak / quantile(near, .5));
        }
        std::vector<double> floor_bins;
        const auto P = [&](double hz) { return mean[std::size_t(std::lround(hz / bin) + long(n)) % n] / double(rows); };
        for (double hz = 200; hz < 900; hz += bin) { floor_bins.push_back(P(hz)); floor_bins.push_back(P(-hz)); }
        const double floor = quantile(floor_bins, .5);
        std::printf("T=%4.0f ms  peak(+/-40 Hz)/median bin: median %5.1f dB p90 %5.1f dB | line power as C/N0 within", T * 1e3, db(quantile(crest, .5)), db(quantile(crest, .9)));
        for (double half : {6., 15., 30., 60.}) {
            double s = 0;
            for (double hz = -half; hz <= half + 1e-9; hz += bin) s += P(hz) / floor - 1;
            std::printf(" %.0f:%.1f", half, db(s * bin));
        }
        std::printf(" dB-Hz\n");
        if (T == 1.) {
            std::printf("mean profile dB over floor (Hz:dB)");
            for (int hz : {-100,-60,-40,-30,-20,-15,-10,-5,0,5,10,15,20,30,40,60,100}) std::printf(" %d:%.1f", hz, db(P(hz) / floor));
            std::printf("\n");
        }
        (void)w2;
    }
    // Line alone: low-pass by 8 ms boxcars twice, then 125 Hz samples.
    const std::size_t dec = std::size_t(rate * .008);
    std::vector<cd> s;
    for (std::size_t at = a; at + 2 * dec <= b; at += dec) {
        cd t{}; for (std::size_t i = 0; i < 2 * dec; ++i) t += z[at + i] * (1. - std::abs(double(i) - double(dec) + .5) / double(dec));
        s.push_back(t / double(dec));
    }
    std::vector<double> e, d; double m1 = 0, m2 = 0; cd lag1{};
    for (std::size_t i = 0; i < s.size(); ++i) { const double p = std::norm(s[i]); e.push_back(p); m1 += p; m2 += p * p;
        if (i) { lag1 += s[i] * std::conj(s[i - 1]); d.push_back(std::arg(s[i] * std::conj(s[i - 1])) / (2 * pi * .008)); } }
    m1 /= double(s.size()); m2 /= double(s.size());
    std::printf("line envelope in ~55 Hz: kurtosis ratio E[p^2]/E[p]^2 = %.2f (1 steady tone, 2 noise-like); p10 %.1f p50 %.1f p90 %.1f dB re mean\n", m2 / (m1 * m1), db(quantile(e, .1) / m1), db(quantile(e, .5) / m1), db(quantile(e, .9) / m1));
    std::printf("8 ms coherence |r1| = %.3f; instantaneous frequency p10 %.1f p50 %.1f p90 %.1f Hz\n", std::abs(lag1) / (m1 * double(s.size() - 1)), quantile(d, .1), quantile(d, .5), quantile(d, .9));
    // Coherence against lag: how long the line stays a sinusoid.
    std::printf("coherence |r(tau)|:");
    for (int lag : {1, 2, 4, 8, 16, 32, 64, 125, 250}) { cd r{}; for (std::size_t i = std::size_t(lag); i < s.size(); ++i) r += s[i] * std::conj(s[i - std::size_t(lag)]); std::printf(" %.0fms %.2f", lag * 8., std::abs(r) / (m1 * double(s.size() - std::size_t(lag)))); }
    std::printf("\n\n");
}
