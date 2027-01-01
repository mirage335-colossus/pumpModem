#pragma once

#include "datapump/tunnel/mission.hpp"

#include <memory>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

namespace datapump::gui::tunnel_ui {

struct PacketCarrierMeasurement {
    double utc = 0, absolute_rf_hz = 0, physical_audio_hz = 0;
    double modulation_span_hz = 0;
};

// Scheduled echoes hold the predicted RX dial during each reply. The independent line measurement
// is diagnostic only. Never submit it as orbit data.
enum class PacketCarrierPurpose { learn_orbit, measurement_only, echo };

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
    // Native mono 48 kHz real IF capture. The audio spectrum is centered at
    // 12 kHz and the IF center is the requested RF dial. Search covers a
    // bounded ±4 kHz for orbit learning and ±6 kHz about the tracked dial
    // for echo diagnostics. `inverted` reverses the RF/audio offset
    // sign for radios whose IF spectrum is spectrally inverted.
    // Measurement-only samples can recenter a field but never train an
    // orbit. Switching purpose starts a fresh measurement window.
    void consume_if(tunnel::Mission&, const tunnel::Relay&, double first_utc,
                    double dial_hz, std::span<const float> pcm,
                    bool discontinuity = false, bool inverted = false,
                    PacketCarrierPurpose purpose = PacketCarrierPurpose::learn_orbit);
    // Last modulation-qualified numeric estimate, for acquisition diagnostics.
    std::optional<PacketCarrierMeasurement> last_measurement() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Recorded Doppler corrections describe the total offset. Preserve the
// original narrow correction for legacy captures. For a large IF offset,
// remove the coarse component in the continuous mixer before filtering.
inline double if_mixer_hz(double first,double last) {
    return std::abs(first)<=500.&&std::abs(last)<=500.?0.:.5*(first+last);
}
inline bool valid_audio_ramp(bool wide,double first,double last) {
    const double mixer=wide?if_mixer_hz(first,last):0.;
    return std::abs(mixer)<=4000.&&std::abs(first-mixer)<=500.&&std::abs(last-mixer)<=500.;
}

// Stateful real-IF to ordinary USB-D audio projection. Input and output are
// mono 48 kHz PCM; the input IF center is 12 kHz. The 200–3450 Hz complex
// passband retains the carrier and Bell-202 sidebands while rejecting the real-input
// image. State is preserved across contiguous chunks. `inverted` conjugates
// the translated analytic stream for radio paths whose IF spectrum is
// inverted. The RF carrier at dial + offset_hz projects to the established
// 550 Hz USB-D carrier used by Tunnel sideband tuning in either orientation.
class IfAudioProjector {
public:
    IfAudioProjector();
    ~IfAudioProjector();
    IfAudioProjector(const IfAudioProjector&) = delete;
    IfAudioProjector& operator=(const IfAudioProjector&) = delete;
    void reset();
    std::vector<float> process(std::span<const float> if_pcm,
                               bool discontinuity = false, bool inverted = false,
                               double offset_hz = 0.);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::gui::tunnel_ui
