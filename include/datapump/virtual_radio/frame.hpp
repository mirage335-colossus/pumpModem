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
// A Legacy receiver asks for ordinary band conditions. On transmit the
// same declaration identifies the nominal waveform drive, never its text.
enum class Practice : std::uint32_t {
    off, general, ft8, ft4, psk31, psk63, psk125,
    mfsk_narrow, mfsk_medium, mfsk_wide, morse
};
struct Radio {
    double rx_hz = default_dial_hz, tx_hz = default_dial_hz;
    double latitude = 0, longitude = 0, altitude_m = 0;
    double tx_latitude = 0, tx_longitude = 0, tx_altitude_m = 0;
    std::uint32_t tx_site_valid = 0;
    double power_w = 10;
    // Positive excess above estimated requirement before extra attenuation.
    double margin_db = 0, required_cn0_db = 0;
    // A long integrated waveform can have a zero or negative threshold
    // in dB-Hz. Keep validity independent of the numeric value.
    std::uint32_t cn0_valid = 0;
    void link_budget(double available_db_hz,double margin) {
        margin_db=margin;
        required_cn0_db=available_db_hz-margin;
        cn0_valid=1;
    }
    // Local LEO antenna gain on TX and RX (-12..40 dBi, Auto = 0).
    // Indoor (0..23 dB) and loss floor (100..200 dB) are Tunnel RX controls.
    double antenna_gain_dbi = 0, indoor_loss_db = 0, downlink_loss_db = 145;
    std::uint32_t site_valid = 0, norad = 0;
    Mode rx_mode = Mode::usb, tx_mode = Mode::usb;
    std::int32_t noise_db = -60;
    std::uint32_t spread = 0; // Index into the complete shared Fast spread list.
    std::uint32_t bandwidth_hz = 3000, tone_tenths_hz = 0;
    // The active packet service from the rig plan, even with Auto selected.
    std::uint32_t tunnel_norad = 0;
    Practice practice = Practice::off;
};
// The local transmitter supplies the candidate regenerated Bell 202 waveform
// alongside its real uplink. One fixed 20 ms block holds 24 tone choices.
// A partial burst has no return, even if the shorter return tones all fit.
struct RelayBlock {
    std::uint32_t start=0, complete=0, count=0, tones=0;
    // The source process also supplies its keyed uplink modulation reference
    // so the host can reject audio that does not match its declared AFSK.
    std::uint32_t up_count=0, up_tones=0;
};
struct Input {
    Radio radio;
    std::uint32_t id = 0, listening = 0, transmitting = 0;
    Samples samples{};
    RelayBlock relay{};
};
static_assert(sizeof(Input) <= 4088, "virtual station frame must fit the bounded pipe record");
enum class Source : std::uint32_t { quiet, generated, recording, noise, invalid };
struct Output {
    Samples samples{};
    Source source = Source::quiet;
};
}
