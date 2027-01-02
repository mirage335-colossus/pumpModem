#include "datapump/matrix/link_plan.hpp"

#include "datapump/matrix/message.hpp"
#include "datapump/matrix/workspace.hpp"
#include "datapump/satellite/so131.hpp"
#include "datapump/resampler.hpp"
#include "datapump/tuning.hpp"
#include "matrix/carrier_trajectory.hpp"
#include "matrix/interference.hpp"
#include "matrix/long_diffuse.hpp"
#include "matrix/mfsk_sections.hpp"
#include "matrix/so131_tracks.hpp"
#include "matrix/tone_transition.hpp"
#include "illustrative_fhss.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <numbers>
#include <span>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace datapump::matrix {
namespace {

constexpr double nominal_required_en0_db = 26.;
constexpr double reference_cells = 64.;
constexpr double nominal_clock_loss_limit_db = 1.;
constexpr double comparable_receive_work = 1.15;
constexpr double comparable_workspace = 1.15;
// Bound shorter words by the nominal fast-link work reference. The faster
// 62.5 Hz lattice fits this budget with nominal clock and drift only.
constexpr double short_compact_word_work_limit = 1.;
constexpr double wider_trajectory_projection_loss_db = 1.;
constexpr double ordinary_carrier_limit_hz = 31.25;
constexpr std::array rolling_waveforms{Waveform::standard, Waveform::mid_15, Waveform::mid_15_31,
    Waveform::mid_15_62, Waveform::wide_125};
// Cap interleaving near the complete-search work of the full 180 dB case.
// Like the other work estimates, this is hardware-independent and nominal.
constexpr double max_long_interleaved_work = 3.;
// Limit the wide offset to the set of rolling trajectories with bounded
// history and an acquisition-work estimate inside this ceiling.
constexpr double max_wide_offset_work = 4.8;
constexpr double max_wide_if_affine_work = 28.;
constexpr std::array wide_spread_hold_options{short_wide_offset_hold, short_wide_offset_two_checkpoint_hold};
constexpr double max_deep_wide_offset_work = 9.;
constexpr double max_extended_wide_offset_work = 20.;
// The wide-IF receiver certifies bounded misses before keyed scoring and
// retains scores one device tile at a time. The old exact menu count still
// bounds the catalogue, but no longer predicts its quiet service cost.
constexpr double max_extended_wide_if_work = 280.;
constexpr double max_extended_aurora_work = 32.;
constexpr double max_extended_aurora_wide_if_work = 450.;
constexpr unsigned legacy_wide_offset_deep_hold = 7936;
constexpr double wide_offset_filter_guard_hz = 50.;
constexpr std::array wide_offset_waveforms{Waveform::mid_15, Waveform::mid_15_31,
    Waveform::mid_15_62, Waveform::wide_125};
constexpr std::array long_interleave_options{2u, 4u};
constexpr std::array<unsigned, 7> copy_options{1, 2, 4, 8, 16, 32, 64};
constexpr std::array held_shapes{
    std::pair{2u, 8u}, std::pair{4u, 8u}, std::pair{2u, 16u}, std::pair{4u, 16u},
    std::pair{2u, 32u}, std::pair{4u, 32u}, std::pair{8u, 32u}, std::pair{2u, 64u}, std::pair{4u, 64u}};

void validate_input(const LinkInputs& inputs) {
    const auto finite = [](double value) { return std::isfinite(value); };
    if (!finite(inputs.transmit_dbm) || inputs.transmit_dbm < -300 || inputs.transmit_dbm > 300 ||
        !finite(inputs.path_loss_db) || inputs.path_loss_db < 0 || inputs.path_loss_db > max_link_path_loss_db ||
        !finite(inputs.noise_dbm_hz) || inputs.noise_dbm_hz < -300 || inputs.noise_dbm_hz > 50 ||
        !finite(inputs.reserve_db) || inputs.reserve_db < 0 || inputs.reserve_db > 100 ||
        !finite(inputs.shift_hz) || std::abs(inputs.shift_hz) > max_rf_shift_hz ||
        (inputs.nominal_rf_shift_hz && (!finite(*inputs.nominal_rf_shift_hz) ||
                                        std::abs(*inputs.nominal_rf_shift_hz) > max_rf_shift_hz)) ||
        (inputs.rf_reference_hz && (inputs.shift_hz == 0. || !finite(*inputs.rf_reference_hz) ||
                                   *inputs.rf_reference_hz <= 0. || *inputs.rf_reference_hz > max_rf_shift_hz)) ||
        !finite(inputs.drift_hz_per_second) || inputs.drift_hz_per_second < 0 ||
        inputs.drift_hz_per_second > 1 ||
        (inputs.carrier_hz && (!finite(*inputs.carrier_hz) || *inputs.carrier_hz <= 0. || *inputs.carrier_hz > 300.e9)))
        throw std::invalid_argument("Matrix link inputs are outside supported finite ranges");
    if (const auto slew = inputs.carrier_slew_hz_per_second) {
        if (!(*slew >= 0 && *slew <= maximum_declared_carrier_slew_hz_per_second))
            throw std::invalid_argument("Matrix carrier slew must be between 0 and 1000 Hz/s.");
        if (inputs.experimental_daily_carrier || inputs.drift_hz_per_second != 0.)
            throw std::invalid_argument("Matrix measured carrier slew requires the rate-only search.");
    }
    if (const auto& radio = inputs.if_radio) {
        if (!(radio->frequency_hz > 0. && radio->frequency_hz < inputs.shift_hz))
            throw std::invalid_argument("Matrix low-side IF radio frequency must be positive and below the RF shift.");
        if (inputs.shift_oscillator == "baseband-clock" || radio->oscillator == "baseband-clock")
            throw std::invalid_argument("Matrix IF radio and converter require independent oscillator declarations.");
    }
    if (inputs.wide_eme_coarse && (!inputs.wide_eme_capture || inputs.receive_tuned_rf_error_hz || inputs.if_radio))
        throw std::invalid_argument("Matrix coarse EME tuning uses the wide EME front end, one RF oscillator and a fixed 3500 Hz residual.");
    if (const auto residual = inputs.receive_tuned_rf_error_hz;
        residual && !(*residual > 0. && *residual <= wide_if_iq_edge_hz))
        throw std::invalid_argument("Matrix tuned RF residual must be positive and at most 3500 Hz.");
    if (inputs.receive_tuned_rf_error_hz || inputs.wide_eme_coarse) {
        if (inputs.shift_hz == 0. || inputs.shift_oscillator == "baseband-clock" || inputs.shift_oscillator == "off")
            throw std::invalid_argument("Matrix tuned RF residual requires an independent RF oscillator and nonzero shift.");
        if (inputs.experimental_daily_carrier || inputs.oscillator_environment == OscillatorEnvironment::offset_only)
            throw std::invalid_argument("Matrix tuned RF residual requires an oscillator environment or measured carrier slew.");
    }
}

constexpr std::array environment_ids{
    std::pair{OscillatorEnvironment::automatic, std::string_view{"auto"}},
    std::pair{OscillatorEnvironment::steady_room, std::string_view{"steady-room"}},
    std::pair{OscillatorEnvironment::indoor_hvac, std::string_view{"indoor-hvac"}},
    std::pair{OscillatorEnvironment::rapid_thermal, std::string_view{"rapid-thermal"}},
    std::pair{OscillatorEnvironment::verified_lock, std::string_view{"verified-lock"}},
    std::pair{OscillatorEnvironment::offset_only, std::string_view{"offset-only"}}};

struct EnvironmentalSlew { double percent, seconds; };
struct ReferenceSlew {
    std::string_view oscillator;
    std::array<EnvironmentalSlew, 3> conditions;
    double operating_ppm = 0;
    double verified_seconds = 0;
};

// Pairwise engineering stresses for settled equipment, ordinary operation
// and stronger thermal forcing. The IC-7100 Auto value covers paired motion
// at the observed IC-705 key-down rate with margin. GPSDO rows retain a
// broader usable-output envelope for explicit environmental stresses.
// See _ref/oscillator/ for the device evidence and observation intervals.
constexpr std::array reference_slew{
    ReferenceSlew{"crystal", {{{1, 300}, {4, 300}, {20, 300}}}},
    ReferenceSlew{"cb-ssb", {{{2, 300}, {10, 300}, {20, 300}}}},
    ReferenceSlew{"ic-7100", {{{30, 300}, {24, 60}, {100, 60}}}},
    ReferenceSlew{"gpsdo-xo", {{{3, 30}, {30, 30}, {100, 25}}}, .5, 1.},
    ReferenceSlew{"gpsdo-tcxo", {{{6, 30}, {60, 30}, {100, 10}}}, .2, 2.},
    ReferenceSlew{"gpsdo-ocxo", {{{6, 30}, {60, 30}, {100, 10}}}, .1, 10.}};
constexpr double verified_gpsdo_pairwise_ppm = .0001;

bool uses_environment(const LinkInputs& inputs) {
    return !inputs.experimental_daily_carrier && !inputs.carrier_slew_hz_per_second &&
        inputs.oscillator_environment != OscillatorEnvironment::offset_only;
}

tuning::OscillatorPreset oscillator(std::string_view id, bool baseband) {
    if (id == "off") return {"off", "Off", 0, 0, true};
    if (id == "baseband-clock") {
        if (baseband) throw std::invalid_argument("The baseband oscillator cannot reference itself");
        return {"baseband-clock", "Same Baseband reference", 0, 0, true};
    }
    const auto result = tuning::parse_oscillator_preset(id);
    if (baseband && !result.baseband_supported)
        throw std::invalid_argument("This oscillator preset cannot declare the Matrix baseband clock");
    return result;
}

OscillatorSlewEstimate reference_motion(const tuning::OscillatorPreset& oscillator, OscillatorEnvironment environment,
                                        bool automatic_lock) {
    if (!oscillator.clock_error_ppm) return {.environment = environment};
    const auto reference = std::ranges::find(reference_slew, oscillator.id, &ReferenceSlew::oscillator);
    const bool gpsdo = reference != reference_slew.end() && reference->verified_seconds > 0.;
    if (gpsdo && (environment == OscillatorEnvironment::verified_lock ||
                  (automatic_lock && environment == OscillatorEnvironment::automatic)))
        return {100., verified_gpsdo_pairwise_ppm, reference->verified_seconds, OscillatorEnvironment::verified_lock};
    if (environment == OscillatorEnvironment::verified_lock)
        environment = OscillatorEnvironment::indoor_hvac;
    const auto ppm = gpsdo ? reference->operating_ppm : oscillator.clock_error_ppm;
    if (environment == OscillatorEnvironment::offset_only) return {.ppm = ppm, .environment = environment};
    if (reference == reference_slew.end())
        throw std::invalid_argument("Matrix needs an environmental slew estimate for this reference.");
    const auto condition = environment == OscillatorEnvironment::steady_room ? 0u :
        environment == OscillatorEnvironment::rapid_thermal ? 2u : 1u;
    const auto [percent, seconds] = reference->conditions[condition];
    return {percent, ppm, seconds, environment};
}

// Resolve requested offsets against the nominal dial. Auto uses the span
// produced by the selected waveform or the one in the original list.
std::pair<double, double> hop_bounds(const Fhss& hops, double shift) {
    const auto first = shift + hops.range.lower_hz;
    if (hops.range.upper_hz) return {first, shift + *hops.range.upper_hz};
    if (hops.shifts_hz.empty()) throw std::invalid_argument("Missing Matrix FHSS frequencies.");
    const auto [low, high] = std::ranges::minmax_element(hops.shifts_hz);
    return {first, first + (*high - *low)};
}

// By default list entries are absolute RF dials. The nominal shift still
// selects the keyed channel. Size the oscillator model for the largest
// converter excursion including the nominal dial and its tuning correction.
// Named sets are resolved by plan_link before quoting the final geometry.
double oscillator_shift(const LinkInputs& inputs) {
    if (!inputs.fhss.enabled() || inputs.fhss.shifts_hz.empty()) return inputs.shift_hz;
    const auto correction = inputs.shift_hz - inputs.nominal_rf_shift_hz.value_or(inputs.shift_hz);
    const auto intermediate = inputs.if_radio ? inputs.if_radio->frequency_hz : 0.;
    const auto nominal = std::abs(inputs.shift_hz) - intermediate;
    double converter = nominal;
    if (inputs.fhss.mode == FhssMode::list && inputs.fhss.range != FhssRange{}) {
        // Quote the actual endpoints rather than the original list. The
        // largest converter excursion always occurs at one of the extremes.
        const auto [low, high] = hop_bounds(inputs.fhss, inputs.nominal_rf_shift_hz.value_or(inputs.shift_hz));
        converter = std::max({converter, std::abs(low + correction - intermediate),
                              std::abs(high + correction - intermediate)});
    } else {
        for (const auto dial : inputs.fhss.shifts_hz)
            converter = std::max(converter, std::abs(dial + correction - intermediate));
    }
    return converter == nominal ? inputs.shift_hz : intermediate + converter;
}

struct OscillatorReferences {
    tuning::OscillatorPreset baseband;
    OscillatorMotionEstimate motion;
    double phase_rad_sqrt_s;
};

OscillatorReferences oscillator_references(const LinkInputs& inputs) {
    const auto check_override = [](std::optional<OscillatorEnvironment> environment) {
        if (!environment) return;
        (void)oscillator_environment_id(*environment);
        if (*environment == OscillatorEnvironment::offset_only)
            throw std::invalid_argument("Matrix offset-only applies to the whole link.");
    };
    (void)oscillator_environment_id(inputs.oscillator_environment);
    check_override(inputs.baseband_oscillator_environment);
    check_override(inputs.rf_oscillator_environment);
    if ((inputs.baseband_oscillator_environment || inputs.rf_oscillator_environment) &&
        (inputs.oscillator_environment == OscillatorEnvironment::offset_only ||
         inputs.carrier_slew_hz_per_second || inputs.experimental_daily_carrier))
        throw std::invalid_argument("Matrix reference environments cannot be combined with offset-only, measured slew or experimental daily motion.");

    const auto baseband_environment = inputs.baseband_environment();
    const auto rf_environment = inputs.rf_environment();
    const bool shared = inputs.shift_oscillator == "baseband-clock";
    const auto automatic_lock = uses_environment(inputs);
    auto baseband = oscillator(inputs.baseband_oscillator, true);
    const auto shift = oscillator(inputs.shift_oscillator, false);
    const auto clock = reference_motion(baseband, baseband_environment, automatic_lock);
    baseband.clock_error_ppm = clock.ppm;
    OscillatorMotionEstimate motion{clock, shared ? clock : reference_motion(shift, rf_environment, automatic_lock), shared};
    auto phase_degrees = std::hypot(baseband.phase_noise_degrees_per_sqrt_second,
        oscillator_shift(inputs) == 0. || shared ? 0. : shift.phase_noise_degrees_per_sqrt_second);
    if (inputs.if_radio) {
        const auto radio = oscillator(inputs.if_radio->oscillator, false);
        motion.if_radio = reference_motion(radio, rf_environment, automatic_lock);
        phase_degrees = std::hypot(phase_degrees, radio.phase_noise_degrees_per_sqrt_second);
    }
    return {baseband, motion, phase_degrees * std::numbers::pi / 180.};
}

struct RfMotion {
    double error_hz;
    double slew_ppm_hz_per_second;
    double shift_hz;
};

RfMotion rf_motion(const LinkInputs& inputs, const OscillatorMotionEstimate& motion) {
    const auto if_hz = inputs.if_radio ? inputs.if_radio->frequency_hz : 0.;
    const auto shift = oscillator_shift(inputs);
    const auto converter_hz = std::max(std::abs(shift) - if_hz, inputs.rf_reference_hz.value_or(0.));
    RfMotion result{motion.rf.ppm * 1.e-6 * converter_hz, converter_hz * motion.rf.ppm_per_second(), shift};
    if (motion.if_radio) {
        result.error_hz += motion.if_radio->ppm * 1.e-6 * if_hz;
        result.slew_ppm_hz_per_second += if_hz * motion.if_radio->ppm_per_second();
    }
    return result;
}

double receive_rf_error(const LinkInputs& inputs, const RfMotion& rf) {
    const auto residual = inputs.wide_eme_coarse ? wide_eme_coarse_residual_hz :
        inputs.receive_tuned_rf_error_hz.value_or(rf.error_hz);
    return std::min(rf.error_hz, residual);
}

tuning::SpreadPreset spread(std::string_view id) {
    if (id == "off") return {"off", "Off", 0, 0, false};
    return tuning::parse_fast_spread_preset(id);
}

// Matrix uses two Gaussian paths for every nonzero spread declaration.
// Manual fixed-ray fixtures are separate from planned links.
void set_propagation(LinkPlan& plan, const tuning::SpreadPreset& channel) {
    plan.doppler_hz = channel.doppler_hz;
    plan.delay_ms = channel.delay_ms;
    plan.simulation_channel = channel.doppler_hz || channel.delay_ms ? Channel::diffuse : Channel::flat;
}

double maximum_audio_frequency(const Profile& profile) {
    const auto center = profile.receive_audio_center_hz();
    const auto first = profile.position_begin();
    return std::max(std::abs(center + profile.position_hz(first)),
                    std::abs(center + profile.position_hz(first + profile.position_extent() - 1)));
}

std::optional<double> carrier_slew_for_profile(const LinkInputs& inputs, const Profile& profile,
                                               const OscillatorMotionEstimate& motion) {
    if (!uses_environment(inputs)) return inputs.carrier_slew_hz_per_second;
    auto rf_slew = rf_motion(inputs, motion).slew_ppm_hz_per_second;
    auto audio_hz = maximum_audio_frequency(profile);
    if (profile.wide_if_capture || profile.wide_eme_capture) {
        const auto translation = profile.receive_audio_center_hz() - profile.transmit_audio_center_hz();
        // The receiver moves its own dial to center its wide audio passband.
        if (motion.if_radio)
            rf_slew += std::abs(translation) * motion.if_radio->ppm_per_second();
        else
            rf_slew = (std::max(std::abs(oscillator_shift(inputs)), inputs.rf_reference_hz.value_or(0.)) +
                       std::abs(translation)) * motion.rf.ppm_per_second();
        audio_hz += std::max(0., -translation);
    }
    if (profile.wide_eme_capture) audio_hz = std::max(audio_hz, double(profile.capture_audio_high_hz()));
    // Using the magnitudes also covers a common RF/audio reference with
    // either sign of RF translation. The simulator keeps its correlation.
    return 1.e-6 * (rf_slew + audio_hz * motion.baseband.ppm_per_second());
}

// A candidate can be viable even when a different receiver could not
// quote any duration. Derive its simulation and link budget from the
// declaration, including the actual audio passband of this candidate.
LinkPlan declared_link(const LinkInputs& inputs, const Profile& profile, const tuning::SpreadPreset& channel,
                       const OscillatorReferences& references, const RfMotion& rf) {
    const auto& [baseband, motion, diffusion] = references;
    const auto rf_clock_error = receive_rf_error(inputs, rf);
    LinkPlan result;
    result.profile = profile;
    result.received_dbm = inputs.transmit_dbm - inputs.path_loss_db;
    result.cn0_db_hz = result.received_dbm - inputs.noise_dbm_hz;
    set_propagation(result, channel);
    result.declared_clock_error_ppm = baseband.clock_error_ppm;
    result.uncompensated_rf_error_hz = rf.error_hz;
    // Simulation uses the combined RF envelope and slew as one adversarial
    // trajectory. It can realize the full summed excursion with a single curve.
    const auto shift_hz = std::abs(rf.shift_hz);
    const bool combined=inputs.if_radio.has_value()||inputs.rf_reference_hz.has_value();
    const auto rf_ppm = combined && shift_hz>0. ? rf.error_hz / (shift_hz * 1.e-6) : motion.rf.ppm;
    const auto rf_slew = combined && shift_hz>0. ? rf.slew_ppm_hz_per_second / shift_hz : motion.rf.ppm_per_second();
    result.declared_oscillators = {
        .clock_bound_ppm = baseband.clock_error_ppm,
        .rf_bound_ppm = shift_hz == 0. ? 0. : rf_ppm,
        .shift_hz = rf.shift_hz,
        .phase_rad_sqrt_s = diffusion,
        .shared_reference = motion.shared_reference && shift_hz != 0.,
        .wander = uses_environment(inputs) || inputs.carrier_slew_hz_per_second || inputs.experimental_daily_carrier,
        .carrier_slew_hz_per_second = carrier_slew_for_profile(inputs, profile, motion),
        .clock_slew_ppm_per_second = uses_environment(inputs) ?
            std::optional{motion.baseband.ppm_per_second()} : std::nullopt,
        .rf_slew_ppm_per_second = uses_environment(inputs) ?
            std::optional{shift_hz == 0. ? 0. : rf_slew} : std::nullopt,
        .tuned_rf_error_hz = inputs.receive_tuned_rf_error_hz || inputs.wide_eme_coarse ?
            std::optional{rf_clock_error} : std::nullopt,
        .fhss_correction_hz = inputs.fhss.enabled() ?
            inputs.shift_hz - inputs.nominal_rf_shift_hz.value_or(inputs.shift_hz) : 0.,
        .fhss_if_hz = inputs.fhss.enabled() && inputs.if_radio ? inputs.if_radio->frequency_hz : 0.,
        .fhss_if_error_hz = inputs.fhss.enabled() && motion.if_radio ?
            motion.if_radio->ppm * 1.e-6 * inputs.if_radio->frequency_hz : 0.
    };
    return result;
}

double ordinary_carrier_envelope(const Profile& profile, double offset_hz, double initial_residual_hz,
                                 std::optional<double> slew_hz_per_second, double clock_ppm) {
    if (!slew_hz_per_second) return offset_hz;
    const auto duration = double(profile.max_word_samples()) / profile.iq_rate_hz();
    // The constant trial nearest the word midpoint covers motion to
    // either edge. The independent absolute envelope also covers the zero trial.
    const auto excursion = .5 * duration * *slew_hz_per_second / (1. - clock_ppm * 1.e-6);
    return std::min(offset_hz, initial_residual_hz + excursion);
}

double tone_seconds(const Profile& profile) {
    return static_cast<double>(profile.tone_samples()) / profile.iq_rate_hz();
}

double rectangular_cell_power(double offset_hz, double bin_spacing_hz) {
    const auto radians = std::numbers::pi * offset_hz / bin_spacing_hz;
    if (radians == 0.) return 1.;
    const auto amplitude = std::sin(radians) / radians;
    return amplitude * amplitude;
}

double phase_diffusion_loss(const Profile& profile, double phase_rad_sqrt_s) {
    // Wiener phase coherence over an aperture is at least its endpoint
    // value in expectation.
    return 5. / std::log(10.) * phase_rad_sqrt_s * phase_rad_sqrt_s * cell_samples / profile.iq_rate();
}

double stationary_motion_loss(const Profile& profile, double motion_amplitude_hz,
                              double initial_residual_hz) {
    const auto seconds = static_cast<double>(profile.max_word_samples()) / profile.iq_rate();
    const auto spacing = profile.bin_spacing_hz();
    const auto swing = 2. * std::numbers::pi * seconds / detail::carrier_wander_period_seconds;
    const auto variance = motion_amplitude_hz * motion_amplitude_hz * std::min(1., swing * swing / 12.);
    // Use a fixed trial near the word's mean carrier. The zero-mean
    // motion variance is bounded by amplitude² and by (max slope × T)²/12.
    // The triangular delay integral for sinc² bounds half its second
    // derivative by π²/(3 spacing²), giving a mean power allowance.
    const auto nominal = rectangular_cell_power(initial_residual_hz, spacing);
    const auto moving = nominal - variance * std::pow(std::numbers::pi / spacing, 2.) / 3.;
    return moving > 0. ? 10. * std::log10(nominal / moving) : std::numeric_limits<double>::infinity();
}

double absolute_carrier_motion_loss(const Profile& profile, double offset_hz, double initial_residual_hz) {
    const auto spacing = profile.bin_spacing_hz();
    if (offset_hz >= spacing) return std::numeric_limits<double>::infinity();
    // On the zero-offset projection, reference phase to the center of a
    // rectangular look. For any continuous phase with |f(t)| <= offset_hz,
    // the phase arc from that center is at most 2*pi*offset_hz*|t| <= pi.
    // Integrate the lower cosine envelope before squaring its amplitude.
    const auto matched = rectangular_cell_power(offset_hz, spacing);
    const auto nominal = rectangular_cell_power(initial_residual_hz, spacing);
    return std::max(0., 10. * std::log10(nominal / matched));
}

double held_carrier_residual(const Profile& profile, double clock_ppm) {
    const auto half_band = (profile.position_extent() - 1) * profile.bin_spacing_hz() / 2.;
    return profile.bin_spacing_hz() / 4. + clock_ppm / (1.e6 - clock_ppm) * half_band;
}

bool compatible(const Profile& profile, const tuning::SpreadPreset& channel) {
    if (profile.sub9()) return channel.id == "none" || channel.id == "sub9-best" || channel.id == "sub9-moderate";
    // Fast declares the full 2-sigma Doppler width and differential delay.
    // The adjacent-tone midpoint is at least two standard deviations away,
    // and the maximum delay leaves at least three quarters of a tone settled.
    return profile.tone_spacing_hz() >= 2. * channel.doppler_hz &&
           1000. * tone_seconds(profile) >= 4. * channel.delay_ms;
}

bool supports_long_diffuse_projection(unsigned iq_rate, const tuning::SpreadPreset& channel, double clock_ppm,
                                      double carrier_error, double drift) {
    return drift == 0. && long_diffuse_envelope(iq_rate, static_cast<float>(channel.doppler_hz),
        static_cast<float>(carrier_error), static_cast<float>(clock_ppm));
}

void use_long_diffuse_projection(Search& search, const tuning::SpreadPreset& channel, double carrier_error,
                                 double phase_rad_sqrt_s) {
    search.long_diffuse_projection = true;
    search.long_diffuse_doppler_hz = static_cast<float>(channel.doppler_hz);
    search.long_diffuse_phase_rad_sqrt_s = static_cast<float>(phase_rad_sqrt_s);
    search.carrier_radius_hz = static_cast<float>(carrier_error);
    search.spread = false;
}

detail::LongDiffusePlan diffuse_plan(const Profile& profile, const Search& search) {
    return detail::plan_long_diffuse(profile.iq_rate(), search.long_diffuse_doppler_hz,
        search.carrier_radius_hz, search.long_diffuse_phase_rad_sqrt_s);
}

double required_energy(const Profile& profile, const tuning::SpreadPreset& channel) {
    const auto cells = static_cast<double>(profile.tone_count() * profile.cells_per_tone);
    // A provisional noncoherent energy-detector model. Independent noise-only
    // squared magnitudes add with standard deviation proportional to sqrt(cells).
    // It estimates sensitivity scaling and is not a calibrated miss/false-alarm rule.
    const auto integration = 5. * std::log10(cells / reference_cells);
    const auto width_ratio = channel.doppler_hz / profile.bin_spacing_hz();
    const auto occupied_width = 5. * std::log10(1. + width_ratio * width_ratio);
    const auto remaining_flat = 1. - channel.delay_ms / (1000. * tone_seconds(profile));
    const auto transition = -20. * std::log10(remaining_flat);
    // In the smaller pools, independently mapped words share more tones on
    // average. Allow for the reduced expected power contrast with a wrong word.
    const auto contrast = (1. - 1. / profile.position_count()) / (1. - 1. / grid_positions);
    const auto shared_tones = profile.waveform == Waveform::standard ? 0. : -20. * std::log10(contrast);
    const auto acquisition = profile.waveform == Waveform::standard ? 0. :
        10. * std::log10(compact_acquisition_energy_cutoff / Search{}.energy_cutoff);
    return nominal_required_en0_db + integration + occupied_width + transition + shared_tones + acquisition;
}

double held_energy_target(const Profile& profile, const tuning::SpreadPreset& channel, double clock_ppm,
                          const Search& search, const detail::LongDiffusePlan* diffuse = nullptr,
                          std::optional<double> wide_offset_response = {}) {
    // Match the short-cell absolute support gate of the wide-pool detector.
    // The independent cell powers are averaged inside each tone, so their
    // number remains the physical time-bandwidth product, even during a hold.
    const auto cells = static_cast<double>(profile.tone_count() * profile.cells_per_tone);
    const auto scale = clock_ppm / (1.e6 - clock_ppm);
    const auto spread_ratio = channel.doppler_hz / profile.bin_spacing_hz();
    // A carrier trial absorbs the common offset. Charge for the remaining
    // rate-dependent error from band centre to its furthest tone, and for
    // half a coarse carrier bin of residual. The narrow diffuse projection
    // instead budgets the full declared carrier envelope about the zero bin.
    const auto residual = search.long_diffuse_projection ? double(search.carrier_radius_hz) :
        held_carrier_residual(profile, clock_ppm);
    const auto matched = wide_offset_response.value_or(diffuse ? 1. :
        rectangular_cell_power(residual, profile.bin_spacing_hz()));
    const auto word_seconds = static_cast<double>(profile.max_word_samples()) / profile.iq_rate();
    const auto timing_error = .5 * profile.acquisition_step_samples() / profile.iq_rate();
    const auto delay_seconds = channel.delay_ms / 1000.;
    const auto boundary = word_seconds * scale + delay_seconds + timing_error;
    const auto aperture_cells = diffuse ? diffuse->cells_per_look : 1u;
    const auto aperture_seconds = static_cast<double>(aperture_cells * cell_samples) / profile.iq_rate();
    // Crossing a tone boundary can reduce squared aperture amplitude twice
    // as fast as lost sample support. Charge that loss at every tone.
    const auto dwell = tone_seconds(profile);
    const auto partial_aperture = diffuse ? aperture_seconds : 0.;
    auto time_support = 1. - 2. * (boundary + partial_aperture) / dwell;
    Search defaults;
    defaults.long_diffuse_translations = search.long_diffuse_translations;
    const auto& quoted = wide_offset_response ? search : defaults;
    const auto acquisition = profile.long_tone_energy() ?
        quoted.energy_cutoff_for(profile, true) / defaults.energy_cutoff : 1.;
    // The rolling scorer subtracts the across-tone mean of each bin to
    // reject stationary lines. A wanted tone contributes to that mean.
    auto keyed_tone_fraction = profile.long_tone_energy() ? 1. - 1. / symbols : 1.;
    if (profile.long_tone_energy() && (profile.copies > 1 || profile.wide_eme_capture)) {
        // Credit only wholly supported cells. With a bounded sample
        // clock, equal-sign endpoint errors lose support at one edge. If the
        // signs differ their magnitudes sum to at most one dwell's rate error,
        // already covered by the word-wide bound.
        // Allow one projection aperture at each edge of the surviving interval.
        time_support = 1. - (boundary + 2. * aperture_seconds) / dwell;
    }
    if (profile.long_tone_energy() && profile.copies > 1) {
        // Independently placed visits usually share fewer wanted cells with
        // the across-visit mean than the legacy one-copy allowance assumes.
        // In the expected model charge the visit itself twice and a uniform
        // position collision for the others, retaining room for bin leakage.
        keyed_tone_fraction = std::max(keyed_tone_fraction,
            1. - 2. / profile.tone_count() - 1. / profile.position_count());
    }
    const auto legacy_spread_charge = !wide_offset_response &&
        (!diffuse || (profile.iq_rate() == sample_rate && channel.doppler_hz == .5));
    const auto required = wide_energy_support_cutoff * acquisition * std::sqrt(cells) *
        (legacy_spread_charge ? std::sqrt(1. + spread_ratio * spread_ratio) : 1.);
    if (profile.waveform != Waveform::standard)
        keyed_tone_fraction *= 1. - 1. / profile.position_count();
    const auto gain = diffuse ? diffuse->gain_db : 0.;
    return 10. * std::log10(required / (matched * time_support * keyed_tone_fraction)) - gain;
}

double drift_projection_loss(double residual_sweep_hz, double bin_spacing_hz) {
    const auto half_bin_hz = bin_spacing_hz / 4.;
    // Average the rectangular-cell response along the worst residual ramp.
    // The baseline target already allows half a coarse carrier bin of error.
    constexpr int points = 16;
    double mean = 0;
    for (int i = 0; i < points; ++i) {
        const auto offset = (2 * i + 1.) / points - 1.;
        mean += rectangular_cell_power(half_bin_hz + offset * residual_sweep_hz, bin_spacing_hz) / points;
    }
    return std::max(0., 10. * std::log10(rectangular_cell_power(half_bin_hz, bin_spacing_hz) / mean));
}

double nominal_clock_loss(double seconds, double tone_duration, double maximum_hz, double clock_ppm) {
    const auto slip = clock_ppm * 1.e-6 * seconds;
    const auto half_phase_range = std::numbers::pi * maximum_hz * slip;
    if (half_phase_range >= std::numbers::pi / 2.) return std::numeric_limits<double>::infinity();
    // For flat tones, the retained projection can share a common phase
    // origin at the center of its error arc. Charge twice the maximum timing
    // slip per tone as boundary samples that can have any phase.
    const auto boundary = 2. * slip / tone_duration;
    const auto amplitude = (1. - boundary) * std::cos(half_phase_range) - boundary;
    return amplitude > 0. ? -20. * std::log10(amplitude) : std::numeric_limits<double>::infinity();
}

struct ReceiveWork {
    double relative, word_scores;
};

struct TrajectoryWork {
    std::size_t paths = 0, centers = 0, rows = 0;
};

TrajectoryWork trajectory_work(const Profile& profile, const Search& search,
                               const detail::WideOffsetTrajectory& geometry) {
    if (geometry.harmonic) {
        const auto work = detail::wide_offset_harmonic_work(profile, search, geometry);
        return {work.paths, work.centers, work.rows};
    }
    const auto work = detail::wide_offset_polynomial_work(profile, search, geometry);
    return {work.paths, work.centers, work.rows};
}

TrajectoryWork trajectory_work(const Profile& profile, const Search& search) {
    const auto geometry = detail::carrier_trajectories(profile, search);
    TrajectoryWork work{.paths = geometry.paths.size(), .rows = geometry.rows()};
    for (const auto& path : geometry.paths) work.centers += path.last_shift - path.first_shift + 1;
    return work;
}

double trajectory_projection_allowance(const Profile& profile, double rf_clock_error) {
    // The projected-power sweep supports a tighter allowance where an
    // RF reference dominates a swing covering at least nine half-bins.
    // Elsewhere, keep extra room for both amplitude and center quantization.
    return profile.long_checkpoint_factor() == 1 && rf_clock_error >= 9. * profile.bin_spacing_hz() / 2. ?
        .8 : wider_trajectory_projection_loss_db;
}

double trajectory_motion_loss(const Profile& profile, double projection_allowance, std::size_t path_count) {
    const auto acquisition = Search{}.energy_cutoff_for(profile, true);
    const auto cutoff = detail::carrier_trajectory_cutoff(acquisition, path_count);
    return projection_allowance + 10. * std::log10(cutoff / acquisition);
}

ReceiveWork estimate_receive_work(const Profile& profile, const Search& search, TrajectoryWork trajectory) {
    constexpr double apertures_per_cell = 8.;
    const double starts = profile.iq_rate_hz() / profile.acquisition_step_samples();
    const double utc_span = 2. * (utc_search_radius.count() + 1. / starts);
    const double key_interval = std::chrono::duration<double>(profile.utc_key_slot()).count();
    const double addresses = (profile.utc_exact_calendar() ? std::floor(utc_span / key_interval) :
        std::ceil(utc_span / key_interval)) + 1. +
        (profile.utc_uniform_calendar() ? 0. : std::floor(utc_span / utc_data_start_period.count()) + 1.);
    const double carrier_bins = search.long_diffuse_projection ? (search.long_diffuse_translations ? 3. : 1.) :
        1. + 2. * std::ceil(search.carrier_radius_hz / (profile.bin_spacing_hz() / 2.));
    const double trials = (search.clock_trial_ppm ? 3. : 1.) * (search.drift_trial_hz_per_second ? 3. : 1.);
    const double tones = profile.tone_count();
    const double families = starts * addresses * carrier_bins * trials;
    // Relative FFT/interpolation cost from local full-clock versus nominal
    // 62.5 Hz replay. This ranks plans and makes no hardware capacity promise.
    constexpr double projection_weight = 12.;
    constexpr double reference = 500. * (24. * 3. * 32. + projection_weight);
    if (profile.coded_mfsk) {
        // All group widths share FFT history. Each has its own clock
        // trials and placement scores, including the one-word layout.
        auto searches = starts * addresses * profile.mfsk_search_count(search.clock_trial_ppm) *
            search.mfsk_windows();
        if (profile.mfsk_message_words || profile.mfsk_layout_count() > 1) {
            // Charge all earlier boundary checks and a second pass over
            // the winning lanes after an erasure. While a d-lane Auto
            // continuation fills, shorter layouts can already check for
            // fresh UTC openings. Charge those provisional scans even
            // when continuing DATA makes their results unusable. The
            // full blind sweep already includes the shorter layouts.
            const auto tracked = 1. + 2. * search.tracking_radius_steps(profile);
            double prefix = 0., shorter = 0.;
            for (unsigned d = 1; d <= profile.mfsk_interleave_depth(); ++d) {
                if (!profile.mfsk_tail_width(d)) continue;
                const auto slopes = profile.mfsk_slopes_for(search.clock_trial_ppm, d);
                prefix += d * slopes;
                const auto continuation = tracked * (prefix / d + slopes) / profile.mean_word_seconds();
                searches = std::max(searches, (shorter + continuation) * search.mfsk_windows());
                if (!profile.mfsk_message_words) shorter += starts * addresses * slopes;
            }
        }
        const auto rows = tones * profile.position_count() / words + symbols;
        const auto projections = profile.iq_rate_hz() / profile.mfsk_projection_step();
        // Share the FFT. Each additional aperture sums its actual power bins
        // per position, in the same word-normalized units as row deposits.
        const double extra = detail::MfskSections::projection_work(profile, search) +
            (search.mfsk_windows() - 1) * (2. * Search::mfsk_local_bins(profile) + 1.) *
            profile.position_count() / words;
        // The track retry shares the FFT but can need every placement
        // and all 1024 words on a miss. Include it at every start.
        // Each label lookup deposits all seven centers in one packed
        // vector. Also charge the two running confidence updates, center
        // selection and the two likelihood tables made per projection.
        const auto track_trials = detail::So131Tracks::eligible(profile,search) ?
            searches / search.mfsk_windows() : 0.;
        const auto track_work = track_trials ? track_trials *
            (rows + 3.*tones*detail::So131Tracks::centers/words) +
            detail::So131Tracks::projection_work(profile)*projections : 0.;
        const auto fft_cost = profile.mfsk_base_look_samples() == 256 ? 2.25 : 1.;
        return {(searches * rows + (projection_weight * fft_cost + extra) * projections + track_work) / reference,
                (searches + track_trials*detail::So131Tracks::centers) * words};
    }
    if (profile.sub9()) {
        // Budget full independent FFTs even when adjacent starts can reuse a cell.
        // Budget ordinary and contrast scores for both apertures, plus the
        // noise-weighted retry when spread processing is enabled.
        const auto scoring = families * (search.spread ? 5. : 2.);
        const auto projection = starts * tones * profile.cells_per_tone;
        return {(scoring * tones + projection_weight * projection) / reference, scoring * words};
    }
    if (profile.long_tone_energy()) {
        // Every short cell is projected once. All starts and word addresses
        // share the same energy history, and each tone is a range query.
        const auto restart_families = search.carrier_restart_bins ?
            (2. * families + starts * addresses * (tones - 1.)) * (*search.carrier_restart_bins ? 2. : 1.) : 0.;
        const auto energy_families = (families + starts * addresses * trajectory.centers) * (search.spread ? 2. : 1.) +
            restart_families;
        // A 16-cell FFT costs 65% of sixteen old zero-padded transforms by
        // butterfly count. Charge the original projection work until the
        // receiver has complete workload timings for the new normalization.
        const auto row_planes = search.wide_offset_section_bins.empty() ? 1. : 2.;
        const auto projection_work = projection_weight * profile.bin_spacing_hz() +
            starts * trajectory.paths * (row_planes * trajectory.rows + tones);
        return {(energy_families * tones + projection_work) / reference,
                energy_families * words};
    }

    // Match the coarse projection lattice. Consecutive nominal groups can
    // retain their overlapping rows when no affine trial replaces the tile.
    const double group = std::clamp(std::size_t(1024) / profile.tone_count(), std::size_t(1), std::size_t(16));
    const double stride = apertures_per_cell * profile.cells_per_tone;
    const double nominal_rows = trials == 1. && group >= stride ? 1. :
        1. + (tones - 1.) * std::min(group, stride) / group;
    const auto nominal_group = profile.cells_per_tone >= 16 && trials == 1. ? std::max(16., group) : group;
    const double cell_work = profile.cells_per_tone > 1 ?
        tones * profile.cells_per_tone * std::min(nominal_group, apertures_per_cell) / nominal_group : nominal_rows;
    const double projections = starts * (cell_work + (trials - 1.) * tones * profile.cells_per_tone);
    return {(families * tones + projection_weight * projections) / reference, families * words};
}

Search with_carrier_restart(const Profile& profile, Search search, const LinkInputs& inputs,
                            double available_extra_work = .3) {
    search.carrier_restart_bins.reset();
    if (!uses_environment(inputs) || !profile.supports_carrier_restart() ||
        profile.hopping || search.long_diffuse_projection || search.clock_trial_ppm || search.drift_trial_hz_per_second ||
        !search.carrier_radius_hz || search.configured_start) return search;

    // A direct wide capture retains both sides of the RF restart. Charge
    // its larger center bank against the full remaining wide-IF work quote.
    // The interleaved route charges every possible split confirmation against
    // its complete nominal work budget, including the unsuccessful search.
    const auto maximum_extra_work = profile.wide_eme_capture || profile.interleaved_rolling_waveform() ?
        available_extra_work : std::min(.3, available_extra_work);
    const auto original_work = estimate_receive_work(profile, search, {}).relative;
    // Keep the existing capture guard. The restart's raw plane localizes
    // settled fragments; a uniform flat plane also tolerates their motion.
    const auto bin = profile.bin_spacing_hz();
    const auto wide_bins = profile.wide_offset_pool() ?
        unsigned(std::max(0., std::floor(search.wide_offset_guard_hz / bin - .5))) : search.spread_bins;
    search.carrier_restart_bins = std::min(wide_bins, search.spread_bins);
    if (estimate_receive_work(profile, search, {}).relative - original_work > maximum_extra_work)
        search.carrier_restart_bins = 0;
    if (estimate_receive_work(profile, search, {}).relative - original_work > maximum_extra_work)
        search.carrier_restart_bins.reset();
    return search;
}

bool prefer_airtime(const LinkPlan& left, const LinkPlan& right) {
    if (left.word_seconds != right.word_seconds) return left.word_seconds < right.word_seconds;
    if (left.estimated_receiver_work != right.estimated_receiver_work)
        return left.estimated_receiver_work < right.estimated_receiver_work;
    if (left.profile.tone_spacing_hz() != right.profile.tone_spacing_hz())
        return left.profile.tone_spacing_hz() < right.profile.tone_spacing_hz();
    return left.margin_db > right.margin_db;
}

bool prefer_keyed_geometry(const LinkPlan& left, const LinkPlan& right) {
    // Preserve frequency diversity and limit individual tone exposure among
    // plans with comparable receiver costs. Neither predicts an observer ROC.
    if (left.profile.position_count() != right.profile.position_count())
        return left.profile.position_count() > right.profile.position_count();
    const auto left_dwell = tone_seconds(left.profile);
    const auto right_dwell = tone_seconds(right.profile);
    if (left_dwell != right_dwell) return left_dwell < right_dwell;
    return prefer_airtime(left, right);
}

std::uint64_t reference_workspace(const LinkPlan& plan) {
    const WorkspaceCarrier carrier{plan.estimated_carrier_paths, plan.estimated_carrier_centers,
        plan.estimated_carrier_projection_rows};
    // One CPU lane without stacks or adapters compares the geometry at both
    // peers. Live DSP admission still charges the workers and devices used.
    auto search = plan.search;
    // Compare DSP geometry independently of optional receipt plots. Live
    // admission uses the requested detector, waveform and device buffers.
    search.keep_detector = false;
    search.keep_tone_scope = false;
    // Receiver-only lookahead must not shift the common waveform choice
    // across the comparable-workspace boundary. Local admission and the
    // workspace display still include every buffered aperture and IQ view.
    return estimate_workspace_bytes(plan.profile, search, {.workers = 1}, carrier) -
           detail::LineGuard::lookahead_bytes(plan.profile, search);
}

LinkPlan& select_automatic_plan(std::span<LinkPlan> candidates) {
    const auto lowest = std::ranges::min_element(candidates, {}, &LinkPlan::estimated_receiver_work);
    const auto work_limit = lowest->estimated_receiver_work * comparable_receive_work;
    using Candidate = std::pair<LinkPlan*, std::uint64_t>;
    std::vector<Candidate> comparable;
    for (auto& candidate : candidates)
        if (candidate.estimated_receiver_work <= work_limit)
            comparable.emplace_back(&candidate, reference_workspace(candidate));
    const auto smallest = std::ranges::min_element(comparable, {}, &Candidate::second);
    const auto workspace_limit = static_cast<double>(smallest->second) * comparable_workspace;
    auto* best = smallest->first;
    for (const auto& [candidate, bytes] : comparable)
        if (static_cast<double>(bytes) <= workspace_limit && prefer_keyed_geometry(*candidate, *best))
            best = candidate;
    return *best;
}

LinkPlan& select_ordinary_plan(std::span<LinkPlan> candidates) {
    auto& baseline = select_automatic_plan(candidates);
    const auto one_cell_word = [](const Profile& profile) {
        return profile.copies == 1 && profile.cells_per_tone == 1;
    };
    if (!one_cell_word(baseline.profile)) return baseline;

    const auto workspace_limit = static_cast<double>(reference_workspace(baseline)) * comparable_workspace;
    const auto within_receive_budget = [&](const LinkPlan& candidate) {
        return candidate.estimated_receiver_work <= short_compact_word_work_limit &&
            static_cast<double>(reference_workspace(candidate)) <= workspace_limit;
    };
    if (baseline.doppler_hz == 0. && baseline.delay_ms == 0.) {
        const auto fast = std::ranges::find_if(candidates, [&](const LinkPlan& candidate) {
            return one_cell_word(candidate.profile) && candidate.profile.waveform == Waveform::fast_62 &&
                candidate.word_seconds < baseline.word_seconds && !candidate.search.clock_trial_ppm &&
                !candidate.search.drift_trial_hz_per_second && within_receive_budget(candidate);
        });
        if (fast != candidates.end()) return *fast;
    }

    if (baseline.profile.fsk_rate_hz() != 15.625) return baseline;

    // Keep the same nominal keyed band and number of transmitted tones.
    // The shorter dwell halves word energy at the declared transmit power.
    const auto bandwidth = [](const Profile& profile) {
        return profile.position_count() * profile.tone_spacing_hz();
    };
    for (auto& candidate : candidates) {
        if (!one_cell_word(candidate.profile) || candidate.profile.waveform != Waveform::fast_31 ||
            bandwidth(candidate.profile) != bandwidth(baseline.profile) ||
            candidate.search.clock_trial_ppm != baseline.search.clock_trial_ppm ||
            candidate.search.drift_trial_hz_per_second != baseline.search.drift_trial_hz_per_second ||
            !within_receive_budget(candidate))
            continue;
        return candidate;
    }
    return baseline;
}

struct WideOffsetCapture {
    double low_hz, high_hz;

    bool fits(const Profile& profile) const {
        const auto center = profile.receive_audio_center_hz();
        return low_hz >= profile.capture_audio_low_hz() && high_hz <= profile.capture_audio_high_hz() &&
            std::max(center - low_hz, high_hz - center) <= profile.capture_iq_edge_hz();
    }

    bool fits_wide_audio_rate(const Profile& profile, std::string_view spread_id) const {
        constexpr auto non_eme_passband_hz = 44'100 * audio::wide_audio_passband_fraction;
        return !profile.wide_eme_capture || spread_id == "eme-focused" || high_hz <= non_eme_passband_hz;
    }
};

float upward_float_bound(double value) {
    const auto narrowed = static_cast<float>(value);
    return narrowed >= value ? narrowed :
        std::nextafter(narrowed, std::numeric_limits<float>::infinity());
}

WideOffsetCapture wide_offset_capture(const Profile& profile, const Search& search) {
    const auto center = profile.receive_audio_center_hz();
    const auto first = profile.position_begin();
    const auto last = first + profile.position_extent() - 1;
    const auto guard = double(search.carrier_radius_hz) + search.wide_offset_guard_hz;
    return {center + profile.position_hz(first) - guard, center + profile.position_hz(last) + guard};
}

double wide_offset_carrier_error(const Profile& profile, double rf_error_hz, double rf_clock_ppm,
                                 double clock_ppm) {
    const auto receive_edge = maximum_audio_frequency(profile);
    if (!profile.wide_if_capture && !profile.wide_eme_capture)
        return rf_error_hz + clock_ppm * 1.e-6 * receive_edge;
    // The external USB receiver is tuned below the transmit dial to place
    // its narrow transmitted tones in the middle of the wide receive IF.
    const auto receive_translation = profile.receive_audio_center_hz() - profile.transmit_audio_center_hz();
    const auto audio_error = clock_ppm * 1.e-6 * (receive_edge + std::max(0., -receive_translation));
    return (rf_error_hz + rf_clock_ppm * 1.e-6 * std::abs(receive_translation) + audio_error) / (1. - clock_ppm * 1.e-6);
}

Search wide_offset_search(const Profile& profile, const tuning::SpreadPreset& channel, double carrier_error,
                          double clock_ppm, const LinkInputs& inputs, std::optional<double> slew) {
    if (!profile.wide_offset_pool() || !profile.long_tone_energy() ||
        !profile.valid_rolling_tone_hold() || inputs.drift_hz_per_second != 0. ||
        clock_ppm > 100.) {
        throw std::invalid_argument("Matrix wide carrier search requires a bounded rolling hold, a baseband clock "
            "within 100 ppm and no separate linear drift declaration.");
    }

    Search search;
    search.keep_tone_scope = true;
    search.wide_eme_carrier_bank = profile.wide_eme_capture;
    search.carrier_radius_hz = upward_float_bound(carrier_error);
    if (slew) {
        if (*slew > maximum_declared_carrier_slew_hz_per_second)
            throw std::invalid_argument("Matrix carrier slew exceeds the supported rolling-search range.");
        search.carrier_slew_hz_per_second = upward_float_bound(*slew);
        search.carrier_radius_hz = std::max(search.carrier_radius_hz, float(profile.bin_spacing_hz() / 4.));
    }
    search.long_carrier_wander_hz = search.carrier_radius_hz;
    search.clock_tolerance_ppm = upward_float_bound(clock_ppm);
    search.spread = channel.doppler_hz > profile.bin_spacing_hz() / 2.;
    search.spread_bins = std::max(1u, static_cast<unsigned>(std::ceil(channel.doppler_hz / profile.bin_spacing_hz())));
    // The Gaussian declaration is the full two-sigma width. Keep two
    // standard deviations on each side, room for the outer rounded carrier
    // trial and a finite filter transition.
    search.wide_offset_guard_hz = upward_float_bound(
        channel.doppler_hz + profile.bin_spacing_hz() / 2. + wide_offset_filter_guard_hz);

    const auto capture = wide_offset_capture(profile, search);
    if (!capture.fits(profile)) {
        if (profile.wide_eme_capture)
            throw std::invalid_argument("Matrix wide EME carrier search exceeds the 2500–21500 Hz receive band or its guarded I/Q capture.");
        throw std::invalid_argument(profile.wide_if_capture ?
            "Matrix carrier search exceeds the 1000–8000 Hz wide receive IF or its guarded I/Q capture." :
            "Matrix carrier search exceeds the 250–3500 Hz wide SSB passband or its guarded I/Q capture.");
    }
    if (!capture.fits_wide_audio_rate(profile, channel.id))
        throw std::invalid_argument("Matrix guarded receive band exceeds the 44.1 kHz audio passband for this spread.");

    search.validate(profile.iq_rate());
    (void)search.tracking_radius_steps(profile);
    return search;
}

double wide_offset_projection_response(const Profile& profile, const Search& search, double doppler,
                                       double phase_rad_sqrt_s, double residual_hz) {
    const auto bin_width = profile.bin_spacing_hz();
    const auto half_band = (profile.position_extent() - 1) * bin_width / 2.;
    const auto clock_error = double(search.clock_tolerance_ppm) / (1.e6 - search.clock_tolerance_ppm) * half_band;
    const auto max_phase = 2. * std::numbers::pi * (residual_hz + clock_error) / bin_width;
    const auto doppler_phase = std::numbers::pi * doppler / bin_width;
    const auto phase_decay = .5 * phase_rad_sqrt_s * phase_rad_sqrt_s / bin_width;
    // Expected power of a rectangular spectral look with Gaussian diffuse
    // Doppler and oscillator phase diffusion, from its time-pair covariance.
    // The triangular smoother has a nonnegative Fourier kernel, so the
    // minimum cosine over the allowed error arc bounds both statistics.
    constexpr unsigned steps = 256;
    const double n = search.spread_bins + 1.;
    double narrow = 0., wide = 0.;
    for (unsigned i = 0; i < steps; ++i) {
        const auto u = (i + .5) / steps;
        const auto doppler_lag = doppler_phase * u;
        const auto k = 2. * (1. - u) / steps * std::exp(-.5 * doppler_lag * doppler_lag - phase_decay * u) *
            std::cos(std::min(std::numbers::pi, max_phase * u));
        narrow += k;
        const auto ratio = std::sin(n * std::numbers::pi * u) / (n * std::sin(std::numbers::pi * u));
        wide += k * ratio * ratio;
    }
    // Same white-noise variance normalization as the rolling scorer.
    const auto gain = 1.4 * std::sqrt(3. / 8. * (3. * n * n * n) / (2. * n * n + 1.));
    return search.spread ? std::max(narrow, wide * gain) : narrow;
}

struct WideOffsetQuote {
    Search search;
    ReceiveWork work;
    TrajectoryWork trajectory;
    double required_en0_db, motion_loss_db;
    double work_limit;
};

// Sample the expected power in one FFT bin under the declared diffuse and
// oscillator covariance. The grid is also commensurate with the flat stencil.
// Interpolation and oscillator motion within a short look are deducted from
// the response before a plan is quoted.
class WideOffsetPowerResponse {
    static constexpr unsigned steps_per_bin = 16;
    static constexpr unsigned residual_steps = unsigned(detail::wide_offset_response_extent_bins) * steps_per_bin;

public:
    static constexpr unsigned max_side_bins = 8;

    WideOffsetPowerResponse(double iq_rate, double doppler, double phase_rad_sqrt_s)
        : grid_hz_(iq_rate / (cell_samples * steps_per_bin)) {
        const auto look_seconds = cell_samples / iq_rate;
        std::array<double, cell_samples> covariance{};
        for (unsigned lag = 1; lag < cell_samples; ++lag) {
            const auto seconds = lag / iq_rate;
            const double doppler_phase = std::numbers::pi * doppler * seconds;
            covariance[lag] = 2. * (cell_samples - lag) / double(cell_samples * cell_samples) *
                std::exp(-.5 * (doppler_phase * doppler_phase + phase_rad_sqrt_s * phase_rad_sqrt_s * seconds));
            const double radians_per_hz = 2. * std::numbers::pi * seconds;
            interpolation_loss_ += covariance[lag] * radians_per_hz * radians_per_hz * grid_hz_ * grid_hz_ / 8.;
            phase_slope_loss_ += covariance[lag] * radians_per_hz * look_seconds / 2.;
        }
        for (unsigned k = 0; k < response_.size(); ++k) {
            const auto angle = 2. * std::numbers::pi * (k * grid_hz_) / iq_rate;
            const auto twice_cosine = 2. * std::cos(angle);
            double current = .5 * twice_cosine, before = 1.;
            auto power = 1. / cell_samples;
            for (unsigned lag = 1; lag < cell_samples; ++lag) {
                power += covariance[lag] * current;
                const double next = twice_cosine * current - before;
                before = current;
                current = next;
            }
            response_[k] = power;
        }
    }

    auto lower_response_grid(unsigned side_bins, double slope, double spacing_bins, std::size_t positions) const {
        std::array<double, residual_steps + 1> result{};
        const unsigned width = 2 * side_bins + 1;
        // Same-parity powers sum to one by Parseval. Each bin belongs to
        // at most ceil(width/stride) legal windows. Deduct that bound on
        // mean word support here, in place of the ordinary 1-1/M charge.
        const auto mean_word = std::ceil(width / spacing_bins) / positions;
        const auto scale = 1. / ((1. - 1. / positions) * std::sqrt(width));
        const auto allowance = mean_word + width * (interpolation_loss_ + slope * phase_slope_loss_ + 1.e-8);
        auto minimum = std::numeric_limits<double>::infinity();
        for (unsigned k = 0; k < result.size(); ++k) {
            auto power = response_[k];
            for (unsigned side = 1; side <= side_bins; ++side) {
                const int delta = int(side * steps_per_bin);
                power += response_[k + delta] + response_[std::abs(int(k) - delta)];
            }
            minimum = std::min(minimum, power);
            result[k] = (minimum - allowance) * scale;
        }
        return result;
    }

    double lower_response(const std::array<double, residual_steps + 1>& grid, double offset_hz) const {
        if (!(offset_hz >= 0. && offset_hz <= grid_hz_ * residual_steps))
            return -std::numeric_limits<double>::infinity();
        return grid[static_cast<unsigned>(std::ceil(offset_hz / grid_hz_))];
    }

private:
    std::array<double, residual_steps + max_side_bins * steps_per_bin + 1> response_{};
    double grid_hz_;
    double interpolation_loss_ = 0., phase_slope_loss_ = 0.;
};

std::optional<WideOffsetQuote> quote_deep_wide_offset(const Profile& profile, const tuning::SpreadPreset& channel,
        Search search, const detail::WideOffsetTrajectory& geometry, const TrajectoryWork& trajectory,
        const WideOffsetPowerResponse& power, bool extended = false) {
    search.spread = true;
    search.wide_offset_flat_spread = true;
    search.energy_cutoff = detail::carrier_trajectory_cutoff(long_acquisition_energy_cutoff, 1);
    search.acquisition_energy_cutoff = detail::carrier_trajectory_cutoff(compact_acquisition_energy_cutoff, 1);
    const auto work = estimate_receive_work(profile, search, trajectory);
    const auto extended_two_visits = profile.four_position_daily_visits();
    const auto extended_work = extended_two_visits ?
        (profile.wide_if_capture ? max_extended_aurora_wide_if_work : max_extended_aurora_work) :
        (profile.wide_if_capture ? max_extended_wide_if_work : max_extended_wide_offset_work);
    // The explicitly selected wide EME IF covers more carrier trials and
    // uses finer timing checkpoints. Keep the existing wide-IF work bound.
    const auto work_limit = profile.wide_eme_capture ? max_wide_if_affine_work :
        extended ? extended_work : max_deep_wide_offset_work;
    if (work.relative > work_limit) return {};

    const auto bin_width = profile.bin_spacing_hz();
    const auto first_position = profile.position_begin();
    const auto maximum_tone = std::max(std::abs(profile.position_hz(first_position)),
        std::abs(profile.position_hz(first_position + profile.position_extent() - 1)));
    const auto max_clock_offset = double(search.clock_tolerance_ppm) / (1.e6 - search.clock_tolerance_ppm) * maximum_tone;
    const auto maximum_slope = geometry.rate_bounded ? geometry.maximum_slope_hz_per_second :
        2. * std::numbers::pi * detail::declared_wander_fraction * search.long_carrier_wander_hz /
            (detail::carrier_wander_period_seconds * (1. - search.clock_tolerance_ppm * 1.e-6));
    const auto spacing = profile.tone_spacing_hz() / bin_width;
    const auto positions = profile.position_count();
    const auto sections = detail::wide_offset_trajectory_section_bounds_hz(profile, geometry);
    const auto stationary = search.energy_cutoff_for(profile, true);
    std::optional<WideOffsetQuote> best;
    const auto cover_stencil = [&](Search& candidate, unsigned side) {
        candidate.spread_bins = std::max(1u, side);
        candidate.wide_offset_guard_hz = std::max(search.wide_offset_guard_hz,
            upward_float_bound(detail::wide_offset_center_guard_hz(geometry) + candidate.spread_bins * bin_width));
        const auto capture = wide_offset_capture(profile, candidate);
        return capture.fits(profile) && capture.fits_wide_audio_rate(profile, channel.id);
    };
    const auto consider = [&](Search candidate, const TrajectoryWork& proposed, double response, double fixed) {
        if (!(response > 0.)) return;
        const auto extra_trials = 10. * std::log10(
            detail::carrier_trajectory_cutoff(stationary, proposed.paths) / stationary);
        const auto required = held_energy_target(profile, channel, candidate.clock_tolerance_ppm, candidate, nullptr,
                                                 response) + extra_trials;
        if (!std::isfinite(required) || (best && required >= best->required_en0_db)) return;
        const auto loss = std::max(0., 10. * std::log10(fixed / response)) + extra_trials;
        const auto selected_work = estimate_receive_work(profile, candidate, proposed);
        best = WideOffsetQuote{std::move(candidate), selected_work, proposed, required, loss, work_limit};
    };
    struct SectionChoice {
        double response = -std::numeric_limits<double>::infinity();
        double matched = 0.;
        std::uint8_t side_bins = 0;
    };
    std::vector<SectionChoice> choices(extended ? sections.size() : 0);
    for (unsigned side = extended ? 0u : 1u; side <= WideOffsetPowerResponse::max_side_bins; ++side) {
        auto candidate = search;
        if (!cover_stencil(candidate, side)) continue;
        const auto response_grid = power.lower_response_grid(side, maximum_slope, spacing, positions);
        const auto fixed = power.lower_response(response_grid, bin_width / 4. + max_clock_offset);
        double response = 0.;
        for (std::size_t section = 0; section < sections.size(); ++section) {
            const auto [bound_hz, fraction] = sections[section];
            const auto local = power.lower_response(response_grid, bound_hz + max_clock_offset);
            response += fraction * local;
            if (extended && local > choices[section].response)
                choices[section] = {local, fixed, static_cast<std::uint8_t>(side)};
        }
        if (side) {
            if (geometry.rate_bounded) {
                // The rate-bounded bank also scores one zero-centered path
                // for the entire word. Its mismatch is bounded by the full
                // offset envelope even when a chord's section bound is wider.
                const auto zero_path = power.lower_response(response_grid,
                    double(search.carrier_radius_hz) + max_clock_offset);
                response = std::max(response, zero_path);
            }
            consider(std::move(candidate), trajectory, response, fixed);
        }
    }
    if (extended && !choices.empty()) {
        auto candidate = search;
        unsigned largest = 0;
        double response = 0., fixed = 0.;
        candidate.wide_offset_section_bins.reserve(choices.size());
        for (std::size_t section = 0; section < choices.size(); ++section) {
            const auto& choice = choices[section];
            candidate.wide_offset_section_bins.push_back(choice.side_bins);
            largest = std::max(largest, unsigned(choice.side_bins));
            response += sections[section].fraction * choice.response;
            fixed += sections[section].fraction * choice.matched;
        }
        if (response > 0. && cover_stencil(candidate, largest)) {
            const auto adaptive_trajectory = geometry.harmonic ? trajectory : trajectory_work(profile, candidate, geometry);
            if (estimate_receive_work(profile, candidate, adaptive_trajectory).relative <= work_limit)
                consider(std::move(candidate), adaptive_trajectory, response, fixed);
        }
    }
    return best;
}

std::optional<WideOffsetQuote> quote_wide_offset(const Profile& profile, const tuning::SpreadPreset& channel,
                                               Search search, double diffusion, double available_en0_db,
                                               double reserve_db, std::optional<WideOffsetPowerResponse>& power,
                                               bool extended = false) {
    const auto geometry = detail::wide_offset_trajectory(profile, search);
    if (!geometry) return {};
    const auto residual = geometry->residual_hz;
    const auto trajectory = trajectory_work(profile, search, *geometry);
    if (geometry->rate_bounded || profile.cells_per_tone > wide_offset_affine_max_hold) {
        if (!power) power.emplace(profile.iq_rate_hz(), channel.doppler_hz, diffusion);
        return quote_deep_wide_offset(profile, channel, search, *geometry, trajectory, *power, extended);
    }
    const auto quote = [&](Search candidate) -> std::optional<WideOffsetQuote> {
        const auto work = estimate_receive_work(profile, candidate, trajectory);
        const auto work_limit = profile.wide_if_capture ? max_wide_if_affine_work : max_wide_offset_work;
        if (work.relative > work_limit) return {};
        if (candidate.spread) {
            // The receiver tests both the raw and smoothed power statistic.
            // Charge that choice separately from the carrier trial family.
            candidate.energy_cutoff = detail::carrier_trajectory_cutoff(long_acquisition_energy_cutoff, 1);
            candidate.acquisition_energy_cutoff = detail::carrier_trajectory_cutoff(compact_acquisition_energy_cutoff, 1);
        }
        auto response = wide_offset_projection_response(profile, candidate, channel.doppler_hz, diffusion, residual);
        if (candidate.spread && residual >= profile.bin_spacing_hz()) {
            // A curved carrier trajectory can leave one rectangular FFT
            // cell's main lobe on a longer hold. The adjacent projected
            // modes can preserve a useful diffuse statistic with the same
            // keyed trial count. Keep the wider stencil only if it helps.
            auto wider = candidate;
            ++wider.spread_bins;
            const auto wider_response = wide_offset_projection_response(profile, wider, channel.doppler_hz,
                diffusion, residual);
            if (wider_response > response) {
                candidate = wider;
                response = wider_response;
            }
        }
        if (!(response > 0.)) return {};
        const auto stationary = candidate.energy_cutoff_for(profile, true);
        const auto cutoff = detail::carrier_trajectory_cutoff(stationary, trajectory.paths);
        const auto extra_trials = 10. * std::log10(cutoff / stationary);
        const auto required = held_energy_target(profile, channel, candidate.clock_tolerance_ppm, candidate, nullptr,
            response) + extra_trials;
        if (!std::isfinite(required)) return {};
        const auto stationary_response = wide_offset_projection_response(profile, candidate, channel.doppler_hz,
            diffusion, profile.bin_spacing_hz() / 4.);
        const auto loss = std::max(0., 10. * std::log10(stationary_response / response)) + extra_trials;
        return WideOffsetQuote{std::move(candidate), work, trajectory, required, loss, work_limit};
    };
    const auto basic = quote(search);
    if (basic && available_en0_db - basic->required_en0_db >= reserve_db) return basic;

    // A weak signal can straddle a short-look FFT null from residual carrier
    // error even in a narrow channel. The neighboring bins are already
    // projected. Try smoothing only when its extra keyed scoring can buy
    // margin within the same work budget.
    auto smoothed = basic;
    if (!search.spread) {
        search.spread = true;
        smoothed = quote(search);
    }
    return smoothed && (!basic || smoothed->required_en0_db < basic->required_en0_db) ?
        std::move(smoothed) : basic;
}

LinkPlan apply_wide_offset_quote(LinkPlan candidate, const Profile& profile, const LinkInputs& inputs,
                                 double carrier_error, std::optional<double> slew, WideOffsetQuote quote) {
    const auto capture = wide_offset_capture(profile, quote.search);
    candidate.profile = profile;
    candidate.search = with_carrier_restart(profile, std::move(quote.search), inputs, quote.work_limit - quote.work.relative);
    candidate.declared_oscillators.carrier_slew_hz_per_second = slew;
    candidate.word_seconds = profile.mean_word_seconds();
    candidate.block_en0_db = candidate.cn0_db_hz + 10. * std::log10(candidate.word_seconds);
    candidate.required_en0_db = quote.required_en0_db;
    candidate.margin_db = candidate.block_en0_db - quote.required_en0_db;
    candidate.fits = candidate.margin_db >= inputs.reserve_db;
    candidate.carrier_error_hz = carrier_error;
    candidate.minimum_capture_audio_hz = capture.low_hz;
    candidate.maximum_capture_audio_hz = capture.high_hz;
    candidate.tx_joules_per_bit = std::pow(10., (inputs.transmit_dbm - 30.) / 10.) * candidate.word_seconds / 10.;
    const auto work = candidate.search.carrier_restart_bins ?
        estimate_receive_work(profile, candidate.search, quote.trajectory) : quote.work;
    candidate.estimated_receiver_work = work.relative;
    candidate.estimated_word_scores_per_second = work.word_scores;
    candidate.estimated_carrier_paths = quote.trajectory.paths;
    candidate.estimated_carrier_centers = quote.trajectory.centers;
    candidate.estimated_carrier_projection_rows = quote.trajectory.rows;
    candidate.oscillator_motion_loss_db = quote.motion_loss_db;
    return candidate;
}

void validate_wide_eme_link(const LinkInputs& inputs, const tuning::SpreadPreset& channel,
                            std::optional<double> slew) {
    if (inputs.wide_eme_coarse && channel.id != "eme-focused" && channel.id != "none")
        throw std::invalid_argument("Matrix coarse tuning supports the EME Focused and None spread declarations.");
    if (inputs.receive_tuned_rf_error_hz)
        throw std::invalid_argument("Matrix wide EME capture searches the full RF oscillator envelope. Clear the tuned residual.");
    if (!slew)
        throw std::invalid_argument("Matrix wide EME capture needs an oscillator environment or measured carrier slew bound.");
}

double tuning_scan_cn0_floor(double reserve_db) {
    // The two-look gate is quoted per Hann look. Charge the worst
    // half-bin scalloping loss and the operator's requested reserve.
    // This is a nominal spectral gate, not a probability of acquisition
    // through arbitrary fades.
    constexpr double hann_noise_bandwidth = 1.5;
    constexpr double half_bin_loss_db = 1.43;
    return 10. * std::log10(simulation_tuning_peak_to_floor * hann_noise_bandwidth /
        simulation_tuning_look_seconds) + half_bin_loss_db + reserve_db;
}

LinkPlan plan_wide_capture_geometry(LinkPlan base, const LinkInputs& inputs, const tuning::SpreadPreset& channel,
                                    double rf_error_hz, const OscillatorMotionEstimate& motion,
                                    std::optional<WideOffsetPowerResponse>& power) {
    const auto profile = base.profile;
    const auto slew = base.declared_oscillators.carrier_slew_hz_per_second;
    const auto dial_ppm = motion.if_radio ? motion.if_radio->ppm : motion.rf.ppm;
    const auto clock_ppm = base.declared_clock_error_ppm;
    base.carrier_error_hz = wide_offset_carrier_error(profile, rf_error_hz, dial_ppm, clock_ppm);
    Search search;
    try {
        validate_wide_eme_link(inputs, channel, slew);
        if (!compatible(profile, channel))
            throw std::invalid_argument("Matrix wide IF waveform is incompatible with the declared Doppler and delay.");
        search = wide_offset_search(profile, channel, base.carrier_error_hz, clock_ppm, inputs, slew);
    } catch (const std::invalid_argument& error) {
        base.limit = error.what();
        return base;
    }
    const auto seconds = double(profile.block_samples()) / profile.iq_rate_hz();
    const auto available = base.cn0_db_hz + 10. * std::log10(seconds);
    auto quote = quote_wide_offset(profile, channel, search, base.declared_oscillators.phase_rad_sqrt_s,
        available, inputs.reserve_db, power);
    if (!quote) {
        base.limit = "Matrix wide IF capture exceeds the bounded carrier trajectory, projection or receiver work budget.";
        return base;
    }
    const auto carrier_error = base.carrier_error_hz;
    auto plan = apply_wide_offset_quote(std::move(base), profile, inputs, carrier_error, slew, std::move(*quote));
    if (!plan.fits) {
        plan.margin_shortfall_db = inputs.reserve_db - plan.margin_db;
        std::ostringstream detail;
        detail.imbue(std::locale::classic());
        detail << std::fixed << std::setprecision(2) << "Matrix wide IF capture is " << plan.margin_shortfall_db
               << " dB short of the requested reserve at " << plan.word_seconds << " s per DATA word.";
        plan.limit = detail.str();
    }
    plan.requires_automatic_tuning = inputs.wide_eme_coarse &&
        plan.uncompensated_rf_error_hz > wide_eme_coarse_residual_hz;
    if (plan.fits && plan.requires_automatic_tuning) {
        const auto scan_radius = plan.uncompensated_rf_error_hz +
            plan.declared_clock_error_ppm * 1.e-6 * profile.receive_audio_center_hz() + 31.25;
        const auto dwells = 1. + std::ceil(2. * scan_radius / simulation_tuning_step_hz);
        // A sweep includes a full dwell at each edge. After centering, allow
        // reacquisition from a partial word and the scheduled-start margin.
        plan.estimated_tuning_sweep_seconds = dwells * simulation_tuning_dwell_seconds;
        plan.estimated_tuning_seconds = plan.estimated_tuning_sweep_seconds +
            simulation_tuning_settle_seconds + 2. * plan.word_seconds + 2.;
        constexpr double startup_allowance_seconds = 20.;
        const auto phrase_seconds = static_cast<double>(acquisition_words().size()) * plan.word_seconds;
        const auto repeats = std::ceil((plan.estimated_tuning_seconds + startup_allowance_seconds) / phrase_seconds);
        if (repeats <= max_acquisition_repeats && plan.cn0_db_hz >= tuning_scan_cn0_floor(inputs.reserve_db))
            plan.recommended_lead_in_repeats = static_cast<unsigned>(repeats);
    }
    return plan;
}

LinkPlan plan_wide_capture(LinkPlan base, const LinkInputs& inputs, const tuning::SpreadPreset& channel,
                           double rf_error_hz, const OscillatorMotionEstimate& motion,
                           std::optional<Waveform> waveform) {
    // All these lattices have the same projection rate. Share the diffuse
    // response grid while comparing actual received work and their guards.
    std::optional<WideOffsetPowerResponse> power;
    const auto quote = [&](const LinkPlan& shape) {
        return plan_wide_capture_geometry(shape, inputs, channel, rf_error_hz, motion, power);
    };
    if (inputs.wide_eme_coarse || waveform == Waveform::fast_62 || (!waveform && channel.id == "eme-focused"))
        return quote(base);

    std::vector<LinkPlan> viable;
    std::optional<LinkPlan> closest;
    const auto consider = [&] {
        if (!compatible(base.profile, channel)) return;
        auto candidate = quote(base);
        if (candidate.fits) viable.push_back(std::move(candidate));
        else if (!closest || (candidate.word_seconds > 0. &&
                              (!closest->word_seconds || candidate.margin_db > closest->margin_db)))
            closest = std::move(candidate);
    };
    if (!waveform) {
        consider();
        base.profile.cells_per_tone = short_wide_offset_two_checkpoint_hold;
        base.profile.validate();
        consider();
    }
    base.profile.waveform = Waveform::fast_62_125;
    for (const auto cells : wide_spread_hold_options) {
        base.profile.cells_per_tone = cells;
        base.profile.validate();
        consider();
    }
    if (!viable.empty()) return std::move(select_automatic_plan(viable));
    return closest ? std::move(*closest) : quote(base);
}

LinkPlan plan_wide_offset(LinkPlan base, const LinkInputs& inputs, const tuning::SpreadPreset& channel,
                          double rf_error_hz, std::optional<Waveform> waveform, bool allow_wide_if = true) {
    auto profile = base.profile;
    if (!profile.wide_offset_pool()) profile.position_pool = PositionPool::hf_wide_offset;
    profile.hopping = false;
    if (!profile.nominal_shift_hz) profile.nominal_shift_hz = wide_offset_nominal_shift_hz;

    std::vector<LinkPlan> viable;
    std::optional<LinkPlan> closest;
    bool compatible_pool = false;
    bool capture_admitted = false;
    std::string rejection;
    const auto clock_ppm = base.declared_clock_error_ppm;
    const auto diffusion = base.declared_oscillators.phase_rad_sqrt_s;
    const auto motion = estimate_oscillator_motion(inputs);
    const auto dial_ppm = motion.if_radio ? motion.if_radio->ppm : motion.rf.ppm;
    std::optional<WideOffsetPowerResponse> power;
    const auto consider = [&](unsigned first, unsigned last, bool extended, bool longer_two_visits = false) {
        for (const auto geometry : wide_offset_waveforms) {
            if (waveform && geometry != *waveform) continue;
            profile.waveform = geometry;
            // A four-position label carries only two bits of discrimination
            // per logical symbol. Use independent placement and label equations
            // on the second visit so an early partial word is less ambiguous.
            profile.copies = profile.compact_rolling_copies();
            const auto carrier_error = wide_offset_carrier_error(profile, rf_error_hz, dial_ppm, clock_ppm);
            base.carrier_error_hz = std::max(base.carrier_error_hz, carrier_error);
            for (const auto cells : wide_offset_long_tone_holds) {
                const bool is_longer_two_visit = profile.copies == 2 && cells > wide_offset_extended_two_visit_hold;
                if (cells < first || cells > last || is_longer_two_visit != longer_two_visits) continue;
                profile.cells_per_tone = cells;
                if (!profile.valid_rolling_tone_hold() || !compatible(profile, channel)) continue;
                compatible_pool = true;
                const auto slew = carrier_slew_for_profile(inputs, profile, motion);
                // The shorter SSB visits share DATA-anchored tracking and
                // use the declared slew bank for their sensitivity estimate.
                if (profile.short_ssb_rolling_waveform() && !slew) continue;
                Search search;
                try {
                    profile.validate();
                    search = wide_offset_search(profile, channel, carrier_error, clock_ppm, inputs, slew);
                } catch (const std::invalid_argument& failure) {
                    rejection = failure.what();
                    continue;
                }
                capture_admitted = true;
                if (!slew && !inputs.experimental_daily_carrier) continue;
                const auto seconds = double(profile.block_samples()) / profile.iq_rate();
                const auto available = base.cn0_db_hz + 10. * std::log10(seconds);
                auto quote = quote_wide_offset(profile, channel, search, diffusion, available,
                    inputs.reserve_db, power, extended);
                if (!quote) continue;
                auto candidate = apply_wide_offset_quote(base, profile, inputs, carrier_error, slew, std::move(*quote));
                if (candidate.fits) viable.push_back(std::move(candidate));
                else if (!closest || candidate.margin_db > closest->margin_db) closest = std::move(candidate);
            }
        }
    };
    consider(short_wide_offset_single_visit_hold + 1, wide_offset_affine_max_hold, false);
    if (viable.empty()) consider(wide_offset_affine_max_hold + 1, legacy_wide_offset_deep_hold, false);
    if (viable.empty()) consider(wide_offset_affine_max_hold + 1, wide_offset_long_tone_holds.back(), true);
    if (viable.empty()) consider(wide_offset_extended_two_visit_hold + 1, wide_offset_longer_two_visit_hold, true, true);
    // Keep the established two-visit fallback for unquotable geometries.
    if (viable.empty() && !closest && uses_environment(inputs))
        consider(short_wide_offset_hold, short_wide_offset_hold, false);
    // A shorter single visit limits the worst-case excursion over a word
    // without reducing the carrier envelope or changing the receive IF.
    if (viable.empty() && (uses_environment(inputs) || inputs.carrier_slew_hz_per_second)) {
        consider(short_wide_offset_single_visit_hold, short_wide_offset_single_visit_hold, false);
        if (viable.empty())
            consider(short_wide_offset_single_visit_hold, short_wide_offset_single_visit_hold, true);
    }
    if (allow_wide_if && inputs.allow_automatic_eme_capture && !capture_admitted && compatible_pool &&
        !profile.wide_if_capture && clock_ppm <= 100. &&
        inputs.drift_hz_per_second == 0.) {
        base.profile.wide_if_capture = true;
        base.profile.position_pool = profile.position_pool;
        return plan_wide_offset(std::move(base), inputs, channel, rf_error_hz, waveform);
    }

    if (!viable.empty()) {
        if (!waveform) return std::move(select_automatic_plan(viable));
        const auto lowest = std::ranges::min_element(viable, {}, &LinkPlan::estimated_receiver_work);
        const auto comparable = lowest->estimated_receiver_work * comparable_receive_work;
        auto best = lowest;
        for (auto candidate = viable.begin(); candidate != viable.end(); ++candidate)
            if (candidate->estimated_receiver_work <= comparable && prefer_airtime(*candidate, *best))
                best = candidate;
        return std::move(*best);
    }
    if (closest) {
        auto best = std::move(*closest);
        best.margin_shortfall_db = inputs.reserve_db - best.margin_db;
        std::ostringstream detail;
        detail.imbue(std::locale::classic());
        detail << std::fixed << std::setprecision(2) << "Best bounded wide carrier search is " << best.margin_shortfall_db
               << " dB short of the requested reserve at " << best.word_seconds << " s per DATA word.";
        best.limit = detail.str();
        return best;
    }
    if (capture_admitted && inputs.oscillator_environment == OscillatorEnvironment::offset_only &&
        !inputs.carrier_slew_hz_per_second && !inputs.experimental_daily_carrier)
        base.limit = "Matrix wide carrier search needs an oscillator environment or measured carrier slew bound. "
            "Oscillator ppm supplies frequency offset only.";
    else if (!compatible_pool)
        base.limit = "No wide carrier search waveform meets the selected profile, Doppler and delay.";
    else if (!rejection.empty())
        base.limit = std::move(rejection);
    else
        base.limit = "Matrix wide carrier search cannot cover the declared motion within its rolling work budget.";
    return base;
}

double sub9_expected_bin(double offset_hz, double spread_hz, double phase_rad_sqrt_s, double seconds) {
    // Rectangular periodogram response to the declared two-sigma Gaussian
    // Doppler law and independent Wiener phase diffusion. The triangular
    // lag weight is the overlap of two length-seconds rectangular windows.
    const auto doppler = std::numbers::pi * spread_hz * seconds;
    const auto phase = .5 * phase_rad_sqrt_s * phase_rad_sqrt_s * seconds;
    const auto offset = 2. * std::numbers::pi * offset_hz * seconds;
    constexpr int intervals = 128;
    double response = 0.;
    for (int i = 0; i < intervals; ++i) {
        const auto time = (i + .5) / intervals;
        response += (1. - time) * std::exp(-.5 * std::pow(doppler * time, 2.) - phase * time) *
            std::cos(offset * time);
    }
    return 2. * response / intervals;
}

double sub9_keyed_contrast_energy(const Profile& profile, double residual, double spread_hz,
                                 double phase, double time_support, double cutoff, double surviving) {
    const auto positions = profile.position_count();
    const auto seconds = double(cell_samples) / profile.iq_rate_hz();
    const auto centered = sub9_expected_bin(residual, spread_hz, phase, seconds);
    double mean = 0., mean_square = 0., placement_variance = 0.;
    for (std::size_t actual = 0; actual < positions; ++actual) {
        double row_mean = 0., row_square = 0.;
        for (std::size_t hypothesis = 0; hypothesis < positions; ++hypothesis) {
            const auto error = (double(hypothesis) - double(actual)) * profile.tone_spacing_hz() + residual;
            const auto response = sub9_expected_bin(error, spread_hz, phase, seconds);
            row_mean += response / positions;
            row_square += response * response / positions;
        }
        mean += row_mean / positions;
        mean_square += row_square / positions;
        placement_variance += (row_square - row_mean * row_mean) / positions;
    }
    // The keyed gate compares the winner against other words. Independent
    // periodogram looks and balanced key positions give a provisional mean
    // contrast. Erased visits lose signal contrast and signal variance, while
    // their rows still contribute thermal noise to the comparison.
    const auto contrast = (centered - mean) * time_support * surviving;
    const auto noise = (1. - 1. / positions) / profile.cells_per_tone;
    const auto c = cutoff * cutoff * noise;
    const auto b = 2. * c * mean * surviving;
    const auto a = profile.tone_count() * contrast * contrast -
        surviving * (cutoff * cutoff * placement_variance + c * mean_square);
    if (contrast <= 0. || a <= 0.) return std::numeric_limits<double>::infinity();
    const auto per_cell = (b + std::sqrt(b * b + 4. * a * c)) / (2. * a);
    return per_cell * profile.tone_count() * profile.cells_per_tone;
}

LinkPlan plan_sub9(LinkPlan result, const LinkInputs& inputs, const tuning::SpreadPreset& channel,
                   double rf_error_hz, double minimum_required_en0_db = 0., bool nominal_outage_budget = false) {
    const auto& profile = result.profile;
    if (!compatible(profile, channel)) {
        result.limit = "Matrix Sub9 requires the None, Sub9 best, or Sub9 moderate Doppler / delay declaration.";
        return result;
    }
    const auto half_width = .5 * profile.position_count() * profile.tone_spacing_hz();
    const auto carrier = inputs.carrier_hz.value_or(profile.transmit_audio_center_hz() + inputs.shift_hz);
    if (!(carrier > half_width && carrier + half_width < 9000.)) {
        result.limit = "Matrix Sub9 requires the absolute carrier and its nominal 25 mHz channel below 9 kHz.";
        return result;
    }
    const auto clock_error = result.declared_clock_error_ppm;
    const auto spacing = profile.tone_spacing_hz();
    const auto carrier_error = rf_error_hz + clock_error * 1.e-6 * maximum_audio_frequency(profile);
    const auto slew = result.declared_oscillators.carrier_slew_hz_per_second;
    const auto word_seconds = std::chrono::duration<double>(profile.utc_slot()).count();
    if (carrier_error > sub9_max_carrier_hz || clock_error > 100.) {
        result.limit = "Matrix Sub9 oscillator offset exceeds the narrow receive aperture or sample-clock allowance.";
        return result;
    }
    if (inputs.experimental_daily_carrier || inputs.drift_hz_per_second != 0.) {
        result.limit = "Matrix Sub9 uses a bounded fixed-carrier search. The declared carrier motion needs a different receiver.";
        return result;
    }
    auto search = Search{};
    search.keep_tone_scope = true;
    search.carrier_radius_hz = static_cast<float>(std::max(spacing / 4., carrier_error));
    search.clock_tolerance_ppm = static_cast<float>(clock_error);
    search.spread = true;
    // A stationary trial can fit the word midpoint. Use the tighter of its
    // slew allowance and the absolute allowance about the zero-offset trial.
    const auto static_error = held_carrier_residual(profile, clock_error);
    const auto residual = slew ? ordinary_carrier_envelope(profile, carrier_error, static_error, slew, clock_error) :
        std::min(carrier_error, static_error);
    if (residual >= spacing / 2.) {
        result.limit = "Matrix Sub9 cannot keep the declared carrier motion within a separated tone across the word.";
        return result;
    }
    const auto phase = result.declared_oscillators.phase_rad_sqrt_s;
    const auto seconds = double(cell_samples) / profile.iq_rate_hz();
    const auto response = sub9_expected_bin(residual, channel.doppler_hz, phase, seconds);
    const auto neighbor = sub9_expected_bin(spacing - residual, channel.doppler_hz, phase, seconds);
    const auto contrast = (1. - 1. / profile.position_count()) * (response - neighbor);
    const auto boundary_seconds = word_seconds * clock_error / (1.e6 - clock_error) +
        .5 * profile.acquisition_step_samples() / profile.iq_rate_hz() + .001 * channel.delay_ms;
    const auto support = 1. - 2. * boundary_seconds / tone_seconds(profile);
    if (contrast <= 0. || support <= 0.) {
        result.limit = "Matrix Sub9 expected tone contrast does not cover the declared channel and oscillators.";
        return result;
    }
    const auto cells = double(profile.tone_count() * profile.cells_per_tone);
    const auto cutoff = search.energy_cutoff_for(profile, true);
    const auto support_target = wide_energy_support_cutoff * cutoff / search.energy_cutoff * std::sqrt(cells);
    // The periodogram variance model assumes independent looks. The Moderate
    // fixture near the direct estimate needed extra energy at off-grid timing.
    const auto diffuse_allowance_db = channel.id == "sub9-moderate" ? 2. : 0.;
    const auto required_en0 = [&](double erased) {
        const auto surviving = 1. - erased;
        const auto energy = std::max(support_target / (contrast * support * surviving),
            sub9_keyed_contrast_energy(profile, residual, channel.doppler_hz, phase, support, cutoff, surviving));
        return std::max(minimum_required_en0_db, 10. * std::log10(energy) + diffuse_allowance_db);
    };
    const auto block_en0 = result.cn0_db_hz + 10. * std::log10(word_seconds);
    auto required = required_en0(0.);
    if (profile.copies > 1) {
        // Independent keyed choices across rounds support discrete visit
        // losses. Prefer planning for a full third of the word. Near the
        // range limit, model the outage allowed by the uninterrupted budget.
        result.uninterrupted_margin_db = block_en0 - required;
        result.modeled_outage_fraction = nominal_outage_budget ?
            interruption_energy_limit(*result.uninterrupted_margin_db) : 1. / 3.;
        required = required_en0(result.modeled_outage_fraction);
    }
    if (!std::isfinite(required)) {
        result.limit = "Matrix Sub9 carrier and Doppler overlap leave insufficient expected keyed contrast.";
        return result;
    }
    const auto work = estimate_receive_work(profile, search, {});
    result.search = search;
    result.word_seconds = word_seconds;
    result.block_en0_db = block_en0;
    result.required_en0_db = required;
    result.margin_db = result.block_en0_db - required;
    result.carrier_error_hz = carrier_error;
    result.minimum_capture_audio_hz = profile.receive_audio_center_hz() - half_width - search.carrier_radius_hz;
    result.maximum_capture_audio_hz = profile.receive_audio_center_hz() + half_width + search.carrier_radius_hz;
    result.tx_joules_per_bit = std::pow(10., (inputs.transmit_dbm - 30.) / 10.) * word_seconds / 10.;
    result.estimated_receiver_work = work.relative;
    result.estimated_word_scores_per_second = work.word_scores;
    result.fits = result.margin_db >= inputs.reserve_db;
    result.margin_shortfall_db = std::max(0., inputs.reserve_db - result.margin_db);
    if (!result.fits) {
        std::ostringstream detail;
        detail.imbue(std::locale::classic());
        detail << std::fixed << std::setprecision(2)
               << "Matrix Sub9 link budget is " << result.margin_shortfall_db << " dB short of the requested reserve. "
               << "At the declared TX power and path loss, the modeled receiver input noise limit is about "
               << inputs.noise_dbm_hz - result.margin_shortfall_db << " dBm/Hz.";
        // P T / (N0 ln 2) bounds the information in white Gaussian noise,
        // even with known alignment and unlimited bandwidth.
        const auto ideal_information_bits = std::pow(10., result.block_en0_db / 10.) / std::numbers::ln2;
        if (ideal_information_bits < 10.)
            detail << " At the declared received energy, the ideal white-noise information bound for one word is "
                   << std::defaultfloat << std::setprecision(3) << ideal_information_bits << " bits.";
        result.limit = detail.str();
    }
    return result;
}

// Auto and a receiver reconstructing the selected profile must use the
// same spread apertures, including the extended adaptive alternative.
std::optional<WideOffsetQuote> quote_rolling_profile(const Profile& profile, const tuning::SpreadPreset& channel,
    const Search& search, double diffusion, double available, double reserve, std::optional<WideOffsetPowerResponse>& power) {
    const bool extended_hold = profile.rolling_hold_cells() > legacy_wide_offset_deep_hold;
    auto quote = quote_wide_offset(profile, channel, search, diffusion, available, reserve, power, extended_hold);
    if (!profile.wide_eme_capture && !extended_hold && (!quote || available - quote->required_en0_db < reserve)) {
        auto extended = quote_wide_offset(profile, channel, search, diffusion, available, reserve, power, true);
        if (extended && (!quote || extended->required_en0_db < quote->required_en0_db)) quote = std::move(extended);
    }
    return quote;
}

// Select the pool, passband and word energy first. Subdividing a hold
// afterwards must never steer the pool comparison toward fewer positions
// or a longer word just because the new schedule costs more to score.
LinkPlan interleave_rolling_plan(LinkPlan baseline, const LinkInputs& inputs) {
    auto profile = baseline.profile;
    const auto slew = baseline.declared_oscillators.carrier_slew_hz_per_second;
    const auto total = profile.cells_per_tone;
    if (!profile.wide_offset_pool() || profile.iq_rate() != 8000 || profile.copies != 1 || !slew)
        return baseline;

    // At most one additional baseline's worth of one-lane workspace for
    // the new maps and scoring rows. Actual device/worker admission remains
    // separate. Keep even the full restart fallback inside nominal work.
    const auto workspace_limit = 2 * reference_workspace(baseline);
    const auto channel = spread(inputs.spread);
    std::optional<WideOffsetPowerResponse> power;
    for (auto visits = max_rolling_visits; visits > 1; --visits) {
        if (total % visits) continue;
        profile.copies = visits;
        profile.cells_per_tone = total / visits;
        if (!profile.interleaved_rolling_waveform() || !compatible(profile, channel)) continue;
        const auto search = wide_offset_search(profile, channel, baseline.carrier_error_hz,
            baseline.declared_clock_error_ppm, inputs, slew);
        auto quote = quote_rolling_profile(profile, channel, search, baseline.declared_oscillators.phase_rad_sqrt_s,
            baseline.block_en0_db, inputs.reserve_db, power);
        if (!quote) continue;
        auto candidate = apply_wide_offset_quote(baseline, profile, inputs, baseline.carrier_error_hz,
            slew, std::move(*quote));
        if (candidate.fits && candidate.search.carrier_restart_bins >= baseline.search.carrier_restart_bins &&
            candidate.estimated_receiver_work <= short_compact_word_work_limit &&
            reference_workspace(candidate) <= workspace_limit)
            return candidate;
    }
    return baseline;
}

// Expected contrast of one coherent look at the edge of the declared
// carrier envelope. The Gaussian tap spectrum has sigma B/2. Use the
// finite FFT window and account for correlated half-bin powers.
double mfsk_narrow_response(const Profile& p, unsigned n, double radius, double doppler,
                            double phase, bool broad) {
    // The same long coherent aperture is priced for multiple interleave
    // widths, copy counts and link losses. Reuse the exact finite sum
    // without rounding a radius or substituting a nearby spread model.
    struct Aperture {
        unsigned samples;
        double rate, radius, doppler, phase;
        std::size_t positions;
        bool broad;
        bool operator==(const Aperture&) const = default;
    };
    struct Entry { Aperture aperture; double response; };
    static thread_local std::array<Entry, 32> recent{};
    static thread_local std::size_t next = 0;
    const Aperture key{n, p.iq_rate_hz(), radius, doppler, phase, p.position_count(), broad};
    const bool expensive = n >= 4096;
    if (expensive)
        for (const auto& entry : recent)
            if (entry.aperture == key) return entry.response;
    constexpr auto pi = std::numbers::pi;
    const auto width = broad ? 3. : 1.;
    double response = width / n;
    for (unsigned lag = 1; lag < n; ++lag) {
        const double t = lag / p.iq_rate_hz();
        const double x = pi * doppler * t;
        const auto covariance = std::exp(-.5 * (x * x + phase * phase * t));
        const auto bins = broad ? 1. + 2. * std::cos(pi * lag / n) : 1.;
        response += 2. * (n - lag) / (double(n) * n) * covariance * bins *
            std::cos(2. * pi * radius * t);
    }
    const auto overlap = 1. / (n * std::sin(pi / (2. * n)));
    const auto deviation = broad ? std::sqrt(width + 4. * overlap * overlap) : 1.;
    // Subtract an upper bound on the signal in the mean over positions.
    // The outer projections are shared with the adjoining tone at 62.5 Hz.
    const auto contrast = (response - width / p.position_count()) / deviation;
    if (expensive) recent[next++ % recent.size()] = {key, contrast};
    return contrast;
}

double mfsk_required(double cutoff, double looks) {
    // First skew correction for the conditional tail of the sum of powers.
    return cutoff * std::sqrt(looks) + cutoff * cutoff / 3.;
}

bool coherent_mfsk(const Profile& p, const Search& search, double doppler, double diffusion) {
    const double radius = search.carrier_radius_hz;
    const double seconds = tone_seconds(p);
    // Doppler width is charged in the covariance below. It is not a
    // second deterministic carrier displacement.
    if (search.spread || !p.mfsk_carrier_fits_symbol(radius) ||
        diffusion * std::sqrt(seconds) > .2) return false;
    // A single FFT already integrates the entire symbol. There is no
    // second coefficient to combine and no need for a complex history.
    if (p.mfsk_looks == 1) return false;
    // Compare full-aperture E/N0 at one copy. More copies reduce the
    // relative skew penalty of coherent accumulation. The selected mode
    // still has to meet reserve after the actual timing and dwell losses.
    auto one_copy = p;
    one_copy.copies = 1;
    const double cutoff = search.energy_cutoff_for(one_copy, true);
    const auto coherent = mfsk_narrow_response(p, p.tone_samples(), radius, doppler, diffusion, false);
    const auto power = mfsk_narrow_response(p, p.mfsk_base_look_samples(), radius, doppler, diffusion, false);
    return coherent * mfsk_required(cutoff, symbols * p.mfsk_looks) >= power * mfsk_required(cutoff, symbols);
}

double mfsk_wide_response(const Profile&, const Search&, unsigned side, double doppler_hz, double phase);

LinkPlan plan_link_impl(const LinkInputs&, Profile, std::optional<Waveform>, std::optional<unsigned> sub9_hold,
                        std::vector<LinkPlan>* short_plans = nullptr);

} // namespace

void configure_fhss(Profile& profile, const Fhss& settings, std::optional<double> cn0_db_hz,
                    std::string_view spread_id) {
    if (!settings.enabled()) { profile.fhss = {}; return; }
    auto p = profile;
    p.fhss = settings;
    const auto rf = p.nominal_carrier_hz();
    if (settings.mode != FhssMode::list)
        p.fhss.shifts_hz = illustrative_fhss::shifts(settings.mode == FhssMode::fcc, rf,
            p.transmit_audio_center_hz(), p.position_count() * p.tone_spacing_hz());
    if (settings.range != FhssRange{}) {
        const auto [first, last] = hop_bounds(p.fhss, p.rf_shift_hz);
        illustrative_fhss::fit(p.fhss.shifts_hz, first, last);
    }
    if (!p.fhss.dwell_ms) p.fhss.dwell_ms = rf >= fhss_boundary_hz ? 400 : 40000;
    p.validate();
    if (!settings.dwell_ms && rf < fhss_boundary_hz && cn0_db_hz) {
        LinkPlan candidate;
        candidate.fits = true;
        candidate.cn0_db_hz = *cn0_db_hz;
        set_propagation(candidate, spread(spread_id));
        // Compare complete stream word times. Scan longest first so equal
        // durations retain the longer dwell. Rolling holds keep their
        // existing checkpoint geometry.
        auto fallback_ms = p.fhss.dwell_ms;
        auto shortest_word = p.mean_word_seconds();
        // Keep the Auto policy tied to the displayed ratio for this
        // candidate's complete padded word. A bound is not a privacy test.
        for (auto it = fhss_dwells_ms.rbegin() + 1; it != fhss_dwells_ms.rend(); ++it) {
            p.fhss.dwell_ms = *it;
            if (p.guarded_hops() && !p.tones_per_hop()) break;
            const auto word = p.mean_word_seconds();
            if (word < shortest_word) {
                shortest_word = word;
                fallback_ms = *it;
            }
            if (p.word_samples(0) <= p.dwell_samples()) continue;
            candidate.profile = p;
            candidate.word_seconds = word;
            const auto estimate = estimate_data_observer(candidate);
            if (estimate && estimate->time_ratio > 1.) {
                profile = std::move(p);
                return;
            }
        }
        p.fhss.dwell_ms = fallback_ms;
    }
    profile = std::move(p);
}

double Interruption::surviving_fraction(double word, double tone) const {
    if (!(gap_seconds > 0.)) return 1.;
    // Four cycles still lost acquisition when a shortened opening,
    // missed activation and deep fade coincided. Spread even a lone
    // word over eight, still debiting a whole opening plus the phase
    // and switching losses. This does not increase relay duty cycle.
    if (word < std::max(2. * gap_seconds, 8. * period_seconds)) return 0.;
    double usable = word - gap_seconds - 2. * tone;
    if (period_seconds > 0.) {
        const double cycles = std::floor(word / period_seconds);
        const double tail = word - cycles * period_seconds;
        const double worst = (cycles - 1.) * on_seconds + std::max(0., tail - (period_seconds - on_seconds));
        // Discard one placement per possible switching edge. The two
        // loss cases are alternatives, not simultaneous predictions.
        usable = std::min(usable, worst - 2. * (cycles + 1.) * tone);
    }
    return std::max(0., std::floor(usable / tone) * tone / word);
}

double interruption_energy_limit(double uninterrupted_margin_db) {
    if (!(uninterrupted_margin_db > 0.)) return 0.;
    return -std::expm1(-uninterrupted_margin_db * (std::log(10.) / 10.)) / 3.;
}

std::string_view oscillator_environment_id(OscillatorEnvironment environment) {
    const auto value = std::ranges::find(environment_ids, environment, [](const auto& entry) { return entry.first; });
    if (value == environment_ids.end()) throw std::invalid_argument("Unknown Matrix oscillator environment.");
    return value->second;
}

OscillatorEnvironment parse_oscillator_environment(std::string_view id) {
    const auto value = std::ranges::find(environment_ids, id, [](const auto& entry) { return entry.second; });
    if (value == environment_ids.end()) throw std::invalid_argument("Unknown Matrix oscillator environment: " + std::string(id));
    return value->first;
}

OscillatorMotionEstimate estimate_oscillator_motion(const LinkInputs& inputs) {
    return oscillator_references(inputs).motion;
}

bool spread_compatible(const Profile& profile, std::string_view spread_id) {
    profile.validate();
    return compatible(profile, spread(spread_id));
}

Search plan_search_for_profile(const LinkInputs& inputs, const Profile& profile) {
    // A public caller may supply only the named mode. The resolved profile
    // carries the actual channels used by the transmitter and receiver.
    if (inputs.fhss.enabled() && inputs.fhss.shifts_hz.empty() && !profile.fhss.shifts_hz.empty()) {
        auto resolved = inputs;
        resolved.fhss.shifts_hz = profile.fhss.shifts_hz;
        return plan_search_for_profile(resolved, profile);
    }
    validate_input(inputs);
    profile.validate();
    if (inputs.wide_eme_capture && !profile.wide_eme_capture)
        throw std::invalid_argument("Matrix wide EME receive planning requires the wide EME waveform geometry.");
    if (profile.wide_eme_capture && (profile.cells_per_tone == wide_eme_coarse_hold) != inputs.wide_eme_coarse) {
        if (!inputs.wide_eme_capture && inputs.allow_automatic_eme_capture) {
            // The resolved short EME geometry carries the coarse-tuning
            // requirement even when the caller's declaration is Auto.
            auto coarse = inputs;
            coarse.wide_eme_capture = true;
            coarse.wide_eme_coarse = true;
            return plan_search_for_profile(coarse, profile);
        }
        throw std::invalid_argument("Matrix wide EME waveform does not match the tuned or untuned receive mode.");
    }
    if (profile.sub9()) {
        auto declaration = inputs;
        declaration.carrier_hz = profile.absolute_carrier_hz.value_or(profile.transmit_audio_center_hz() + inputs.shift_hz);
        const auto plan = plan_link_impl(declaration, profile, Waveform::sub9, profile.cells_per_tone);
        if (!plan.word_seconds) throw std::invalid_argument(plan.limit);
        return plan.search;
    }
    const auto channel = spread(inputs.spread);
    if (!compatible(profile, channel))
        throw std::invalid_argument("Matrix waveform is incompatible with the declared Doppler and delay.");
    const auto [baseband, motion, diffusion] = oscillator_references(inputs);
    const auto rf_clock_error = receive_rf_error(inputs, rf_motion(inputs, motion));
    const auto carrier_error = rf_clock_error + baseband.clock_error_ppm * 1.e-6 * maximum_audio_frequency(profile);
    const auto slew = carrier_slew_for_profile(inputs, profile, motion);
    if (profile.wide_offset_pool()) {
        if (profile.wide_eme_capture) validate_wide_eme_link(inputs, channel, slew);
        if (!slew && !inputs.experimental_daily_carrier)
            throw std::invalid_argument("Matrix wide carrier search needs an oscillator environment or measured carrier slew bound.");
        const auto dial_ppm = motion.if_radio ? motion.if_radio->ppm : motion.rf.ppm;
        const auto capture_error = wide_offset_carrier_error(profile, rf_clock_error, dial_ppm, baseband.clock_error_ppm);
        const auto search = wide_offset_search(profile, channel, capture_error, baseband.clock_error_ppm, inputs, slew);
        const auto available = inputs.transmit_dbm - inputs.path_loss_db - inputs.noise_dbm_hz +
            10. * std::log10(double(profile.block_samples()) / profile.iq_rate());
        std::optional<WideOffsetPowerResponse> power;
        auto quote = quote_rolling_profile(profile, channel, search, diffusion, available, inputs.reserve_db, power);
        if (!quote) throw std::invalid_argument("Matrix wide carrier search exceeds the bounded rolling motion or work budget.");
        return with_carrier_restart(profile, std::move(quote->search), inputs, quote->work_limit - quote->work.relative);
    }
    if (profile.coded_mfsk) {
        if (carrier_error > Profile::mfsk_max_side_bins * profile.mfsk_frequency_bin_hz() || inputs.drift_hz_per_second ||
            baseband.clock_error_ppm > 100.)
            throw std::invalid_argument("Matrix short MFSK exceeds the clock or carrier coverage.");
        Search search;
        if (inputs.interruption.minimum_word_seconds > 0.) search.reserve_satellite_calendars();
        // Preserve the spectral detector without buffering a multi-day IQ
        // recording solely for the optional per-tone phase display.
        search.keep_tone_scope = !profile.mfsk_spectral_history();
        search.clock_trial_ppm = upward_float_bound(baseband.clock_error_ppm);
        search.carrier_radius_hz = upward_float_bound(carrier_error);
        search.so131_jump_recovery = profile.so131_narrow;
        search.spread = carrier_error + channel.doppler_hz > profile.mfsk_frequency_bin_hz() / 2.;
        if (carrier_error > profile.mfsk_frequency_bin_hz() || inputs.carrier_slew_hz_per_second ||
            profile.so131_narrow) {
            // Cover the full radio error in each look, even if a retune
            // moves the carrier to the opposite edge of the passband.
            if (!slew || *slew > maximum_declared_carrier_slew_hz_per_second)
                throw std::invalid_argument("Guarded MFSK needs an oscillator environment or measured carrier slew bound.");
            search.spread = true;
            search.carrier_slew_hz_per_second = upward_float_bound(*slew);
            const auto coverage = unsigned(std::ceil(search.carrier_radius_hz / profile.mfsk_frequency_bin_hz()));
            // Keep the established aperture, sensitivity and work budget
            // for declarations already covered by the standard search.
            const auto limit = coverage <= Profile::mfsk_standard_side_bins ?
                Profile::mfsk_standard_side_bins : Profile::mfsk_max_side_bins;
            search.spread_bins = std::clamp(1u + coverage, 2u, limit);
            // The first guarded aperture used to skip directly from three
            // to seven bins. Five also cover this whole carrier interval.
            // Include the outer pair only if the extra signal outweighs
            // the additional noise and overlap with neighboring positions.
            if (coverage == 2 &&
                mfsk_wide_response(profile, search, 2, channel.doppler_hz, diffusion) >
                mfsk_wide_response(profile, search, 3, channel.doppler_hz, diffusion))
                search.spread_bins = 2;
            if (profile.so131_narrow) {
                // Keep the broad carrier aperture and add local windows to
                // the narrower alphabet. Charge all six searches below.
                const auto bin = profile.mfsk_frequency_bin_hz();
                const auto bias = unsigned(std::ceil(satellite::so131_max_bias_hz / bin));
                search.spread_bins = std::clamp(coverage + bias, Search::mfsk_local_bins(profile),
                                                Profile::mfsk_max_side_bins);
                if (search.mfsk_edge_bins(profile, true) * bin < search.carrier_radius_hz + satellite::so131_max_bias_hz)
                    throw std::invalid_argument("SO-131 receive windows do not cover the compensated carrier.");
                search.mfsk_offset_windows = true;
            }
            search.wide_offset_guard_hz = upward_float_bound(wide_offset_filter_guard_hz +
                std::max(channel.doppler_hz, search.mfsk_edge_bins(profile,true) * profile.mfsk_frequency_bin_hz() - search.carrier_radius_hz));
            if (!wide_offset_capture(profile, search).fits(profile))
                throw std::invalid_argument("Matrix MFSK exceeds the guarded SSB or I/Q passband.");
            if (inputs.fhss.enabled()) search.mfsk_fhss_doppler_hz = upward_float_bound(channel.doppler_hz);
        }
        search.mfsk_coherent_symbol = !profile.so131_narrow && coherent_mfsk(profile, search, channel.doppler_hz, diffusion);
        search.mfsk_section_doppler_hz = upward_float_bound(channel.doppler_hz);
        search.mfsk_section_phase_rad_sqrt_s = upward_float_bound(diffusion);
        search.mfsk_section_slew_hz_per_second = upward_float_bound(slew.value_or(0.));
        search.validate(profile.iq_rate());
        return search;
    }
    if (inputs.carrier_slew_hz_per_second)
        throw std::invalid_argument("Matrix rate-only carrier search requires a guarded rolling waveform.");
    // A later packed word may span a complete RF guard even when the
    // first word ends before the retune. Cover every launch phase.
    const auto word_seconds = static_cast<double>(profile.max_word_samples()) / profile.iq_rate();
    const auto residual_sweep = inputs.drift_hz_per_second * word_seconds / 4.;
    const auto radius = carrier_error + 2. * residual_sweep;
    if (radius > ordinary_carrier_limit_hz || residual_sweep > profile.bin_spacing_hz() / 2.)
        throw std::invalid_argument("Matrix waveform exceeds the receiver coverage for the declared oscillator and drift.");
    if (profile.long_tone_energy() && inputs.drift_hz_per_second)
        throw std::invalid_argument("Extended Matrix holds require the bounded trajectory search for carrier motion.");

    Search search;
    search.keep_tone_scope = true;
    search.carrier_radius_hz = static_cast<float>(std::max(profile.bin_spacing_hz() / 4., radius));
    search.spread_bins = std::clamp(static_cast<unsigned>(std::ceil(channel.doppler_hz / profile.bin_spacing_hz())), 1u, 16u);
    search.drift_trial_hz_per_second = static_cast<float>(inputs.drift_hz_per_second);
    if (profile.cells_per_tone == 1 || search.drift_trial_hz_per_second)
        search.clock_trial_ppm = static_cast<float>(baseband.clock_error_ppm);
    else search.clock_tolerance_ppm = static_cast<float>(baseband.clock_error_ppm);
    const auto motion_envelope = ordinary_carrier_envelope(profile, carrier_error,
        held_carrier_residual(profile, baseband.clock_error_ppm), slew, baseband.clock_error_ppm);
    if (!inputs.experimental_daily_carrier && !profile.long_tone_energy() && motion_envelope >= profile.bin_spacing_hz())
        throw std::invalid_argument("Matrix waveform cannot cover the carrier envelope for this oscillator environment.");
    if (profile.long_tone_energy()) {
        const auto diffuse_eligible = supports_long_diffuse_projection(profile.iq_rate(), channel,
            baseband.clock_error_ppm, carrier_error, inputs.drift_hz_per_second);
        if (profile.waveform == Waveform::standard) search.acquisition_energy_cutoff = long_acquisition_energy_cutoff;
        if ((profile.waveform != Waveform::standard || profile.cells_per_tone * profile.copies > legacy_max_long_tone_cells) &&
            !diffuse_eligible)
            throw std::invalid_argument("Wide-spacing and deepest Matrix holds require the stable-carrier projection.");
        if (diffuse_eligible) {
            use_long_diffuse_projection(search, channel, carrier_error, diffusion);
        } else if (inputs.experimental_daily_carrier) {
            search.long_carrier_wander_hz = static_cast<float>(carrier_error);
            const auto fixed_loss = stationary_motion_loss(profile, detail::declared_wander_fraction * carrier_error,
                held_carrier_residual(profile, baseband.clock_error_ppm));
            const auto projection_allowance = trajectory_projection_allowance(profile, rf_clock_error);
            const auto trajectory = fixed_loss > projection_allowance ? trajectory_work(profile, search) : TrajectoryWork{};
            if (!trajectory.paths || trajectory_motion_loss(profile, projection_allowance, trajectory.paths) >= fixed_loss)
                search.long_carrier_wander_hz = 0.f;
        } else if (motion_envelope >= profile.bin_spacing_hz()) {
            throw std::invalid_argument("Matrix long hold cannot cover the carrier envelope for this oscillator environment.");
        }
    }
    search.validate(profile.iq_rate());
    (void)search.tracking_radius_steps(profile);
    return with_carrier_restart(profile, std::move(search), inputs);
}

static LinkPlan plan_fixed_if(const LinkInputs& inputs, Profile profile, std::optional<Waveform> waveform,
                              std::vector<LinkPlan>& short_plans) {
    auto plan = plan_link_impl(inputs, profile, waveform, std::nullopt, &short_plans);
    if (plan.fits) return interleave_rolling_plan(std::move(plan), inputs);
    if (waveform || inputs.wide_eme_capture || profile.wide_audio_capture() ||
        !inputs.allow_automatic_eme_capture ||
        inputs.shift_hz == 0. || inputs.receive_tuned_rf_error_hz ||
        (inputs.carrier_hz && *inputs.carrier_hz < 9000.) || profile.position_pool != PositionPool::hf_wide_352)
        return plan;

    const bool eme_focused = inputs.spread == "eme-focused";
    // Auto can reuse the direct wide IF for the qualified CB-class reference
    // when the ordinary IF cannot cover its offset. Include the full tone
    // and filter guard in the resulting wide plan.
    if (!eme_focused && (inputs.shift_oscillator != "cb-ssb" || inputs.if_radio ||
                         plan.uncompensated_rf_error_hz <= wide_if_iq_edge_hz ||
                         plan.uncompensated_rf_error_hz >= wide_eme_iq_edge_hz))
        return plan;

    auto wide = inputs;
    wide.wide_eme_capture = true;
    auto wide_plan = plan_link_impl(wide, profile, std::nullopt, std::nullopt);
    if (wide_plan.fits || !eme_focused) return wide_plan;
    // Honor an independent IF declaration and leave the declared RF offset
    // intact when the residual bank could not shrink its search.
    if (inputs.if_radio || inputs.shift_oscillator == "baseband-clock" ||
        wide_plan.uncompensated_rf_error_hz <= wide_eme_coarse_residual_hz ||
        inputs.experimental_daily_carrier || inputs.oscillator_environment == OscillatorEnvironment::offset_only)
        return plan;

    wide.wide_eme_coarse = true;
    auto coarse_plan = plan_link_impl(wide, profile, std::nullopt, std::nullopt);
    if (coarse_plan.fits && coarse_plan.recommended_lead_in_repeats) return coarse_plan;
    if (coarse_plan.fits && coarse_plan.cn0_db_hz < tuning_scan_cn0_floor(inputs.reserve_db))
        plan.limit = "Matrix RF search needs more C/N0 for automatic tuning than for post-tuning DATA.";
    else if (coarse_plan.fits)
        plan.limit = "Matrix automatic EME tuning exceeds the time available in its bounded acquisition lead-in.";
    else if (coarse_plan.word_seconds > 0. && coarse_plan.margin_shortfall_db > 0.)
        return coarse_plan;
    return plan;
}

namespace {

// Compare actual dwell calendars. Compact words can share edges while
// rolling words retain their clock and lose samples at RF transitions.
double apply_dwell(LinkPlan& plan, const LinkInputs& inputs) {
    if (!inputs.fhss.enabled()) return 0.;
    auto& p = plan.profile;
    configure_fhss(p, inputs.fhss, plan.cn0_db_hz, inputs.spread);
    plan.word_seconds = p.mean_word_seconds();
    const auto watts = std::pow(10., (inputs.transmit_dbm - 30.) / 10.);
    plan.tx_joules_per_bit = watts * p.mean_tx_energy_samples() / p.iq_rate_hz() / 10.;
    double live = 1.;
    if (p.long_tone_energy()) {
        const auto dwells = 1 + (p.block_samples() - 1) / p.dwell_samples();
        live -= (2. * p.flat_offset() * dwells) / p.block_samples();
    } else {
        plan.search = plan_search_for_profile(inputs, p);
        // Guarded timing can change the affine search and UTC address count.
        const auto work = estimate_receive_work(p, plan.search, {});
        plan.estimated_receiver_work = work.relative;
        plan.estimated_word_scores_per_second = work.word_scores;
        // Two outer train tapers cost at most one ramp of amplitude.
        if (p.packed()) live -= p.ramp_samples() / p.data_energy_samples();
    }
    const auto loss = -20. * std::log10(live);
    plan.margin_db -= loss;
    plan.required_en0_db += loss;
    return loss;
}

constexpr double preferred_cost_ratio = 3.9810717055349722; // 6 dB target
constexpr double extended_cost_ratio = 7.943282347242816; // 9 dB for faster tones

constexpr bool within_preferred_cost(double duration, double energy, double reference_time, double reference_energy) {
    return duration <= preferred_cost_ratio * reference_time && energy <= preferred_cost_ratio * reference_energy;
}

static_assert(within_preferred_cost(3.98, 3.98, 1., 1.) && !within_preferred_cost(4., 1., 1., 1.) &&
              !within_preferred_cost(1., 4., 1., 1.));

bool preferred_fits(const LinkPlan& plan, const LinkPlan& reference, double reserve) {
    return plan.fits && plan.margin_db >= reserve &&
        within_preferred_cost(plan.word_seconds, plan.tx_joules_per_bit,
                              reference.word_seconds, reference.tx_joules_per_bit) &&
        plan.estimated_receiver_work <= std::max(short_compact_word_work_limit,
            comparable_receive_work * reference.estimated_receiver_work) &&
        reference_workspace(plan) <= 2 * reference_workspace(reference);
}

// For wider searches, adjacent tone windows overlap. Account for shared
// bins AND for the correlation between even and odd bins of the padded
// FFT. The scorer uses the variance over positions after removing the
// row mean, so its expected noise variance is Var(window) - Var(mean).
double mfsk_window_deviation(unsigned side, unsigned stride, unsigned positions, unsigned n) {
    const int width = 2 * int(side) + 1;
    const auto covariance = [&](int separation) {
        double sum = 0.;
        for (int d = 1 - width; d < width; ++d) {
            const int lag = std::abs(separation + d);
            if (lag && !(lag % 2)) continue;
            const double amplitude = lag ? 1. / (n * std::sin(std::numbers::pi * lag / (2 * n))) : 1.;
            sum += (width - std::abs(d)) * amplitude * amplitude;
        }
        return sum;
    };
    const auto variance = covariance(0);
    double mean = positions * variance;
    for (unsigned d = 1; d < positions; ++d)
        mean += 2. * (positions - d) * covariance(d * stride);
    return std::sqrt(variance - mean / (positions * positions));
}

// Minimum power over the declared envelope for the actual finite look.
// Apply the rectangular bin sum in the lag domain once, then scan its
// cosine series. A curvature bound covers offsets between samples.
double mfsk_wide_response(const Profile& p, const Search& search, unsigned side, double doppler_hz, double phase) {
    const auto n = p.mfsk_base_look_samples();
    constexpr auto pi = std::numbers::pi;
    const unsigned width = 2 * side + 1;
    const auto slew = search.carrier_slew_hz_per_second.value();
    const double step = p.mfsk_frequency_bin_hz() / 16.;
    std::array<double, 256> weights{};
    double allowance = 0.;
    for (unsigned lag = 1; lag < n; ++lag) {
        const double t = lag / p.iq_rate_hz();
        const double x = pi * doppler_hz * t;
        const double angle = pi * lag / (2 * n);
        weights[lag] = 2. * (n - lag) / (n * n) * std::exp(-.5 * (x * x + phase * phase * t)) *
            std::sin(width * angle) / std::sin(angle);
        const auto radians = 2. * pi * t;
        allowance += std::abs(weights[lag]) * (radians * radians * step * step / 8. +
            radians * slew * n / (2. * p.iq_rate_hz()));
    }
    double minimum = std::numeric_limits<double>::infinity();
    for (unsigned k = 0; k <= std::ceil(search.carrier_radius_hz / step); ++k) {
        const double c = std::cos(2. * pi * k * step / p.iq_rate_hz());
        double power = double(width) / n, before = 1., current = c;
        for (unsigned lag = 1; lag < n; ++lag) {
            power += weights[lag] * current;
            const auto next = 2. * c * current - before;
            before = current;
            current = next;
        }
        minimum = std::min(minimum, power);
    }
    // Parseval applies separately to the even and odd FFT bins. Bound
    // how many windows can use each bin of either parity. This also
    // covers a carrier at an inner tone, where mean subtraction costs most.
    const unsigned stride = unsigned(p.tone_spacing_hz() / p.mfsk_frequency_bin_hz());
    const auto mean = (std::ceil(2. * side / stride) + std::ceil(2. * (side + 1) / stride)) / p.position_count();
    return (minimum - allowance - mean) / mfsk_window_deviation(side, stride, p.position_count(), n);
}

// A cadence that protects a contiguous word can repeatedly put one
// interleaved lane inside a relay blackout. On the cycle circle, a tone
// is lost whenever its start falls within one tone of the off interval.
// Slide that expanded interval over the sorted starts, including wrap.
// All possible cycle phases are covered without stepping a time grid.
double periodic_interleave_survival(const Profile& p, const Interruption& relay) {
    const auto period = relay.period_seconds;
    const auto tone = tone_seconds(p);
    if (relay.on_seconds <= tone) return 0.;
    const auto tolerance = 16. * std::numeric_limits<double>::epsilon() *
        std::max(period, p.mfsk_history_span() / p.iq_rate_hz());
    const auto lost_span = period - relay.on_seconds + tone + tolerance;
    const auto count = p.tone_count();
    std::vector<double> phases(count);
    std::size_t lost = 0;
    // Short messages and the last group may use any smaller width.
    // The contiguous one-word bound is checked separately.
    const auto slots = std::size_t(std::ceil(relay.on_seconds / tone));
    for (unsigned depth = 2; depth <= p.mfsk_interleave_depth(); ++depth) {
        if (!p.mfsk_tail_width(depth)) continue;
        const auto extra = 1 + (slots + depth - 2) / depth;
        for (unsigned lane = 0; lane < depth; ++lane) {
            for (std::size_t i = 0; i < count; ++i)
                phases[i] = std::fmod(p.mfsk_interleaved_tone(lane, i, depth) * tone, period);
            std::ranges::sort(phases);
            std::size_t end = 0;
            for (std::size_t first = 0; first < count; ++first) {
                while (end < first + count &&
                       (end < count ? phases[end] : phases[end - count] + period) - phases[first] <= lost_span)
                    ++end;
                // At most one tone per stripe per lane. In the worst
                // alignment a missed opening touches two partial stripes
                // as well as all the fully covered stripes between them.
                lost = std::max(lost, end - first + extra);
                if (lost >= count) return 0.;
            }
        }
    }
    return double(count - lost) / count;
}

std::optional<LinkPlan> prefer_mfsk(LinkPlan& baseline, const LinkInputs& inputs, Profile p) {
    if (p.hopping || p.position_pool != PositionPool::hf_wide_352 || inputs.experimental_daily_carrier)
        return {};
    if (baseline.requires_automatic_tuning || baseline.profile.wide_audio_capture() ||
        inputs.wide_eme_capture || p.wide_audio_capture()) {
        baseline.preferred_rate_note = "Short MFSK requires ordinary SSB capture without automatic receiver tuning.";
        return {};
    }
    const auto references = oscillator_references(inputs);
    const auto rf = rf_motion(inputs, references.motion);
    const auto channel = spread(inputs.spread);
    p.coded_mfsk = true;
    p.fm_compact = inputs.fm_compact;
    // SO-131 uses an independent narrow direct-FSK alphabet. Compact FM-D
    // remains a distinct audio-sideband mode.
    p.so131_narrow = p.satellite_channel == SatelliteChannel::scheduled(101101);
    p.mfsk_message_words = inputs.mfsk_message_words;
    p.waveform = channel.doppler_hz <= 31.25 ? Waveform::mid_15_62 : Waveform::wide_125;
    p.cells_per_tone = 1;
    inputs.apply_channel(p);
    // Use the guarded SSB center only for an automatic dial. A rejected
    // rolling search may still contain its unconfigured initial geometry.
    const auto radius = receive_rf_error(inputs, rf) + references.baseband.clock_error_ppm * 1.e-6 *
        maximum_audio_frequency(p);
    if (!p.audio_carrier_hz && !p.nominal_shift_hz && (radius > ordinary_carrier_limit_hz ||
                                                       inputs.carrier_slew_hz_per_second)) {
        // The extreme negative tone is 62.5 Hz farther from center than
        // the positive edge. Move up 50 Hz for the widest guarded searches.
        p.nominal_shift_hz = wide_offset_nominal_shift_hz;
        const auto at_center = receive_rf_error(inputs, rf) + references.baseband.clock_error_ppm *
            1.e-6 * maximum_audio_frequency(p);
        if (at_center > Profile::mfsk_standard_side_bins * Profile::mfsk_bin_hz)
            p.nominal_shift_hz += 50;
    }
    const auto watts = std::pow(10., (inputs.transmit_dbm - 30.) / 10.);
    // The satellite bank charges the actual sum of its distinct calendars.
    // A long, deeply interleaved profile may use spare work from cheaper
    // calendars. Each one must still be feasible on its own.
    const auto work_limit = p.mfsk_page_search || inputs.interruption.minimum_word_seconds > 0. ?
        short_compact_word_work_limit : baseline.fits ? std::max(short_compact_word_work_limit,
        comparable_receive_work * baseline.estimated_receiver_work) : short_compact_word_work_limit;
    const bool preferred = baseline.fits && baseline.profile.fsk_rate_hz() >= 6.25;
    const bool console_page = p.address_mode == AddressMode::utc && !inputs.fhss.enabled() &&
        !inputs.allow_dense_mfsk && !inputs.mfsk_message_words;
    const bool hf_page = console_page && p.mfsk_page_search && inputs.mfsk_min_depth == 5 && inputs.hf_console();
    // A compact calendar is not an equivalent service for a full HF page.
    // Keep the complete work budget and price the actual workspace at
    // admission. Local RAM must never change the public calendar.
    const auto memory_limit = baseline.fits && !hf_page ?
        (p.mfsk_page_search ? 3u : 2u) * reference_workspace(baseline) :
        std::numeric_limits<std::uint64_t>::max();
    std::vector<LinkPlan> candidates;
    baseline.preferred_rate_note = "Short MFSK cannot meet the requested reserve within the supported symbol count.";
    const auto original = p;
    const auto first = p.waveform;
    for (const auto waveform : {first, Waveform::mid_15_31}) {
        // The denser path is currently qualified for stable, non-hopping
        // SSB channels. Preserve the established diffuse and FHSS choices.
        if (waveform == Waveform::mid_15_31 && (!inputs.allow_dense_mfsk || inputs.fhss.enabled() ||
            (channel.id != "none" && channel.id != "hf-best"))) continue;
        p = original;
        p.waveform = waveform;
        if (p.fm_compact && waveform == Waveform::wide_125) continue;
        if (radius > Profile::mfsk_max_side_bins * p.mfsk_frequency_bin_hz()) continue;
        if (!p.audio_carrier_hz && !p.nominal_shift_hz &&
            (radius > p.mfsk_frequency_bin_hz() || inputs.carrier_slew_hz_per_second))
            p.nominal_shift_hz = wide_offset_nominal_shift_hz;
        const auto preceding = candidates.size();
        const auto lengths = waveform == Waveform::mid_15_31 ?
            std::span<const unsigned>(Profile::mfsk_dense_lengths) : std::span<const unsigned>(Profile::mfsk_lengths);
        for (const auto length : lengths) {
            // The shared SO-50 WideIF tracker supports at most 64 ms
            // holds. A single longer alternative disables it for the
            // entire bank. Price only calendars it can actually follow.
            if (original.mfsk_sparse_utc && p.fm_compact &&
                length * p.mfsk_base_look_samples() > 512) continue;
            // Bridge the last coherent holds when 80 looks exceed the
            // blind search budget but 160 exceed the carrier tolerance.
            if ((length == 100 || length == 120) && !p.mfsk_page_search) continue;
            // Preserve the qualified shorter visits when they can carry
            // the full span. Longer holds are an escape for otherwise
            // unsearchable pages, never a reason to shorten the group.
            if (length > Profile::mfsk_regular_looks &&
                ((!p.mfsk_page_search && !p.mfsk_message_words) ||
                 ((length == 320 || length == 2560) && candidates.size() > preceding))) break;
            // Keep the preferred rates whenever one is viable. For an
            // extended page compare all holds. Lower slope and timing
            // costs can shorten the whole word despite a slower cadence.
            if (p.so131_narrow && length == 1 && inputs.interruption.minimum_word_seconds >= 20.)
                continue; // Leave room in the bank for the brief five-word calendar.
            if (length > 10 && candidates.size() > preceding && !inputs.interruption.minimum_word_seconds &&
                !p.mfsk_page_search) break;
            p.mfsk_looks = length;
            // Probe the ordinary one-copy geometry for carrier acquisition.
            // The sparse UTC grid requires a whole number of slots per word.
            p.mfsk_sparse_utc = false;
            p.mfsk_blind_limit = Profile::mfsk_max_depth;
            p.fhss = {};
            p.copies = 1;
            if (!p.mfsk_page_search && baseline.fits && p.fsk_rate_hz() < std::min(6.25, baseline.profile.fsk_rate_hz())) break;
            if (!compatible(p, channel)) continue;
            const auto minimum = inputs.interruption.minimum_word_seconds;
            constexpr unsigned max_copies = 256;
            unsigned first_copy_count = 1;
            if (minimum > 0.) {
                // Non-hopping coded words grow by exactly one full round
                // per copy. Skip unsuitable rates before quoting the bank.
                const auto round_seconds = p.mean_word_seconds();
                if (minimum > max_copies * round_seconds) continue;
                // Round down, then compare the actual calendar below so
                // floating-point division cannot skip an exact boundary.
                // Even a long message on a short pass needs interleaving.
                // One long look can meet the duration floor while leaving
                // each word vulnerable to a single contiguous outage.
                first_copy_count = std::max(2u, unsigned(minimum / round_seconds));
            }
            auto base = declared_link(inputs, p, channel, references, rf);
            try {
                base.search = plan_search_for_profile(inputs, p);
            } catch (const std::invalid_argument&) {
                // An extra lattice must not discard a valid established candidate.
                if (waveform == first) throw;
                break;
            }
            base.carrier_error_hz = base.search.carrier_radius_hz;
            if (base.search.wide_offset_guard_hz > 0) {
                const auto capture = wide_offset_capture(p, base.search);
                base.minimum_capture_audio_hz = capture.low_hz;
                base.maximum_capture_audio_hz = capture.high_hz;
            }
            const auto coherent = base.search.mfsk_coherent_symbol;
            // For a relay, compare the original all-offset score against
            // the native bank that also keeps five overlapping local scores.
            // The receiver keeps window zero for abrupt changes either way.
            // Quote a local score only if ONE window covers the entire word
            // at every possible midpoint and declared slew. Charge all six
            // trials to the threshold, workspace and complete work estimate.
            // After a frequency restart the segments can land in disjoint
            // local windows. Use the full-offset score for the entire quote,
            // including its noise, mean-subtraction and saturation costs.
            const bool compare = !inputs.interruption.frequency_restart &&
                (inputs.rf_reference_hz || p.so131_narrow) && !inputs.fhss.enabled() &&
                base.search.spread && base.search.spread_bins > Search::mfsk_inner_bins &&
                base.search.carrier_slew_hz_per_second && !coherent && p.address_mode == AddressMode::utc;
            for (const bool local : {false, true}) {
                if (local && !compare) break;
                // Keep the full score at RX, but never quote that score
                // alone for the SO-131 alphabet.
                if (p.so131_narrow && !local) continue;
                auto plan = compare && !local ? base : std::move(base);
                p.copies = 1;
                auto aperture = plan.search;
                double drift_room = 0.;
                if (local) {
                    const double bin = p.mfsk_frequency_bin_hz();
                    const auto side = aperture.spread_bins;
                    const double half_gap = .5 * Search::mfsk_center(side, 3) * bin;
                    const double edge = aperture.carrier_radius_hz - Search::mfsk_center(side, 5) * bin;
                    // At 500 Hz, charge the finite-look response all the
                    // way to the outer bin. Include the worst seam and
                    // the declared slew across the whole interleave.
                    const auto inner = Search::mfsk_local_bins(p);
                    const double bound = (inner - ((p.fm_half_khz() || p.so131_narrow) ? 0. : .5)) * bin;
                    drift_room = bound - std::max(half_gap, edge);
                    if (p.so131_narrow) drift_room -= satellite::so131_max_bias_hz;
                    if (drift_room < 0) break;
                    aperture.carrier_radius_hz = upward_float_bound(bound);
                    aperture.spread_bins = inner;
                    plan.search.mfsk_offset_windows = true;
                }
                const double response = aperture.spread_bins > 1 ?
                    mfsk_wide_response(p, aperture, aperture.spread_bins, plan.doppler_hz, references.phase_rad_sqrt_s) :
                    mfsk_narrow_response(p, coherent ? p.tone_samples() : p.mfsk_base_look_samples(),
                        plan.carrier_error_hz, plan.doppler_hz, references.phase_rad_sqrt_s, plan.search.spread);
                if (!(response > 0.)) continue;
                // Charge the actual shaping before admitting a calendar. Do
                // not switch the pulse when a later pass quote is marginal.
                plan.mfsk_glide_loss_db = -10. * std::log10(detail::mfsk_glide_power(p));
                // At high power the desired signal itself contributes to the
                // row variance. With k of P positions illuminated, the squared
                // score of N uniform placements saturates near N*(P-k)/k.
                // Allow a factor of two for the second moment of diffuse power.
                const auto side = aperture.spread ? aperture.spread_bins : 0u;
                const double illuminated = 1. + std::floor(2. * side * p.mfsk_frequency_bin_hz() / p.tone_spacing_hz());
                if (illuminated >= p.position_count()) continue;
                // The FHSS dwell is configured only after the initial margin
                // check. Hopped DATA always uses one layout.
                // A one-copy fixed-frequency profile now also searches
                // striped groups. Quote the actual single-layout FHSS grid.
                const auto single_cutoff = [&] {
                    auto hopped = p;
                    hopped.fhss.mode = inputs.fhss.mode;
                    return plan.search.energy_cutoff_for(hopped, true);
                }();
                // Establish the shortest viable cadence with the compact
                // public search. Then widen that SAME candidate as far as
                // the declared link allows. Cost, worst slip, clock trials,
                // swept relay loss and slew exposure all grow monotonically
                // with the set of widths. Keep the last passing quote.
                unsigned next_copy = first_copy_count, accepted = 0, upper = 0, previous_upper = 0;
                while (accepted ? accepted + 1 < upper : next_copy <= max_copies) {
                    if (accepted) {
                        p.mfsk_blind_limit = (accepted + upper) / 2;
                        previous_upper = upper;
                        upper = p.mfsk_blind_limit; // tighten on any failed check
                    } else {
                        p.copies = next_copy++;
                        const auto compact = length <= 2 ? std::clamp(p.copies, 4u, 7u) :
                            length == 10 && p.copies >= 25 ? 4u : 7u;
                        // The 16-position alphabets may need
                        // all six moving-carrier windows. Price a complete
                        // five-word page first, then expand only with spare
                        // bank capacity. Never price seven as a prerequisite.
                        p.mfsk_blind_limit = p.so131_narrow ? std::max(2u, inputs.mfsk_min_depth) :
                            inputs.fm_compact ? std::max(5u, inputs.mfsk_min_depth) :
                            p.mfsk_page_search ? inputs.mfsk_min_depth :
                            std::max(inputs.mfsk_min_depth, compact);
                        // A public pass calendar can dedicate a search to a
                        // short page. Price only its declared layouts, before
                        // evaluating clock trials, thresholds and fade losses.
                        if (original.mfsk_sparse_utc) {
                            p.mfsk_sparse_utc = true;
                            if (p.utc_slot() % Profile::sparse_opening_period != std::chrono::nanoseconds::zero())
                                continue;
                            p.mfsk_blind_limit = inputs.mfsk_min_depth;
                        }
                    }
                    if (p.tone_count() > p.mfsk_word_limit() / p.tone_samples() ||
                        ((p.mfsk_page_search || p.mfsk_message_words) && p.tone_count() >
                            p.mfsk_span_limit() / p.tone_samples() / (p.mfsk_message_words ? p.mfsk_message_words : 5)))
                        break;
                    if (minimum > 0. && p.mean_word_seconds() < minimum) continue;
                    if (console_page && p.utc_opening_period() > max_automatic_utc_opening_period) continue;
                    if (p.mfsk_interleave_depth() < inputs.mfsk_min_depth) continue;
                    if (!p.mfsk_clock_grid_fits(plan.search.clock_trial_ppm)) {
                        baseline.preferred_rate_note = "MFSK span exceeds the supported clock grid.";
                        break;
                    }
                    // When the copy count crosses a layout boundary the
                    // acquisition trial count and observation span change.
                    auto cutoff = inputs.fhss.enabled() ? single_cutoff : plan.search.energy_cutoff_for(p, true);
                    if (p.mfsk_message_words) cutoff = std::max(cutoff, plan.search.energy_cutoff_for(p, false));
                    const auto minimum_tones = (channel.doppler_hz ? 2. : 1.) * cutoff * cutoff *
                        illuminated / (p.position_count() - illuminated);
                    plan.mfsk_minimum_tones = minimum_tones;
                    if (local && .5 * *aperture.carrier_slew_hz_per_second * p.mfsk_history_span() /
                        (p.iq_rate_hz() * (1. - aperture.clock_trial_ppm * 1.e-6)) > drift_room) {
                        if (p.mfsk_interleave_depth() > 1) continue;
                        break;
                    }
                    if (p.tone_count() <= minimum_tones) continue;
                    const auto active = p.tone_count() * tone_seconds(p);
                    // Even a single word must span the design fade or eight cycles.
                    auto retained = inputs.interruption.surviving_fraction(active, tone_seconds(p));
                    if (retained * p.tone_count() <= minimum_tones) continue;
                    // Skip even ideally insufficient candidates before constructing
                    // the RF list and running the Auto dwell observer comparison.
                    const auto looks = double(p.tone_count()) * (coherent ? 1 : length);
                    plan.block_en0_db = plan.cn0_db_hz + 10. * std::log10(active);
                    // Solving S / sqrt(1 + (S / saturation)^2) >= cutoff
                    // charges the signal's contribution even below saturation.
                    const auto required = mfsk_required(cutoff, looks);
                    const auto continuous = 10. * std::log10(required / response) -
                        5. * std::log10(1. - minimum_tones / p.tone_count());
                    // Lost rows still add noise. Retain the full look count
                    // and price saturation using only surviving placements.
                    const auto required_with_loss = [&](double fraction) {
                        return fraction == 1. ? continuous :
                            10. * std::log10(required / (response * fraction)) -
                            5. * std::log10(1. - minimum_tones / (fraction * p.tone_count()));
                    };
                    auto ideal = required_with_loss(retained);
                    if (plan.block_en0_db - ideal < inputs.reserve_db) continue;
                    try {
                        if (inputs.fhss.enabled()) configure_fhss(p, inputs.fhss, plan.cn0_db_hz, inputs.spread);
                        p.validate();
                    } catch (const std::invalid_argument& error) {
                        baseline.preferred_rate_note = std::string("Short MFSK unavailable. ") + error.what();
                        break;
                    }
                    const double ppm = plan.search.clock_trial_ppm;
                    // An intermediate width can be the longest still using
                    // one slope and have more residual slip than either end.
                    double slip = 0.;
                    for (unsigned depth = 1; depth <= p.mfsk_interleave_depth(); ++depth) {
                        if (!p.mfsk_tail_width(depth)) continue;
                        const auto slopes = p.mfsk_slopes_for(ppm, depth);
                        const auto residual = slopes == 1 ? ppm : ppm / (slopes - 1.);
                        slip = std::max(slip, .5 * p.max_word_samples() * depth * residual / (1.e6 - ppm));
                    }
                    // A virtual opening can round twice, once for the
                    // missing interval and once for each tone placement.
                    const auto lost = slip + .5 * p.acquisition_step_samples() +
                        (p.mfsk_spectral_history() ? 1. : .5) * p.mfsk_history_step() +
                        p.iq_rate_hz() * plan.delay_ms / 1000.;
                    const auto support = 1. - lost / p.tone_samples() -
                        (p.packed() ? p.ramp_samples() / p.data_energy_samples() : 0.);
                    if (!(support > 0.)) continue;
                    // A partial coherent look loses amplitude before squaring.
                    // Other disjoint looks still contribute their full exposure.
                    const auto partial = std::fmod((1. - support) * length, 1.);
                    const double gain = coherent ? support * support :
                        support - partial * (1. - partial) / length;
                    plan.required_en0_db = ideal - 10. * std::log10(gain) + plan.mfsk_glide_loss_db;
                    plan.margin_db = plan.block_en0_db - plan.required_en0_db;
                    if (plan.margin_db < inputs.reserve_db) continue;
                    plan.profile = p;
                    const auto work = estimate_receive_work(p, plan.search, {});
                    // Most pass calendars get one share. At the bottom
                    // of the gap-limited ladder a further halving cannot
                    // cover the design gap twice. Let that long-message
                    // calendar use up to two thirds, reserving a third
                    // for the slower alternatives. The bank must still
                    // admit every simultaneous search against one total.
                    const auto expansion_limit = minimum == 0. ? short_compact_word_work_limit :
                        minimum < 4. * inputs.interruption.gap_seconds ? 2. / 3. : 1. / satellite_calendar_limit;
                    const auto limit = accepted ? std::min(work_limit, expansion_limit) : work_limit;
                    if (work.relative > limit || reference_workspace(plan) > memory_limit) {
                        baseline.preferred_rate_note = "Short MFSK exceeds the receiver work or workspace budget.";
                        // UTC address counts can drop, and a longer word may
                        // fit fewer layouts in the history budget. Requote
                        // each width transition before doing a phase sweep.
                        if (inputs.fhss.enabled() && p.copies >= 10) break;
                        continue;
                    }
                    // Only pay for the exact all-phase sweep on an otherwise
                    // viable candidate. An isolated gap cannot erase more
                    // placements after spreading them across several words.
                    if (inputs.interruption.period_seconds > 0. && p.mfsk_interleave_depth() > 1) {
                        retained = std::min(retained, periodic_interleave_survival(p, inputs.interruption));
                        if (retained * p.tone_count() <= minimum_tones) continue;
                        ideal = required_with_loss(retained);
                        plan.required_en0_db = ideal - 10. * std::log10(gain) + plan.mfsk_glide_loss_db;
                        plan.margin_db = plan.block_en0_db - plan.required_en0_db;
                        if (plan.margin_db < inputs.reserve_db) continue;
                    }
                    if (retained < 1.) {
                        plan.uninterrupted_margin_db = plan.margin_db + (ideal - continuous);
                        plan.modeled_outage_fraction = 1. - retained;
                    }
                    plan.word_seconds = p.mean_word_seconds();
                    plan.tx_joules_per_bit = watts * p.mean_tx_energy_samples() / p.iq_rate_hz() / 10.;
                    plan.estimated_receiver_work = work.relative;
                    plan.estimated_word_scores_per_second = work.word_scores;
                    if (baseline.fits) {
                        const auto cost = std::max(plan.word_seconds / baseline.word_seconds,
                            plan.tx_joules_per_bit / baseline.tx_joules_per_bit);
                        if (!hf_page && (cost > extended_cost_ratio || (cost > preferred_cost_ratio &&
                            p.fsk_rate_hz() < 2. * baseline.profile.fsk_rate_hz()))) {
                            baseline.preferred_rate_note = "Short MFSK would exceed the DATA time or energy budget.";
                            break;
                        }
                        // A rate preference must not veto an equally fast
                        // striped page. Full HF pages take precedence even
                        // when shorter unprotected schedules are available.
                        if (!hf_page && preferred && cost >= 1. && (!console_page || cost > 2. ||
                            (cost > 1. && p.mfsk_interleave_depth() < 5))) break;
                        if (cost > preferred_cost_ratio)
                            plan.preferred_rate_note = cost > extended_cost_ratio ?
                                "Five-word HF interleaving exceeds the usual 9 dB time and energy allowance." :
                                "Shorter tones exceed the 6 dB goal but fit the 9 dB time and energy allowance.";
                    } else {
                        plan.preferred_rate_note = "No viable reference waveform for a DATA time and energy comparison.";
                    }
                    plan.fits = true;
                    if (!accepted) {
                        candidates.push_back(plan);
                        // Without a public duration, satellite path
                        // quotes vary during the pass. Keep the compact
                        // calendar independent of spare link margin. This
                        // also preserves the acquisition threshold through
                        // a relay dropout followed by a frequency jump.
                        if (p.mfsk_message_words || p.mfsk_page_search || p.mfsk_sparse_utc || p.fhss.enabled() ||
                            (inputs.allow_dense_mfsk && minimum == 0.) ||
                            work.relative >= expansion_limit) break;
                        p.mfsk_blind_limit = Profile::mfsk_max_depth;
                        upper = p.mfsk_interleave_depth() + 1;
                    } else {
                        candidates.back() = plan;
                        upper = previous_upper;
                    }
                    accepted = candidates.back().profile.mfsk_interleave_depth();
                }
            }
        }
    }
    if (candidates.empty()) return {};
    if (p.mfsk_page_search) {
        // Retain shorter tone visits for fade diversity whenever close
        // to the fastest whole page. Every candidate covers all requested widths.
        const auto& fastest = *std::ranges::min_element(candidates, {}, &LinkPlan::word_seconds);
        return *std::ranges::min_element(candidates, {}, [&fastest](const LinkPlan& plan) {
            // If faster visits more than double the receiver work, allow
            // only half the usual airtime premium for that extra diversity.
            const double allowance = plan.estimated_receiver_work > 2. * fastest.estimated_receiver_work ? 1.05 : 1.10;
            return std::tuple{plan.word_seconds > fastest.word_seconds * allowance, -plan.profile.fsk_rate_hz(),
                              plan.word_seconds, plan.estimated_receiver_work};
        });
    }
    if (inputs.interruption.minimum_word_seconds > 0.) {
        // Adjacent holds can yield essentially the same on-air duration
        // with very different start grids and group depths. Preserve the
        // best spreading before economizing on simultaneous RX work.
        const double shortest = std::ranges::min_element(candidates, {}, &LinkPlan::word_seconds)->word_seconds;
        const bool last = inputs.interruption.minimum_word_seconds < 4. * inputs.interruption.gap_seconds;
        return *std::ranges::min_element(candidates, {}, [shortest,last](const LinkPlan& plan) {
            const auto depth = plan.profile.mfsk_interleave_depth();
            // At the last gap-limited rate no faster calendar can cover
            // the rest of the train. Prefer wider qualified layouts here.
            const auto width = last && plan.estimated_receiver_work <= 2. / 3. ? depth : 1u;
            // For equivalent pass calendars prefer the lower, more efficient
            // sideband when it fits the same receiver allocation. Long
            // interleaves still need the wider grid for frequency motion.
            return std::tuple{plan.word_seconds > std::max(shortest * 1.10, shortest + .512001),
                              depth == 1, -int(width), !plan.profile.fm_half_khz(),
                              plan.profile.so131_narrow && plan.profile.waveform != Waveform::mid_15_31,
                              plan.estimated_receiver_work, plan.word_seconds};
        });
    }
    // Prefer a striped calendar within one tenth of the shortest
    // airtime. All candidates already satisfy the receiver-work, energy
    // and workspace bounds. Avoid trading a large rate loss for width.
    const double shortest = std::ranges::min_element(candidates, {}, &LinkPlan::word_seconds)->word_seconds;
    // Satellite calendars already declare their page requirement with
    // mfsk_min_depth. Don't re-rank their fixed common waveform locally.
    const bool prefer_page = !inputs.allow_dense_mfsk;
    return *std::ranges::min_element(candidates, {}, [shortest, prefer_page](const LinkPlan& plan) {
        const auto depth = plan.profile.mfsk_interleave_depth();
        return std::tuple{plan.word_seconds > shortest * 1.10, prefer_page && depth < 5, depth == 1,
                          plan.word_seconds, plan.tx_joules_per_bit};
    });
}

// If coded MFSK cannot buy shorter symbols, try more keyed rounds of
// the selected rolling word. Its sample count, projection history, grid,
// clock tolerance and fixed-carrier motion allowance stay unchanged.
LinkPlan shorten_rolling_visits(LinkPlan baseline, const LinkInputs& inputs) {
    const auto& original = baseline.profile;
    if (!original.long_tone_energy() || original.wide_offset_pool() ||
        baseline.search.carrier_restart_bins || baseline.search.long_carrier_wander_hz ||
        inputs.experimental_daily_carrier)
        return baseline;
    const auto total = original.copies * original.cells_per_tone;
    const auto channel = spread(inputs.spread);
    const auto diffuse = baseline.search.long_diffuse_projection ?
        std::optional{diffuse_plan(original, baseline.search)} : std::nullopt;
    const auto workspace_limit = 2 * reference_workspace(baseline);
    auto best = baseline;
    for (auto visits = max_ordinary_rolling_visits; visits > std::max(4u, original.copies); --visits) {
        if (total % visits || !valid_long_tone_hold(visits, total / visits, original.iq_rate())) continue;
        auto candidate = baseline;
        auto& p = candidate.profile;
        p.copies = visits;
        p.cells_per_tone = total / visits;
        p.fhss = {};
        if (!compatible(p, channel)) continue;
        auto tracking = candidate.search;
        tracking.quiet_slots = 2;
        try {
            (void)tracking.tracking_radius_steps(p);
        } catch (const Error&) {
            continue; // Preserve the full two-quiet-slot tracking window.
        }
        candidate.required_en0_db = held_energy_target(p, channel, baseline.declared_clock_error_ppm,
            candidate.search, diffuse ? &*diffuse : nullptr) + baseline.oscillator_motion_loss_db +
            (diffuse ? 0. : phase_diffusion_loss(p, baseline.declared_oscillators.phase_rad_sqrt_s));
        candidate.margin_db = candidate.block_en0_db - candidate.required_en0_db;
        if (!std::isfinite(candidate.margin_db) ||
            (baseline.fits ? candidate.margin_db < inputs.reserve_db : candidate.margin_db <= best.margin_db)) continue;
        const auto work = estimate_receive_work(p, candidate.search, {});
        if (work.relative > max_long_interleaved_work || reference_workspace(candidate) > workspace_limit) continue;
        candidate.estimated_receiver_work = work.relative;
        candidate.estimated_word_scores_per_second = work.word_scores;
        // A rejected IF quote has yet to pass through the RF calendar.
        if (original.fhss.enabled()) apply_dwell(candidate, inputs);
        if (candidate.word_seconds > baseline.word_seconds || candidate.tx_joules_per_bit > baseline.tx_joules_per_bit)
            continue;
        candidate.fits = candidate.margin_db >= inputs.reserve_db;
        if (candidate.fits) return candidate;
        if (!baseline.fits) best = std::move(candidate);
    }
    return best;
}

LinkPlan prefer_cell_rate(LinkPlan baseline, const LinkInputs& inputs, Profile configured,
                          std::vector<LinkPlan>& short_plans) {
    if (baseline.profile.sub9() || (inputs.carrier_hz && *inputs.carrier_hz < 9000.)) return baseline;
    if (!baseline.fits || baseline.profile.cells_per_tone != 1) {
        std::vector<LinkPlan> eligible;
        for (auto& plan : short_plans) {
            try {
                apply_dwell(plan, inputs);
                if (preferred_fits(plan, baseline, inputs.reserve_db)) eligible.push_back(std::move(plan));
            } catch (const std::invalid_argument&) {
                // Some lattices cannot accommodate the selected dwell.
            }
        }
        if (!eligible.empty()) baseline = std::move(select_ordinary_plan(eligible));
    }
    const bool page_eligible = !inputs.allow_dense_mfsk && !inputs.fhss.enabled() &&
        configured.address_mode == AddressMode::utc && !configured.hopping &&
        configured.position_pool == PositionPool::hf_wide_352 && !inputs.experimental_daily_carrier &&
        !inputs.wide_eme_capture && !configured.wide_audio_capture() &&
        !baseline.requires_automatic_tuning && !baseline.profile.wide_audio_capture();
    if (!page_eligible && baseline.fits && baseline.profile.fsk_rate_hz() >= 62.5 && baseline.profile.copies == 1)
        return baseline;
    try {
        auto coded = prefer_mfsk(baseline, inputs, configured);
        auto& compact = coded ? *coded : baseline;
        if (page_eligible && compact.profile.mfsk_interleave_depth() < 5) {
            // Requote even when a preferred ordinary waveform beat the
            // initial coded search. On very deep links a whole page may
            // exceed the clock grid. Try the widest shorter span before
            // falling back to an unstriped word. Never truncate slopes.
            configured.mfsk_page_search = true;
            auto page = inputs;
            const auto hf = inputs.hf_console();
            for (unsigned width = 5; width > compact.profile.mfsk_interleave_depth(); --width) {
                page.mfsk_min_depth = width;
                auto reference = baseline;
                const bool full_hf = hf && width == 5;
                try {
                    const auto eligible = [&](const std::optional<LinkPlan>& full) {
                        return full && (full_hf || !compact.fits || (full->word_seconds <= 2. * compact.word_seconds &&
                            full->tx_joules_per_bit <= 2. * compact.tx_joules_per_bit));
                    };
                    auto full = prefer_mfsk(reference, page, configured);
                    if (full_hf && (!full || !full->search.mfsk_coherent_symbol) &&
                        !inputs.carrier_hz && !configured.nominal_shift_hz &&
                        !configured.audio_carrier_hz && compact.search.carrier_radius_hz < 1.) {
                        // A disciplined RF reference can leave the free-running
                        // audio clock as the main limit on coherent accumulation.
                        // At 1,400 Hz the lowest DATA tone is still 400 Hz.
                        // Requote every bound before accepting this Auto center.
                        auto lower = configured;
                        lower.nominal_shift_hz = 1400 - grid_center_hz;
                        reference = baseline;
                        try {
                            auto alternate = prefer_mfsk(reference, page, lower);
                            if (alternate && (!full || (alternate->search.mfsk_coherent_symbol &&
                                alternate->word_seconds < full->word_seconds)))
                                full = std::move(alternate);
                        } catch (const std::invalid_argument&) {
                            // A tuning constraint on the alternative must
                            // not discard a viable page at the normal center.
                        }
                    }
                    if (eligible(full)) {
                        if (full_hf && compact.fits && full->word_seconds > 2. * compact.word_seconds)
                            full->preferred_rate_note = "Five-word HF interleaving uses " +
                                std::to_string(unsigned(std::floor(full->word_seconds / compact.word_seconds))) +
                                "× or more of the compact airtime.";
                        compact = std::move(*full);
                        break;
                    }
                } catch (const std::invalid_argument&) {
                    // The next smaller span may still fit the complete grid.
                    continue;
                }
            }
            if (compact.fits && compact.profile.mfsk_interleave_depth() < 5) {
                compact.preferred_rate_note = "50-bit interleaving unavailable within the link, clock, "
                    "airtime and receiver limits. Auto uses up to " +
                    std::to_string(compact.profile.mfsk_interleave_depth()) + " word(s) per group.";
            }
            return compact;
        }
        if (coded) return *coded;
    } catch (const std::invalid_argument& error) {
        baseline.preferred_rate_note = std::string("Short MFSK unavailable. ") + error.what();
    }
    if (baseline.fits && baseline.profile.fsk_rate_hz() >= 6.25) baseline.preferred_rate_note.clear();
    return baseline;
}

} // namespace

static LinkPlan plan_link_once(const LinkInputs& inputs, Profile profile, std::optional<Waveform> waveform) {
    const bool so131_channel = profile.satellite_channel == SatelliteChannel::scheduled(101101);
    profile.fhss = {};
    profile.coded_mfsk = false;
    profile.fm_compact = false;
    profile.so131_narrow = false;
    profile.mfsk_message_words = 0;
    profile.mfsk_page_search = false;
    profile.mfsk_looks = 10;
    std::vector<LinkPlan> short_plans;
    const bool sparse = std::exchange(profile.mfsk_sparse_utc, false);
    auto plan = plan_fixed_if(inputs, profile, waveform, short_plans);
    profile.mfsk_sparse_utc = sparse;
    if (inputs.fm_compact || inputs.mfsk_message_words || inputs.mfsk_min_depth > 1 ||
        inputs.interruption.gap_seconds > 0. || inputs.interruption.minimum_word_seconds > 0. ||
        so131_channel) {
        // An uninterrupted winner is not an eligible airtime or workspace
        // reference. Use the ordinary no-baseline MFSK work limit and
        // never fall back to an unprotected short word.
        plan.fits = false;
        plan.margin_shortfall_db = 0.;
        try {
            if (auto candidate = prefer_mfsk(plan, inputs, profile)) return *candidate;
            // A caller asking explicitly for a minimum must also be
            // able to reach a suitable extended blind layout. Preserve
            // wider ordinary winners and the separate satellite bank.
            if (inputs.mfsk_min_depth > 1 && inputs.mfsk_min_depth <= 5 &&
                !inputs.mfsk_message_words && !inputs.allow_dense_mfsk && !inputs.fhss.enabled() &&
                inputs.interruption == Interruption{} && profile.address_mode == AddressMode::utc) {
                profile.mfsk_page_search = true;
                if (auto extended = prefer_mfsk(plan, inputs, profile)) return *extended;
            }
        } catch (const std::invalid_argument& error) {
            // A valid converter declaration can exceed the guarded
            // passband of the preferred MFSK candidate. Return a failed
            // quote so an optional preference can be repriced without
            // relaxing the receiver aperture or the declared RF error.
            plan.limit = std::string("Coded MFSK unavailable. ") + error.what();
            return plan;
        }
        if (so131_channel) {
            plan.fits = false;
            plan.margin_shortfall_db = std::max(0., inputs.reserve_db - plan.margin_db);
            plan.limit = "SO-131 narrow direct-FSK plan exceeds the selected link or receiver budget.";
            return plan;
        }
        plan.limit = "No coded MFSK word fits the interruption, receiver and margin limits.";
        return plan;
    }
    if (inputs.fhss.enabled() && plan.fits) {
        try {
            double allowed_loss = 0.;
            for (;;) {
                const auto loss = apply_dwell(plan, inputs);
                if (plan.margin_db >= inputs.reserve_db) break;
                if (loss <= allowed_loss || !std::isfinite(loss)) {
                    plan.fits = false;
                    plan.limit = "Matrix FHSS quiet edges exceed the rolling link reserve.";
                    break;
                }
                auto adjusted = inputs;
                adjusted.reserve_db += (allowed_loss = std::ceil(loss * 10.) / 10.);
                plan = plan_fixed_if(adjusted, profile, waveform, short_plans);
                if (!plan.fits) break;
            }
        } catch (const std::exception& error) {
            plan.fits = false;
            plan.limit = error.what();
        }
    }
    if (waveform) return plan;
    plan = prefer_cell_rate(std::move(plan), inputs, profile, short_plans);
    if (!plan.fits) return plan;
    return shorten_rolling_visits(std::move(plan), inputs);
}

LinkPlan plan_link(const LinkInputs& inputs, Profile profile, std::optional<Waveform> waveform) {
    if (inputs.fm_compact && (waveform || inputs.fhss.enabled() || profile.fhss.enabled() ||
        profile.hopping || profile.address_mode != AddressMode::utc))
        throw std::invalid_argument("Compact FM-D requires Auto waveform, UTC and fixed RF.");
    if (!inputs.mfsk_min_depth || inputs.mfsk_min_depth > Profile::mfsk_max_depth)
        throw std::invalid_argument("Invalid minimum Matrix interleaving depth.");
    if (inputs.mfsk_message_words && (inputs.mfsk_message_words < 2 ||
        inputs.mfsk_message_words > Profile::mfsk_max_message_words || waveform ||
        inputs.fhss.enabled() || profile.fhss.enabled() || profile.hopping))
        throw std::invalid_argument("An agreed Matrix span requires Auto waveform, fixed RF and 2–1024 DATA words.");
    const auto [gap, period, on, minimum, frequency_restart] = inputs.interruption;
    if (profile.mfsk_sparse_utc) {
        const bool periodic = !inputs.fm_compact && period > 0. && inputs.mfsk_min_depth == 2;
        const bool so50 = inputs.fm_compact && profile.satellite_channel == SatelliteChannel::scheduled(27607) &&
            period == 0. && gap > 0. && inputs.mfsk_min_depth == 1;
        const bool so131 = !inputs.fm_compact && profile.satellite_channel == SatelliteChannel::scheduled(101101) &&
            period == 0. && inputs.mfsk_min_depth == 2;
        if (!(minimum > 0.) || inputs.mfsk_message_words || !(periodic || so50 || so131))
            throw std::invalid_argument("Invalid sparse Matrix UTC relay search.");
    }
    if (inputs.interruption != Interruption{} &&
        (!(minimum >= 0. && minimum <= 1800.) ||
         !(gap >= 0. && gap <= 86400.) ||
         (frequency_restart && (!(gap > 0.) || period != 0.)) ||
         !((period == 0. && on == 0.) || (gap > 0. && period > on && on > 0. && period <= 86400.)) ||
         (minimum > 0. && (profile.hopping || profile.fhss.enabled())) ||
         waveform || inputs.fhss.enabled() || profile.address_mode != AddressMode::utc))
        throw std::invalid_argument("Invalid Matrix interruption or incompatible waveform");
    if (inputs.fhss.mode != FhssMode::fcc && inputs.fhss.mode != FhssMode::eu)
        return plan_link_once(inputs, profile, waveform);

    // The illustrative list depends on the selected waveform bandwidth.
    // Quote again with its actual converter envelope when geometry changes.
    // The private list affects only oscillator bounds. configure_fhss still
    // generates the named channels and preserves their keyed order.
    auto resolved = inputs;
    resolved.fhss.shifts_hz.clear();
    for (;;) {
        auto plan = plan_link_once(resolved, profile, waveform);
        if (!plan.profile.fhss.enabled()) return plan;
        auto actual = inputs;
        actual.fhss.shifts_hz = plan.profile.fhss.shifts_hz;
        const auto shift = oscillator_shift(actual);
        const auto quoted = oscillator_shift(resolved);
        if (std::abs(shift) <= std::abs(quoted)) {
            if (shift == quoted) return plan;
            // A narrower generated set can follow a change of geometry.
            // The quote used the wider bound. Publish the actual search and
            // oscillator declaration for the selected list.
            const auto channel = spread(actual.spread);
            const auto refs = oscillator_references(actual);
            const auto declaration = declared_link(actual, plan.profile, channel, refs, rf_motion(actual, refs.motion));
            plan.declared_oscillators = declaration.declared_oscillators;
            plan.declared_clock_error_ppm = declaration.declared_clock_error_ppm;
            plan.uncompensated_rf_error_hz = declaration.uncompensated_rf_error_hz;
            plan.search = plan_search_for_profile(actual, plan.profile);
            return plan;
        }
        // Only increase the quoted envelope. The list depends on a finite
        // set of waveform bandwidths, so this also resolves geometry cycles.
        resolved.fhss.shifts_hz = actual.fhss.shifts_hz;
    }
}

void LinkInputs::apply_channel(Profile& profile) const {
    profile.audio_carrier_hz = carrier_hz ? std::optional{*carrier_hz - shift_hz} : std::nullopt;
    // Subtracting a negative shift and adding it back can move a carrier
    // by one ULP across a channel midpoint (e.g. 8125.015 Hz at -100 Hz).
    profile.absolute_carrier_hz = carrier_hz;
    profile.rf_shift_hz = nominal_rf_shift_hz.value_or(shift_hz);
    profile.fec_channel = fec_channel.value_or(profile.fec_channel);
}

namespace {

LinkPlan plan_link_impl(const LinkInputs& inputs, Profile profile, std::optional<Waveform> waveform,
                        std::optional<unsigned> sub9_hold, std::vector<LinkPlan>* short_plans) {
    validate_input(inputs);

    const bool sub9_carrier = inputs.carrier_hz && *inputs.carrier_hz < 9000.;
    const bool sub9 = waveform == Waveform::sub9 || (!waveform && sub9_carrier);
    const bool wide_eme = inputs.wide_eme_capture || profile.wide_eme_capture;
    if (wide_eme && (sub9_carrier || (waveform && *waveform != Waveform::fast_62 &&
                                     (*waveform != Waveform::fast_62_125 || inputs.wide_eme_coarse)))) {
        LinkPlan result;
        result.limit = inputs.wide_eme_coarse ?
            "Matrix coarse EME tuning uses its 62.5 Hz-spacing waveform with Auto or 62.5 selected." :
            "Matrix direct wide IF uses Auto, 62.5, or 62.5-125.";
        return result;
    }
    if (sub9_carrier && waveform && *waveform != Waveform::sub9) {
        LinkPlan result;
        result.limit = "An explicit absolute carrier below 9 kHz requires the Sub9 waveform.";
        return result;
    }
    inputs.apply_channel(profile);
    const bool explicit_deep_hold = profile.position_pool == PositionPool::hf_wide_352 && profile.copies == 4 &&
        profile.cells_per_tone == extended_centered_visit_cells &&
        profile.waveform == Waveform::standard && (!waveform || *waveform == profile.waveform);
    const auto references = oscillator_references(inputs);
    const auto& [baseband, motion, diffusion] = references;
    const auto channel = spread(inputs.spread);
    // The Profile shift is an audio-band keyed-waveform translation. This
    // independent input is the RF shift used by the declared radio oscillator.
    if (wide_eme) {
        profile.waveform = Waveform::fast_62;
        profile.position_pool = PositionPool::hf_wide_offset;
        profile.address_mode = AddressMode::utc;
        profile.copies = 1;
        profile.cells_per_tone = inputs.wide_eme_coarse ? wide_eme_coarse_hold : short_wide_offset_hold;
        profile.hopping = false;
        profile.wide_if_capture = false;
        profile.wide_eme_capture = true;
        profile.validate();
    } else if (sub9) {
        profile.waveform = Waveform::sub9;
        if (!sub9_hold) profile.copies = 1;
        profile.cells_per_tone = sub9_hold.value_or(sub9_cells_per_tone);
        profile.position_pool = PositionPool::hf_wide_352;
        profile.wide_if_capture = false;
        profile.hopping = false;
        profile.nominal_shift_hz = 0;
        if (!profile.audio_carrier_hz) profile.audio_carrier_hz = sub9_default_carrier_hz;
        profile.validate();
    } else if (!profile.wide_offset_pool() && !explicit_deep_hold) {
        profile.copies = profile.position_pool == PositionPool::hf_guarded_128 ? 2 : 1;
        profile.hopping = false;
        profile.cells_per_tone = 1;
        profile.waveform = Waveform::standard;
        profile.validate();
    }

    Search search;
    search.keep_tone_scope = true;
    search.spread = true;
    search.drift_trial_hz_per_second = static_cast<float>(inputs.drift_hz_per_second);
    search.clock_trial_ppm = static_cast<float>(baseband.clock_error_ppm);
    const auto rf = rf_motion(inputs, motion);
    const auto rf_clock_error = receive_rf_error(inputs, rf);

    auto result = declared_link(inputs, profile, channel, references, rf);
    result.search = search;
    if (wide_eme) return plan_wide_capture(std::move(result), inputs, channel, rf_clock_error, motion, waveform);
    if (sub9) {
        auto reference = plan_sub9(result, inputs, channel, rf_clock_error, 0., sub9_hold.has_value());
        if (waveform) return reference;
        if (channel.id == "sub9-moderate") {
            result.profile.copies = sub9_max_copies;
            std::optional<LinkPlan> best_unfit;
            for (bool nominal_outage_budget : {false, true}) {
                for (const auto hold : sub9_tone_holds) {
                    result.profile.cells_per_tone = hold;
                    auto candidate = plan_sub9(result, inputs, channel, rf_clock_error, reference.required_en0_db,
                                               nominal_outage_budget);
                    if (candidate.fits) return candidate;
                    if (!best_unfit || (candidate.word_seconds &&
                            (!best_unfit->word_seconds || candidate.margin_db > best_unfit->margin_db)))
                        best_unfit = std::move(candidate);
                }
            }
            return std::move(*best_unfit);
        }
        // Short holds have fewer independent power looks. Retain at least
        // the original profile's modeled energy requirement when it can be
        // quoted. Evaluate each hold's own spread, clock and slew losses.
        for (const auto hold : sub9_tone_holds) {
            if (hold == sub9_cells_per_tone) break;
            result.profile.cells_per_tone = hold;
            auto candidate = plan_sub9(result, inputs, channel, rf_clock_error, reference.required_en0_db);
            if (candidate.fits) return candidate;
        }
        return reference;
    }
    const auto ordinary_carrier_error = rf_clock_error + baseband.clock_error_ppm * 1.e-6 * maximum_audio_frequency(profile);
    if (profile.wide_offset_pool())
        return plan_wide_offset(result, inputs, channel, rf_clock_error, waveform);
    if (!explicit_deep_hold && profile.position_pool == PositionPool::hf_wide_352 &&
        (ordinary_carrier_error > ordinary_carrier_limit_hz || inputs.carrier_slew_hz_per_second)) {
        // The ordinary grid's carrier limit is not a physical cutoff for
        // compact rolling. Quote the full pool in its normal SSB passband
        // before narrowing the allocation or requiring a wide receive IF.
        auto full = result;
        full.profile.position_pool = PositionPool::hf_full_rolling;
        auto full_plan = plan_wide_offset(std::move(full), inputs, channel, rf_clock_error, waveform, false);
        auto compact = plan_wide_offset(std::move(result), inputs, channel, rf_clock_error, waveform);
        const bool preserve_shorter_full_pool = compact.profile.copies == 2 &&
            compact.profile.cells_per_tone > wide_offset_extended_two_visit_hold &&
            full_plan.word_seconds < compact.word_seconds && full_plan.estimated_receiver_work <= 1.;
        // The added holds extend the four-tone operating range. Preserve an
        // already feasible, shorter full pool within the nominal fast-link
        // work estimate. More costly full pools still compete on receiver work.
        if (!waveform && full_plan.fits && compact.fits && !preserve_shorter_full_pool) {
            std::array candidates{std::move(full_plan), std::move(compact)};
            return std::move(select_automatic_plan(candidates));
        }
        if (full_plan.fits && (!compact.fits || compact.profile.wide_if_capture ||
            preserve_shorter_full_pool ||
            full_plan.estimated_receiver_work <= comparable_receive_work * compact.estimated_receiver_work))
            return full_plan;
        if (!compact.fits && full_plan.word_seconds > 0. &&
            (compact.word_seconds == 0. || full_plan.margin_db > compact.margin_db)) return full_plan;
        return compact;
    }
    if (inputs.carrier_slew_hz_per_second) {
        result.limit = "Matrix rate-only carrier search requires a guarded rolling waveform.";
        return result;
    }

    const auto base = result;
    std::vector<LinkPlan> viable;
    bool have_compatible = false, have_candidate = false;
    bool limited_by_drift = false, limited_by_fast_search = false, limited_by_platform = false;
    bool limited_by_rolling_carrier = false;
    const auto transmit_watts = std::pow(10., (inputs.transmit_dbm - 30.) / 10.);
    const auto oscillator_loss = [&](const Profile& geometry, double carrier_error, double residual) {
        if (inputs.experimental_daily_carrier)
            return stationary_motion_loss(geometry, detail::declared_wander_fraction * carrier_error, residual);
        const auto slew = carrier_slew_for_profile(inputs, geometry, motion);
        const auto envelope = ordinary_carrier_envelope(geometry, carrier_error,
            std::max(residual, held_carrier_residual(geometry, baseband.clock_error_ppm)),
            slew, baseband.clock_error_ppm);
        const auto loss = absolute_carrier_motion_loss(geometry, envelope, residual);
        limited_by_rolling_carrier |= !std::isfinite(loss);
        return loss;
    };
    const auto phase_loss = [&](const Profile& geometry) {
        return phase_diffusion_loss(geometry, base.declared_oscillators.phase_rad_sqrt_s);
    };
    const auto quote = [&](const Profile& geometry, const Search& candidate_search, double required, double carrier_error,
                           double motion_loss, TrajectoryWork trajectory = {}) {
        const auto seconds = static_cast<double>(geometry.block_samples()) / geometry.iq_rate();
        const auto available = base.cn0_db_hz + 10. * std::log10(seconds);
        const auto search = with_carrier_restart(geometry, candidate_search, inputs);
        const auto work = estimate_receive_work(geometry, search, trajectory);
        auto candidate = base;
        candidate.profile = geometry;
        candidate.search = search;
        candidate.declared_oscillators.carrier_slew_hz_per_second = carrier_slew_for_profile(inputs, geometry, motion);
        candidate.word_seconds = seconds;
        candidate.block_en0_db = available;
        candidate.required_en0_db = required;
        candidate.margin_db = available - required;
        candidate.fits = candidate.margin_db >= inputs.reserve_db;
        candidate.carrier_error_hz = carrier_error;
        candidate.tx_joules_per_bit = transmit_watts * seconds / 10.;
        candidate.estimated_receiver_work = work.relative;
        candidate.estimated_word_scores_per_second = work.word_scores;
        candidate.estimated_carrier_paths = trajectory.paths;
        candidate.estimated_carrier_centers = trajectory.centers;
        candidate.estimated_carrier_projection_rows = trajectory.rows;
        candidate.oscillator_motion_loss_db = motion_loss;
        return candidate;
    };
    if (explicit_deep_hold) {
        try {
            const auto stable = plan_search_for_profile(inputs, profile);
            const auto diffuse = diffuse_plan(profile, stable);
            const auto required = held_energy_target(profile, channel, baseband.clock_error_ppm, stable, &diffuse);
            result = quote(profile, stable, required, ordinary_carrier_error, 0.);
            if (!result.fits) {
                result.margin_shortfall_db = inputs.reserve_db - result.margin_db;
                result.limit = "The explicit deep Matrix hold falls short of the requested link reserve.";
            }
        } catch (const std::invalid_argument& error) {
            result.limit = error.what();
        }
        return result;
    }
    const auto consider = [&](LinkPlan candidate) {
        if (!std::isfinite(candidate.required_en0_db)) return;
        if (candidate.fits) viable.push_back(std::move(candidate));
        else if (!have_candidate || candidate.margin_db > result.margin_db) result = std::move(candidate);
        have_candidate = true;
    };
    // Use the same carrier bank. The ordinary geometry divides both
    // samples and sections per tone by the visit count, which leaves every
    // absolute section boundary in place.
    const auto consider_interleavings = [&](const LinkPlan& baseline, const detail::LongDiffusePlan* diffuse,
                                             const TrajectoryWork& trajectory, const auto& offer) {
        for (const auto copies : long_interleave_options) {
            auto geometry = baseline.profile;
            const auto cells = geometry.cells_per_tone / copies;
            if (!valid_long_tone_hold(copies, cells, geometry.iq_rate())) continue;
            geometry.copies = copies;
            geometry.cells_per_tone = cells;
            const auto required = held_energy_target(geometry, channel, baseband.clock_error_ppm, baseline.search,
                diffuse) + (diffuse ? 0. : phase_loss(geometry));
            auto candidate = quote(geometry, baseline.search, required + baseline.oscillator_motion_loss_db,
                baseline.carrier_error_hz, baseline.oscillator_motion_loss_db, trajectory);
            if (candidate.estimated_receiver_work <= max_long_interleaved_work) offer(std::move(candidate));
        }
    };
    const auto minimum_copies = profile.copies;
    for (const auto geometry : supported_waveforms) {
        if (geometry == Waveform::sub9 || (!waveform && geometry == Waveform::fast_62_125)) continue;
        if (waveform && geometry != *waveform) continue;
        if (geometry != Waveform::standard && profile.position_pool != PositionPool::hf_wide_352) continue;
        profile.waveform = geometry;
        if (!compatible(profile, channel)) continue;
        have_compatible = true;
        const auto bin_spacing = profile.bin_spacing_hz();
        const auto maximum_hz = maximum_audio_frequency(profile);
        const auto carrier_error = rf_clock_error + baseband.clock_error_ppm * 1.e-6 * maximum_hz;
        search.spread_bins = std::clamp(static_cast<unsigned>(std::ceil(channel.doppler_hz / bin_spacing)),
                                        1u, 16u);
        for (const auto copies : copy_options) {
            if (copies < minimum_copies) continue;
            profile.copies = copies;
            const auto seconds = static_cast<double>(profile.block_samples()) / profile.iq_rate();
            if (profile.utc_opening_period() > max_automatic_utc_opening_period) continue;
            // The nearest of {−b, 0, b} leaves a centered residual sweep of ±b*T/4.
            const auto residual_sweep = inputs.drift_hz_per_second * seconds / 4.;
            if (residual_sweep > bin_spacing / 2.) {
                limited_by_drift = true;
                break;
            }
            const auto radius = carrier_error + 2. * residual_sweep;
            if (radius > ordinary_carrier_limit_hz) break;

            auto candidate_search = search;
            candidate_search.carrier_radius_hz = std::max(bin_spacing / 4., radius);
            double clock_loss = 0.;
            if (geometry != Waveform::standard &&
                channel.doppler_hz == 0. && channel.delay_ms == 0. &&
                inputs.drift_hz_per_second == 0. && baseband.clock_error_ppm > 0.) {
                const auto loss = nominal_clock_loss(seconds, tone_seconds(profile), maximum_hz,
                    baseband.clock_error_ppm);
                if (loss <= nominal_clock_loss_limit_db) {
                    candidate_search.clock_trial_ppm = 0.;
                    clock_loss = loss;
                }
            }
            // The complete receiver fell behind the half-second waveform
            // with affine trials on representative CPU hardware. Keep it available
            // explicitly and use the same automatic rule at both stations.
            if (!waveform && geometry == Waveform::fast_62 &&
                (candidate_search.clock_trial_ppm || candidate_search.drift_trial_hz_per_second)) {
                limited_by_fast_search = true;
                break;
            }
            candidate_search.validate(profile.iq_rate());
            const auto motion_loss = oscillator_loss(profile, carrier_error, bin_spacing / 4.);
            const auto required = required_energy(profile, channel) + phase_loss(profile) + motion_loss +
                drift_projection_loss(residual_sweep, bin_spacing) + clock_loss;
            auto candidate = quote(profile, candidate_search, required, carrier_error, motion_loss);
            if (candidate.fits && waveform) return candidate;
            consider(std::move(candidate));
        }
    }

    const auto rolling = std::ranges::find_if(rolling_waveforms, [&](Waveform candidate) {
        auto geometry = profile;
        geometry.waveform = candidate;
        geometry.cells_per_tone = long_tone_holds.front();
        return compatible(geometry, channel);
    });
    if (!waveform && rolling != rolling_waveforms.end() && profile.position_pool == PositionPool::hf_wide_352 &&
        !inputs.drift_hz_per_second && baseband.clock_error_ppm <= 100 &&
        (base.cn0_db_hz <= 14. || viable.empty())) {
        // Select the lowest IQ rate, then the largest tone pool that meets
        // the declared separation. All compact rolling profiles share 8 kHz.
        profile.waveform = *rolling;
        const bool standard = profile.waveform == Waveform::standard;
        const auto carrier_error = rf_clock_error + baseband.clock_error_ppm * 1.e-6 * maximum_audio_frequency(profile);
        const auto diffuse_eligible = supports_long_diffuse_projection(profile.iq_rate(), channel,
            baseband.clock_error_ppm, carrier_error, inputs.drift_hz_per_second);
        limited_by_rolling_carrier |= !standard && !diffuse_eligible;
        if (carrier_error <= ordinary_carrier_limit_hz && (standard || diffuse_eligible)) {
            auto held_search = base.search;
            held_search.carrier_radius_hz = std::max(profile.bin_spacing_hz() / 4., carrier_error);
            held_search.clock_trial_ppm = 0.;
            held_search.clock_tolerance_ppm = static_cast<float>(baseband.clock_error_ppm);
            held_search.validate(profile.iq_rate());
            for (const auto& [copies, cells] : held_shapes) {
                if (!standard) break;
                profile.cells_per_tone = cells;
                profile.copies = copies;
                if (!compatible(profile, channel)) continue;
                const auto motion_loss = oscillator_loss(profile, carrier_error,
                    held_carrier_residual(profile, baseband.clock_error_ppm));
                const auto required = held_energy_target(profile, channel, baseband.clock_error_ppm, held_search) +
                    phase_loss(profile);
                consider(quote(profile, held_search, required + motion_loss, carrier_error, motion_loss));
            }
            if (viable.empty()) {
                // The rolling power path supports longer holds without
                // storing a complete word of raw IQ. Evaluate both carrier
                // routes with the same declared oscillator motion.
                auto long_search = held_search;
                std::optional<detail::LongDiffusePlan> diffuse;
                std::vector<std::pair<LinkPlan, TrajectoryWork>> rejected_rolling;
                const auto consider_single_visit = [&](LinkPlan candidate, const TrajectoryWork& trajectory = {}) {
                    if (!candidate.fits && std::isfinite(candidate.required_en0_db))
                        rejected_rolling.emplace_back(candidate, trajectory);
                    consider(std::move(candidate));
                };
                if (standard) long_search.acquisition_energy_cutoff = long_acquisition_energy_cutoff;
                if (diffuse_eligible) {
                    use_long_diffuse_projection(long_search, channel, carrier_error,
                        base.declared_oscillators.phase_rad_sqrt_s);
                    diffuse = diffuse_plan(profile, long_search);
                }
                for (const auto cells : long_tone_holds) {
                    // Exhaust the established tier before adding airtime.
                    // The deeper tiers preserve the size of the rolling power
                    // history and the seconds per carrier section.
                    if (cells > max_unmerged_long_tone_cells && !viable.empty()) break;
                    profile.copies = 1;
                    profile.cells_per_tone = cells;
                    if (cells > legacy_max_long_tone_cells && !diffuse_eligible) break;
                    if (!valid_long_tone_hold(1, cells, profile.iq_rate())) continue;
                    if (!profile.long_waveform_samples_fit()) {
                        limited_by_platform = true;
                        continue;
                    }
                    profile.validate();
                    (void)long_search.tracking_radius_steps(profile);
                    if (diffuse) {
                        const auto required = held_energy_target(profile, channel, baseband.clock_error_ppm,
                            long_search, &*diffuse);
                        consider_single_visit(quote(profile, long_search, required, carrier_error, 0.));
                        continue;
                    }
                    const auto projection_loss = trajectory_projection_allowance(profile, rf_clock_error);
                    const auto required = held_energy_target(profile, channel, baseband.clock_error_ppm, long_search) +
                        phase_loss(profile);
                    const auto residual = held_carrier_residual(profile, baseband.clock_error_ppm);
                    const auto fixed_loss = oscillator_loss(profile, carrier_error, residual);
                    auto fixed = quote(profile, long_search, required + fixed_loss, carrier_error, fixed_loss);
                    consider_single_visit(fixed);
                    if (!inputs.experimental_daily_carrier || fixed.fits || fixed_loss <= projection_loss) continue;

                    auto moving = long_search;
                    moving.long_carrier_wander_hz = static_cast<float>(carrier_error);
                    const auto trajectory = trajectory_work(profile, moving);
                    if (!trajectory.paths) continue;
                    const auto motion_loss = trajectory_motion_loss(profile, projection_loss, trajectory.paths);
                    if (motion_loss >= fixed_loss) continue;
                    consider_single_visit(quote(profile, moving, required + motion_loss, carrier_error, motion_loss,
                        trajectory), trajectory);
                }
                if (viable.empty()) {
                    // Independent visits can improve the support allowance at the same
                    // airtime. A one-visit shortfall cannot rule out an interleaving.
                    for (const auto& [baseline, trajectory] : rejected_rolling)
                        consider_interleavings(baseline, diffuse ? &*diffuse : nullptr, trajectory, consider);
                }
            }
        }
    }

    if (!viable.empty()) {
        auto& best = select_ordinary_plan(viable);
        if (short_plans && !waveform && best.profile.cells_per_tone != 1)
            for (const auto& choice : viable)
                if (choice.profile.cells_per_tone == 1) short_plans->push_back(choice);
        if (best.profile.long_tone_energy()) {
            // Keep the selected energy, UTC calendar and carrier route.
            // More visits share the same FFT history and trajectory sections.
            // Bound the extra keyed scoring at an absolute search-work limit.
            const auto& baseline = best;
            auto interleaved = baseline;
            const auto diffuse = baseline.search.long_diffuse_projection ?
                std::optional{diffuse_plan(baseline.profile, baseline.search)} : std::nullopt;
            if (baseline.profile.copies == 1) {
                const auto trajectory = trajectory_work(baseline.profile, baseline.search);
                consider_interleavings(baseline, diffuse ? &*diffuse : nullptr, trajectory,
                    [&](LinkPlan candidate) {
                        if (candidate.fits) interleaved = std::move(candidate);
                    });
            }
            if (diffuse && interleaved.profile.waveform == Waveform::standard && channel.doppler_hz == .5) {
                // Retain the original waveform and centered statistic. The
                // extra hypotheses give some common-Doppler tolerance if
                // their blind-search allowance still leaves the requested
                // centered-channel reserve.
                auto translated = interleaved.search;
                translated.long_diffuse_translations = true;
                const auto required = held_energy_target(interleaved.profile, channel, baseband.clock_error_ppm,
                    translated, &*diffuse);
                auto candidate = quote(interleaved.profile, translated, required, interleaved.carrier_error_hz, 0.);
                const auto workspace_limit =
                    static_cast<double>(reference_workspace(interleaved)) * comparable_workspace;
                if (candidate.fits && candidate.estimated_receiver_work <= max_long_interleaved_work &&
                    static_cast<double>(reference_workspace(candidate)) <= workspace_limit)
                    interleaved = std::move(candidate);
            }
            return interleaved;
        }
        return std::move(best);
    }
    // At a deep sensitivity boundary the across-tone mean can cost less
    // than the added timing loss. Quote that benefit even on a near miss.
    if (!waveform && have_candidate && result.profile.long_tone_energy()) {
        result = shorten_rolling_visits(std::move(result), inputs);
        if (result.fits) return result;
    }
    if (viable.empty() && (limited_by_rolling_carrier || uses_environment(inputs)) &&
        profile.position_pool == PositionPool::hf_wide_352) {
        // A spread can rule out the 6.25 Hz waveform even though the
        // radio error remains inside the ordinary carrier search. Retain
        // the full compact tone pool and use guarded moving-carrier
        // rolling power when the centered diffuse projection cannot fit.
        auto fallback = base;
        fallback.profile.position_pool = PositionPool::hf_full_rolling;
        auto rolling_plan = plan_wide_offset(std::move(fallback), inputs, channel, rf_clock_error, waveform);
        if (rolling_plan.fits || (rolling_plan.word_seconds > 0. &&
            (!have_candidate || rolling_plan.margin_db > result.margin_db))) return rolling_plan;
    }
    if (!have_compatible) {
        result.limit = "No available Matrix waveform for the selected settings meets the declared spread. "
            "Tone spacing must be at least twice the Doppler width and tone duration at least four times the delay.";
        return result;
    }
    if (!have_candidate) {
        result.limit = limited_by_fast_search ?
            "The 62.5 Hz waveform requires explicit selection for this clock or drift search." :
            "No supported Matrix waveform covers the declared oscillator and drift within the ±31.25 Hz carrier search.";
        return result;
    }
    result.margin_shortfall_db = inputs.reserve_db - result.margin_db;
    std::ostringstream detail;
    detail.imbue(std::locale::classic());
    if (limited_by_drift) detail << "The automatic drift limit excludes some longer profiles. ";
    if (limited_by_platform) detail << "The platform audio sample range excludes some longer profiles. ";
    if (limited_by_rolling_carrier) {
        detail << "The declared carrier or clock exceeds the rolling projection's envelope. ";
        if (inputs.oscillator_environment == OscillatorEnvironment::offset_only && !inputs.experimental_daily_carrier)
            detail << "Select an oscillator environment to evaluate a guarded rolling waveform. ";
    }
    detail << std::fixed << std::setprecision(2)
           << "Best eligible Matrix profile is " << result.margin_shortfall_db
           << " dB short of the requested " << inputs.reserve_db << " dB reserve in the provisional sensitivity model. "
           << result.cn0_db_hz << " dB-Hz C/N0 and " << result.profile.copies
           << (result.profile.long_tone_energy() ? (result.profile.copies == 1 ? " visit (" : " visits (") :
               (result.profile.copies == 1 ? " copy (" : " copies ("))
           << result.word_seconds << " s per 10-bit DATA word) give " << result.margin_db << " dB estimated margin.";
    if (result.profile.long_tone_energy()) {
        const auto extrapolated_days = result.word_seconds / 86400. * std::pow(10., result.margin_shortfall_db / 5.);
        detail << " At the same detector losses, power accumulation alone would require about "
               << std::setprecision(1) << extrapolated_days << " days of DATA per word. "
               << "This is an extrapolation beyond the eligible profile.";
    }
    result.limit = detail.str();
    return result;
}

} // namespace

void apply_declared_simulation(Simulation& simulation, const LinkPlan& plan, bool wander) {
    simulation.oscillators = plan.declared_oscillators;
    simulation.oscillators->wander &= wander;
    simulation.channel = plan.simulation_channel;
    simulation.spread_hz = plan.doppler_hz;
    simulation.delay_ms = plan.delay_ms;
}

} // namespace datapump::matrix
