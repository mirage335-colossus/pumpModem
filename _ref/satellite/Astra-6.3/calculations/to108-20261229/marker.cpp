// Offline reconstruction of the two marker pairs from the 29 Dec 2026 TO-108 pass.
// Validate the reconstruction against bank/LOW.s16 before using SHIFT as a template.
#include "datapump/satellite/gp.hpp"
#include "datapump/satellite/orbit.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::satellite;
constexpr Site cedar_park{30.5052, -97.8203, 240.};
constexpr double sample_rate = 48000.;
constexpr double tau = 2. * std::numbers::pi;

std::vector<std::int16_t> marker(const Orbit& orbit, double start, double uplink, double dial) {
    const auto factor = [&](double seconds) {
        const auto state = orbit.at(start + seconds, cedar_park).value();
        return 1. - state.range_rate_km_s / 299792.458;
    };
    if (std::round(uplink / factor(7.) + 1500.) != dial)
        throw std::runtime_error("Unexpected recorded dial. Check orbit and epoch.");
    std::vector<std::int16_t> pcm;
    auto silence = [&](int count) { pcm.resize(pcm.size() + count); };
    auto tone = [&](int count, double offset = 0.) {
        const auto first = pcm.size();
        auto pitch = [&](int k) {
            return dial - (uplink + offset) / factor((first + k) / sample_rate);
        };
        double phase = 0., hz = 0., step = 0.;
        for (int k = 0; k < count; ++k) {
            if (k % 480 == 0) {
                hz = pitch(k);
                step = (pitch(k + 480) - hz) / 480.;
            }
            const double r = std::min({1., k / 240., (count - 1 - k) / 240.});
            const double envelope = .5 - .5 * std::cos(std::numbers::pi * r);
            pcm.push_back(std::lround(31000. * envelope * std::sin(phase)));
            phase = std::remainder(phase + tau * hz / sample_rate, tau);
            hz += step;
        }
    };
    tone(223200);
    silence(13440);
    tone(256800, 375.);
    silence(9600);
    for (std::string_view letter : {".-", "-...", "...--", ".--.", ".."}) {
        for (char symbol : letter) {
            tone(symbol == '.' ? 3200 : 9600);
            silence(3200);
        }
        silence(6400);
    }
    silence(2400);
    if (pcm.size() != 684640) throw std::runtime_error("Marker length changed");
    return pcm;
}

void write_new(const char* path, const std::vector<std::int16_t>& pcm) {
    static_assert(std::endian::native == std::endian::little);
    auto* file = std::fopen(path, "wbx");
    if (!file) throw std::runtime_error(std::string("Cannot create new file ") + path);
    const auto count = std::fwrite(pcm.data(), sizeof(pcm[0]), pcm.size(), file);
    if (std::fclose(file) != 0 || count != pcm.size()) throw std::runtime_error("Short write");
}
} // namespace

int main() try {
    std::ifstream input("AMSAT-GP.kvn", std::ios::binary);
    if (!input) throw std::runtime_error("Missing AMSAT-GP.kvn");
    const std::string raw{std::istreambuf_iterator<char>(input), {}};
    const Orbit orbit(parse_gp_kvn(raw).at(44881));
    const auto low = marker(orbit, 1798517306.440, 435275000., 435269103.);
    const auto shift = marker(orbit, 1798517680., 435295000., 435306379.);
    write_new("LOW-reconstructed.s16", low);
    write_new("SHIFT-reconstructed.s16", shift);
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
