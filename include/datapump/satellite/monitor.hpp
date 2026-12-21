#pragma once

#include "datapump/satellite/detector.hpp"
#include "datapump/satellite/rig.hpp"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace datapump::satellite {
enum class TransmitKeying { manual, civ };

struct Reception {
    std::size_t mode_index;
    double dial_hz;
    Detection detection;
    // Chord of the actual virtual dial history over the FT fit. Absent
    // when the history is incomplete or the physical dial was assumed.
    std::optional<double> virtual_rate_hz_s{};
};

// A passive listener. The capture callback only copies into a bounded queue.
// Radio control and detection each have a separate owner. Only an explicitly
// requested key_transmit can key the radio. With automatic=false, the dial is set by
// the operator. slope_hz_s is the residual audio slope after any radio tuning.
// dial_slope_hz_s describes the continuous predicted dial trajectory. It
// smooths discrete tuning steps before detection when supplied.
class Monitor {
public:
    Monitor();
    // Local byte-transport factory for deterministic device-free checks.
    explicit Monitor(std::function<std::unique_ptr<CivTransport>()> transport_factory);
    ~Monitor();
    Monitor(const Monitor&) = delete;
    Monitor& operator=(const Monitor&) = delete;

    void tune(std::size_t mode_index, RigPlan plan, double slope_hz_s, bool automatic,
              double dial_slope_hz_s=0, const std::string& device={},
              double beacon_hz=0, double beacon_utc=0);
    // Wait for the serial worker to relinquish the port. Passing false skips
    // restoration, while still returning an opted-in keying session to RX.
    void stop(bool restore_radio = true);
    // Keep power and VFO assignment fixed while tuning through local TX.
    // begin_transmit waits for in-flight configuration and atomically checks
    // the acknowledged active mode and ceiling. It never keys the radio.
    bool begin_transmit(std::size_t mode_index, double maximum_watts);
    // Playback worker only, after the output device and source are ready.
    // Manual waits cancellably for physical PTT, with VOX disabled. CI-V
    // verifies RX before keying. Neither may create a logical TX session.
    bool key_transmit(TransmitKeying, std::stop_token = {});
    // Call from playback callbacks while the keyed source is advancing.
    // A stalled source expires after three seconds and requests RX.
    bool transmit_heartbeat();
    bool transmit_ready() const;
    // Retained through completion so the GUI can report a failed handoff.
    // Cleared by the next explicit transmission preflight or session reset.
    std::string transmit_error() const;
    // Optional raw, uncalibrated PO/ALC peaks from sparse bounded polling.
    // Missing/unsupported readings never change drive or TX decisions.
    std::string meter_status() const;
    void transmitting(bool active);
    bool power_ready(std::size_t mode_index, double maximum_watts) const;
    std::optional<unsigned> usb_mod_level() const;
    // Last verified TX-band RF POWER control value (0-255), when available.
    std::optional<unsigned> rf_power_level() const;
    // Empty input or rate zero marks a discontinuity. Safe on a capture thread.
    void audio(std::span<const float> samples, std::uint32_t sample_rate) noexcept;
    std::vector<Reception> take();
    // Display snapshot, oldest to newest. A blank row separates receive
    // windows. Gaps and device changes discard prior rows. Small dial steps
    // remain aligned to the virtual dial used by the detector.
    std::vector<SpectrumRow> spectrum() const;
    std::string status() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
