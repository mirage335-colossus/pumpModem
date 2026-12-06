#pragma once

#include "datapump/fast/modem.hpp"
#include "completion.hpp"
#include "fsk_active_acquisition.hpp"
#include "fsk_active_completion.hpp"
#include "fsk_active_servo.hpp"
#include "fsk_schedule.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::fast::fsk::active {

struct StreamConfig {
    AcquisitionConfig acquisition;
    // Full possible path support, in 2 kHz ticks, including front-end memory
    // not already accounted for separately in the disturbance envelope.
    unsigned maximum_path_ticks=48;
    unsigned startup_training_groups{};
    bool independent_carrier=false;
};

// Intervals in analysis support are absolute capture-local 2 kHz ticks. PCM
// always uses absolute input sample ticks, before mixing or decimation. The
// spans are borrowed for the current synchronous hook invocation.
struct NativeSupport {
    std::uint64_t first_tick;
    std::span<const float> samples;
};

inline constexpr auto activity_aperture(std::uint32_t rate) noexcept {
    return static_cast<unsigned>(symbol_samples_ceil(rate)/2);
}

struct StreamStartup {
    const AcquisitionCandidate& candidate;
    NativeSupport raw;
};

struct StreamPilot {
    std::uint64_t group;
    detail::FskTimingInterval predicted;
    std::optional<detail::FskTimingInterval> preceding_positive;
    // A fixed grid covering the carried timing class before using this
    // pilot's receipt. Its exact samples and memory bind the DATA allowance.
    std::optional<CausalGrid> bracket_grid;
    AnalysisSupport analysis;
    NativeSupport raw;
    const detail::WaveformContext* waveform{};
};

// Select a complete observed window of at most two pilots and their DATA.
// The first sample retains its phase. A nonzero residual uses separate
// caller-owned scratch whose contents remain valid until its next use.
AnalysisSupport rotate_window(AnalysisSupport observed,std::uint64_t first,
    std::size_t count,double residual_hz,std::vector<Sample>& scratch);

struct PilotAssessment {
    // Coverage for the whole possible positive epoch. A point nomination,
    // fit residual, terminal marker, missing sync or low level cannot
    // stand in for independent evidence of the corresponding FSK tones.
    std::optional<detail::FskTimingInterval> positive_timing;
    // Observation policy for the group immediately preceding this
    // pilot. Only independently established bounds can certify signs.
    std::optional<ServoAllowance> bracket_allowance;
    // Residual relative to the startup-derotated capture grid.
    double carrier_offset_hz{};
    // Independent local per-tone observations across the preceding DATA.
    std::optional<DataDecision> local_data;
    bool prefer_local_data{};
    // Measured analysis spans for the matched pilot and reliably decided DATA.
    std::optional<ReceivedSignalRange> observed_pilot;
    std::optional<ReceivedSignalRange> observed_data;
};

struct StreamTerminal {
    // The latest positive public pilot also occupies the closing position
    // if transmission ended. This anchor by itself says nothing about end.
    std::uint64_t close_group;
    detail::FskTimingInterval close_pilot;
    MarkerWindow terminal_start_raw;
    std::uint64_t next_pilot_group;
    NativeSupport raw;
    AnalysisSupport analysis;
};

struct StreamHooks {
    PositiveFskAcquisition::OpeningContexts openings;
    std::function<void(const detail::WaveformContext&)> establish_nonce;
    // Positive acquisition at nominal 2 kHz reference tick zero.
    std::function<std::optional<detail::FskTimingInterval>(const StreamStartup&,std::stop_token)> acquire;
    std::function<PilotAssessment(const StreamPilot&,std::stop_token)> assess_pilot;
    // Fixed codec geometry. Positive weights indicate one, negative
    // weights indicate zero, and zero is an unknown position.
    IntervalSink interval;
    SymbolObserver symbols;
    SymbolObserver preamble;
    // Optional pair. Verify a closing marker from its complete supported
    // PCM interval. A new candidate resets the marker-specific verification.
    std::function<TerminalObservation(const StreamTerminal&,std::stop_token)> terminal;
    std::function<void()> interrupt_terminal;
    // Score disjoint observed native apertures after the protected opening.
    // The second argument accounts for overlap with verified pilot/DATA.
    std::function<detail::CompletionWatch::Lock(NativeSupport,detail::CompletionWatch::Lock)> activity;
};

class ActiveFskStream {
public:
    ActiveFskStream(StreamConfig,StreamHooks);
    ~ActiveFskStream();
    ActiveFskStream(ActiveFskStream&&) noexcept;
    ActiveFskStream& operator=(ActiveFskStream&&) noexcept;
    ActiveFskStream(const ActiveFskStream&)=delete;
    ActiveFskStream& operator=(const ActiveFskStream&)=delete;

    // Consume a contiguous native PCM prefix, returning the exact count.
    // Neither exhausting the supplied span nor an empty span closes DATA.
    std::size_t consume(std::span<const float>,std::stop_token={});
    // Cancellation discards partial/deferred DATA and any unfinished
    // terminal proof. It never emits an interval or declares physical end.
    void interrupt();
    ModemProgress progress() const noexcept;
    std::optional<std::uint64_t> completion() const noexcept;
    std::uint64_t raw_samples_consumed() const noexcept;
    std::size_t workspace_bytes() const noexcept;

    // Positive startup and tracking share one continuously rotated
    // observation grid. A receiver may use an observed carrier estimate
    // for the DATA/pilot fit while retaining independent clock bounds.
    static Sample derotate(Sample,std::uint64_t tick,double carrier_hz) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
