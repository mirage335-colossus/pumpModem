#pragma once

#include "../matrix/ic7100_hardware.hpp"
#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace datapump::gui::tunnel_ui {

inline constexpr unsigned radio_sample_rate=48000;
inline constexpr std::size_t radio_queue_samples=4*radio_sample_rate;
// Leave half the physical queue for work already in flight and capture.
inline constexpr double radio_refinement_limit=.5*radio_queue_samples/radio_sample_rate;
inline constexpr std::size_t radio_max_receive_samples=radio_sample_rate;
inline constexpr std::size_t radio_max_transmit_samples=5*radio_sample_rate/2;

struct RadioTuning {
    double rx_hz=0,tx_hz=0;
    bool ssb_rx=false;
    // An explicitly scheduled SONATE-2 short FM-D field.
    bool scheduled_fm=false;
    // Set by the session for Auto packets, probes and noise as well as
    // scheduled fields. A bare manual request does not borrow the mixer.
    bool allow_drive=scheduled_fm;
    // Keep pre-demodulator Wide IF on the receive side of the scheduled FM-D
    // split, including the immediate post-PTT echo window.
    bool echo_if=false;
};

// The UTC slot expired at the final pre-PTT authorization check. No audio
// was keyed. Callers may skip this one exchange while keeping the calendar.
class MissedSlot final : public std::runtime_error {
public:
    explicit MissedSlot(std::string message):std::runtime_error(std::move(message)){}
};
struct RadioBlock {
    double start_utc=0,rx_hz=0;
    // A local tune/profile change or PTT interval breaks continuity. This
    // is never observed silence and cannot establish message completion.
    bool discontinuity=false;
    std::vector<float> pcm;
    struct VirtualQueue {
        std::uint64_t queued=0,peak=0,cleared_blocks=0,stream_breaks=0;
    } practice;
};

// A control worker serializes all public calls. A separate capture owner
// keeps the paired codec open and copies into a bounded four-second queue.
// Neither listening, tuning, reconnecting nor receive content can request TX.
// No automatic retry or reconnect is performed after an equipment failure.
class Radio {
public:
    using TransportFactory=std::function<std::unique_ptr<satellite::CivTransport>()>;
    explicit Radio(matrix_ui::SatelliteHardware hardware={},TransportFactory transport={},
                   matrix_ui::Ic7100Usb expected={});
    ~Radio();
    Radio(const Radio&)=delete;
    Radio& operator=(const Radio&)=delete;

    // Return the first available mono 48 kHz prefix, up to max_samples
    // (1..48000). Blocks until input, cancellation or equipment failure.
    // Opening/tuning uses the rig's bounded transactions; capture startup
    // has a seven-second deadline. Subsequent polls reuse the open stream.
    RadioBlock receive(double rx_hz,std::size_t max_samples,std::stop_token={});
    // Slow page reception uses the USB-D receive VFO while the radio keeps
    // the conventional FM-D split available for the next operator-approved
    // uplink packet.
    RadioBlock receive_ssb(double rx_hz,std::size_t max_samples,std::stop_token={});
    // Passive wide USB-D observation of narrow/CW satellite beacons. The
    // next packet operation explicitly restores its selected RX/TX pair.
    RadioBlock receive_usb(double dial_hz,std::size_t max_samples,std::stop_token={});
    // Broadcast time codes need slow AGC to preserve their AM pulse envelope.
    // This profile never prepares a split or keying path.
    RadioBlock receive_time(double dial_hz,std::size_t max_samples,std::stop_token={});
    // Receiver-only 12 kHz IF capture from the IC-7100's USB audio interface.
    // The radio stays in wide FM receive; returned rx_hz is the commanded RF
    // center, and the returned 48 kHz PCM is the radio's real IF output.
    // Switching to AF profiles or stopping restores the borrowed connector
    // setting. This API can never key or prepare the transmitter.
    RadioBlock receive_if(double center_hz,std::size_t count,std::stop_token={});
    // Free-running capture. Device and channel are fixed until stop().
    // There is no paired-radio discovery, CI-V command or playback here.
    RadioBlock receive_manual(const std::string& device,std::string_view channels,
                              bool if_rx,std::size_t count,std::stop_token={});
    // Explicit idle discard between passes/observations. Keeps the paired
    // codec open, clears queued PCM and never changes PTT. The next receive
    // or transmit call resumes input; this is not successful reception.
    void pause_receive();
    double queued_seconds() const;

    // Only a passive virtual page listener can buffer through a scheduled
    // field search. Keep the short control queue for sends and probes.
    void track_packet(unsigned norad,bool passive_page=false);
    struct PacketTones {
        std::vector<std::uint8_t> up,down;
    };

    // One finite, explicitly operator-approved FM-D transmission. Requested
    // watts are station-side PEP and are capped/quantized for the selected
    // IC-7100 band, independent of unity
    // PCM gain. The PCM block is mono 48 kHz, finite, within [-1,1], and
    // at most 2.5 seconds (120000 samples), matching short relay packets.
    // Optional Doppler correction is resolved once, immediately before PTT,
    // and may only change dials within their original bands. Dials then stay
    // fixed throughout this PCM block. The scheduler uses short packets and
    // updates at each packet boundary.
    // No serial work blocks PCM or delays unkeying with a background retune.
    // Capture remains open, discarding keyed input and resuming directly
    // after confirmed PTT release so a delayed simplex echo can be heard.
    // Cancellation/error always attempts PTT release; an unconfirmed
    // physical return to RX is reported as an error and requires inspection.
    // playback_complete runs only after the finite audio has drained,
    // before PTT release. A later release error cannot undo that playback.
    void transmit(RadioTuning,double requested_power_watts,std::span<const float> pcm,
                  bool operator_approved,std::stop_token={},
                  std::function<RadioTuning()> doppler={},
                  std::function<bool()> still_authorized={},
                  std::function<void(std::span<const float>)> on_transmit_samples={},
                  const PacketTones& relay_tones={},
                  std::function<void()> playback_complete={});
    // Close capture and release borrowed radio settings. Reports uncertain
    // restoration. Destruction makes the same cleanup attempt without throwing.
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
