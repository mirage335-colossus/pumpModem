#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace datapump::tunnel {

struct TransmitOptions {
    // A repeated frame may set AX.25's has-been-repeated bit on its path.
    bool path_repeated = false;
    // Allows a simulator to represent relays with different flag padding.
    std::uint8_t opening_flags = 45; // about 300 ms at 1200 baud
    std::uint8_t closing_flags = 3;
    // Initial Bell 202 audio phase for simulated regenerated relay frames.
    // Local uplink calls use the default phase and retain their existing
    // waveform. Valid range is [0, 2*pi) radians.
    double initial_phase = 0;
};

// Already modulated mark/space choices, in time order. Only the local
// transmitter can build the simulated relay's candidate waveform.
[[nodiscard]] std::vector<std::uint8_t> transmit_tones(std::string_view callsign,
    std::string_view via,std::span<const std::uint8_t> payload,TransmitOptions options);

// Build one APRS UI frame and render it as 48 kHz mono Bell 202 AFSK.
// `callsign` is the transmitting station; `via` is exactly one supported
// digipeater path (ARISS or DP0SNX). `payload` is the printable Tunnel info
// field and is kept opaque by this framing layer.
[[nodiscard]] std::vector<float> transmit(std::string_view callsign,
                                          std::string_view via,
                                          std::span<const std::uint8_t> payload);

// Simulation overload for a regenerated frame whose path H-bit or flag
// padding differs from the original uplink packet.
[[nodiscard]] std::vector<float> transmit(std::string_view callsign,
                                          std::string_view via,
                                          std::span<const std::uint8_t> payload,
                                          TransmitOptions options);

} // namespace datapump::tunnel
