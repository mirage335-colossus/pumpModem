#include "datapump/matrix/link_plan.hpp"

#include "datapump/tuning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace datapump::matrix {
namespace {

constexpr double nominal_required_en0_db = 26.;
constexpr double reference_cells = 64.;
constexpr double frequency_bin_hz = spacing_hz / 2.;
constexpr std::array<unsigned, 7> copy_options{1, 2, 4, 8, 16, 32, 64};

void validate_input(const LinkInputs& inputs) {
    const auto finite = [](double value) { return std::isfinite(value); };
    if (!finite(inputs.transmit_dbm) || inputs.transmit_dbm < -300 || inputs.transmit_dbm > 300 ||
        !finite(inputs.path_loss_db) || inputs.path_loss_db < 0 || inputs.path_loss_db > 600 ||
        !finite(inputs.noise_dbm_hz) || inputs.noise_dbm_hz < -300 || inputs.noise_dbm_hz > 50 ||
        !finite(inputs.reserve_db) || inputs.reserve_db < 0 || inputs.reserve_db > 100 ||
        !finite(inputs.shift_hz) || std::abs(inputs.shift_hz) > 300.e9 ||
        !finite(inputs.drift_hz_per_second) || inputs.drift_hz_per_second < 0 ||
        inputs.drift_hz_per_second > 1)
        throw std::invalid_argument("Matrix link inputs are outside supported finite ranges");
}

tuning::OscillatorPreset oscillator(std::string_view id, bool baseband) {
    if (id == "off") return {"off", "Off", 0, 0, true};
    if (id == "baseband-clock") {
        if (baseband) throw std::invalid_argument("The baseband oscillator cannot reference itself");
        return {"baseband-clock", "Same Baseband reference", 0, 0, true};
    }
    auto result = tuning::parse_oscillator_preset(id);
    if (baseband && !result.baseband_supported)
        throw std::invalid_argument("This oscillator preset cannot declare the Matrix baseband clock");
    return result;
}

tuning::SpreadPreset spread(std::string_view id) {
    if (id == "off") return {"off", "Off", 0, 0, false};
    return tuning::parse_fast_spread_preset(id);
}

double maximum_audio_frequency(const Profile& profile) {
    const auto first = static_cast<double>(first_bin + static_cast<int>(profile.position_begin()));
    const auto last = first + static_cast<double>(profile.position_count() - 1);
    return std::max(std::abs(grid_center_hz + profile.nominal_shift_hz + first * spacing_hz),
                    std::abs(grid_center_hz + profile.nominal_shift_hz + last * spacing_hz));
}

double required_energy(const Profile& profile, const tuning::SpreadPreset& channel) {
    const auto cells = static_cast<double>(profile.tone_count() * profile.cells_per_tone);
    // A provisional noncoherent energy-detector model. Independent noise-only
    // squared magnitudes add with standard deviation proportional to sqrt(cells).
    // It estimates sensitivity scaling and is not a calibrated miss/false-alarm rule.
    const auto integration = 5. * std::log10(cells / reference_cells);
    const auto occupied_width = 5. * std::log10(1. +
        (channel.doppler_hz / static_cast<double>(spacing_hz)) *
        (channel.doppler_hz / static_cast<double>(spacing_hz)));
    const auto remaining_flat = 1. - channel.delay_ms / (1000. * cell_samples / sample_rate);
    const auto transition = -20. * std::log10(remaining_flat);
    return nominal_required_en0_db + integration + occupied_width + transition;
}

double drift_projection_loss(double residual_sweep_hz) {
    constexpr double half_bin_hz = frequency_bin_hz / 2.;
    const auto cell_power = [](double frequency_hz) {
        const auto radians = std::numbers::pi * frequency_hz / spacing_hz;
        if (radians == 0) return 1.;
        const auto amplitude = std::sin(radians) / radians;
        return amplitude * amplitude;
    };
    // Average the rectangular-cell response along the worst residual ramp.
    // The baseline target already allows half a coarse carrier bin of error.
    constexpr int points = 16;
    double mean = 0;
    for (int i = 0; i < points; ++i) {
        const auto offset = (2 * i + 1.) / points - 1.;
        mean += cell_power(half_bin_hz + offset * residual_sweep_hz) / points;
    }
    return std::max(0., 10. * std::log10(cell_power(half_bin_hz) / mean));
}

} // namespace

LinkPlan plan_link(const LinkInputs& inputs, Profile profile) {
    validate_input(inputs);

    const auto baseband = oscillator(inputs.baseband_oscillator, true);
    const auto shift_oscillator = oscillator(inputs.shift_oscillator, false);
    const auto channel = spread(inputs.spread);
    // The Profile shift is an audio-band keyed-waveform translation. This
    // independent input is the RF shift used by the declared radio oscillator.
    profile.copies = profile.position_pool == PositionPool::hf_guarded_128 ? 2 : 1;
    profile.hopping = false;
    profile.cells_per_tone = 1;
    profile.validate();

    Search search;
    search.keep_tone_scope = true;
    search.spread = true;
    search.spread_bins = std::clamp(static_cast<unsigned>(std::ceil(channel.doppler_hz / spacing_hz)), 1u, 16u);
    search.drift_trial_hz_per_second = static_cast<float>(inputs.drift_hz_per_second);
    search.clock_trial_ppm = static_cast<float>(baseband.clock_error_ppm);
    const auto shift_clock_ppm = inputs.shift_oscillator == "baseband-clock" ?
        baseband.clock_error_ppm : shift_oscillator.clock_error_ppm;
    const auto audio_clock_error = baseband.clock_error_ppm * 1.e-6 * maximum_audio_frequency(profile);
    const auto rf_clock_error = shift_clock_ppm * 1.e-6 * std::abs(inputs.shift_hz);
    const auto carrier_error = audio_clock_error + rf_clock_error;

    LinkPlan result;
    result.profile = profile;
    result.search = search;
    result.received_dbm = inputs.transmit_dbm - inputs.path_loss_db;
    result.cn0_db_hz = result.received_dbm - inputs.noise_dbm_hz;
    result.doppler_hz = channel.doppler_hz;
    result.delay_ms = channel.delay_ms;
    result.carrier_error_hz = carrier_error;

    bool have_candidate = false;
    bool limited_by_drift = false;
    const unsigned minimum_copies = profile.position_pool == PositionPool::hf_guarded_128 ? 2 : 1;
    for (const auto copies : copy_options) {
        if (copies < minimum_copies) continue;
        auto candidate_profile = profile;
        candidate_profile.copies = copies;
        const auto seconds = static_cast<double>(candidate_profile.block_samples()) / sample_rate;
        // The drift hypotheses are {−b, 0, b}. The worst nearest-trial error
        // is b/2. Centering the residual sweep in carrier leaves ±b*T/4.
        const auto residual_sweep = inputs.drift_hz_per_second * seconds / 4.;
        if (residual_sweep > spacing_hz / 2.) {
            limited_by_drift = true;
            break;
        }
        const auto radius = carrier_error + 2. * residual_sweep;
        if (radius > 31.25) break;

        auto candidate_search = search;
        candidate_search.carrier_radius_hz = std::max(frequency_bin_hz / 2., radius);
        candidate_search.validate();

        const auto available = result.cn0_db_hz + 10. * std::log10(seconds);
        const auto required = required_energy(candidate_profile, channel) + drift_projection_loss(residual_sweep);
        const auto margin = available - required;

        if (!have_candidate || margin > result.margin_db) {
            have_candidate = true;
            result.profile = candidate_profile;
            result.search = candidate_search;
            result.word_seconds = seconds;
            result.block_en0_db = available;
            result.required_en0_db = required;
            result.margin_db = margin;
            const auto transmit_watts = std::pow(10., (inputs.transmit_dbm - 30.) / 10.);
            result.tx_joules_per_bit = transmit_watts * seconds / 10.;
        }
        if (margin >= inputs.reserve_db) {
            result.fits = true;
            return result;
        }
    }

    if (!have_candidate) {
        result.limit = "No supported Matrix profile covers the declared oscillator, drift, and search bounds.";
        return result;
    }
    result.limit = limited_by_drift ?
        "Longer profiles exceed the automatic drift limit before reaching the requested margin." :
        "Best supported profile is below the requested margin in the provisional sensitivity model.";
    return result;
}

} // namespace datapump::matrix
