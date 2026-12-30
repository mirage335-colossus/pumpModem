#include "datapump/virtual_radio/archive.hpp"
#include "datapump/virtual_radio/flac.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace datapump::virtual_radio;
constexpr std::uint64_t max_raw_bytes = 512ull * 1024 * 1024;
constexpr std::uint64_t max_flac_bytes = 32ull * 1024 * 1024;

template<class T>
T integer(std::string_view value, const char* name) {
    T result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size())
        throw std::runtime_error(std::string("invalid ") + name);
    return result;
}

double real(std::string_view value, const char* name) {
    double result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size() || !std::isfinite(result))
        throw std::runtime_error(std::string("invalid ") + name);
    return result;
}

std::vector<std::int16_t> load_s16le(const std::filesystem::path& source) {
    std::error_code ec;
    const auto length = std::filesystem::file_size(source, ec);
    if (ec || length == 0 || length > max_raw_bytes || length % 2 != 0)
        throw std::runtime_error("input must be a nonempty, even-sized s16le file of at most 512 MiB");
    std::ifstream input(source, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open the PCM input");
    std::vector<unsigned char> bytes(static_cast<std::size_t>(length));
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!input || input.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("PCM input changed or could not be read completely");
    std::vector<std::int16_t> samples(bytes.size() / 2);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto bits = static_cast<std::uint16_t>(std::uint16_t(bytes[i * 2]) |
                          static_cast<std::uint16_t>(std::uint16_t(bytes[i * 2 + 1]) << 8));
        samples[i] = std::bit_cast<std::int16_t>(bits);
    }
    return samples;
}

std::vector<std::int16_t> load_flac(const std::filesystem::path& source) {
    std::error_code ec;
    const auto length = std::filesystem::file_size(source, ec);
    if (ec || length == 0 || length > max_flac_bytes)
        throw std::runtime_error("FLAC input must be nonempty and at most 32 MiB");
    std::ifstream input(source, std::ios::binary);
    std::vector<std::byte> bytes(static_cast<std::size_t>(length));
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!input || input.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("FLAC input changed or could not be read completely");
    return decode_starter_flac(bytes);
}

void usage() {
    std::cerr << "Usage\n  virtual_starter --import-s16 INPUT FREQ_HZ LOW_HZ HIGH_HZ "
                 "UTC_SAMPLE_ZERO IF_HZ LOW_OFFSET_HZ HIGH_OFFSET_HZ\n\n"
                 "Imports exact 48 kHz mono signed-16 PCM. "
                 "The archive is always datapump.dpvtr beside this executable.\n"
                 "LOW/HIGH describe the catalog row. Offsets describe the recorded "
                 "RF span relative to FREQ_HZ.\n";
}
}

int main(int argc, char** argv) {
    try {
        if (argc != 10 || std::string_view(argv[1]) != "--import-s16") {
            usage();
            return 2;
        }
        if constexpr (std::endian::native != std::endian::little)
            throw std::runtime_error("this importer currently requires a little-endian host");

        const std::filesystem::path source = argv[2];
        const auto frequency = integer<std::int64_t>(argv[3], "frequency");
        const auto low = integer<std::int64_t>(argv[4], "low frequency");
        const auto high = integer<std::int64_t>(argv[5], "high frequency");
        const double utc = real(argv[6], "sample-zero UTC");
        const int if_hz = integer<int>(argv[7], "IF reference");
        const int low_offset = integer<int>(argv[8], "low RF offset");
        const int high_offset = integer<int>(argv[9], "high RF offset");
        if (frequency <= 0 || low <= 0 || high < low || utc < 0 || utc >= 1e12 ||
            if_hz < 0 || if_hz > 24000 || low_offset >= high_offset ||
            low_offset < -24000 || high_offset > 24000)
            throw std::runtime_error("recording metadata is outside supported RF or time bounds");

        auto pcm = source.extension() == ".flac" ? load_flac(source) : load_s16le(source);
        if (pcm.size() > 48000ull * 300)
            throw std::runtime_error("starter capture exceeds the five-minute limit");
        if (!flac_available()) throw std::runtime_error("in-process libFLAC is unavailable");
        std::vector<float> window_rms;
        constexpr std::size_t noise_window=12000;
        window_rms.reserve((pcm.size()+noise_window-1)/noise_window);
        for (std::size_t start=0;start<pcm.size();start+=noise_window) {
            const auto end=std::min(pcm.size(),start+noise_window);
            long double power=0;
            for (std::size_t i=start;i<end;++i) {
                const auto normalized=static_cast<long double>(pcm[i])/32768.L;
                power+=normalized*normalized;
            }
            window_rms.push_back(static_cast<float>(std::sqrt(power/static_cast<long double>(end-start))));
        }
        std::ranges::sort(window_rms);
        const auto noise_rms=window_rms[(window_rms.size()-1)/10];
        Archive archive;
        Clip clip{{frequency, low, high}, utc, if_hz, low_offset, high_offset, noise_rms,
                  static_cast<std::uint64_t>(pcm.size())};
        archive.append(clip, pcm);
        std::cout << "Appended " << pcm.size() << " exact s16 samples to datapump.dpvtr.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "virtual_starter: " << error.what() << '\n';
        return 1;
    }
}
