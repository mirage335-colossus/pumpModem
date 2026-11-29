#pragma once

#ifdef MATRIX_DETECTOR_MOCKUP
#include "cover-cancellation.hpp"
#include "cover-observers.hpp"
#include "radio-power.hpp"
#include <optional>
#endif

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace matrix_detector_mockup {

class ProcessingTelemetry;

inline constexpr std::size_t tone_count = 64;
inline constexpr std::size_t position_count = 352;
inline constexpr std::size_t grid_size = tone_count * position_count;
inline constexpr std::size_t fft_size = 512;
inline constexpr std::size_t sample_count = 32768;
inline constexpr int sample_rate_hz = 3200;
inline constexpr double tone_duration_seconds = 0.16;
inline constexpr double first_frequency_hz = 450.0;
inline constexpr double frequency_step_hz = 6.25;
inline constexpr double minimum_simulation_noise_variance = 1e-30;
inline constexpr unsigned maximum_unassisted_label_copies = 64;
inline constexpr std::string_view threshold_provenance =
    "Frozen coherent-branch comparison in block_reception.cpp, calibration seed 0x962ec1, "
    "399 Gaussian quiet blocks, order statistic 398 for each branch (nominal 0.5% each). "
    "This nominal budget applies to the reference calibration.";

enum class Scenario {
    TxLoopback,
    CoherentWeak,
    PhaseResetWeak,
    Quiet,
    Missing
};

enum class Decision {
    TransmitExpectation,
    PerToneAccepted,
    CoherentAccepted,
    SoftAccepted,
    ScoredAbsent,
    Unscored
};

enum class TrackKind {
    None,
    TransmitTruth,
    PerToneWinner,
    CoherentWinner,
    SoftWinner
};

enum class TransmissionSource {
    FullOutput,
    ModeledReceiver
};

enum class SimulationProfile {
    Flat,
    Moderate,
    Stressed,
    DiffuseModerate,
    DiffuseDisturbed
};

enum class ReceiverStrategy { Automatic, ToneEnergy, Joint, Soft };
enum class SoftDetector { Energy, Covariance, Flat, Helper, ArrivalCovariance, ClockArrivalCovariance };
enum class BlindCompute { Automatic, Cpu, Vulkan };

struct SimulationSettings {
    double block_energy_over_noise_db{}; // received block energy / complex-sample noise variance
    double noise_variance_per_complex_sample{}; // complex sample power, I and Q combined
    double oscillator_offset_hz{}; // positive offset advances carrier phase
    double oscillator_drift_hz_per_second{};
    double arrival_offset_samples{}; // positive means later arrival
    double sample_clock_error_ppm{}; // positive means faster receive sampling clock
    double delayed_path_seconds{}; // excess delay of the equal-gain second ray
    double doppler_separation_hz{}; // ray frequency separation; not RMS Doppler spread
    double cover_fraction{}; // share of transmit power assigned to keyed cover in Simulation
    double diffuse_doppler_width_hz{}; // full 2-sigma Gaussian width per independently faded ray
    double helper_lead_seconds{.45}; // Helper start relative to DATA in blind simulation
#ifdef MATRIX_DETECTOR_MOCKUP
    std::optional<RadioPowerSettings> radio_power;
#endif
    ReceiverStrategy receiver_strategy{ReceiverStrategy::Automatic};
    unsigned label_copies{2};
    BlindCompute blind_compute{BlindCompute::Automatic};
};

struct Complex {
    float i{};
    float q{};
};

// Value-owned research telemetry. Callers should treat the returned snapshot as
// immutable. Spectra are the native FFT output in detector input codes, expressed
// as dB relative to that aperture's in-band median power. The nominal plane uses
// the native zero-offset 512-sample FFT. Branch planes use the winning aperture
// alignment. Energy evidence grids contain the receiver's exact 0..15 quantized
// evidence for one-bin and five-bin hypotheses, row-major by tone then position.
// Scope values are the quantized signed I codes from the same detector input
// conversion, with a separate flag for each sample erased by its input guard.
struct Snapshot {
    Scenario scenario{Scenario::Missing};
    Decision decision{Decision::Unscored};
    Decision loopback_decision{Decision::Unscored};
    TrackKind display_track{TrackKind::None};

    std::array<float, grid_size> nominal_spectrum_db{};
    std::array<float, grid_size> energy_spectrum_db{};
    std::array<float, grid_size> coherent_spectrum_db{};
    std::array<std::uint8_t, grid_size> energy_evidence{};
    std::array<std::uint8_t, grid_size> energy_evidence_1bin{};
    std::array<std::uint8_t, grid_size> energy_evidence_5bin{};
    std::array<std::uint8_t, fft_size> input_erased{};
    std::array<std::int16_t, tone_count> tx_position{};
    std::array<std::int8_t, tone_count> tx_phase_quarter_turn{};
    std::array<std::int16_t, tone_count> energy_position{};
    std::array<std::int16_t, tone_count> coherent_position{};
    std::array<std::int16_t, tone_count> soft_position{};
    std::array<Complex, tone_count> coherent_raw{};
    std::array<Complex, tone_count> coherent_corrected{};
    std::array<Complex, tone_count> coherent_window_sum{};
    std::array<Complex, tone_count> soft_phase{};
    Complex soft_sum{};
    std::array<std::int8_t, fft_size> input_i_code{};

    bool has_spectrum{};
    bool has_energy_spectrum{};
    bool has_coherent_spectrum{};
    bool has_energy{};
    bool has_tx{};
    bool has_coherent{};
    bool has_input{};
    bool per_tone_available{};
    bool coherent_available{};

    double per_tone_score{};
    double coherent_score{};
    double cutoff_per_tone{};
    double cutoff_coherent{};
    double soft_score{};
    double soft_cutoff{};
    int soft_timing_samples{};
    double soft_arrival_score{};
    int soft_arrival_word{-1};
    int soft_arrival_quarters{};
    double soft_clock_arrival_score{};
    int soft_clock_arrival_word{-1};
    int soft_clock_arrival_quarters{};
    double soft_clock_ppm{};
    bool soft_available{};
    bool has_soft_phase{};
    bool has_soft_spectrum{};
    bool word_pending{};
    SoftDetector soft_detector{SoftDetector::Energy};
    std::array<double, 4> soft_branch_scores{};
    std::array<int, 4> soft_branch_words{-1, -1, -1, -1};
    double search_seconds{};
    int winning_word{-1};
    int loopback_word{-1};
    int per_tone_word{-1};
    int coherent_word{-1};
    int energy_time_samples{};
    int coherent_coarse_time_samples{};
    int coherent_fine_time_samples{};
    double frequency_cycles_per_block{};
    double source_block_energy_db{};
    double received_noise_variance{};
    unsigned window_width_tones{};
    unsigned energy_aperture_width_bins{1};
    std::uint64_t source_seed{};
    std::uint64_t public_ordinal{};
};

// Runs one deterministic, bounded native-reference scenario. It does not open
// audio devices or start a streaming receiver. Missing input has no spectral or
// phase validity flags set.
bool capture(Scenario scenario, Snapshot& snapshot, std::string* error = nullptr,
             ProcessingTelemetry* processing = nullptr);
bool check_analytic_sampling();

struct TraceBlock {
    Snapshot detector;
    // FullOutput projects the ideal emitted rectangular tone together with
    // the direct receiver's seeded reference AWGN. The native detector still
    // scores the sampled IQ. ModeledReceiver leaves this plane unused.
    std::array<float, grid_size> tx_monitor_power_above_noise_db{};
    std::array<float, grid_size> receiver_power_above_noise_db{};
    bool transmitted{};
    double row_start_seconds{};
    double score_ready_seconds{};
    bool completed_message{};
};

#ifdef MATRIX_DETECTOR_MOCKUP
struct CoverRecovery {
    unsigned correct{};
    unsigned absent{};
    unsigned wrong{};
};

struct NoiseCoverReport {
    double reference_power{};
    double combined_power{};
    double tone_power{};
    double cover_power{};
    double peak_to_mean_db{};
    CoverRecovery reference, received, exact_subtraction, phase_error;
    CoverObservers observers;
};

struct CoverSlotComparison {
    bool exact_recovered{};
    double exact_energy_score{};
    double exact_coherent_score{};
    double bin_residual_db{};
};

struct RadioPowerReport {
    RadioPowerPlan plan;
    double mean_mw{};
    double peak_mw{};
    double high_pilot_mw{};
    double low_pilot_mw{};
    double auxiliary_mean_mw{};
    double auxiliary_peak_mw{};
    double pilot_peak_mw{};
    bool pilot_admitted{};
    double first_fsk_hz{};
    int fsk_positions{};
    bool helper_placement_ok{};
    double placement_stray_db{};
    double emitted_stray_db{};
    double legacy_aux_stray_db{};
    double received_stray_db{};
    std::optional<double> matched_cover_db;
    std::optional<CoverCancellationReport> cancellation;
    std::optional<double> measured_cancellation_db;
    std::array<CoverSlotComparison, 2> fixture_slots{};
    double cancellation_seconds{};
    bool energy_decision{};
    bool soft_decision{};
    bool initial_spectrum_only{};
    unsigned active_words{2};
    CoverRecovery no_cover, received, energy_only, coherent_only, uncancelled, wideband_input, exact_subtraction, phase_error;
    RadioObservers observers;
};

struct BlindReplayReport {
    bool helper_detected{};
    std::optional<std::uint64_t> first_ordinal;
    std::optional<double> data_onset_seconds;
    double data_acquisition_seconds{};
    double acquisition_seconds{};
    double carrier_hz{};
    double clock_ppm{};
    bool clock_reliable{};
    std::size_t clipped_samples{};
};
#endif

struct Trace {
    std::vector<TraceBlock> blocks;
    TransmissionSource source{TransmissionSource::FullOutput};
    SimulationProfile profile{SimulationProfile::Flat};
    SimulationSettings settings;
    double duration_seconds{};
    double modeled_source_end_seconds{};
    double compute_seconds{};
    double noise_floor_bin_dbfs{};
    double tx_peak{};
    double row_origin_seconds{};
#ifdef MATRIX_DETECTOR_MOCKUP
    std::optional<NoiseCoverReport> noise_cover;
    std::optional<RadioPowerReport> radio_power;
    std::optional<RadioDrivePlan> radio_drive;
    std::optional<BlindReplayReport> blind;
#endif
};

SimulationSettings settings_for(SimulationProfile profile);
bool simulate(TransmissionSource source, SimulationProfile profile, Trace& trace,
              std::string* error = nullptr);
#ifdef MATRIX_DETECTOR_MOCKUP
enum class CoverFixtureFault { None, WrongKey, WrongNonce, WrongCalendar };
enum class SimulationEvidence { Full, Receiver, Calibration, WordReceipts };
inline constexpr double soft_energy_cutoff = 5.65;
inline constexpr double soft_covariance_cutoff = 6.5;
inline constexpr double soft_static_arrival_scale = 6.25;
inline constexpr double soft_clock_scale = 6.75;
// Maximum normalized score over 63 complete clean Moderate null records.
inline constexpr double moderate_static_arrival_cutoff = 1.0597109853285052;
inline constexpr int wide_clock_limit_ppm = 32;
inline constexpr int wide_clock_step_ppm = 4;
inline constexpr int wide_clock_hypotheses = 2 * wide_clock_limit_ppm / wide_clock_step_ppm + 1;

struct CoverRecoveryFixture {
    std::uint64_t seed;
    CoverFixtureFault fault{CoverFixtureFault::None};
    SimulationEvidence evidence{SimulationEvidence::Full};
    bool estimate_cover{}; // Historical sparse-path cancellation comparison.
    std::optional<double> receiver_delay_seconds{}; // Controlled receiver-model mismatch.
    std::optional<unsigned> receiver_covariance_lag{}; // Paired statistical-combining control.
    bool search_static_arrival{}; // Complete-word experimental comparison of arrival-phase hypotheses.
    bool use_nominal_soft_admission{}; // Preserve the original policy in paired controls.
    std::optional<double> static_arrival_cutoff_multiple{}; // Exercise the frozen rule in qualification.
    bool search_sample_clock{}; // Compare declared -30, 0 and +30 ppm rate hypotheses.
    bool search_wide_sample_clock{};
    std::optional<double> wide_clock_cutoff_multiple{};
    bool suppress_fsk{}; // Matched unassisted null with the same public calendar.
};

bool check_unassisted_arrival();
bool check_unassisted_clock();
bool simulate(TransmissionSource source, SimulationProfile profile,
              const SimulationSettings& settings, Trace& trace, std::string* error = nullptr,
              const CoverRecoveryFixture* fixture = nullptr, ProcessingTelemetry* processing = nullptr);
#else
bool simulate(TransmissionSource source, SimulationProfile profile,
              const SimulationSettings& settings, Trace& trace,
              std::string* error = nullptr);
#endif

} // namespace matrix_detector_mockup
