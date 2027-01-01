#pragma once

#include "datapump/matrix/session.hpp"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace datapump::matrix {

inline constexpr double max_link_path_loss_db = 600.;
inline constexpr double sub9_default_carrier_hz = 8125.;
inline constexpr double sub9_carrier_preset_step_hz = .05;
inline constexpr unsigned sub9_carrier_preset_count = 20;
inline constexpr double wide_eme_coarse_residual_hz = 3500.;

enum class OscillatorEnvironment { automatic, steady_room, indoor_hvac, rapid_thermal, verified_lock, offset_only };

std::string_view oscillator_environment_id(OscillatorEnvironment);
OscillatorEnvironment parse_oscillator_environment(std::string_view);

struct IfRadio {
    double frequency_hz;
    std::string_view oscillator;
};

// One contiguous loss per word, or a repeating loss with unknown phase.
// A longer isolated fade can also be requested on a cyclic path. Neither
// hypothesis changes the instantaneous link power or the keyed waveform.
struct Interruption {
    double gap_seconds = 0, period_seconds = 0, on_seconds = 0;
    // Optional UTC coded MFSK airtime floor for each word, independent of
    // the physical losses above. Zero preserves ordinary rate selection.
    double minimum_word_seconds = 0;
    // A single dropout can end on another carrier inside the declared
    // search. Price the full acquisition window across both segments.
    bool frequency_restart = false;
    bool operator==(const Interruption&) const = default;
    double surviving_fraction(double word_seconds, double tone_seconds) const;
};

struct LinkInputs {
    double transmit_dbm = 0;
    double path_loss_db = 154;
    double noise_dbm_hz = -174;
    double reserve_db = 3;
    double shift_hz = 0; // Physical RF translation, independent of Profile::nominal_shift_hz.
    double drift_hz_per_second = 0;
    std::string_view baseband_oscillator = "crystal";
    std::string_view shift_oscillator = "baseband-clock";
    std::string_view spread = "hf-midlatitude-moderate";
    // Measured upper bound on continuous relative carrier motion, in Hz/s.
    // A frequency tolerance in ppm is not a measurement of this rate.
    std::optional<double> carrier_slew_hz_per_second;
    bool experimental_daily_carrier = false;
    OscillatorEnvironment oscillator_environment = OscillatorEnvironment::automatic;
    // Per-reference overrides for the named environmental presets. The
    // measured, daily and offset-only modes describe the whole link.
    std::optional<OscillatorEnvironment> baseband_oscillator_environment;
    std::optional<OscillatorEnvironment> rf_oscillator_environment;
    // Absolute RF carrier. The local audio center is this frequency minus shift_hz.
    std::optional<double> carrier_hz;
    // Whole-capture common RF residual after external receiver tuning. It
    // leaves the transmit carrier and declared oscillator slew unchanged.
    std::optional<double> receive_tuned_rf_error_hz{};
    // Optional independent low-side IF radio. Its dial plus the converter
    // LO make up shift_hz. The RF oscillator declares the converter LO.
    std::optional<IfRadio> if_radio{};
    // Use a calibrated 2500–21500 Hz receive front end for EME Focused.
    bool wide_eme_capture = false;
    // Use the short EME waveform after coarse physical receiver tuning.
    // Carrier slew still follows the full-RF oscillator declaration.
    bool wide_eme_coarse = false;
    // Auto may use wider receive hardware when the ordinary capture fails.
    // An explicit capture declaration remains authoritative.
    bool allow_automatic_eme_capture = true;
    // The dial before a fixed Doppler adjustment. Without an adjustment the
    // physical shift and the nominal dial are identical.
    std::optional<double> nominal_rf_shift_hz{};
    std::optional<FecChannel> fec_channel{};
    Fhss fhss{};
    // Qualified satellite-style stable SSB searches may compare a 64-position,
    // 31.25 Hz alphabet using 32 ms looks. Keep established Console plans
    // until their separate operating configurations have been qualified.
    bool allow_dense_mfsk = false;
    bool fm_compact = false; // opt-in FM audio repeater, never inferred from RF
    // Additional RF path segments can require a larger oscillator envelope
    // than the local physical shift. This reference only enlarges that
    // envelope. It never changes the nominal carrier or audio translation.
    std::optional<double> rf_reference_hz{};
    Interruption interruption{};
    // Local operator agreement. Zero keeps blind, variable-length reception.
    unsigned mfsk_message_words = 0;
    // Minimum usable group capacity, before pricing any optional expansion.
    unsigned mfsk_min_depth = 1;
    // Include the Console's 30 MHz HF reference preset and the 160 m band.
    static bool hf_frequency(double hz) {
        return std::abs(hz) >= 1.8e6 && std::abs(hz) <= 30.e6;
    }
    bool hf_console() const {
        return hf_frequency(carrier_hz.value_or(shift_hz)) && !rf_reference_hz;
    }

    // Resolve the same nominal channel for manual and planned waveforms.
    void apply_channel(Profile&) const;

    constexpr OscillatorEnvironment baseband_environment() const {
        return baseband_oscillator_environment.value_or(oscillator_environment);
    }
    constexpr OscillatorEnvironment rf_environment() const {
        return shift_oscillator == "baseband-clock" ? baseband_environment() :
            rf_oscillator_environment.value_or(oscillator_environment);
    }
};

struct OscillatorSlewEstimate {
    double percent = 0, ppm = 0, seconds = 1;
    OscillatorEnvironment environment = OscillatorEnvironment::automatic;

    constexpr double ppm_per_second() const { return ppm * (.01 * percent) / seconds; }
};

struct OscillatorMotionEstimate {
    OscillatorSlewEstimate baseband, rf;
    bool shared_reference = false;
    std::optional<OscillatorSlewEstimate> if_radio{};
};

// Engineering allowances for the two named references. The denominator is
// each reference's declared pairwise offset magnitude, including for a
// shared reference. This also supplies the operator-facing preset labels.
OscillatorMotionEstimate estimate_oscillator_motion(const LinkInputs&);

struct LinkPlan {
    Profile profile;
    Search search;
    bool fits = false;
    std::string limit;
    double received_dbm = 0;
    double cn0_db_hz = 0;
    double word_seconds = 0;
    double block_en0_db = 0;
    double required_en0_db = 0;
    double margin_db = 0;
    // Sub9 diversity and interruption-aware MFSK quote margin after lost visits.
    std::optional<double> uninterrupted_margin_db;
    double modeled_outage_fraction = 0;
    double margin_shortfall_db = 0; // Positive when an eligible candidate falls short of the requested reserve.
    double tx_joules_per_bit = 0; // DATA energy divided by the ten on-air word bits.
    double doppler_hz = 0;
    double delay_ms = 0;
    double carrier_error_hz = 0;
    // Required real receive-passband edges for the wide-offset profile.
    // Ordinary profiles leave these values zero.
    double minimum_capture_audio_hz = 0, maximum_capture_audio_hz = 0;
    double declared_clock_error_ppm = 0;
    double estimated_receiver_work = 0; // Relative to nominal one-copy 62.5 Hz UTC acquisition.
    double estimated_word_scores_per_second = 0;
    std::size_t estimated_carrier_paths = 0, estimated_carrier_centers = 0, estimated_carrier_projection_rows = 0;
    double oscillator_motion_loss_db = 0; // Additional power charged for motion and its search trials.
    SimulationOscillators declared_oscillators;
    Channel simulation_channel = Channel::flat;
    double uncompensated_rf_error_hz = 0.;
    // A physical tuner must bring the full RF error into the sampled band.
    bool requires_automatic_tuning = false;
    unsigned recommended_lead_in_repeats = 0;
    double estimated_tuning_seconds = 0., estimated_tuning_sweep_seconds = 0.;
    // Auto can admit a short-symbol search even if the held receiver
    // cannot provide any time/energy comparison at this carrier slew.
    std::string preferred_rate_note;
    // Mean on-bin projection cost of the transmitted keyed transitions.
    // Included once in required_en0_db, without assuming any RF gain.
    double mfsk_glide_loss_db = 0;
    // Uniform placement count at which the signal's own contribution
    // to row variance saturates the MFSK acquisition statistic.
    double mfsk_minimum_tones = 0;
};

// Returns a theoretical energy estimate and a receiver search proposal ranked
// by relative continuous acquisition work. The shared plan is hardware-independent.
// `fits` means the estimate has the requested reserve within this profile and
// search configuration. It does not claim a measured delivery probability.
// With an explicit waveform, only that base geometry is planned, including
// the original 20-cell Sub9 hold. A profile with four extended centered
// visits requests that exact hold.
LinkPlan plan_link(const LinkInputs& inputs, Profile profile = {},
                   std::optional<Waveform> waveform = {});

// Configure the selected IF waveform after resolving its nominal channel.
// Without a level, use the frequency default. A level alone denotes a flat
// channel. Pass the actual spread declaration for a planned or edited link.
void configure_fhss(Profile&, const Fhss&, std::optional<double> cn0_db_hz = {},
                    std::string_view spread_id = "none");

enum class ObserverMethod { first_tone, tone_power, channel_power, wideband, tone_grid };

struct DataObserverEstimate {
    double time_ratio; // Scheduled elapsed time divided by one DATA word.
    double seconds_from_emission; // Excludes only the leading quiet guard.
    ObserverMethod method;
    bool resolution_limited = false; // The first nonzero IQ sample suffices.
};

// Same-site, known-noise reference. The optional level is for replay quotes.
// search_cells counts alternative onset/grid alignments, including the
// correct one. Each cell has the entire public frequency bank. No key.
std::optional<DataObserverEstimate> estimate_data_observer(const LinkPlan&, std::optional<double> cn0_db_hz = {},
                                                           std::uint32_t search_cells = 1);
// Compatibility accessor for the selected detector, including tone searches.
std::optional<double> radiometer_data_time_ratio(const LinkPlan&, std::optional<double> cn0_db_hz = {});

// At most one third of the linear energy surplus above the receiver target.
double interruption_energy_limit(double uninterrupted_margin_db);

// Uses the declared channel and oscillators for an explicitly chosen wire
// geometry. This selects receive work without quoting a link margin.
// Preserve LinkPlan::search with a quoted plan. Its optional local MFSK
// trials are selected with the time, work and margin comparison.
Search plan_search_for_profile(const LinkInputs&, const Profile&);

// Evaluate the declared spread against the actual rate and spacing, including hold.
bool spread_compatible(const Profile&, std::string_view spread_id);

// Applies the same oscillator and spread assumptions used to quote the link.
// Receiver SNR and manual diagnostic controls remain separate.
void apply_declared_simulation(Simulation&, const LinkPlan&, bool wander = true);

} // namespace datapump::matrix
