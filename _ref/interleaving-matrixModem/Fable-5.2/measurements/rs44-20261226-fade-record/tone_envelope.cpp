// Measurement tool (research material; not modem code).
//
// Reads a 16-bit mono WAV and, for each tone slot of a known duration on a known
// time grid, reports the strongest spectral line in a band and the noise level.
// Used on the archived, Doppler-tracked listening excerpts of the 26 December
// 2026 RS-44 Matrix transmission to obtain a record of received tone strength
// against time. It does not use the transmitted payload or the keyed tone
// schedule: it only looks for one strong line per slot.
//
// Usage: tone_envelope FILE.wav GRID_OFFSET_S SLOT_S F_LO_HZ F_HI_HZ [NOISE_LO_HZ NOISE_HI_HZ | spectrum]
//   GRID_OFFSET_S  time of a slot boundary relative to the first sample
//   NOISE_LO/HI    band whose median bin power is the noise reference
//                  (default: the search band). Use a band inside the flat
//                  part of the recording's audio passband.
//   spectrum       print the average spectrum in 31.25 Hz bins instead
//
// Per slot it prints: slot start (s), the median bin power in the noise band
// (dB, arbitrary reference), then for each of the five strongest lines in the
// search band (each at least 20 Hz from every stronger one) its frequency (Hz)
// and its power over that median (dB).
//
// Scale. The slot is transformed with a rectangular window and zero padding.
// For a steady tone filling the slot, peak power over the MEAN noise bin power
// equals the tone energy over the noise density (Es/N0) plus one. The median
// of exponentially distributed noise power is ln 2 times its mean, so
// Es/N0 = (line over median) * ln 2 - 1, that is the printed dB minus 1.59 dB
// for a strong line.
//
// Build: g++ -O2 -std=c++17 tone_envelope.cpp -o tone_envelope

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

static void fft(std::vector<std::complex<double>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double angle = -2 * M_PI / double(len);
        const std::complex<double> step(std::cos(angle), std::sin(angle));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> w(1);
            for (std::size_t k = 0; k < len / 2; ++k, w *= step) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 6) { std::fprintf(stderr, "usage: see source\n"); return 2; }
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<char> raw((std::istreambuf_iterator<char>(in)), {});
    if (raw.size() < 44 || std::memcmp(raw.data(), "RIFF", 4)) { std::fprintf(stderr, "not a WAV\n"); return 1; }
    std::uint32_t rate = 0; std::uint16_t channels = 0, bits = 0;
    std::size_t at = 12, data_at = 0, data_size = 0;
    while (at + 8 <= raw.size()) {
        std::uint32_t size; std::memcpy(&size, &raw[at + 4], 4);
        if (!std::memcmp(&raw[at], "fmt ", 4)) {
            std::memcpy(&channels, &raw[at + 10], 2); std::memcpy(&rate, &raw[at + 12], 4); std::memcpy(&bits, &raw[at + 22], 2);
        } else if (!std::memcmp(&raw[at], "data", 4)) { data_at = at + 8; data_size = std::min<std::size_t>(size, raw.size() - data_at); break; }
        at += 8 + size + (size & 1);
    }
    if (channels != 1 || bits != 16 || !data_at) { std::fprintf(stderr, "need 16-bit mono\n"); return 1; }
    const std::size_t count = data_size / 2;
    std::vector<double> x(count);
    for (std::size_t i = 0; i < count; ++i) { std::int16_t v; std::memcpy(&v, &raw[data_at + 2 * i], 2); x[i] = v; }
    const double grid = std::atof(argv[2]), slot = std::atof(argv[3]), lo = std::atof(argv[4]), hi = std::atof(argv[5]);
    const bool spectrum = argc > 6 && std::string(argv[6]) == "spectrum";
    const double noise_lo = !spectrum && argc > 7 ? std::atof(argv[6]) : lo;
    const double noise_hi = !spectrum && argc > 7 ? std::atof(argv[7]) : hi;
    const std::size_t slot_samples = std::size_t(std::llround(slot * rate));
    std::size_t n = 1; while (n < 2 * slot_samples) n <<= 1;
    const double bin = double(rate) / double(n);
    std::printf("# file %s  rate %u  samples %zu  duration %.3f s  slot %.4f s  fft %zu  bin %.4f Hz\n", argv[1], rate, count,
                double(count) / rate, slot, n, bin);
    double first = grid;
    while (first < 0) first += slot;
    while (first - slot >= 0) first -= slot;
    std::vector<double> average(std::size_t(std::ceil(4000. / 31.25)), 0.);
    std::size_t slots = 0;
    if (!spectrum) std::printf("# search %.1f to %.1f Hz  noise reference %.1f to %.1f Hz\n# start_s median_db then five times: line_hz line_over_median_db\n", lo, hi, noise_lo, noise_hi);
    for (double start = first; (start + slot) * rate <= double(count); start += slot, ++slots) {
        const std::size_t s0 = std::size_t(std::llround(start * rate));
        std::vector<std::complex<double>> a(n);
        for (std::size_t i = 0; i < slot_samples; ++i) a[i] = x[s0 + i];
        fft(a);
        if (spectrum) {
            for (std::size_t k = 0; k < n / 2; ++k) {
                const std::size_t b = std::size_t(k * bin / 31.25);
                if (b < average.size()) average[b] += std::norm(a[k]);
            }
            continue;
        }
        const std::size_t k0 = std::size_t(lo / bin), k1 = std::size_t(hi / bin);
        std::vector<double> power(k1 - k0 + 1);
        for (std::size_t k = k0; k <= k1; ++k) power[k - k0] = std::norm(a[k]);
        std::vector<double> sorted;
        for (std::size_t k = std::size_t(noise_lo / bin); k <= std::size_t(noise_hi / bin); ++k) sorted.push_back(std::norm(a[k]));
        std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
        const double median = sorted[sorted.size() / 2];
        // The five strongest lines, each at least 20 Hz from every stronger one.
        const std::size_t guard = std::size_t(20. / bin);
        std::printf("%9.3f %7.2f", start, 10 * std::log10(median));
        for (int line = 0; line < 5; ++line) {
            const std::size_t peak = std::max_element(power.begin(), power.end()) - power.begin();
            std::printf(" %9.2f %6.2f", (k0 + peak) * bin, 10 * std::log10(power[peak] / median));
            for (std::size_t k = peak > guard ? peak - guard : 0; k < std::min(power.size(), peak + guard + 1); ++k) power[k] = 0;
        }
        std::printf("\n");
    }
    if (spectrum) {
        const double top = *std::max_element(average.begin(), average.end());
        for (std::size_t b = 0; b < average.size(); ++b) std::printf("%8.2f %7.2f\n", b * 31.25, 10 * std::log10(average[b] / top + 1e-30));
    }
    return 0;
}
