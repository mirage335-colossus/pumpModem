#include "datapump/matrix/link_plan.hpp"

#include "datapump/tuning.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <vector>

namespace datapump::matrix {
namespace {

constexpr double nominal_required_en0_db = 26.;
constexpr double reference_cells = 64.;
constexpr double nominal_clock_loss_limit_db = 1.;
constexpr double comparable_receive_work = 1.15;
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
    const auto center = grid_center_hz + profile.nominal_shift_hz;
    const auto first = profile.position_begin();
    return std::max(std::abs(center + profile.position_hz(first)),
                    std::abs(center + profile.position_hz(first + profile.position_extent() - 1)));
}

double tone_seconds(const Profile& profile) {
    return static_cast<double>(profile.tone_samples()) / profile.iq_rate();
}

bool compatible(const Profile& profile, const tuning::SpreadPreset& channel) {
    // Fast declares the full 2-sigma Doppler width and differential delay.
    // The adjacent-tone midpoint is at least two standard deviations away,
    // and the maximum delay leaves at least three quarters of a tone settled.
    return profile.tone_spacing_hz() >= 2. * channel.doppler_hz &&
           1000. * tone_seconds(profile) >= 4. * channel.delay_ms;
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

double drift_projection_loss(double residual_sweep_hz, double bin_spacing_hz) {
    const auto half_bin_hz = bin_spacing_hz / 4.;
    const auto cell_power = [bin_spacing_hz](double frequency_hz) {
        const auto radians = std::numbers::pi * frequency_hz / bin_spacing_hz;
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

ReceiveWork estimate_receive_work(const Profile& profile, const Search& search) {
    constexpr double apertures_per_cell = 8.;
    const double starts = apertures_per_cell * profile.bin_spacing_hz();
    const double utc_span = 2. * (utc_search_radius.count() + 1. / starts);
    const double key_interval = std::chrono::duration<double>(profile.utc_key_slot()).count();
    const double addresses = (profile.utc_exact_calendar() ? std::floor(utc_span / key_interval) :
        std::ceil(utc_span / key_interval)) + 1. +
        (profile.utc_uniform_calendar() ? 0. : std::floor(utc_span / utc_data_start_period.count()) + 1.);
    const double carrier_bins = 1. + 2. * std::ceil(search.carrier_radius_hz / (profile.bin_spacing_hz() / 2.));
    const double trials = (search.clock_trial_ppm ? 3. : 1.) * (search.drift_trial_hz_per_second ? 3. : 1.);
    const double tones = profile.tone_count();
    const double families = starts * addresses * carrier_bins * trials;

    // Match the coarse projection lattice. Consecutive nominal groups can
    // retain their overlapping rows when no affine trial replaces the tile.
    const double group = std::clamp(std::size_t(1024) / profile.tone_count(), std::size_t(1), std::size_t(16));
    const double stride = apertures_per_cell * profile.cells_per_tone;
    const double nominal_rows = trials == 1. && group >= stride ? 1. :
        1. + (tones - 1.) * std::min(group, stride) / group;
    const double projections = starts * (nominal_rows + (trials - 1.) * tones) * profile.cells_per_tone;
    // Relative FFT/interpolation cost from local full-clock versus nominal
    // 62.5 Hz replay. This ranks plans and makes no hardware capacity promise.
    constexpr double projection_weight = 12.;
    constexpr double reference = 500. * (24. * 3. * 32. + projection_weight);
    return {(families * tones + projection_weight * projections) / reference, families * words};
}

bool prefer_airtime(const LinkPlan& left, const LinkPlan& right) {
    if (left.word_seconds != right.word_seconds) return left.word_seconds < right.word_seconds;
    if (left.estimated_receiver_work != right.estimated_receiver_work)
        return left.estimated_receiver_work < right.estimated_receiver_work;
    if (left.profile.tone_spacing_hz() != right.profile.tone_spacing_hz())
        return left.profile.tone_spacing_hz() < right.profile.tone_spacing_hz();
    return left.margin_db > right.margin_db;
}

} // namespace

bool spread_compatible(const Profile& profile, std::string_view spread_id) {
    profile.validate();
    return compatible(profile, spread(spread_id));
}

LinkPlan plan_link(const LinkInputs& inputs, Profile profile, std::optional<Waveform> waveform) {
    validate_input(inputs);

    const auto baseband = oscillator(inputs.baseband_oscillator, true);
    const auto shift_oscillator = oscillator(inputs.shift_oscillator, false);
    const auto channel = spread(inputs.spread);
    // The Profile shift is an audio-band keyed-waveform translation. This
    // independent input is the RF shift used by the declared radio oscillator.
    profile.copies = profile.position_pool == PositionPool::hf_guarded_128 ? 2 : 1;
    profile.hopping = false;
    profile.cells_per_tone = 1;
    profile.waveform = Waveform::standard;
    profile.validate();

    Search search;
    search.keep_tone_scope = true;
    search.spread = true;
    search.drift_trial_hz_per_second = static_cast<float>(inputs.drift_hz_per_second);
    search.clock_trial_ppm = static_cast<float>(baseband.clock_error_ppm);
    const auto shift_clock_ppm = inputs.shift_oscillator == "baseband-clock" ?
        baseband.clock_error_ppm : shift_oscillator.clock_error_ppm;
    const auto rf_clock_error = shift_clock_ppm * 1.e-6 * std::abs(inputs.shift_hz);

    LinkPlan result;
    result.profile = profile;
    result.search = search;
    result.received_dbm = inputs.transmit_dbm - inputs.path_loss_db;
    result.cn0_db_hz = result.received_dbm - inputs.noise_dbm_hz;
    result.doppler_hz = channel.doppler_hz;
    result.delay_ms = channel.delay_ms;
    result.declared_clock_error_ppm = baseband.clock_error_ppm;

    const auto base = result;
    std::vector<LinkPlan> viable;
    bool have_compatible = false, have_candidate = false;
    bool limited_by_drift = false, limited_by_fast_search = false;
    const auto transmit_watts = std::pow(10., (inputs.transmit_dbm - 30.) / 10.);
    const auto minimum_copies = profile.copies;
    for (const auto geometry : supported_waveforms) {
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
            if (radius > 31.25) break;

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
            const auto available = result.cn0_db_hz + 10. * std::log10(seconds);
            const auto required = required_energy(profile, channel) +
                drift_projection_loss(residual_sweep, bin_spacing) + clock_loss;
            const auto margin = available - required;
            const auto work = estimate_receive_work(profile, candidate_search);
            auto candidate = base;
            candidate.profile = profile;
            candidate.search = candidate_search;
            candidate.fits = margin >= inputs.reserve_db;
            candidate.word_seconds = seconds;
            candidate.block_en0_db = available;
            candidate.required_en0_db = required;
            candidate.margin_db = margin;
            candidate.carrier_error_hz = carrier_error;
            candidate.tx_joules_per_bit = transmit_watts * seconds / 10.;
            candidate.estimated_receiver_work = work.relative;
            candidate.estimated_word_scores_per_second = work.word_scores;
            if (candidate.fits) {
                if (waveform) return candidate;
                viable.push_back(std::move(candidate));
            } else if (!have_candidate || margin > result.margin_db) {
                result = std::move(candidate);
            }
            have_candidate = true;
        }
    }

    if (!viable.empty()) {
        if (std::ranges::any_of(viable, [](const auto& plan) { return plan.profile.waveform != Waveform::wide_125; }))
            std::erase_if(viable, [](const auto& plan) { return plan.profile.waveform == Waveform::wide_125; });
        const auto lowest = std::ranges::min_element(viable, {}, &LinkPlan::estimated_receiver_work);
        const auto ceiling = lowest->estimated_receiver_work * comparable_receive_work;
        auto best = lowest;
        for (auto candidate = viable.begin(); candidate != viable.end(); ++candidate)
            if (candidate->estimated_receiver_work <= ceiling && prefer_airtime(*candidate, *best))
                best = candidate;
        return std::move(*best);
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
    result.limit = limited_by_drift ?
        "Longer profiles exceed the automatic drift limit before reaching the requested margin." :
        "Best eligible profile is below the requested margin in the provisional sensitivity model.";
    return result;
}

} // namespace datapump::matrix
