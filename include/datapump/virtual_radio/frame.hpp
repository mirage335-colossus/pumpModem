#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace datapump::virtual_radio {
inline constexpr unsigned default_dial_hz = 1'853'500;
inline constexpr unsigned sample_rate = 48000;
inline constexpr std::size_t block_size = 960;
inline constexpr std::size_t max_stations = 8;
using Samples = std::array<float, block_size>;
enum class Mode : std::uint32_t { usb, lsb, am, fm, if12 };
struct Radio {
    double rx_hz = default_dial_hz, tx_hz = default_dial_hz;
    double latitude = 0, longitude = 0, altitude_m = 0;
    double tx_latitude = 0, tx_longitude = 0, tx_altitude_m = 0;
    std::uint32_t tx_site_valid = 0;
    double power_w = 10;
    // Positive excess above estimated requirement before extra attenuation.
    double margin_db = 0, required_cn0_db = 0;
    std::uint32_t site_valid = 0, norad = 0;
    Mode rx_mode = Mode::usb, tx_mode = Mode::usb;
    std::int32_t noise_db = -60;
    std::uint32_t spread = 0; // Index into the complete shared Fast spread list.
    std::uint32_t bandwidth_hz = 3000, tone_tenths_hz = 0;
};
struct Input {
    Radio radio;
    std::uint32_t id = 0, listening = 0, transmitting = 0;
    Samples samples{};
};
enum class Source : std::uint32_t { quiet, generated, recording, noise, invalid };
struct Output {
    Samples samples{};
    Source source = Source::quiet;
};
}
