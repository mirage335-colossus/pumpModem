// Readers for the archived field recordings, shared by the measurement
// programs in this directory. Read only. Standard library only.
// ADPCM layout and timing convention follow tests/matrix_rs44_replay.cpp.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace cap {
using cd = std::complex<double>;
constexpr double pi = std::numbers::pi;

// In-place radix-2 transform. Forward, unscaled.
inline void fft(std::vector<cd>& a, bool inverse = false) {
    const std::size_t n = a.size();
    if (n & (n - 1)) throw std::runtime_error("transform length must be a power of two");
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    static thread_local std::vector<cd> w;
    static thread_local std::size_t wn = 0;
    if (wn != n) {
        w.resize(n / 2);
        for (std::size_t k = 0; k < n / 2; ++k) w[k] = std::polar(1., -2 * pi * double(k) / double(n));
        wn = n;
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const std::size_t step = n / len;
        for (std::size_t i = 0; i < n; i += len)
            for (std::size_t k = 0; k < len / 2; ++k) {
                const cd t = inverse ? std::conj(w[k * step]) : w[k * step];
                const cd u = a[i + k], v = a[i + k + len / 2] * t;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
    }
}

struct Audio { std::vector<float> x; double rate = 0; };

inline std::vector<std::uint8_t> bytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<std::uint8_t> b(std::size_t(in.tellg()));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
    return b;
}

inline std::vector<float> adpcm(const std::vector<std::uint8_t>& b) {
    static const std::array<int, 8> delta{-1,-1,-1,-1,2,4,6,8};
    static const std::array<int, 89> steps{
        7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,
        73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,
        408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,
        1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,
        7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,
        22385,24623,27086,29794,32767};
    std::vector<float> out;
    out.reserve(b.size() * 2);
    int step = 0;
    for (std::size_t p = 0; p + 8 <= b.size();) {
        if (std::memcmp(b.data() + p, "SYNC", 4) || b[p + 4] > 88) throw std::runtime_error("bad ADPCM block");
        int index = b[p + 4], value = std::int16_t(b[p + 6] + 256 * b[p + 7]);
        p += 8;
        for (int n = 0; n < 1001 && p < b.size(); ++n, ++p)
            for (int s : {0, 4}) {
                const int c = (b[p] >> s) & 15;
                const int d = (step >> 3) + (c & 1 ? step >> 2 : 0) + (c & 2 ? step >> 1 : 0) + (c & 4 ? step : 0);
                value = std::clamp(value + (c & 8 ? -d : d), -32768, 32767);
                index = std::clamp(index + delta[c & 7], 0, 88);
                step = steps[index];
                out.push_back(float(value));
            }
    }
    return out;
}

inline Audio read(const std::string& path) {
    const auto b = bytes(path);
    const auto ext = path.substr(path.rfind('.') + 1);
    Audio a;
    const auto s16 = [&](std::size_t at, std::size_t end, unsigned channels) {
        for (; at + 2 * channels <= end; at += 2 * channels)
            a.x.push_back(float(std::int16_t(b[at] | (b[at + 1] << 8))));
    };
    if (ext == "adpcm") { a.x = adpcm(b); a.rate = 12000; }
    else if (ext == "s16") { s16(0, b.size(), 1); a.rate = 12000; }
    else if (ext == "pcm") { s16(0, b.size(), 1); a.rate = 48000; }
    else if (ext == "f32") {
        a.x.resize(b.size() / 4);
        std::memcpy(a.x.data(), b.data(), a.x.size() * 4);
        a.rate = 8000;
    } else if (ext == "wav") {
        const auto u32 = [&](std::size_t i) { return std::uint32_t(b[i] | b[i+1] << 8 | b[i+2] << 16) + (std::uint32_t(b[i+3]) << 24); };
        unsigned channels = 1, bits = 16;
        for (std::size_t p = 12; p + 8 <= b.size();) {
            const auto n = u32(p + 4);
            if (!std::memcmp(b.data() + p, "fmt ", 4)) {
                channels = b[p + 10]; a.rate = u32(p + 12); bits = b[p + 22];
            } else if (!std::memcmp(b.data() + p, "data", 4)) {
                if (bits != 16) throw std::runtime_error("only 16-bit WAV is read");
                s16(p + 8, std::min<std::size_t>(b.size(), p + 8 + n), channels);
                break;
            }
            p += 8 + n + (n & 1);
        }
    } else throw std::runtime_error("unknown format " + path);
    return a;
}

struct Dial { double utc, hz; };
// Commands take effect about 115 ms after the logged command time.
inline std::vector<Dial> dials(const std::string& path) {
    std::ifstream in(path);
    std::vector<Dial> d;
    double ms, hz, n;
    while (in >> ms >> hz >> n) d.push_back({ms * .001 + .115, hz});
    return d;
}

// First percentile of packet arrival less decoded duration, less the lag.
inline double origin(const std::string& path, bool is_adpcm, double lag, std::size_t rows = ~std::size_t{}) {
    std::ifstream in(path);
    std::vector<double> e;
    double ms, hz;
    unsigned long long n;
    while (e.size() < rows && in >> ms >> n >> hz) {
        const double samples = is_adpcm ? double((n / 1009 * 1001 + (n % 1009 > 8 ? n % 1009 - 8 : 0)) * 2) : double(n / 2);
        e.push_back(ms * .001 - samples / 12000. - lag);
    }
    if (e.empty()) throw std::runtime_error("no packets in " + path);
    std::sort(e.begin(), e.end());
    return e[e.size() / 100];
}

template<class V> double quantile(V v, double q) {
    if (v.empty()) return NAN;
    const auto k = std::min(v.size() - 1, std::size_t(q * double(v.size())));
    std::nth_element(v.begin(), v.begin() + std::ptrdiff_t(k), v.end());
    return v[k];
}
inline double db(double r) { return 10 * std::log10(std::max(r, 1e-30)); }
} // namespace cap
