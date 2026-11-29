#pragma once

#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "ssb_candidate_search.hpp"
#include "ssb_quiet.hpp"
#include <memory>

namespace datapump::fast::detail {

struct SsbCycleRefinementProgress {
    std::uint64_t attempted = 0;
    std::uint64_t accepted = 0;
    std::uint64_t rate_updates = 0;
    std::uint64_t phase_updates = 0;
    std::optional<std::uint64_t> first_accepted_wire_ordinal;
    std::optional<std::uint64_t> first_phase_update_wire_ordinal;
};

struct SsbQuietScoreProgress {
    std::uint64_t units = 0;
    std::optional<SsbCenterRange> last;
    std::size_t last_groups = 0, last_observable_groups = 0;
    double last_squared_coherence = 0.;
    double last_projected_to_raw_energy = 0.;
};

struct SsbQuietProgress {
    SsbQuietScoreProgress absent, present, no_detection, unscored;
    std::uint64_t no_detection_unobservable_units = 0;
    std::uint64_t unscored_payload_intervals = 0;
    std::uint64_t longest_quiet_ticks = 0;
    std::uint64_t low_power_calibrated_units = 0, low_power_coherent_veto_units = 0;
    std::uint64_t joint_marker_tests = 0, joint_marker_nulls = 0, joint_marker_unobservable = 0;
    double last_joint_marker_fraction = 1., last_marker_minimum_retained_fraction = 0.;
    double last_joint_noise_reference = 0., last_joint_normalized_excess = 0.;
    std::uint64_t public_timing_tests=0,public_timing_updates=0,public_rate_updates=0;
    std::uint64_t timing_family_tests=0,timing_family_blocks=0,timing_family_unscored=0;
    std::optional<double> latest_public_clock_ratio;
    std::optional<double> low_power_ceiling;
    std::optional<std::uint64_t> quiet_eligible_after_tick;
    std::optional<SsbCenterRange> current_quiet_run, pending_observation, last_predictive_payload;
};

enum class SsbReceiverModel { sparse_delay_doppler, local_fir };
enum class SsbReceiverModelPolicy { sparse_delay_doppler, validate_local_fir };
enum class SsbCycleObservation { before_refinement, after_refinement, refinement_failed };

struct SsbReceiverModelProgress {
    std::optional<SsbReceiverModel> selected;
    bool local_eligible = false;
    bool local_tested = false;
    bool local_admission_present = false, local_prospective_present = false;
    std::optional<double> local_admission_nmse, local_prospective_nmse, local_pooled_nmse;
    std::optional<double> local_first_delay_ticks;
    std::size_t local_taps = 0;
    double declared_delay_ticks = 0.;
    double observed_delay_span_ticks = 0.;
    bool observed_support_exceeds_declaration = false;
    std::optional<double> acquired_clock_ratio_error;
};

struct SsbAcquisitionAttempt {
    std::uint64_t training_first_center_tick, observed_past_last_center_tick;
    double earliest_epoch_from_training_ticks, latest_epoch_from_training_ticks;
    double wall_seconds, training_nmse;
    SsbAcquisitionDiagnostics::Status status;
    std::size_t marker_evaluations;
    std::size_t marker_primary_rejections, marker_decoy_banks;
    double marker_primary_seconds, marker_decoy_seconds;
    double marker_row_seconds, marker_gram_seconds, marker_factor_seconds;
    unsigned training_words;
    bool shortened_attempted;
};

struct SsbAcquisitionWorkerProgress {
    unsigned hardware_threads = 1, worker_budget = 1, owner_limit = 1, started_helpers = 0;
    std::size_t fit_lease_bytes = 0, peak_reserved_bytes = 0, peak_pending_fits = 0, pending_fits = 0;
    std::size_t peak_active_fits = 0;
    std::uint64_t committed_fits = 0, discarded_fits = 0;
};

struct SsbNumericalWorkerProgress {
    unsigned worker_budget=1,started_helpers=0;
    std::size_t reserved_bytes=0;
    std::size_t shared_reservation_bytes=0,per_lane_scratch_bytes=0;
    bool serial_fallback=false;
};

// Continuous single-carrier SSB receive path for a locally matched profile.
class SsbReceiver {
public:
    using IntervalSink = ValidatedIntervalSink;
    using CycleObserver = std::function<void(std::uint64_t,SsbCycleObservation)>;

    SsbReceiver(const Profile&,SsbFrontendGeometry,SsbAcquisitionRequest,double minimum_coherence,
                IntervalSink,std::stop_token stop={},
                SsbReceiverModelPolicy policy=SsbReceiverModelPolicy::sparse_delay_doppler,
                SymbolObserver symbol_observer={},SymbolObserver input_observer={},double declared_delay_ticks=0.,
                bool allow_joint_markers=true);
    ~SsbReceiver();
    SsbReceiver(SsbReceiver&&) noexcept;
    SsbReceiver& operator=(SsbReceiver&&) noexcept;

    std::size_t push(std::span<const float>);
    void finish();
    void set_input_observer(SymbolObserver) noexcept;
    // Local diagnostics only. Set before feeding PCM.
    void set_cycle_observer(CycleObserver);
    const ModemProgress& progress() const noexcept;
    const SsbCandidateSearchProgress& acquisition_progress() const noexcept;
    const SsbAcquisitionWorkerProgress& acquisition_worker_progress() const noexcept;
    SsbNumericalWorkerProgress numerical_worker_progress() const;
    const SsbAcquisitionDiagnostics& last_acquisition_diagnostics() const noexcept;
    std::span<const SsbAcquisitionAttempt> first_acquisition_attempts() const noexcept;
    const SsbCycleRefinementProgress& refinement_progress() const noexcept;
    const SsbQuietProgress& quiet_progress() const noexcept;
    const SsbReceiverModelProgress& model_progress() const noexcept;
    // Raw input count at the current frontend callback, including FIR lookahead.
    std::uint64_t consumed_input_samples() const noexcept;
    std::optional<std::uint64_t> completion_tick() const noexcept;
    std::size_t workspace_bytes() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

bool supports_modeled_ssb_receiver(const Profile&) noexcept;
bool supports_delay_doppler_receiver(const Profile&) noexcept;
// The standard coherent competitor has its own fixed acquisition envelope.
// A missing result means the requested declaration needs another admitted
// backend; it must not be clipped to this narrower envelope.
std::optional<ChannelBounds> coherent_receiver_bounds(const Profile&,const ChannelAssumptions&);
SsbReceiver make_delay_doppler_receiver(const Profile&,ValidatedIntervalSink,std::stop_token stop={},
                                       SymbolObserver symbol_observer={},SymbolObserver input_observer={},
                                       std::optional<ChannelBounds> bounds={},double declared_delay_ms=0.,
                                       double declared_doppler_hz=0.);

// Internal measurements use the operating receiver without changing dispatch.
struct ReceiverDiagnostics {
    static SsbReceiver* ssb(Receiver& receiver) noexcept { return receiver.ssb_.get(); }
    static const SsbReceiver* ssb(const Receiver& receiver) noexcept { return receiver.ssb_.get(); }
    static ::datapump::fast::fsk::Receiver* fsk(Receiver& receiver) noexcept { return receiver.fsk_.get(); }
    static const ::datapump::fast::fsk::Receiver* fsk(const Receiver& receiver) noexcept { return receiver.fsk_.get(); }
};

} // namespace datapump::fast::detail
