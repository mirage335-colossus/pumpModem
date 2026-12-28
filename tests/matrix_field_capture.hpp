#pragma once

// Offline field conversion shared by the Matrix satellite replay tools.
// Use the original packet clock, phase-continuous dial changes and 2:3 FIR.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace matrix_field {
namespace fs = std::filesystem;
using Complex = std::complex<float>;
constexpr double pi = std::numbers::pi;
constexpr int input_rate = 12000;
constexpr int modem_rate = 8000;

constexpr std::array<int, 8> index_delta{-1,-1,-1,-1,2,4,6,8};
constexpr std::array<int, 89> steps{
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,
    73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,
    408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,
    1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,
    7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,
    22385,24623,27086,29794,32767};

inline std::vector<std::int16_t> read_adpcm(const fs::path& path, std::size_t prefix = 0) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("cannot open ADPCM capture");
    const auto end = in.tellg();
    if (end < 0) throw std::runtime_error("cannot size ADPCM capture");
    if (prefix > static_cast<std::size_t>(end)) throw std::runtime_error("short ADPCM prefix");
    std::vector<std::uint8_t> bytes(prefix ? prefix : static_cast<std::size_t>(end));
    in.seekg(0);
    if (!bytes.empty() && !in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("short ADPCM read");
    std::vector<std::int16_t> audio;
    audio.reserve(bytes.size() * 2);
    int step = 0;
    for (std::size_t pos = 0; pos + 8 <= bytes.size();) {
        if (std::string_view(reinterpret_cast<const char*>(bytes.data() + pos), 4) != "SYNC" ||
            bytes[pos + 4] > 88)
            throw std::runtime_error("invalid ADPCM sync block");
        int index = bytes[pos + 4];
        int value = static_cast<std::int16_t>(bytes[pos + 6] + 256 * bytes[pos + 7]);
        pos += 8;
        for (int n = 0; n < 1001 && pos < bytes.size(); ++n, ++pos) {
            for (int shift : {0, 4}) {
                const int code = (bytes[pos] >> shift) & 15;
                const int diff = (step >> 3) + ((code & 1) ? step >> 2 : 0) +
                    ((code & 2) ? step >> 1 : 0) + ((code & 4) ? step : 0);
                value = std::clamp(value + ((code & 8) ? -diff : diff), -32768, 32767);
                index = std::clamp(index + index_delta[code & 7], 0, 88);
                step = steps[index];
                audio.push_back(static_cast<std::int16_t>(value));
            }
        }
    }
    return audio;
}

struct OrbitPoint { double center{}; };
struct DialPoint { double utc{}, hz{}; };

inline std::vector<DialPoint> read_dials(const fs::path& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open dial timeline");
    std::vector<DialPoint> out;
    double ms{}, hz{};
    unsigned long long bytes{};
    while (in >> ms >> hz >> bytes) out.push_back({ms * .001 + .115, hz});
    if (out.empty()) throw std::runtime_error("dial timeline is empty");
    return out;
}

inline double interpolated_center(const std::vector<OrbitPoint>& orbit, double epoch, double utc) {
    const double sec = utc - epoch;
    if (!(sec >= 0. && sec < orbit.size() - 1)) throw std::runtime_error("capture outside orbit table");
    const auto k = static_cast<std::size_t>(std::floor(sec));
    const double f = sec - static_cast<double>(k);
    return orbit[k].center + f * (orbit[k + 1].center - orbit[k].center);
}

inline double origin_from_packets(const fs::path& path, double packet_lag_seconds,
                           std::size_t rows = 0, double epoch = 0.) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open packet timeline");
    std::vector<double> estimates;
    double ms{};
    unsigned long long cumulative{};
    double requested_hz{};
    std::size_t count = 0;
    while ((!rows || count < rows) && (in >> ms >> cumulative >> requested_hz)) {
        ++count;
        if (epoch && (ms * .001 < epoch + 4 || ms * .001 >= epoch + 50)) continue;
        const auto decoded_samples = (cumulative / 1009 * 1001 + (cumulative % 1009 > 8 ? cumulative % 1009 - 8 : 0)) * 2;
        estimates.push_back(ms * .001 - static_cast<double>(decoded_samples) / input_rate - packet_lag_seconds);
    }
    if (rows && count != rows) throw std::runtime_error("short packet timeline");
    if (estimates.empty()) throw std::runtime_error("packet timeline is empty");
    std::sort(estimates.begin(), estimates.end());
    return estimates[estimates.size() / 100];
}

inline std::array<std::array<float, 96>, 2> make_filter() {
    std::array<std::array<float, 96>, 2> filter{};
    for (int half = 0; half < 2; ++half) for (int k = -47; k <= 48; ++k) {
        const double u = k - half * .5;
        const double a = pi * u * 2. * 1925. / input_rate;
        filter[half][k + 47] = static_cast<float>(2. * 1925. / input_rate *
            (u == 0 ? 1. : std::sin(a) / a) *
            (.42 + .50 * std::cos(pi * u / 48) + .08 * std::cos(2 * pi * u / 48)));
    }
    return filter;
}

inline std::vector<Complex> recenter_audio(const std::vector<std::int16_t>& audio, double t0,
        const std::vector<DialPoint>& dials, const std::vector<OrbitPoint>& orbit, double epoch,
        std::size_t first = 0, std::size_t count = 0, double correction_hz = 0.) {
    // The satellite captures retain 64 samples either side of a requested
    // cut. The RS-44 replay uses the whole file, dropping unavailable taps.
    if (!count) count = audio.size();
    if (first > audio.size() || count > audio.size() - first) throw std::runtime_error("invalid capture cut");
    const auto left = first - std::min<std::size_t>(first,64);
    const auto right = std::min(audio.size(), first + count + 64);
    const auto filter = make_filter();
    std::vector<Complex> out(count * 2 / 3);
    std::vector<Complex> corrected(right - left);
    double phase = 0.;
    std::size_t di = 0;
    for (std::size_t i = left; i < right; ++i) {
        const double utc = t0 + static_cast<double>(i) / input_rate;
        while (di + 1 < dials.size() && dials[di + 1].utc <= utc) ++di;
        const double error = dials[di].hz - interpolated_center(orbit, epoch, utc) - correction_hz;
        const float x = audio[i] / 16384.f;
        corrected[i-left] = Complex(static_cast<float>(std::cos(phase)), static_cast<float>(std::sin(phase))) * x;
        phase += 2 * pi * error / input_rate;
    }
    for (std::size_t j = 0; j < out.size(); ++j) {
        Complex y{};
        for (int k = 0; k < 96; ++k) {
            const auto index = static_cast<long long>(first - left + 3 * j / 2) + k - 47;
            if (index < 0 || static_cast<std::size_t>(index) >= corrected.size()) continue;
            y += corrected[static_cast<std::size_t>(index)] * filter[j % 2][k];
        }
        out[j] = y;
    }
    // Normalize using the full recorded excerpt, with no injected samples.
    double energy = 0.;
    for (const auto z : out) energy += std::norm(z);
    if (!(energy > 0) || !std::isfinite(energy)) throw std::runtime_error("invalid converted audio");
    const float scale = static_cast<float>(std::sqrt(out.size() / energy));
    for (auto& z : out) z *= scale;
    return out;
}

} // namespace matrix_field
