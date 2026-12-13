#pragma once

#include "datapump/matrix/session.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace datapump::matrix {

inline constexpr double max_link_path_loss_db = 600.;
inline constexpr double sub9_default_carrier_hz = 8125.;
inline constexpr double sub9_carrier_preset_step_hz = .05;
inline constexpr unsigned sub9_carrier_preset_count = 20;

enum class OscillatorEnvironment { automatic, steady_room, indoor_hvac, rapid_thermal, verified_lock, offset_only };

std::string_view oscillator_environment_id(OscillatorEnvironment);
OscillatorEnvironment parse_oscillator_environment(std::string_view);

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

    constexpr double ppm_per_second() const { return ppm * (.01 * percent) / seconds; }
};

struct OscillatorMotionEstimate {
    OscillatorSlewEstimate baseband, rf;
    bool shared_reference = false;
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
    // Sub9 diversity plans quote margin_db under modeled lost tone visits.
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

// At most one third of the linear energy surplus above the receiver target.
double interruption_energy_limit(double uninterrupted_margin_db);

// Uses the declared channel and oscillators for an explicitly chosen wire
// geometry. This selects receive work without quoting a link margin.
Search plan_search_for_profile(const LinkInputs&, const Profile&);

// Evaluate the declared spread against the actual rate and spacing, including hold.
bool spread_compatible(const Profile&, std::string_view spread_id);

// Applies the same oscillator and spread assumptions used to quote the link.
// Receiver SNR and manual diagnostic controls remain separate.
void apply_declared_simulation(Simulation&, const LinkPlan&, bool wander = true);

} // namespace datapump::matrix
