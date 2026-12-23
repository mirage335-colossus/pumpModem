// Rebuild the 77 Highland FT4 research slots of 2026-12-23, offline.
// g++ -std=c++20 -O2 -ffp-contract=off highland-ft4-audio.cpp -o highland-audio
// highland-audio ../measurements/rs44-highland-20261223 NEW_OUTPUT_DIRECTORY
// This reproduces the recorded experiment, including its clock and codec
// assumptions. There is no connection to the application or a live receiver.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
namespace fs = std::filesystem;
constexpr double pi = std::numbers::pi;
constexpr int rate = 12000, samples = 90000, slots = 77;
constexpr int first = 1798035675; // 14:21:15 UTC
constexpr double audio_origin = 1798035673.6385;
constexpr double reference = 435609300.0;
constexpr std::size_t bytes = 3507008;
constexpr std::array delta{-1,-1,-1,-1,2,4,6,8};
constexpr std::array steps{
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,
    73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,
    408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,
    1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,
    7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,
    22385,24623,27086,29794,32767};

std::vector<std::int16_t> read_audio(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    std::vector<unsigned char> data(bytes);
    if (!input.read(reinterpret_cast<char*>(data.data()), bytes) || input.peek() != EOF)
        throw std::runtime_error("Expected the 3507008-byte Highland capture");
    std::vector<std::int16_t> audio;
    audio.reserve(2 * bytes);
    // The field conversion held the last IMA step across SYNC headers.
    // The predictor and index reload at each header, and the first nibble
    // of the entire file uses step zero. Preserve that behavior for replay.
    int step = 0;
    for (std::size_t pos = 0; pos < bytes;) {
        if (bytes-pos < 8 || !std::equal(data.begin()+pos, data.begin()+pos+4, "SYNC")
            || data[pos+4] > 88)
            throw std::runtime_error("Invalid ADPCM block");
        int index = data[pos+4];
        int value = static_cast<std::int16_t>(data[pos+6] + 256 * data[pos+7]);
        pos += 8;
        // 1001 bytes per full block, then a partial block at the end.
        for (int n = 0; n < 1001 && pos < bytes; ++n, ++pos) {
            for (int shift : {0, 4}) {
                const int code = (data[pos] >> shift) & 15;
                const int diff = (step >> 3) + ((code&1) ? step >> 2 : 0) +
                    ((code&2) ? step >> 1 : 0) + ((code&4) ? step : 0);
                value = std::clamp(value + ((code&8) ? -diff : diff), -32768, 32767);
                index = std::clamp(index + delta[code&7], 0, 88);
                step = steps[index];
                audio.push_back(static_cast<std::int16_t>(value));
            }
        }
    }
    return audio;
}

struct Dial { double utc, hz; };
struct Track {
    std::array<Dial,78> dial;
    std::array<double,579> doppler;
    explicit Track(const fs::path& directory) {
        // Command UTC in Unix seconds, requested USB dial in Hz.
        std::ifstream commands(directory/"dial.tsv");
        double previous = first - 2;
        for (auto& d : dial) {
            if (!(commands >> d.utc >> d.hz) || !(d.utc > previous && d.utc < first+578)
                || !(std::abs(d.hz-reference) < 10000))
                throw std::runtime_error("Invalid dial series");
            previous = d.utc;
            d.utc += .055; // assumed dial update latency
        }
        if (dial.front().utc > first || !(commands >> std::ws).eof())
            throw std::runtime_error("Wrong dial coverage");
        // Whole UTC second and predicted downlink shift in Hz.
        std::ifstream geometry(directory/"doppler.tsv");
        int second = first;
        for (auto& hz : doppler) {
            int utc;
            if (!(geometry >> utc >> hz) || utc != second++ || !(std::abs(hz) < 10000))
                throw std::runtime_error("Invalid Doppler series");
        }
        if (!(geometry >> std::ws).eof()) throw std::runtime_error("Extra Doppler records");
    }
};

// One 7.5-second file, mono 16-bit little-endian PCM.
void save(const fs::path& directory, int utc, const std::vector<std::int16_t>& pcm) {
    char name[32];
    std::snprintf(name, sizeof(name), "261223_%02d%02d%02d.wav",
                  utc/3600%24, utc/60%60, utc%60);
    std::vector<unsigned char> wav;
    wav.reserve(44 + 2*samples);
    auto append = [&](std::uint32_t word, int length) {
        for (int i = 0; i < length; ++i) wav.push_back((word >> (8*i)) & 255);
    };
    for (const auto field : {0x46464952,36+2*samples,0x45564157,0x20746d66,16,
                             65537,rate,2*rate,1048578,0x61746164,2*samples})
        append(field,4);
    for (const auto v : pcm) append(static_cast<std::uint16_t>(v),2);
    auto* file = std::fopen((directory/name).string().c_str(),"wbx");
    if (!file) throw std::runtime_error("Cannot create a new WAV file");
    const auto written = std::fwrite(wav.data(),1,wav.size(),file);
    if (std::fclose(file) || written != wav.size()) throw std::runtime_error("WAV write failed");
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 3) throw std::runtime_error("Usage: highland-audio INPUT_DIR NEW_OUTPUT_DIR");
    const fs::path input = argv[1], output = argv[2];
    const Track track(input);
    const auto audio = read_audio(input/"remote.adpcm");
    if (!fs::create_directory(output)) throw std::runtime_error("Output directory already exists");

    std::array<double,65> h{};
    for (int m = -31; m <= 31; m += 2)
        h[m+32] = 2./(pi*m) * (.5 + .5*std::cos(pi*m/32));
    std::vector<std::int16_t> pcm(samples);
    std::size_t command = 0;
    for (int slot = 0; slot < slots; ++slot) {
        const double start = first + 7.5*slot;
        const int offset = int(std::lround((start-audio_origin)*rate));
        double phase = 0; // each corrected slot has its own phase origin
        for (int i = 0; i < samples; ++i) {
            const int j = offset+i;
            const double utc = start + double(i)/rate;
            while (command+1 < track.dial.size() && track.dial[command+1].utc <= utc) ++command;
            const int sec = int(utc)-first;
            const auto& dop = track.doppler;
            const double shift = track.dial[command].hz-reference -
                (dop[sec] + (utc-(first+sec))*(dop[sec+1]-dop[sec]));
            double quadrature = 0;
            for (int m = -31; m <= 31; m += 2) quadrature += h[m+32]*audio[j-m];
            const double mixed = audio[j]*std::cos(phase) - quadrature*std::sin(phase);
            pcm[i] = static_cast<std::int16_t>(std::clamp(std::lround(mixed),-32768L,32767L));
            phase += 2*pi*shift/rate;
        }
        save(output, int(start), pcm);
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
