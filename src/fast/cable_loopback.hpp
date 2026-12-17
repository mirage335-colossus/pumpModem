#pragma once

#include "datapump/audio.hpp"
#include "datapump/fast/simulation.hpp"
#include <chrono>
#include <functional>
#include <optional>
#include <string_view>

namespace datapump::fast::detail {

inline std::uint32_t cable_capture_preroll(std::uint32_t rate) noexcept {
    // Capture actual ambient before playback; this interval is not waveform.
    return static_cast<std::uint32_t>((2*static_cast<std::uint64_t>(rate)+4)/5);
}
std::uint64_t cable_completion_grace_samples(const Profile&) noexcept;

struct CableOptions {
    Profile profile;
    std::string capture_device,playback_device;
    audio::ChannelMode channels=audio::ChannelMode::left_mono;
    double gain=1.,required_upper_hz=0.;
    bool exclusive=false;
    std::uint64_t audio_limit_samples=0;
    std::chrono::steady_clock::time_point deadline;
    std::chrono::milliseconds capture_start_timeout{5000};
    // Zero selects the full native fallback observation allowance.
    std::uint64_t completion_grace_samples=0;
    bool date_audio=false;
    std::uint32_t maximum_hardware_rate=0;
    bool shared_playback=false;
};
struct CableProduced {
    std::size_t samples;
    bool quiet_started;
    // Cumulative source bit count whose complete DATA support is in this PCM block.
    std::uint64_t source_bits=0;
    bool first_source_block_complete=false;
};
struct CableConsumed {
    std::size_t samples;
    bool stop;
    // Static diagnostic for an unsuccessful receiver stop.
    std::string_view receiver_failure{};
};
enum class CablePhase { opening_capture, opening_playback, sending, waiting_completion, closing };
struct CableProgress {
    CablePhase phase=CablePhase::opening_capture;
    std::uint64_t transmitted_samples=0,captured_samples=0,consumed_samples=0;
    std::uint32_t capture_sample_rate=0;
    // Cumulative source bits from fully consumed PCM blocks.
    std::uint64_t transmitted_source_bits=0;
    bool first_source_block_complete=false;
};
struct CableCallbacks {
    std::function<CableProduced(std::span<float>)> produce;
    std::function<CableConsumed(std::span<const float>,bool quiet_before_input)> consume;
    std::function<std::uint64_t()> input_limit;
    // The consumer can report that no receiver acquisition has ever armed
    // fallback. Such a trial only needs the normal playback/capture drain.
    std::function<bool()> has_acquired;
    audio::CaptureCallback capture_observer;
    // Request the exclusive input gain capability and observe provider-rate
    // input ahead of resampling. Fixed-gain probes may leave this empty.
    audio::CaptureMonitor capture_monitor;
    // Optional display work runs on the watchdog, outside the audio and
    // receiver callbacks, with the current capture window only.
    std::function<void()> publish_display;
    std::function<void(const CableProgress&)> publish_progress;
    std::function<void()> playback_ready;
    // Called after capture format validation and before the first PCM callback.
    // Receivers and sample-rate-dependent state must be ready before returning.
    std::function<void(const audio::StreamFormat&)> capture_ready;
    // Native provider timing for the first output sample after capture rate conversion.
    std::function<void(const audio::TimePrediction&)> capture_timing;
};
enum class CableEnd { receiver, receiver_failure, capture_eof, capture_timeout, playback_eof, no_completion, audio_limit, wall_limit, cancelled, audio_error };
struct CableResult {
    CableEnd end=CableEnd::cancelled;
    std::size_t capacity_samples=0,peak_samples=0,pending_samples=0,workspace_bytes=0;
    std::size_t playback_workspace_bytes=0;
    std::uint64_t consumed_samples=0;
    std::uint64_t transmitted_samples=0,captured_samples=0;
    std::uint64_t transmitted_source_bits=0;
    bool first_source_block_complete=false;
    std::uint32_t capture_sample_rate=0;
    std::optional<audio::StreamFormat> capture_format,playback_format;
    bool capture_discontinuity=false;
    std::string error;
};

double cable_upper_hz(const Profile&,const SimulationReport&);
std::string_view cable_end_name(CableEnd) noexcept;
// Converts support/count endpoints between wire and actual capture clocks.
// Rounding is always upward so sample bounds cannot truncate physical support.
std::uint64_t cable_rescale_samples_ceil(std::uint64_t samples,std::uint32_t from_rate,
                                         std::uint32_t to_rate);
// Floors hard quota limits so rate conversion can never admit an extra frame.
std::uint64_t cable_rescale_samples_floor(std::uint64_t samples,std::uint32_t from_rate,
                                          std::uint32_t to_rate);
// Earliest defensible completion in native capture coordinates for a known
// local test source. The physical receiver never uses this bound.
std::optional<std::uint64_t> cable_terminal_completion_minimum(const Profile&,const SimulationReport&,
    const ChannelAssumptions&,const CableResult&);
// Non-receiver terminal results retain their cause and cancel pending DSP
// before the caller closes its receiver stream.
CableResult run_cable_loopback(const CableOptions&,const CableCallbacks&,std::stop_source& receiver_stop);

} // namespace datapump::fast::detail
