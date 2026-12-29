#pragma once
#include "datapump/audio.hpp"
#include "datapump/if_slice.hpp"
#include "datapump/legacy/modem.hpp"
#include "datapump/legacy/clock.hpp"
#include "datapump/legacy/time_observation.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "datapump/legacy/sos.hpp"
#include <chrono>
#include <functional>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::legacy {
struct Detection {
    Config config;
    std::string text;
    // Non-chat decoders publish observations only. Their audio position
    // cannot select a modem, enter chat, or provide a verified identity.
    bool observation=false;
    // End index on the segment's 8 kHz input clock. Zero means unavailable.
    std::uint64_t sample_end=0;
    // An acoustic pattern match, independent of chat and authentication.
    std::optional<SosMatch> sos={};
    // FT standard-message grid field. Never infer this from decoded free text.
    bool standard_grid=false;
    // The carrier is on the corrected virtual dial. sample_end remains on
    // the original capture clock even after an interruption in correction.
    bool ft_corrected=false;
    // Estimated first ramp sample of an FT frame on the capture clock. Absent
    // when the start predates this segment or its UTC mapping became uncertain.
    std::optional<std::chrono::system_clock::time_point> ft_start_utc={};
    // Optional bounded numeric FT calibration evidence. Present only for an
    // opted-in live decode on a continuous capture with reliable UTC mapping.
    std::optional<FtxCalibration> ft_calibration={};
    // Offset of a decoded channel relative to the primary Legacy audio path.
    // It is numeric receive metadata and never part of the decoded message.
    int if_offset_hz=0;
};
// A measured phase has no year, date or absolute time authority. Only
// paced capture supplies its local anchors and only an operator can choose it.
struct TimePhase {
    std::int32_t correction_us=0;
    std::uint16_t period_s=0;
    std::chrono::steady_clock::time_point captured{};
    std::int64_t wall_us=0;
    CaptureTiming timing{};
};
static_assert(std::is_trivially_copyable_v<TimePhase> && sizeof(TimePhase)<=32);
struct MonitorSnapshot {
    // Fresh incremental text only. Each poll consumes one segment's events.
    // Already decoded text is delivered before a later capture gap. A changed
    // segment invalidates any incomplete text assembled by the caller.
    std::vector<Detection> detections;
    std::vector<float> recent_samples;
    std::uint64_t audio_revision=0,segment=0;
    bool active=false;
    // Current physical capture, independent of old labels waiting for delivery.
    std::uint64_t capture_segment=0;
    // Latched after lost PCM, lost text or decoder failure. Ordinary polls and
    // successful audio do not clear it. An explicit capture start or changed
    // monitor settings clears it. The status also retains the loss reason.
    bool loss=false;
    std::string status="Legacy monitor disabled";
    // Number of 8 kHz samples published for this segment. A decoder event
    // may briefly precede publication of the PCM block containing it.
    std::uint64_t sample_end=0;
    // Steady-clock origin of this segment's 8 kHz sample clock. May be
    // unavailable for a queued historical segment or before capture starts.
    std::optional<std::chrono::steady_clock::time_point> sample_origin={};
    // Live satellite FT search, including actual accelerator/fallback status.
    std::string ft_status;
    // A single consumable numeric reference for the current capture only.
    // No general text detection can supply or carry a clock adjustment.
    std::optional<TimeFix> time;
    std::optional<TimePhase> time_phase;
    // Display-only timing evidence has no conversion to a clock reference.
    TimeLog time_log;
    std::optional<TimeProgress> time_status;
};
// Observes an existing capture owner. It never opens or controls an audio
// device. The observer copies a bounded block and never waits for DSP work.
// Configure, poll and close belong to one application owner. Capture callbacks
// may run on an independent provider thread. Exactly one capture owner may
// call the observer at a time, including its start/end notifications.
class Monitor {
public:
    Monitor();
    // Optional 8 kHz input path for local playback. The DSP worker creates a
    // fresh path per continuous segment and consumes its output synchronously.
    // Never run converters or channel models in a device callback.
    using Sink=std::function<void(std::span<const float>)>;
    using Filter=std::function<void(std::span<const float>,const Sink&)>;
    using FilterFactory=Filter(*)();
    explicit Monitor(FilterFactory);
    ~Monitor();
    Monitor(const Monitor&)=delete;
    Monitor& operator=(const Monitor&)=delete;
    // Empty PCM with nonzero rate starts a new continuity segment. During an
    // already open capture it reports lost input and latches a warning. Empty
    // PCM with rate zero ends the stream after admitted PCM has been decoded.
    // A changed PCM rate also resets continuity. Actual loss revokes queued
    // and in-flight old work immediately.
    // The callback is safe after Monitor destruction and may be installed once.
    audio::CaptureMonitor observer() const;
    // A dated block carries the steady-clock position just past its last
    // sample. Undated producers use the callback arrival time in observer().
    using TimedObserver=std::function<void(std::span<const float>,std::uint32_t,
                                           std::chrono::steady_clock::time_point)>;
    // Optional extra FT4/FT8 search in satellite scope. Called only on the
    // monitor's worker with 8 kHz PCM, first-sample Unix seconds and equal
    // length output. Return false on a gap in the correction reference.
    // Copies of the observer share the same stateful callback.
    using FtCorrection=std::function<bool(std::span<const float>,double,std::span<float>)>;
    TimedObserver timed_observer(FtCorrection correction={}) const;
    using CaptureObserver=std::function<void(std::span<const float>,std::uint32_t,
                                             std::chrono::steady_clock::time_point,CaptureTiming)>;
    CaptureObserver capture_observer(FtCorrection correction={}) const;
    using IfSlice=audio::IfSlice;
    // Satellite IF path. All spans are same-length, trajectory-aligned 8 kHz
    // mono streams. The primary slice follows normal Legacy processing.
    // Additional slices are decoded as extra live FT channels.
    using IfObserver=std::function<void(std::span<const float>,std::span<const IfSlice>,
                                        std::chrono::steady_clock::time_point,CaptureTiming)>;
    IfObserver if_observer() const;
    // The dial or mode changed without the audio device being reopened.
    // For WWV USB only, supply the station RF (not the USB dial) to
    // acquire a wide beat. Zero retains the ordinary narrow receiver.
    void retune(TimePreset preset=TimePreset::automatic,unsigned wide_wwv_rf_hz=0);
    // Search this capture's retained 8 kHz history, then new input. Off by
    // default. Changing this setting does not interrupt ordinary reception.
    void sos_search(bool enabled);
    // Drop unpublished display events and retained SOS and satellite FT
    // history without resetting capture or the live demodulators.
    void discard_detections();
    // Practice and offline tests use the browser alone. The live console
    // also checks for SOS. When borrowing another modem's capture with no
    // Legacy view open, omit all chat, station and time decoders.
    // Satellite watches both FT protocols independently of modulation and
    // revisits up to a minute of PCM when history is enabled, including
    // separately retained continuous corrected intervals when available.
    // History and GPU switches do not break the live decoder's sample clock.
    enum class Scope { browser, live, sos_only, satellite, time_only };
    void configure(bool enabled,unsigned squelch,bool historical_search,Scope scope=Scope::browser,
                   bool ft_gpu=false,bool ft_calibration=false);
    // Latest published position, including detections ahead of their PCM
    // display block. Does not consume queued observations or reset DSP.
    struct Position {std::uint64_t segment=0,sample_end=0;};
    Position position() const;
    MonitorSnapshot poll();
    void close();
    bool ready_to_close() const;
    // Queued PCM is bounded by both two native-rate seconds and this cap.
    // One worker-owned block (at most 65536 floats), display history and each
    // decoder's independently bounded workspace are additional allocations.
    static constexpr std::size_t sample_queue_limit=524288;
    static constexpr std::size_t text_queue_limit=65536;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
