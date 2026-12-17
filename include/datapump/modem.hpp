#pragma once
#include "datapump/crypto.hpp"
#include "datapump/types.hpp"
#include <complex>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace datapump::modem {
inline constexpr double minimum_bandwidth_hz = 0.001;
inline constexpr double maximum_bandwidth_hz = 30000000;
// Geometry used by the shared waveform display.
struct Config {
    std::uint32_t sample_rate=6000;
    double carrier_hz=1500,bandwidth_hz=1200;
};
struct Wav { std::uint32_t sample_rate; std::vector<float> samples; };
void validate(const Config& config);
void write_wav(std::ostream& output, std::span<const float> samples, std::uint32_t sample_rate);
Wav read_wav(std::istream& input, std::size_t memory_limit = default_memory_limit);
}
