#pragma once

#include "datapump/execution_resources.hpp"
#include "datapump/clock_sync.hpp"
#include "datapump/matrix/modem.hpp"
#include "datapump/matrix/message.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <limits>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace datapump::matrix {

namespace detail { struct SimulationPreparation; }

enum class Compute { automatic, cpu, gpu };
enum class StageCompute { automatic, cpu, accelerator, cuda_fft, matrix_dft, bounded_matrix_dft };
enum class Decision { data, quiet, uncertain, complete };
enum class CaptureUtcSource { unavailable, provider_timestamp, ingress_estimate };

inline constexpr unsigned default_quiet_slots = 1;
// Minimum excess energy above the estimated noise floor, in reference units.
inline constexpr float wide_energy_support_cutoff = 9.5f;
// Provisional energy margin for blind acquisition on compact tone alphabets.
inline constexpr float compact_acquisition_energy_cutoff = 8.5f;
inline constexpr unsigned satellite_calendar_limit = 7;
inline constexpr float long_acquisition_energy_cutoff = 7.2f;
inline constexpr float long_diffuse_max_carrier_hz = .01f;
inline constexpr float long_diffuse_max_clock_ppm = .0001f;
inline constexpr float long_diffuse_max_doppler_hz = 55.f;

// Wide spectra tolerate a bounded carrier displacement without another
// trajectory bank. The projection charges that full envelope in its gain.
constexpr bool long_diffuse_envelope(unsigned iq_rate, float doppler_hz, float carrier_hz, float clock_ppm) {
    if ((iq_rate == sample_rate || iq_rate == 8000) &&
        carrier_hz <= long_diffuse_max_carrier_hz && clock_ppm <= long_diffuse_max_clock_ppm) return true;
    return iq_rate == 8000 && doppler_hz >= 6.f && carrier_hz <= doppler_hz / 4.f && clock_ppm <= 100.f;
}

inline constexpr double maximum_declared_carrier_slew_hz_per_second = 1000.;
// Leave space for the keyed tones and their diffuse apertures inside the
// qualified passband of the 2.56-sample/s capture.
inline constexpr float sub9_max_carrier_hz = .9f;
inline constexpr unsigned sub9_starts_per_group = 4;

// Arrival dating only. Local sample and RF oscillator searches remain independent.
struct ClockSync {
    clock_sync::Policy policy;
    double audio_error_seconds = clock_sync::default_audio_error_seconds;
    // A physical capture timestamp replaces the unknown receive queue lag
    // with the provider's full two-sided timestamp uncertainty.
    UtcArrivalWindow window(std::optional<double> capture_uncertainty_seconds = {}) const;
    std::chrono::nanoseconds simulated_offset(std::uint64_t seed) const;
};

struct Search {
    // Explicit ordinal mode uses this opening menu. A configured-start UTC
    // comparison supplies its known DATA word address through first_ordinal.
    std::uint64_t first_ordinal = 0;
    unsigned ordinal_count = 8;
    // Number of consecutively scored physical quiet opportunities that close
    // an open message. The Console offers one or two. Satellite uses five.
    unsigned quiet_slots = default_quiet_slots;
    // Acquisition examines overlapping possible starts on consecutive input.
    float carrier_radius_hz = 18.75f;
    // Additional physical band required by the wide-offset capture profile.
    float wide_offset_guard_hz = 0.f;
    unsigned workers = 0; // 0 resolves once to 2 × effective logical capacity.
    // Host RAM allowance for the local operation. This never changes the
    // public waveform or the geometry of retained receiver history.
    std::optional<std::size_t> workspace_bytes;
    Compute compute = Compute::automatic;
    bool keep_detector = true;
    // Also evaluate a multi-bin energy aperture alongside one-bin energy.
    bool spread = true;
    unsigned spread_bins = 1; // Projection-grid bins on each side of the trial center.
    // Keep the full moving-carrier window. Optionally add five overlapping
    // trials on guarded links, always doing so beyond the standard aperture.
    unsigned mfsk_windows() const {
        return spread && (spread_bins > Profile::mfsk_standard_side_bins ||
                          (mfsk_offset_windows && spread_bins > mfsk_inner_bins)) ? 6u : 1u;
    }
    static constexpr unsigned mfsk_inner_bins=4;
    // Five overlapping local windows retain the same centers. The
    // SO-131 local windows must also contain the TX centering range.
    // Both use ±156.25 Hz. FM-D keeps its own seam allowance.
    static constexpr unsigned mfsk_local_bins(const Profile& p) {
        if (p.so131_narrow) return p.waveform == Waveform::mid_15_31 ? 10u : 5u;
        return p.fm_half_khz() ? 5u : mfsk_inner_bins;
    }
    static constexpr int mfsk_center(unsigned side,unsigned window) {
        if(window<2||side<=mfsk_inner_bins)return 0;
        const int edge=int(side-mfsk_inner_bins);
        const int shift=window<4?(edge+1)/2:edge;
        return window&1?shift:-shift;
    }
    // Capture is sized before Auto compares the local windows. The outer
    // windows can extend beyond the full-radius score on compact grids.
    unsigned mfsk_edge_bins(const Profile& p,bool reserve_local=false) const {
        if(!spread)return 0;
        if(spread_bins<=mfsk_inner_bins||(!reserve_local&&mfsk_windows()==1))return spread_bins;
        return std::max(spread_bins,unsigned(mfsk_center(spread_bins,5))+mfsk_local_bins(p));
    }
    bool wide_offset_flat_spread = false; // Equal weights on the wide-offset aperture.
    // Optional per-section flat apertures for moving paths, in tone order.
    // Each value counts the Fourier bins to either side of that row's center.
    std::vector<std::uint8_t> wide_offset_section_bins{};
    float energy_cutoff = 6.7f;
    float coherent_cutoff = 20.f;
    bool helper_assistance = false; // Additional measured carrier hypothesis only.
    // Receiver requests acquisition of the Console pilot pair. No transmit
    // powers, beacon contents or realized oscillator errors accompany it.
    bool track_helper = false;
    bool configured_start = false;
    // A configured UTC comparison beginning at first DATA can supply the
    // opening index as well as the key address.
    std::optional<std::uint64_t> configured_utc_opening;
    // Experimental sample-grid phase search for one-cell tones and a
    // declared arrival window. Cost grows with carrier radius and duration.
    bool fine_phase_search = false;
    // Inclusive local start bound relative to the start of acquisition.
    std::optional<unsigned> acquisition_window_samples;
    // Include the negative and positive values as well as the zero
    // hypothesis. These are discrete trial settings, in received units.
    float clock_trial_ppm = 0;
    float drift_trial_hz_per_second = 0;
    // Static sample-clock allowance for held-tone power search on nominal
    // samples. This expands tracked timing support without resampling.
    float clock_tolerance_ppm = 0;
    // Optional locally declared two-ray covariance, independent of the
    // receiver's per-tone and coherent searches.
    std::optional<float> diffuse_covariance_hz;
    float covariance_delay_ms = 0;
    // Retain the optional narrowband DATA diagnostic with the detector.
    bool keep_tone_scope = false;
    // Explicit comparison controls for available production stage strategies.
    StageCompute projection_compute = StageCompute::automatic;
    StageCompute coherent_compute = StageCompute::automatic;
    StageCompute tensor_compute = StageCompute::automatic;
    bool projection_lookahead = true;
    unsigned vulkan_adapter_limit = 4;
    // Offset the initial order only among equally preferred physical devices.
    unsigned vulkan_adapter_rotation = 0;
    bool coarse_group_batching = true;
    // Optional explicit energy cutoff for blind acquisition only. By default,
    // compact profiles use at least compact_acquisition_energy_cutoff.
    std::optional<float> acquisition_energy_cutoff;
    // Experimental 24-hour and linear carrier trajectories for extended holds.
    // Maximum frequency excursion in physical Hz about an unknown center.
    // Zero preserves the stationary search.
    float long_carrier_wander_hz = 0;
    // Use a longer Doppler-weighted projection when the declared oscillator
    // envelope fits the nominal carrier. The on-air waveform is unchanged.
    bool long_diffuse_projection = false;
    // Full two-sigma Gaussian Doppler width in physical Hz and relative
    // oscillator phase diffusion in radians per square root of a second.
    float long_diffuse_doppler_hz = .5f;
    float long_diffuse_phase_rad_sqrt_s = 0.f;
    // Share the checkpoint FFT across three carrier centers to cover a
    // common propagation Doppler shift under the stable 0.5 Hz declaration.
    bool long_diffuse_translations = false;
    // Optional scratch for grouping adaptive carrier corrections.
    bool grouped_carrier_corrections = true;
    // Wide-offset search with a measured maximum slew and no assumed shape.
    std::optional<float> carrier_slew_hz_per_second;
    // Search one RF restart with independent carrier centers on either side.
    // Zero adds only the single-bin search. A positive value also permits a
    // flat aperture of this many physical Fourier bins on each side.
    std::optional<unsigned> carrier_restart_bins;
    // Dedicated 32 kHz rolling carrier bank for a guarded microwave IF.
    bool wide_eme_carrier_bank = false;
    std::optional<ClockSync> clock_sync{};
    // Combine the disjoint complex looks of each symbol before taking power.
    bool mfsk_coherent_symbol = false;
    // Receiver-only coherent section length in base FFT looks. Zero retains
    // the ordinary detector. No change to the transmitted tone or schedule.
    unsigned mfsk_section_looks(const Profile&) const;
    // Public propagation width for the optional guarded MFSK continuation
    // search. This is independent of the much larger RF tuning uncertainty.
    std::optional<float> mfsk_fhss_doppler_hz;
    bool mfsk_offset_windows = false;
    // Allow a bounded, DATA-qualified residual-frequency retry for a fixed
    // satellite dial. The ordinary broad search remains available.
    bool satellite_carrier_tracking = false;
    // Receiver-local matched comparison switch. Never signalled on air.
    bool suppress_interference = true;
    // SO-131 only. Retry missed MFSK words using peak jumps and narrow hold tracks.
    bool so131_jump_recovery = false;
    // Fixed-dial propagation spread. This sets the duration of phase
    // integration independently of the radio's absolute tuning error.
    float mfsk_section_doppler_hz = 0.f;
    // Planner bounds for fixed-dial integration. An undeclared diffusion
    // keeps the standard duration ceiling. Environmental slew need not
    // request the separate wide-offset capture and power aperture.
    std::optional<float> mfsk_section_phase_rad_sqrt_s;
    float mfsk_section_slew_hz_per_second = 0.f;
    void validate(std::uint32_t iq_rate = sample_rate) const;
    unsigned tracking_radius_steps(const Profile&) const;
    // The stationary energy threshold before any carrier-trajectory allowance.
    // At a tracked boundary the default includes continuation probes.
    float energy_cutoff_for(const Profile&, bool acquiring, bool layout_known = false) const;
    // Charge the whole public family once, before layout and clock trials.
    void reserve_satellite_calendars();
};

struct DetectorRow {
    std::array<float, grid_positions> power_db{};
    std::array<float, grid_positions> evidence{};
    int position = -1;
    float raw_phase = 0;
    float corrected_phase = 0;
};

struct DetectorTrack {
    std::vector<DetectorRow> rows;
    std::uint64_t first_sample = 0;
    double carrier_hz = 0;
    double clock_ppm = 0, drift_hz_per_second = 0;
    float score = 0, cutoff = 0;
    unsigned coherent_window = 0;
    bool statistical = false;
    bool helper_aided = false;
};

struct ScopeTimebase {
    std::uint32_t spacing_samples = cell_samples;
    double iq_rate = sample_rate;

    static constexpr ScopeTimebase from_profile(const Profile& profile) {
        return {profile.spacing_interval_samples(), profile.iq_rate_hz()};
    }

    // Two scope cycles per nominal spacing interval, even for held tones.
    constexpr double period_samples() const { return spacing_samples / 2.; }
    constexpr double frequency_hz() const { return iq_rate / period_samples(); }
    constexpr double cycles_at(std::uint64_t capture_sample) const {
        // Reduce the integer timestamp before converting to floating point.
        // An odd interval needs both cycles for an integer repeating period.
        const auto repeat = spacing_samples % 2 == 0 ? spacing_samples / 2 : spacing_samples;
        return static_cast<double>(capture_sample % repeat) / period_samples();
    }
};

struct ScopeTone {
    // Actual receiver samples in the observed flat part of the fitted tone.
    std::uint64_t first_sample = 0, end_sample = 0;
    unsigned slot = 0;
    int position = -1;
    std::optional<double> hop_shift_hz{}; // Illustrated RF dial at tone onset.
    // Fraction of projected short-aperture power in their coherent mean.
    float coherence = std::numeric_limits<float>::quiet_NaN();
    // Eight points centered on equal subdivisions of the observed interval.
    // Remove the tone frequency and fitted carrier, preserving keyed phase.
    std::array<Sample, 8> iq{};
    // The decoded schedule supplies the ideal keyed phase. Apply one common
    // correction to measured I/Q when the word supports phase alignment.
    // With no verified alignment, compare against the capture phase.
    float expected_phase = std::numeric_limits<float>::quiet_NaN();
    float phase_correction = 0;
    bool phase_alignment_verified = false;
    struct Impulse {
        // Offset of the strongest sample from first_sample in capture units.
        std::uint32_t sample_offset = 0;
        // Peak/RMS amplitude ratio. Zero means no high crest in this bin.
        float crest = 0;
    };
    std::array<Impulse, 8> impulses{};
    // Observed complex samples translated to the common IF, filtered and
    // decimated. Each sample is centered on its physical capture coordinate.
    ScopeTimebase if_timebase{};
    std::uint32_t if_sample_stride = 0;
    std::uint32_t if_filter_radius = 0; // zero uses the triangular decimator's stride
    std::vector<Sample> if_samples{};
    std::uint64_t if_sample_center(std::size_t index) const {
        const auto first = std::min<std::uint64_t>(end_sample - first_sample - 1, if_sample_stride / 2);
        return first + index * std::uint64_t(if_sample_stride);
    }
    // Exclusive right filter support in capture units, used when scrubbing.
    std::uint64_t if_bin_end(std::size_t index) const {
        const auto support = if_filter_radius ? if_filter_radius : if_sample_stride;
        return std::min(end_sample - first_sample, if_sample_center(index) + support);
    }
    double if_sample_offset(std::size_t index) const {
        return static_cast<double>(if_sample_center(index));
    }
    // A short measured interval within an extended tone visit.
    bool sampled_excerpt = false;
    double excerpt_carrier_hz = 0;
};

struct CoherentOpeningEvidence {
    // Natural-log evidence for a blind coherent opening, before tracking.
    double noise = 0, required = 0;
    unsigned strong_rows = 0, concentrated_rows = 0;
    double placement = 0;
    bool placement_checked = false;
};

struct Receipt {
    Decision decision = Decision::quiet;
    bool satellite_pass_end = false;
    // Only on a dated pass-end receipt for an intact DATA run. The
    // admitted calendar had no time left for a full next 10-bit word.
    // This establishes termination, without adding scored observations.
    bool satellite_pass_no_room = false;
    std::optional<std::uint16_t> payload;
    // DATA reports its decoded address. Quiet uses the earliest tracked address.
    std::uint64_t ordinal = 0;
    std::uint64_t first_sample = 0;
    // Exclusive fitted word boundary in capture samples, before any
    // reacquisition overlap. Zero for observations without a tracked slot
    // and for logical lanes ending at or before capture in a late join.
    std::uint64_t word_end_sample = 0;
    // Capture coordinates clip at zero for a late join. For an aperture
    // beginning before capture, this many prefix samples were unavailable.
    std::uint64_t missing_prefix_samples = 0;
    // A terminal interrupted DATA decision can recover a word whose last
    // placements were unavailable. Its word_end_sample is clipped to real
    // input and this extent completes the fitted nominal word boundary.
    std::uint64_t missing_suffix_samples = 0;
    std::uint64_t score_first_sample = 0;
    std::uint64_t scored_through = 0;
    // Local observation geometry. For a transposed block the score starts
    // at the first retained sample of the shared physical aperture and
    // first_sample is the logical slot.
    std::optional<unsigned> mfsk_lane;
    unsigned mfsk_depth = 1;
    double carrier_hz = 0;
    double clock_ppm = 0, drift_hz_per_second = 0;
    float score = 0;
    float cutoff = 0;
    // Moving hypotheses were certified below admission without measuring
    // every score. The displayed quiet/acquisition peak may be incomplete.
    bool carrier_score_bounded = false;
    bool spread = false;
    unsigned coherent_window = 0; // 0 identifies an energy decision.
    bool statistical = false;
    bool helper_aided = false;
    int nominal_shift_hz = 0;
    double receive_audio_center_hz = grid_center_hz;
    std::vector<DetectorRow> detector;
    std::optional<DetectorTrack> alternate;
    // Bounded min/max I/Q overview of the actually captured scored-word span.
    struct ScopeBin {
        float i_min = std::numeric_limits<float>::infinity(), i_max = -std::numeric_limits<float>::infinity();
        float q_min = std::numeric_limits<float>::infinity(), q_max = -std::numeric_limits<float>::infinity();
        bool operator==(const ScopeBin&) const = default;
    };
    std::uint64_t scope_first_sample = 0;
    std::uint64_t scope_sample_count = 0;
    std::vector<ScopeBin> scope_iq;
    std::vector<ScopeTone> scope_tones;
    // Refined carrier reference in physical Hz under the clock fit, separate
    // from the detector tile's carrier_hz.
    double scope_carrier_hz = 0;
    // If nonzero, carrier_hz is the mean of this experimental daily path.
    // The phase is relative to the scored aperture's start.
    double carrier_wander_hz = 0;
    double carrier_wander_phase_radians = 0;
    bool section_tracked_carrier = false;
    // Full aperture width of a DATA decision recovered with a prior FHSS
    // frequency fit. Zero means the ordinary search made the decision.
    unsigned fhss_tracking_bins = 0;
    // Corresponding fixed-dial satellite retry aperture, in projection bins.
    unsigned satellite_tracking_bins = 0;
    // Independent frequency fit for the remainder of this DATA word. The
    // split is a scored tone boundary, not a measured RF interruption time.
    unsigned carrier_restart_tone = 0;
    double carrier_after_restart_hz = 0.;
    std::uint64_t address_step = 1; // Address difference from the preceding tracked opportunity.
    // This DATA independently established a UTC receive alignment.
    bool acquired = false;
    bool so131_jumps = false; // Differential peak evidence admitted this DATA.
    bool so131_tracks = false; // Soft hold tracks admitted this DATA.
    AddressMode address_mode = AddressMode::ordinal;
    // Score and cutoff are negative log10 conditional placement tails.
    bool keyed_placement = false;
    std::optional<CoherentOpeningEvidence> coherent_opening{};
};

struct Work {
    std::uint64_t assignments = 0, units = 0;
    double last_seconds = 0, total_seconds = 0;
};

struct ScoringContention {
    std::uint64_t rounds = 0, quota_observed_rounds = 0, quota_throttled_rounds = 0, gpu_busy_sessions = 0;
    double completion_seconds = 0., host_pause_seconds = 0.;
};

struct AdapterWork {
    std::array<std::uint8_t, 16> uuid{};
    std::string name;
    Work energy, coherent, projection, tensor;
};

struct SimulationAdapterWork {
    std::array<std::uint8_t, 16> uuid{};
    std::string name;
    Work render;
    struct Memory {
        std::size_t buffer_bytes = 0, device_local_bytes = 0;
        unsigned allocation_retries = 0, mapping_retries = 0;
        unsigned device_local_fallback_buffers = 0, host_fallback_buffers = 0;
        // Memory type and heap indices are local to the physical adapter.
        std::uint32_t mapped_type_mask = 0, mapped_heap_mask = 0;
        struct Rejected {
            std::uint32_t type_mask = 0, heap_mask = 0, device_local_type_mask = 0;
            std::uint32_t result_mask = 0; // bit -VkResult (host OOM 1, device OOM 2, mapping failed 5).
        } allocation_rejected, mapping_rejected;
    } memory;
    std::optional<execution::PciAddress> pci_address = {};
};

struct SimulationWork {
    // Disjoint wall intervals for simulation work. Receiver timing includes its DSP stages below.
    double phase_seconds = 0, render_seconds = 0, receiver_seconds = 0, observer_seconds = 0;
    double receiver_setup_seconds = 0;
    // Overlap already included in render_seconds, not added to the wall total.
    double phase_overlap_seconds = 0;
    std::uint64_t phase_increments = 0; // Gaussian phase draws formed during preparation.
    // Near-static diffuse power at the simulated channel center, sampled over
    // unmuted portions of the last DATA word. Diagnostic only.
    std::optional<double> channel_center_fading_db;
    double source_seconds = 0, vulkan_setup_seconds = 0; // Subsets of render_seconds.
    // Per-batch sums can overlap across devices and with phase preparation.
    // Byte counts describe mapped buffer traffic, not physical PCIe transfers.
    struct VulkanStages {
        std::uint64_t batches = 0, failed_batches = 0, dispatches = 0, submissions = 0, timed_submissions = 0;
        std::uint64_t mapped_input_bytes = 0, mapped_output_bytes = 0;
        double ray_seconds = 0, entropy_seconds = 0;
        double mapped_input_seconds = 0, mapped_output_seconds = 0;
        double submit_fence_seconds = 0, device_command_seconds = 0;
    } render_vulkan_stages;
    unsigned render_lanes = 1;
    unsigned render_workspace_deferrals = 0, render_workspace_recoveries = 0;
    std::size_t peak_buffer_bytes = 0;
    Work render_cpu, render_vulkan;
    // Additional CPU mixing is included in render_seconds. The receiver
    // still consumes a single capture and a single realization of noise.
    Work overlap_mix;
    std::vector<SimulationAdapterWork> render_adapters;
    std::string render_status;
};

struct HelperTuningReport {
    std::uint64_t scans = 0, locks = 0, predictions = 0, recenters = 0;
    std::uint64_t first_lock_sample = 0;
    double offset_hz = 0, last_residual_hz = 0;
    bool tracking = false;
};

struct InterferenceReport {
    std::uint64_t frames = 0, conditioned_samples = 0;
    unsigned max_lines = 0;
    // Counts can overlap when a burst arrives during a swept or fixed line.
    std::uint64_t transient_samples = 0, swept_samples = 0;
    // Physical IQ awaiting line confirmation is separate from scorer backlog.
    std::uint64_t lookahead_samples = 0, pending_samples = 0, retrospective_samples = 0;
};

// Inspection only. A rejected hypothesis must never expose its word or
// address, or become a DATA receipt through these diagnostics.
struct InterruptedSearch {
    std::size_t candidates = 0, calendar = 0;
    double score = 0., cutoff = 0.;
    std::uint64_t missing_suffix_samples = 0;
    bool admitted = false;
};

struct CarrierAcquisition {
    // Relative to the predicted IF centre. Support is a scout indication,
    // independent of the modem's DATA decision.
    double prior_hz = 0., offset_hz = 0.;
    bool supported = false;
};

struct Processing {
    InterferenceReport interference{};
    std::optional<HelperTuningReport> helper_tuning{};
    std::optional<InterruptedSearch> interrupted_search{};
    std::optional<CarrierAcquisition> carrier_acquisition{};
    Work schedule, projection, cpu, gpu, coherent, statistical, timing, helper;
    Work opening_verification, coherent_opening_verification;
    std::uint64_t opening_rejections = 0, coherent_opening_rejections = 0;
    std::uint64_t coherent_placement_checks = 0, coherent_placement_rejections = 0;
    // Accelerator work overlaps these stage totals, rather than adding to them.
    Work projection_vulkan, coherent_vulkan, coherent_tensor;
    Work projection_cuda_fft, projection_matrix_dft, projection_bounded_matrix, projection_split, projection_split_cpu;
    std::uint64_t projection_matrix_confirmations = 0;
    std::uint64_t projection_matrix_fft_fallbacks = 0;
    std::uint64_t projection_bounded_quiet_tiles = 0;
    std::uint64_t rolling_projection_reference_batches = 0;
    Work projection_prefetch, projection_prefetch_gpu;
    Work projection_clock;
    Work scoring_overlap; // Coarse scoring rounds shared by host lanes and devices.
    ScoringContention scoring_contention; // Scoring round service and observed contention.
    // Shift runs a device scored that the host also scored for comparison,
    // and those whose comparison exceeded the dispatch guard.
    std::uint64_t scoring_audits = 0, scoring_audit_failures = 0;
    // Largest keyed-contrast and coherent-score differences those
    // comparisons found, against guards of 0.05 and 0.25.
    float scoring_audit_energy_difference = 0, scoring_audit_coherent_difference = 0;
    std::uint64_t coarse_groups_batched = 0, coarse_groups_discarded = 0;
    std::uint64_t projection_clock_reused_cells = 0;
    std::uint64_t projection_shared_cells = 0;
    std::uint64_t projection_prefetch_hits = 0, projection_prefetch_unused = 0;
    std::size_t projection_prefetch_peak_bytes = 0;
    double projection_queue_wait_seconds = 0.;
    std::uint64_t projection_input_bytes = 0, projection_output_bytes = 0;
    double projection_upload_seconds = 0., projection_command_seconds = 0.,
           projection_readback_seconds = 0.;
    std::uint64_t host_projection_assignments = 0, host_coherent_assignments = 0;
    unsigned workers = 1;
    Compute compute = Compute::automatic;
    bool rolling_projection = false;
    std::uint64_t rolling_pending_samples = 0;
    std::string route = "CPU";
    std::string device, device_status;
    std::vector<AdapterWork> adapters;
    std::string projection_route, projection_device, projection_status;
    std::string coherent_route, coherent_status, tensor_route, tensor_device, tensor_status;
    std::uint64_t backlog_samples = 0, peak_backlog_samples = 0;
    std::optional<std::array<std::uint8_t, 16>> device_uuid;
    std::optional<execution::PciAddress> device_pci_address;
    std::uint64_t row_bytes = 0, map_bytes = 0, result_bytes = 0;
    std::uint64_t gpu_map_bytes_total = 0;
    double upload_seconds = 0, command_seconds = 0, readback_seconds = 0;
    double refine_seconds = 0, elapsed_seconds = 0;
    std::optional<double> process_cpu_percent;
    std::optional<SimulationWork> simulation_work = {};
    std::optional<float> energy_maximum, coherent_maximum, statistical_maximum;
    std::optional<float> energy_maximum_cutoff;
    std::optional<double> helper_carrier_hz;
    std::uint64_t helper_observed_through = 0;
    std::uint64_t received = 0, scored_through = 0;
    // One DATA aperture with both guards, before additional onset hypotheses.
    std::uint64_t acquisition_fill_samples = 0;
    std::uint64_t input_gaps = 0;
    CaptureUtcSource capture_utc_source = CaptureUtcSource::unavailable;
    bool acquisition_exhausted = false;
    // Latest bounded search snapshot for inspection only. It is never
    // returned as a public slot receipt or consumed by the decision rule.
    std::shared_ptr<const Receipt> acquisition_observation;
    Work long_wander; // Full carrier-trajectory stage, including accelerator work.
    Work long_wander_vulkan; // Carrier-trajectory subset of GPU work.
    Work carrier_restart; // Additional host scoring for one carrier restart.
    std::uint64_t carrier_restart_quiet_bounds = 0;
    std::uint64_t carrier_restart_words = 0;
    // Best re-scored nomination and its cutoff. A bound can exclude a split
    // before a keyed score is computed, so these can be absent.
    std::optional<float> carrier_restart_maximum, carrier_restart_maximum_cutoff;
    std::uint64_t long_wander_support_pruned = 0; // CPU hypotheses proved below the exact incumbent.
    std::uint64_t long_wander_admission_certified = 0; // CPU hypotheses proved below the admission cutoff.
    std::uint64_t long_wander_grouped_paths = 0; // Adaptive paths corrected in CPU groups before dispatch.
    double long_wander_peak_group_seconds = 0.; // Trajectory stage only.
    std::optional<float> long_wander_maximum;
    bool long_wander_maximum_bounded = false; // Maximum of measured candidates in a partly certified search.

    std::uint64_t cpu_assignments() const {
        return cpu.assignments + host_projection_assignments + host_coherent_assignments +
            opening_verification.assignments + coherent_opening_verification.assignments;
    }
    std::uint64_t gpu_assignments() const {
        return gpu.assignments + projection_vulkan.assignments + coherent_vulkan.assignments +
               coherent_tensor.assignments + projection_cuda_fft.assignments + projection_matrix_dft.assignments +
               projection_bounded_matrix.assignments + projection_prefetch_gpu.assignments;
    }
    std::uint64_t total_gpu_assignments() const {
        return gpu_assignments() + (simulation_work ? simulation_work->render_vulkan.assignments : 0);
    }
};

class Receiver {
public:
    Receiver(Profile, const Crypto&, Search = {});
    ~Receiver();
    Receiver(const Receiver&) = delete;
    Receiver& operator=(const Receiver&) = delete;

    // Ingest contiguous IQ at Profile::iq_rate_hz(), with the Matrix grid
    // translated around zero. Calls release scored receipts in order.
    // EOF never acts as quiet.
    std::vector<Receipt> push(std::span<const Sample>, std::stop_token = {},
                              std::size_t pending_capture_samples = 0);
    // Live capture and simulation allow bounded lookahead before projection.
    // Drain at the real end of a finite source. This adds no quiet samples.
    std::vector<Receipt> push_stream(std::span<const Sample>, bool drain = false,
                                    std::stop_token = {}, std::size_t pending_capture_samples = 0);
    // After draining a physically ended interval, try one previously
    // unadmitted blind UTC scheduled-satellite coded-MFSK singleton.
    // Its missing suffix must be positive. At most one repeated
    // 32-tone round may be unavailable. Missing/partial tones are neutral
    // erasures, never input, quiet or message completion. The interval is
    // consumed even on a miss. Before more input, explicitly report its
    // discontinuity and supply a fresh capture date. Required-GPU scoring
    // is unavailable for this bounded host-only terminal operation.
    std::optional<Receipt> interrupted_data(std::stop_token stop = {});
    // Dates the next IQ sample using the capture clock. A continuous update
    // refreshes the UTC search prior without changing a DATA-established lock.
    // Long power reception also retains sparse dates near historical onsets.
    void set_capture_utc(UtcTime, std::optional<double> capture_uncertainty_seconds = {});
    // A physical input discontinuity drops uncommitted support and any
    // pending quiet count. A subsequent complete DATA block can reacquire.
    void discontinuity();
    // Close an admitted scheduled-satellite episode at its independently
    // established visibility boundary. No samples or quiet slots are invented.
    // The caller must first drain real input from that same continuous pass.
    // An undated boundary still closes the episode as possibly partial.
    std::optional<Receipt> finish_satellite_pass(std::optional<double> end_utc = {});
    // Advance across one physical gap of this many unavailable IQ samples.
    // UTC reception must date the next observed sample before consuming it.
    // For an agreed MFSK span, an initial gap leaving at least one
    // nominal stripe retains the earlier opening search with erased projections.
    // Pass only known elapsed time, never an inferred end or a quiet tail.
    std::optional<Receipt> skip_input(std::size_t samples);
    Processing processing() const;

private:
    friend struct detail::SimulationPreparation;
    friend class ReceiveBank;
    // Multiple satellite calendars share one conditioned replay history.
    Receiver(Profile, const Crypto&, Search, bool shared_input);
    void ingest(std::span<const Sample>, std::span<const Sample> original, bool conditioned,
                std::stop_token, std::vector<Receipt>&);
    // Rebase onto retained physical IQ at an absolute capture coordinate.
    // The bank must provide a fresh UTC anchor before the first sample.
    void restart_at(std::uint64_t sample, bool after_completion = false);
    unsigned simulation_lanes() const;
    void prepare_simulation(unsigned jobs, std::stop_token, const std::function<void(std::size_t)>&);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace datapump::matrix
