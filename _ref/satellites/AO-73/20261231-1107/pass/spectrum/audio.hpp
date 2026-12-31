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

#include <complex>
#include <ctime>
#include <numeric>
#include <map>
#include <string>
#include <sstream>
#include <iomanip>
namespace fs = std::filesystem;
constexpr double pi = std::numbers::pi;
constexpr int rate = 12000, samples = 90000, slots = 77;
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
    size_t bytes=fs::file_size(path);
    std::vector<unsigned char> data(bytes);
    if (!input.read(reinterpret_cast<char*>(data.data()), bytes))
        throw std::runtime_error("short read");
    std::vector<std::int16_t> audio;
    audio.reserve(2 * bytes);
    // The field conversion held the last IMA step across SYNC headers.
    // The predictor and index reload at each header, and the first nibble
    // of the entire file uses step zero. Preserve that behavior for replay.
    int step = 0;
    for (std::size_t pos = 0; pos < bytes;) {
        if (bytes-pos < 8)break; if (!std::equal(data.begin()+pos, data.begin()+pos+4, "SYNC")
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
