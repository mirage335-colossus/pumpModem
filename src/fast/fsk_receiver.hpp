#pragma once
#include "datapump/fast/modem.hpp"
namespace datapump::fast::fsk {
namespace active {class AcousticReceiver;}
namespace parallel {class Receiver;}
struct QuietProgress {
    // off_departures counts quarantined group epochs; raw/color departures
    // count individual OFF cores that confirmed the corresponding alarm.
    std::size_t groups=0,sync_present=0,data_present=0,stale_timing=0,off_departures=0;
    std::size_t off_raw_departures=0,off_color_departures=0,last_departure_group=0;
    std::size_t quarantined_groups=0,last_quarantined_interval=0,last_quarantined_group=0;
    std::size_t noise_observations=0;
    double last_departure_raw_ratio=0,last_departure_color_ratio=0;
    std::size_t episodes_started=0,reference_not_ready=0,invalid_reference=0;
    std::size_t discontinuities=0,raw_vetoes=0,body_vetoes=0,ratio_vetoes=0,accepted_episodes=0,exact_zero_units=0;
    double active_terminal_margin=0.;
    std::size_t prior_off_count=0,episode_groups=0;
    std::uint64_t received_tick=0,next_required_tick=0,last_group_first=0,last_group_past=0;
    std::uint64_t last_verified_sync_tick=0,quiet_eligible_tick=0,ledger_ticks=0,longest_ledger_ticks=0,last_episode_ticks=0;
    double sync_wanted_background=0,sync_wanted_winner=0;
    double off_raw_ratio=0,off_color_ratio=0,raw_ratio=0,body_ratio=0;
    double wanted=0,matched_reference=0,ratio=0,cutoff=0;
    double reference_lower_ratio=0,reference_upper_ratio=0,reference_per_tail_budget=0;
    std::size_t reference_checks_per_hour=0;
    std::int64_t timing_anchor_epoch=0;
    std::uint64_t timing_anchor_input_tick=0;
    double timing_uncertainty_seconds=0,timing_budget_seconds=0,declared_clock_ppm=0;
    long double timing_interval_lo=0,timing_interval_hi=0;
    std::uint64_t timing_reference_nominal_tick=0;
    std::size_t timing_updates=0,timing_conflicts=0;
    // Read-only aggregates over EVERY published interval, including multiple
    // updates inside one consume(). Relative bounds subtract the public
    // reference tick; no transmitted epoch or test oracle enters this state.
    std::size_t timing_qualified_publications=0,timing_unqualified_publications=0;
    long double timing_relative_lower_max=0,timing_relative_upper_min=0;
    long double timing_width_min=0,timing_width_max=0;
    std::size_t timing_lower_extremum_publication=0,timing_upper_extremum_publication=0;
    std::uint64_t timing_lower_extremum_reference_tick=0,timing_upper_extremum_reference_tick=0;
    std::uint64_t timing_lower_extremum_observed_tick=0,timing_upper_extremum_observed_tick=0;
    bool timing_reference_qualified=false,timing_conflict=false;
    ReceiverInputModel input_model=ReceiverInputModel::unknown;
    bool timing_reference_model_assumed=false;
    std::size_t erased_data_groups=0,history_lost_groups=0;
    std::size_t timing_scale_rejections=0;
    std::size_t timing_off_measurements=0,timing_off_survivors=0,timing_off_rejected=0;
    std::uint64_t timing_off_guard_samples=0,timing_off_block_first=0,timing_off_block_count=0;
    long double timing_off_sigma2_upper=0;
    std::size_t timing_reference_blocks=0;
    std::uint64_t timing_raw_block_first=0,timing_raw_block_count=0;
};
// Shared preallocation admission for the canonical facade and component use.
// All format and physical checks use the same private compatibility policy.
std::uint32_t validate_input_format(const Profile&,const ChannelAssumptions&,
    const std::optional<NativeReceiverInput>& native_input={},std::stop_token={},
    ReceiverInputModel input_model=ReceiverInputModel::unknown);
class Receiver {
public:
    Receiver(Profile,IntervalSink,ChannelAssumptions={},SymbolObserver={},SymbolObserver={},std::stop_token={},
             std::optional<NativeReceiverInput> native_input={},ReceiverInputModel input_model=ReceiverInputModel::unknown,
             WaveformSettings waveform={},SymbolObserver preamble_observer={},SymbolObserver fsk_scatter={});
    ~Receiver();
    Receiver(Receiver&&) noexcept;
    Receiver& operator=(Receiver&&) noexcept;
    std::size_t consume(std::span<const float>);
    void finish() noexcept;
    const ModemProgress& progress() const noexcept;
    std::size_t workspace_bytes() const noexcept;
    std::uint32_t input_sample_rate() const noexcept;
    std::string_view backend_name() const noexcept;
    std::optional<std::uint64_t> physical_completion_input_tick() const noexcept;
    // Internal read-only acquisition evidence for timing qualification.
    std::int64_t timing_origin_input_tick() const noexcept;
    unsigned worker_budget() const noexcept;
    unsigned started_helpers() const;
    QuietProgress quiet_progress() const;
    bool active_training() const noexcept {return active_!=nullptr;}
private:
    std::unique_ptr<active::AcousticReceiver> active_;
    std::unique_ptr<parallel::Receiver> parallel_;
};
// Whole public units, six observed seconds, and the admitted clock/delay guard.
std::uint64_t end_silence_samples(const Profile&);
}
