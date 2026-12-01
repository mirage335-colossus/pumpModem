#pragma once

#include "coherent_quiet.hpp"
#include "datapump/fast/channel_assumptions.hpp"
#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>

namespace datapump::fast::detail {
struct CoherentQuietUnit;
using CoherentQuietFamilyDiagnostic=std::function<void(CoherentQuietHistory,const CoherentQuietUnit&,
    std::uint64_t,CoherentQuietCell,const CoherentQuietEvidence&,const CoherentQuietCurveCache&)>;

struct CoherentQuietObserverProgress {
    std::uint64_t point_calls=0,family_calls=0,timing_receipts=0,anchor_contractions=0;
    std::uint64_t certificate_contradictions=0,stale_units=0,support_limit_failures=0;
    std::uint64_t receipt_first_source=0,receipt_past_last_source=0;
    std::uint64_t receipt_first_tick=0,receipt_past_last_tick=0;
    std::uint64_t anchor_source=0;
    double anchor_width=0.,maximum_anchor_width=0.;
    std::size_t maximum_evaluated_cells=0,maximum_support_span=0;
    bool support_limited=false;
};

// Physical quiet for the existing coherent DATA receiver. This owns no DATA
// decoder, decisions or equalizer adaptation; it consumes only fixed public
// symbols and measured input through the shared checked family scorer.
class CoherentQuietObserver {
public:
    CoherentQuietObserver(const Profile&,ChannelBounds admitted,std::size_t processing_factor,
        std::uint64_t filter_delay_input_ticks);
    ~CoherentQuietObserver();
    CoherentQuietObserver(CoherentQuietObserver&&) noexcept;
    CoherentQuietObserver& operator=(CoherentQuietObserver&&) noexcept;

    // Retain the complete startup public-search interval. These are filtered
    // processing ticks; a fitted endpoint alone is not an interval receipt.
    void acquisition_anchor(std::uint64_t source_symbol,double first_tick,double last_tick,
        std::uint64_t consumed_past_last_tick);
    void tracking_hint(std::uint64_t source_symbol,double processing_tick,double period,double frequency);
    // Verified local public pilots can only veto absence. They cannot credit
    // quiet or narrow the independent time and frequency search family.
    // Require a fresh quiet interval beyond measured activity or a terminal.
    void restart_quiet(double processing_past_last_tick);
    void public_symbol(std::uint64_t source_symbol,std::complex<double> known,
        std::uint64_t covered_first_source_symbol,std::uint64_t covered_past_last_source_symbol,
        const CoherentQuietWord& frozen_filter);
    void observe(CoherentQuietHistory,std::stop_token={});
    bool complete() const noexcept;
    std::optional<std::uint64_t> completion_input_tick() const noexcept;
    std::size_t history_capacity() const noexcept;
    std::size_t workspace_bytes() const noexcept;
    CoherentQuietObserverProgress progress() const noexcept;
    // Borrowed synchronous observations for the current retained-cell causal
    // check. No diagnostic sink is installed by the operating receiver.
    void set_family_diagnostic(CoherentQuietFamilyDiagnostic);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Fixed public geometry budget, including a complete observation window.
// This is a transmitter tail allowance, never an EOF completion shortcut.
std::uint64_t coherent_quiet_tail_samples(const Profile&);

} // namespace datapump::fast::detail
