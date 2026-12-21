#pragma once

#include <chrono>
#include <cstdint>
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
    // Empty leaves the power setting alone. Ignored for receive-only plans.
    std::optional<double> tx_power_watts{};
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
};

// One worker owns a Rig. Calls are synchronous and bounded. The device must
// be a local USB serial port, and the radio must use 19200 baud, 8N1, address
// 0x88. Firmware supporting CI-V 25/26 is required. No PTT is sent.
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
    // Return borrowed dials, modes, split and the TX band's RF power level
    // only on this still-open connection, when unkeyed and unchanged by the
    // operator. Always close. Passing false explicitly relinquishes the port
    // without any further commands. Destruction defaults to best-effort restore.
    std::string release(bool restore = true);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
