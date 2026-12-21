#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>

namespace datapump::satellite {

struct RigPlan {
    double rx_dial_hz = 0;
    double tx_dial_hz = 0;
    bool tx_lsb = true;
    bool receive_only = false;
    // Nominal IC-7100 RF ceiling, mapped down to a whole band-relative
    // percentage. Physical output requires station calibration.
    // With modified_ic7100 this is an operator-declared planning value and
    // the radio power setting is left untouched. Empty leaves power alone.
    // Ignored for receive-only plans.
    std::optional<double> tx_power_watts{};
    // Explicit opt-in for a radio with extended tuning. The operator controls
    // RF power externally. Both dials must remain within the radio's RX range.
    bool modified_ic7100 = false;
};
struct TransmitMeters {
    std::optional<unsigned> forward, alc;
};

// Byte transport for the IC-7100 CI-V protocol. The interface also permits
// deterministic device-free tests. Deadlines use the steady clock.
class CivTransport {
public:
    using Deadline = std::chrono::steady_clock::time_point;
    virtual ~CivTransport() = default;
    virtual bool open(std::string& error) = 0;
    virtual void close() noexcept = 0;
    virtual bool write(std::span<const std::uint8_t>, Deadline) = 0;
    virtual bool read(std::uint8_t&, Deadline) = 0;
    // True only after a confirmed transport loss. An ordinary timeout or
    // malformed CI-V reply must not be treated as a new radio session.
    virtual bool disconnected() const noexcept { return false; }
};

// One worker owns a Rig. Calls are synchronous and bounded. The device must
// be a local USB serial port, and the radio must use 19200 baud, 8N1, address
// 0x88. Firmware supporting CI-V 25/26 is required. Ordinary tuning and
// begin-session checks send no PTT. key_transmit is a separate explicit action.
class Rig {
public:
    explicit Rig(std::string device);
    explicit Rig(std::unique_ptr<CivTransport> transport);
    ~Rig();
    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    // Empty on verified/acknowledged success, otherwise a diagnostic.
    // force_check reads back the complete radio state without rewriting an
    // unchanged plan. During TX only same-band frequency corrections are
    // allowed. Power inspection resumes in RX. The controller uses periodic
    // checks to detect front-panel changes.
    std::string tune(RigPlan, bool force_check = false, bool transmitting = false);
    // Explicit playback-ready action. Requires a verified split, RX and VOX
    // off. A failed or uncertain key attempt is never retried.
    // The optional authorization is checked after final power readback and
    // VFO restoration, immediately before the TX write.
    std::string key_transmit(const std::function<bool()>& authorized = {});
    // Read physical TX and verify VOX off. manual=true explicitly owns cleanup
    // of an external-key session, including if a transport throws.
    std::string transmit_state(bool& transmitting, bool manual = false);
    // Always remove our own CI-V PTT. manual=true also requests RX after an
    // explicitly opted-in manual-key session. Held external PTT may prevent it.
    std::string finish_transmit(bool manual = false);
    TransmitMeters transmit_meters(std::chrono::milliseconds budget = std::chrono::milliseconds(100));
    // Last checked DATA USB modulation level on a configured split plan.
    std::optional<unsigned> usb_mod_level() const;
    // Last verified TX-band RF POWER control value (0-255). This is a
    // control setting, not a measurement of transmitted power.
    std::optional<unsigned> rf_power_level() const;
    // Return borrowed dials, modes, split and the TX band's RF power level
    // only on this still-open connection, when unkeyed and unchanged by the
    // operator. Always close. Passing false skips restoration. An explicitly
    // owned CI-V PTT is still removed first. Passive sessions send no commands
    // on release(false). Destruction defaults to best-effort restore.
    std::string release(bool restore = true);
    // A transport loss discarded a borrowed RX snapshot. The old settings
    // cannot safely be restored even after a successful reconnection.
    bool previous_state_lost() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
