// What stands above the floor in the archived recordings, before any
// Doppler correction? Reads the recordings, never the modem.
//
// Windows of 0.5 s (Hann, half overlapped, zero-padded). Each spectrum is
// divided by its own local floor: the median over +/-600 Hz divided by ln 2
// (the mean of exponential noise). A first version used +/-150 Hz; the
// skirts of the New Mexico lines filled that span and hid 10 dB of line.
// Windows within 0.3 s of a retune are skipped. In each 50 Hz cell the
// strongest bin at least 10 dB above the floor is a "peak". Its line power
// is summed over +/-30 Hz less the floor. "core" is the share of that power
// within +/-6 Hz: near 1 for a clean carrier, lower for a broad line. For
// exponential noise about 1 in 1,000 cells reaches 10 dB.
//
// Two frames: audio (hum, receiver-made tones stay put) and RF = dial +
// audio (birdies and carriers fixed in radio frequency stay put).
// C/N0 is line power over floor density. "I/N look" compares it with the
// noise in one 62.5 Hz bin: a 16 ms untapered transform with the line on a
// bin. A dial jump over 6 kHz starts a new section.
#include "capture_io.hpp"
#include <map>
using namespace cap;

struct Hit { float cn0, hz, core; };

int main(int argc, char** argv) {
    std::printf("recording\tsection\tframe\tseconds_used\tline_Hz\tshare_of_windows\tC/N0_median\tC/N0_p90\tI/N_look16ms_median\tIQR_Hz\tcore_share\n");
    for (int a = 1; a < argc; ++a) try {
        std::string spec = argv[a], dial_path;
        if (const auto c = spec.find('@'); c != std::string::npos) { dial_path = spec.substr(c + 1); spec.resize(c); }
        const auto cut = spec.find("measurements/");
        const auto name = spec.substr(cut == std::string::npos ? 0 : cut + 13);
        const auto audio = read(spec);
        std::vector<Dial> dl;
        double t0 = 0;
        if (!dial_path.empty()) {
            dl = dials(dial_path);
            auto packets = dial_path;
            packets.replace(packets.find("-dial"), 5, "");
            const bool ad = spec.ends_with("adpcm");
            t0 = origin(packets, ad, ad ? .17 : .1);
        }
        const double lo = 300, hi = std::min(3000., audio.rate * .42);
        const std::size_t len = std::size_t(audio.rate * .5), hop = len / 2;
        std::size_t n = 1;
        while (n < 2 * len) n <<= 1;
        const double bin = audio.rate / double(n);
        std::vector<double> window(len);
        double w1 = 0, w2 = 0;
        for (std::size_t i = 0; i < len; ++i) {
            window[i] = .5 - .5 * std::cos(2 * pi * double(i) / double(len));
            w1 += window[i]; w2 += window[i] * window[i];
        }
        // Summed over bins, a tone of power C gives C w2 n; the floor in each
        // bin is N0 rate w2. So C/N0 = sum(excess / floor) * bin width.
        int section = 0;
        double base = dl.empty() ? 0 : dl.front().hz;
        std::map<int, std::size_t> used;
        std::map<int, double> bases{{0, base}};
        std::map<std::pair<int,int>, std::map<long, std::vector<Hit>>> hits;
        const long k0 = long(lo / bin), k1 = long(hi / bin), side = long(600 / bin), lobe = long(30 / bin), core = long(6 / bin), cell = long(50 / bin);
        for (std::size_t at = 0; at + len <= audio.x.size(); at += hop) {
            const double u0 = t0 + double(at) / audio.rate, u1 = u0 + .5;
            double dial = 0;
            bool skip = false;
            if (!dl.empty()) {
                const auto it = std::upper_bound(dl.begin(), dl.end(), u0, [](double u, const Dial& d) { return u < d.utc; });
                const auto cur = it == dl.begin() ? it : it - 1;
                dial = cur->hz;
                if (u0 - cur->utc < .3 && cur != dl.begin()) skip = true;
                if (it != dl.end() && it->utc < u1 + .1) skip = true;
                if (std::abs(dial - base) > 6000) { base = dial; bases[++section] = base; }
            }
            if (skip) continue;
            std::vector<cd> z(n);
            for (std::size_t i = 0; i < len; ++i) z[i] = audio.x[at + i] * window[i];
            fft(z);
            std::vector<double> p(std::size_t(k1 + side + 1));
            for (long k = std::max(0L, k0 - side); k <= k1 + side; ++k) p[std::size_t(k)] = std::norm(z[std::size_t(k)]);
            ++used[section];
            for (long c = k0; c + cell <= k1; c += cell) {
                std::vector<double> near;
                for (long j = std::max(0L, c - side); j < std::min(c + side, k1 + side); j += 4) near.push_back(p[std::size_t(j)]);
                const double floor = quantile(near, .5) / std::log(2.);
                const long k = std::max_element(p.begin() + c, p.begin() + c + cell) - p.begin();
                if (!(floor > 1e-9) || p[std::size_t(k)] < 10 * floor) continue;
                double s = 0, inner = 0;
                for (long j = std::max(1L, k - lobe); j <= k + lobe; ++j) {
                    const double e = p[std::size_t(j)] / floor - 1;
                    s += e;
                    if (std::abs(j - k) <= core) inner += e;
                }
                if (!(s > 0)) continue;
                const float cn0 = float(s * bin), share = float(inner / s);
                hits[{section, 0}][std::lround(double(k) * bin / 50)].push_back({cn0, float(double(k) * bin), share});
                if (!dl.empty()) hits[{section, 1}][std::lround((double(k) * bin + dial - bases[section]) / 50)].push_back({cn0, float(double(k) * bin + dial - bases[section]), share});
            }
        }
        for (auto& [s, count] : used) for (int f = 0; f < (dl.empty() ? 1 : 2); ++f) {
            if (count < 16) continue;
            struct Out { double hz, share, med, p90, iqr, core; };
            std::vector<Out> out;
            auto& h = hits[{s, f}];
            std::map<long, bool> taken;
            while (true) {                       // strongest cell pair first
                long best = 0; std::size_t most = 0;
                for (auto& [c, v] : h) {
                    if (taken[c]) continue;
                    std::size_t m = v.size();
                    if (auto it = h.find(c + 1); it != h.end() && !taken[c + 1]) m += it->second.size();
                    if (m > most) { most = m; best = c; }
                }
                if (most < std::max<std::size_t>(6, count / 5) || out.size() >= 12) break;
                std::vector<Hit> v = h[best];
                if (h.count(best + 1) && !taken[best + 1]) v.insert(v.end(), h[best + 1].begin(), h[best + 1].end());
                taken[best] = taken[best + 1] = true;
                std::vector<double> c, z, d;
                for (const auto& x : v) { c.push_back(x.cn0); z.push_back(x.hz); d.push_back(x.core); }
                out.push_back({quantile(z, .5) + (f ? bases[s] : 0.), std::min(1., double(most) / double(count)), db(quantile(c, .5)),
                               db(quantile(c, .9)), quantile(z, .75) - quantile(z, .25), quantile(d, .5)});
            }
            if (out.empty()) std::printf("%s\t%d\t%s\t%.0f\tnone in 20%% of windows\n", name.c_str(), s, f ? "RF" : "audio", double(count) * .25);
            for (auto& o : out)
                std::printf("%s\t%d\t%s\t%.0f\t%.1f\t%.2f\t%.1f\t%.1f\t%.1f\t%.1f\t%.2f\n", name.c_str(), s, f ? "RF" : "audio", double(count) * .25,
                            o.hz, o.share, o.med, o.p90, o.med - db(62.5), o.iqr, o.core);
        }
        std::fflush(stdout);
    } catch (const std::exception& e) { std::fprintf(stderr, "%s: %s\n", argv[a], e.what()); }
}
