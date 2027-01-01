#pragma once

#include "datapump/satellite/detector.hpp"
#include "datapump/satellite/rig.hpp"
#include "datapump/receive_tuning.hpp"
#include "datapump/if_slice.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace datapump::satellite {
enum class TransmitKeying { manual, civ };
enum class RadioRelease { no_session, restored, released, unknown };

// A single explicitly scheduled SO-50 playback. These UTC limits come
// from the accepted pass reservation, never from received content.
struct So50Activation {
    double earliest_utc=0;
    double latest_ready_utc=0;
    double latest_end_utc=0;
    // Nonzero for sparse SO-50 DATA. latest_ready_utc already excludes
    // the playback provider's lead. Earlier deadlines are one grid apart.
    double opening_period_seconds=0;
};

struct Reception {
    std::size_t mode_index;
    double dial_hz;
    Detection detection;
    // Chord of the actual virtual dial history over the FT fit. Absent
    // when the history is incomplete or the physical dial was assumed.
    std::optional<double> virtual_rate_hz_s{};
};

// One sparse, raw CI-V meter poll during an explicitly prepared DATA send.
// UTC is sampled when the reply is collected. Dial and power are the
// acknowledged transmit plan in effect at that poll. Meter values are the
// radio's native 0–255 readings, not calibrated watts or SWR.
struct TransmitMeterSample {
    double utc=0;
    double tx_dial_hz=0;
    std::optional<double> tx_power_watts;
    std::optional<unsigned> rf_power,usb_mod;
    TransmitMeters meters;
};

// Fixed-capacity storage for one opt-in transmit. The monitor is the sole
// writer under its radio-state lock. Read values and dropped() only after
// Monitor::transmitting(false) has returned. The radio worker never allocates
// or performs file I/O while appending. New samples beyond capacity are
// counted and discarded.
class TransmitMeterLog {
public:
    static constexpr std::size_t capacity=1024;
    void append(const TransmitMeterSample& sample) noexcept {
        if(size_==capacity) {
            ++dropped_;
            return;
        }
        samples_[size_++]=sample;
    }
    void clear() noexcept {size_=dropped_=0;}
    [[nodiscard]] std::span<const TransmitMeterSample> values() const noexcept {
        return {samples_.data(),size_};
    }
    [[nodiscard]] std::uint64_t dropped() const noexcept {return dropped_;}
private:
    std::array<TransmitMeterSample,capacity> samples_{};
    std::size_t size_=0;
    std::uint64_t dropped_=0;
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
              double beacon_hz=0, double beacon_utc=0,
              std::optional<double> matrix_dial_hz={},
              CenterProbe probe=CenterProbe::off);
    // Samples are associated with the controlled Matrix receive dial only.
    // A missing segment means the physical dial or model is not trustworthy.
    static audio::ReceiveTuning matrix_tuning(std::weak_ptr<Monitor> radio);
    // A Legacy capture belongs to exactly one acknowledged IF window.
    // Passive detector input follows the held logical dial. The detector
    // itself removes the steps and continuous Doppler in that case.
    static audio::ReceiveTuning legacy_if_tuning(std::weak_ptr<Monitor> radio,bool passive=false);
    // The radio acknowledged the current window. Small follow-up Doppler
    // corrections may still be in flight. This is not TX authorization.
    bool tuned(std::size_t mode_index) const;
    // Fixed-reference recording must not admit a pending Doppler step.
    bool tuned_exactly(std::size_t mode_index,const RigPlan& plan) const;
    // Opt in to bounded, receive-only reacquisition of the current station
    // after a lost or stale session. A failed transmission never resumes.
    void set_auto_reconnect(bool enabled);
    // Background CPU-only FT work when the live input queue is empty.
    void set_ft_intensive(bool enabled);
    // Pin pending playback to one acknowledged receive window. A stop,
    // reconnect or handoff invalidates it, even if the dial returns to the
    // same value before the next GUI tick. Safe in key_transmit's callback.
    std::uint64_t connection_epoch() const noexcept;
    // One stateful 8 kHz alternative to the raw FT search, for a single DSP
    // worker. Construct after tune() and replace on connection_epoch changes.
    // The input timestamp is UTC at the first sample. Output retains the
    // sample count with a 31-sample FIR delay. False means discard this block
    // and reset the corrected decoder, keeping the raw decoder running.
    using FtCorrector=std::function<bool(std::span<const float>,double,std::span<float>)>;
    static FtCorrector ft_corrector(std::weak_ptr<Monitor> radio,std::size_t mode);
    // Last measured physical PTT on a voice, quiet or Console profile. The serial
    // owner waits for release before changing the station or dials.
    bool physical_ptt() const;
    // Wait for the serial worker to relinquish the port. Passing false skips
    // restoration, while still returning an opted-in keying session to RX.
    // Reports the completed serial handoff, without asserting the physical
    // PTT or receive state. A failed restore requires checking the radio.
    RadioRelease stop(bool restore_radio = true);
    // Keep VFO assignment and fixed power unchanged through local TX.
    // Auto tracking holds the preflight level until PTT is verified.
    // begin_transmit waits for in-flight configuration and atomically checks
    // the acknowledged active mode and ceiling. It never keys the radio.
    bool begin_transmit(std::size_t mode_index, double maximum_watts, bool extended_meters = false,
                        std::shared_ptr<TransmitMeterLog> meter_log = {});
    // A separate preflight for one fixed USB-D or LSB-D Console dial.
    // Neither sets nor restores an operator's RF power.
    bool begin_console_transmit(std::size_t mode_index);
    // Playback worker only, after the output device and source are ready.
    // Manual waits cancellably for physical PTT, with VOX disabled. CI-V
    // verifies RX before keying. Neither may create a logical TX session.
    // An optional live-pass check runs on the serial thread just before
    // CI-V PTT. It must not block or call the monitor except connection_epoch.
    // A scheduled SO-50 CI-V action can first send the timer carrier,
    // verify RX, then restore the 67 Hz DATA split before final keying.
    // It is unavailable to other relays, manual PTT and receive profiles.
    bool key_transmit(TransmitKeying, std::stop_token = {}, std::function<bool()> current = {},
                      std::optional<So50Activation> = {});
    // Call from playback callbacks while the keyed source is advancing.
    // A stalled source expires after three seconds and requests RX.
    bool transmit_heartbeat();
    bool transmit_ready() const;
    // Retained through completion so the GUI can report a failed handoff.
    // Cleared by the next explicit transmission preflight or session reset.
    std::string transmit_error() const;
    // Optional raw, uncalibrated PO/ALC peaks from sparse bounded polling.
    // Extended readings include maximum SWR and minimum supply voltage (Vd).
    // Zero is an actual meter reading. An absent value means no usable
    // response. Results survive a normal return to RX until the next
    // verified send or equipment handoff and never change drive decisions.
    TransmitMeters meter_peaks() const;
    std::string meter_status() const;
    void transmitting(bool active);
    bool power_ready(std::size_t mode_index, double maximum_watts) const;
    // Permission to pause capture for a scheduled Matrix preflight only.
    // Pending Doppler and Auto steps require exact begin_transmit readback.
    bool can_prepare_transmit(std::size_t mode_index, double maximum_watts) const;
    std::optional<unsigned> usb_mod_level() const;
    // Last verified TX-band RF POWER control value (0-255), when available.
    std::optional<unsigned> rf_power_level() const;
    // Empty input or rate zero marks a discontinuity. Safe on a capture thread.
    void audio(std::span<const float> samples, std::uint32_t sample_rate,
               std::optional<double> capture_end_utc={},
               std::span<const audio::IfSlice> adjacent={}) noexcept;
    std::vector<Reception> take();
    // Display snapshot, oldest to newest. A blank row separates receive
    // windows. Gaps and device changes discard prior rows. Small dial steps
    // remain aligned to the virtual dial used by the detector.
    std::vector<SpectrumRow> spectrum() const;
    std::string status() const;
private:
    static audio::ReceiveTuning tracked_tuning(std::weak_ptr<Monitor>,bool legacy,bool passive=false);
    bool verify_transmit(std::size_t mode_index, std::optional<double> maximum_watts, bool extended_meters,
                         std::shared_ptr<TransmitMeterLog> meter_log = {});
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
