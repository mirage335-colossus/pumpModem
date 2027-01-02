#pragma once

#include "datapump/receive_tuning.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <string>

namespace datapump::satellite {

// Voice profiles are for the radio microphone and physical PTT only.
// Quiet parking is simplex FM with receive tone squelch.
// Console profiles use a single logical dial. A wide IF can borrow the
// second VFO to retain that dial and DATA mode for TX while RX is in FM.
// Only the two DATA sidebands support software PTT. Neither sets power.
enum class RigProfile { data, ssb_voice, fm_voice, quiet,
                        console_usb, console_lsb, console_am, console_fm,
                        time_usb, time_am,
                        // Satellite Tunnel's half-duplex FM-D USB audio.
                        // Split dials permit independent uplink/downlink
                        // Doppler updates; only explicit key_transmit keys it.
                        tunnel_fm_data,
                        // Matrix FSK satellite uplink through an FM relay.
                        // The radio transmits FM-D USB audio with the relay
                        // access tone while its split downlink stays USB-D.
                        matrix_fm_data,
                        // Receiver-only IC-7100 12 kHz USB IF output. The
                        // radio remains in wide FM receive; USB carries IF.
                        tunnel_if };
constexpr bool console_data(RigProfile profile) {
    return profile==RigProfile::console_usb||profile==RigProfile::console_lsb;
}
constexpr bool console_profile(RigProfile profile) {
    return console_data(profile)||profile==RigProfile::console_am||profile==RigProfile::console_fm||
        profile==RigProfile::time_usb||profile==RigProfile::time_am;
}

struct RigPlan {
    double rx_dial_hz = 0;
    double tx_dial_hz = 0;
    bool tx_lsb = true;
    bool receive_only = false;
    // Literal planned output, independent of the menu threshold. The
    // control spans 1–100%. Actual RF after attenuation must be measured.
    // Empty leaves power alone and cannot arm a satellite transmission.
    // Fixed Console profiles require an empty power setting.
    // Ignored for receive-only plans.
    std::optional<double> tx_power_watts{};
    RigProfile profile = RigProfile::data;
    // FM repeater uplink access tone, in tenths of one Hz (0 = none).
    // Quiet uses this as the receive squelch tone, defaulting to 254.1 Hz.
    unsigned tone_tenths_hz = 0;
    // Matrix tracking, FT surveys and selected telemetry use USB-D.
    // Matrix FM-D uses this split route with a 2.2 kHz RX aperture.
    // Other wide profiles use 3.6 kHz. TX filtering is independent.
    bool wide_rx = false;
    // An externally operated split may feed another modem's audio. Hold
    // the dials across physical PTT and never arm software keying for it.
    bool operator_ptt = false;
    audio::IfBand if_band{}; // RX DSP only, never a CI-V or PTT parameter
    // Optional physical IC-7100 dial for a Legacy or fixed Console channel
    // projected from the 12 kHz USB IF. rx_dial_hz is the logical AF dial.
    double legacy_if_hz = 0;
    // Opt in before keying for Auto linear uplinks only. During supervised
    // playback, allow verified RF POWER steps on the active TX band.
    bool track_tx_power = false;
    // A borrower must explicitly accept the tracked IF. This acknowledges
    // capture format only. PTT remains under the operator's control.
    bool operator_console_if = false;
    // Local virtual propagation metadata. Never serialized to CI-V.
    unsigned tunnel_norad = 0;
    // Keep pre-demodulator 12 kHz IF on VFO A during an explicitly
    // scheduled FM-D Tunnel split transmit. This is independent of USB-D
    // wide_rx and applies only to tunnel_fm_data plans.
    bool tunnel_echo_if = false;
    bool valid_if_owner() const {
        if(operator_console_if)return operator_ptt&&profile==RigProfile::data&&legacy_if_hz>0;
        return !legacy_if_hz||!operator_ptt;
    }
};
struct TransmitMeters {
    std::optional<unsigned> forward, alc, swr, vd;
};

// Byte transport for the IC-7100 CI-V protocol. The interface also permits
// deterministic device-free tests. Deadlines use the steady clock.
class CivTransport {
public:
    using Deadline = std::chrono::steady_clock::time_point;
    virtual ~CivTransport() = default;
    virtual bool open(std::string& error) = 0;
    // A physical port may need the operator to authorize local access.
    virtual bool open(std::string& error, std::stop_token) { return open(error); }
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
    // unchanged plan. During TX only same-band frequency corrections and
    // explicitly opted-in power steps are allowed. The controller uses
    // periodic checks to detect front-panel changes.
    std::string tune(RigPlan, bool force_check = false, bool transmitting = false,
                     std::stop_token open_stop = {});
    // Standalone connection check. Open an idle transport, query RX and
    // close without changing the radio configuration or sending a PTT command.
    std::string check_receive();
    // Explicit data playback action. Requires a verified satellite split or
    // a verified Console simplex dial, RX and VOX off. A failed or
    // uncertain key attempt is never retried.
    // The optional authorization is checked after final power readback and
    // VFO restoration, immediately before the TX write.
    std::string key_transmit(const std::function<bool()>& authorized = {});
    // A user-started virtual simplex transmission can stand in for the
    // physical footswitch required by an operator-PTT satellite plan.
    std::string key_virtual_operator(const std::function<bool()>& authorized = {});
    // Read physical TX and verify VOX off. manual=true explicitly owns cleanup
    // of an external-key session, including if a transport throws.
    std::string transmit_state(bool& transmitting, bool manual = false);
    // Always remove our own CI-V PTT. manual=true also requests RX after an
    // explicitly opted-in manual-key session. Held external PTT may prevent it.
    std::string finish_transmit(bool manual = false);
    // Optional SWR and supply readings use only the remaining PO/ALC budget.
    TransmitMeters transmit_meters(std::chrono::milliseconds budget = std::chrono::milliseconds(100),
                                   bool extended = false);
    // Last checked DATA USB modulation level on a configured playback plan.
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
