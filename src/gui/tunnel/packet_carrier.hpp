#pragma once

#include "datapump/tunnel/mission.hpp"

#include <memory>
#include <optional>
#include <span>

namespace datapump::gui::tunnel_ui {

struct PacketCarrierMeasurement {
    double utc = 0, absolute_rf_hz = 0, physical_audio_hz = 0;
    double modulation_span_hz = 0;
};

// Numeric receive-only center estimator for ordinary regenerated FM/AFSK
// packet downlinks. Input is the untouched 48 kHz USB-D capture, before the
// Tunnel dechirper. It never decodes AX.25, callsigns, addresses or payloads.
// A measurement is submitted only after the physical signal has broadband
// FM sideband evidence; a steady line cannot become a relay observation.
class PacketCarrier {
public:
    PacketCarrier();
    ~PacketCarrier();
    PacketCarrier(const PacketCarrier&) = delete;
    PacketCarrier& operator=(const PacketCarrier&) = delete;

    void reset();
    // Blocks are native mono 48 kHz and at most five seconds. `first_utc`
    // dates the first sample and `dial_hz` is the actual radio dial. Gaps,
    // retunes, mission/site changes and invalid samples retire DSP history.
    void consume(tunnel::Mission&, const tunnel::Relay&, double first_utc,
                 double dial_hz, std::span<const float> pcm,
                 bool discontinuity = false);
    // Last modulation-qualified numeric estimate, for acquisition diagnostics.
    std::optional<PacketCarrierMeasurement> last_measurement() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::gui::tunnel_ui
