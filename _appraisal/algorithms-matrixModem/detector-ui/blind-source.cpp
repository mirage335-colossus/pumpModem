#include "blind-source.hpp"

#include "../calc/mm_common.hpp"
#include "channel_spread.hpp"
#include "diffuse-channel.hpp"
#include "helper-beacon.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>

namespace matrix_detector_mockup {
namespace {

using Sample = std::complex<double>;
namespace helper = datapump::helper;

constexpr auto burst_samples = 2 * sample_count;
constexpr double interpolation_support = 24.; // Same finite support as sample_blind_waveform.
constexpr double center_hz = first_frequency_hz + frequency_step_hz * (position_count / 2);
constexpr double tau = 2. * mm::kPi;
constexpr double equal_ray_gain = 0.7071067811865475244;

bool reject(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

bool within(double value, double minimum, double maximum) {
    return value >= minimum && value <= maximum;
}

bool data_emission(BlindEmission mode) {
    return mode == BlindEmission::Data || mode == BlindEmission::DataWithoutHelper;
}

bool pair_emission(BlindEmission mode) {
    return mode == BlindEmission::Data || mode == BlindEmission::BeaconOnly || mode == BlindEmission::PairOnly;
}

bool valid_scenario(const BlindScenario& scenario, std::string* error) {
    const auto& channel = scenario.channel;
    if (!within(channel.block_energy_over_noise_db, -80., 80.) ||
        !within(channel.noise_variance_per_complex_sample, minimum_simulation_noise_variance, 1.) ||
        !within(channel.oscillator_offset_hz, -sample_rate_hz / 2., sample_rate_hz / 2.) ||
        !within(channel.oscillator_drift_hz_per_second, -100., 100.) ||
        !within(channel.arrival_offset_samples, -double(sample_count), double(sample_count)) ||
        !within(channel.sample_clock_error_ppm, -10000., 10000.) ||
        !within(channel.delayed_path_seconds, 0., double(sample_count) / sample_rate_hz) ||
        !within(channel.doppler_separation_hz, 0., sample_rate_hz / 2.) ||
        !within(channel.diffuse_doppler_width_hz, 0., 100.) ||
        (channel.diffuse_doppler_width_hz > 0. && channel.doppler_separation_hz > 0.))
        return reject(error, "Blind simulation channel is outside the sampled model bounds");
    if (!within(scenario.onset_samples, -double(blind_record_samples), double(blind_record_samples)) ||
        !within(scenario.helper_lead_seconds, 0., double(sample_count) / sample_rate_hz) ||
        !within(scenario.adc_clip, 0., std::numeric_limits<float>::max()) ||
        !std::isfinite(scenario.noise_correlation) || std::abs(scenario.noise_correlation) >= 1.)
        return reject(error, "Invalid blind capture start, Helper lead, ADC rail, or stationary noise coefficient");
    if (scenario.interferer &&
        (!within(scenario.interferer->frequency_hz, -sample_rate_hz / 2., sample_rate_hz / 2.) ||
         !within(scenario.interferer->power_over_noise, 0., std::numeric_limits<float>::max())))
        return reject(error, "Invalid blind capture interferer");

    switch (scenario.emission) {
    case BlindEmission::Data:
    case BlindEmission::DataWithoutHelper:
        if (scenario.first_ordinal == std::numeric_limits<std::uint64_t>::max() ||
            std::any_of(scenario.words.begin(), scenario.words.end(), [](int word) { return word < 0 || word >= 1024; }))
            return reject(error, "A blind DATA source requires two valid ten-bit words and consecutive ordinals");
        break;
    case BlindEmission::BeaconOnly:
    case BlindEmission::SinglePilot:
    case BlindEmission::Silent:
    case BlindEmission::PairOnly:
        break;
    default:
        return reject(error, "Unknown blind emission mode");
    }
    if ((pair_emission(scenario.emission) || scenario.emission == BlindEmission::SinglePilot) &&
        scenario.radio.beacon == BeaconMode::Off)
        return reject(error, "A Helper emission requires a configured Helper radio plan");
    return true;
}

bool make_fixture_cover_session(std::uint64_t seed, CoverSession& session, std::string* error) {
    mm::Rng bytes(seed, 0x636f7665722d6b65ULL);
    CoverKey key;
    CoverNonce nonce;
    for (auto& byte : key) byte = static_cast<unsigned char>(bytes.next());
    for (auto& byte : nonce) byte = static_cast<unsigned char>(bytes.next());
    return new_cover_session(session, key, nonce, error);
}

double mean_power(std::span<const IqSample> samples) {
    double sum = 0.;
    for (const auto sample : samples) sum += std::norm(Sample(sample));
    return sum / samples.size();
}

void render_single_pilot(std::span<IqSample> emission, BlindCapture& capture) {
    constexpr double gain = .5;
    const helper::Plan generator_plan{helper_mockup_high_pilot_hz, gain, 0., 0., 0., 0., false};
    const helper::Generator generator({}, generator_plan);
    const long double duration = static_cast<long double>(emission.size()) / sample_rate_hz;
    const double pilot_power = std::min(capture.power.pilot_reference_mw, capture.power.full_output_mw);
    const double scale = std::sqrt(pilot_power) / (gain * helper::pilot_amplitude_fraction);
    for (std::size_t i = 0; i < emission.size(); ++i) {
        const auto time = static_cast<long double>(i) / sample_rate_hz;
        const auto shift = std::polar(1., tau * static_cast<double>(std::fmod(-center_hz * time, 1.L)));
        emission[i] = static_cast<IqSample>(
            scale * shift * generator.mix_analytic({}, time, 2 * sample_rate_hz, duration, 0.L));
    }
    capture.high_pilot_mw = mean_power(emission);
}

bool render_emission(const BlindScenario& scenario, BlindCapture& capture,
                     std::vector<IqSample>& emission, std::size_t helper_lead, std::string* error) {
    const auto layout = radio_layout(scenario.radio);
    capture.band = layout.cover_band;
    capture.helper_placement_ok = layout.helper_placement_ok;
    if (!resolve_radio_power(scenario.radio, capture.power, error, capture.band.observer_bins())) return false;
    auto& power = capture.power;
    const auto mode = scenario.emission;
    const bool fsk = data_emission(mode);
    const bool pair = pair_emission(mode);
    const bool cover = fsk || mode == BlindEmission::BeaconOnly;
    if (fsk) power.fsk_mw = power.fsk_reference_mw;
    else power.fsk_mw = 0.;
    if (!cover) power.cover_mw = 0.;
    if (!pair && mode != BlindEmission::SinglePilot) power.pilot_reference_mw = 0.;
    if (!pair || mode == BlindEmission::PairOnly) power.auxiliary_straight_mw = 0.;
    power.nominal_total_mw = power.fsk_mw + power.cover_mw + power.auxiliary_straight_mw;
    if (!std::isfinite(power.nominal_total_mw))
        return reject(error, "Blind simulated transmit components exceed the numeric power range");
    if (mode == BlindEmission::Silent) return true;

    // These are transmitter samples only. The detector never receives the
    // component arrays or their scheduled source support.
    emission.resize(burst_samples);
    const NoiseCoverBand cover_band{(capture.band.flat_lower_hz + capture.band.flat_upper_hz) / 2. - center_hz,
                                   (capture.band.flat_upper_hz - capture.band.flat_lower_hz) / 2.,
                                   capture.band.transition_hz};
    CoverSession session;
    if (power.cover_mw > 0. && !make_fixture_cover_session(scenario.seed, session, error)) return false;
    if (fsk) {
        for (std::size_t block = 0; block < scenario.words.size(); ++block)
            render_blind_fsk_block(scenario.first_ordinal + block, scenario.key, scenario.words[block],
                                   std::span(emission).subspan(block * sample_count, sample_count), capture.band);
        CoverWaveforms shaped;
        if (!make_calibrated_noise_cover(emission, power.fsk_mw, power.cover_mw, shaped, error,
                                        power.cover_mw > 0. ? &session : nullptr, cover_band)) return false;
        emission = std::move(shaped.combined);
    } else if (power.cover_mw > 0.) {
        if (!regenerate_cover_reference(emission.size(), cover_band, session, emission, error)) return false;
        const double gain = std::sqrt(power.cover_mw / mean_power(emission));
        for (auto& sample : emission) sample = static_cast<IqSample>(gain * Sample(sample));
    }

    // Build one transmit aperture. DATA and cover begin after the Helper
    // lead, so the canonical beacon sees real headroom over its entire span.
    if (helper_lead > 0) {
        emission.resize(burst_samples + helper_lead);
        std::move_backward(emission.begin(), emission.begin() + burst_samples, emission.end());
        std::fill_n(emission.begin(), helper_lead, IqSample{});
    }
    if (pair) {
        HelperBeacon beacon;
        if (!make_helper_beacon(emission, power, beacon, error)) return false;
        capture.high_pilot_mw = beacon.high_pilot_mw;
        capture.low_pilot_mw = beacon.low_pilot_mw;
        capture.auxiliary_mean_mw = beacon.auxiliary_mean_mw;
        for (std::size_t i = 0; i < emission.size(); ++i) emission[i] += beacon.samples[i];
    } else if (mode == BlindEmission::SinglePilot) {
        render_single_pilot(emission, capture);
    }

    if (fsk && scenario.radio.beacon == BeaconMode::Off) {
        capture.radio_drive = estimate_radio_drive(emission, power, RadioPeakModel::ShapedBurst);
        if (!capture.radio_drive)
            return reject(error, "The emitted FSK and cover exceed the modeled radio power range");
        capture.mean_mw = capture.radio_drive->mean_mw;
        capture.peak_mw = capture.radio_drive->sampled_peak_mw;
    } else {
        capture.mean_mw = mean_power(emission);
        for (const auto sample : emission) capture.peak_mw = std::max(capture.peak_mw, std::norm(Sample(sample)));
    }
    if (!std::isfinite(capture.mean_mw) || !std::isfinite(capture.peak_mw))
        return reject(error, "Blind emitted waveform exceeds the sampled numeric range");
    return true;
}

Sample noise_sample(mm::Rng& rng) {
    const double magnitude = std::sqrt(rng.exp1());
    return std::polar(magnitude, tau * rng.uniform());
}

bool propagate_capture(const BlindScenario& scenario, std::span<const IqSample> emission,
                       std::optional<std::size_t> helper_lead, BlindCapture& capture, std::string* error) {
    const auto& channel = scenario.channel;
    const double rate_scale = 1. + channel.sample_clock_error_ppm * 1e-6;
    const double rate = sample_rate_hz * rate_scale;
    const double delay = channel.delayed_path_seconds * sample_rate_hz;
    const double data_start = scenario.onset_samples + channel.arrival_offset_samples * rate_scale;
    const double source_start = data_start - helper_lead.value_or(0) * rate_scale;
    capture.actual_onset_samples = data_start;
    if (helper_lead) capture.helper_onset_samples = source_start;
    capture.nominal_end_samples = data_start + burst_samples * rate_scale;
    if (!emission.empty())
        capture.signal_end_samples = capture.nominal_end_samples + (delay + interpolation_support) * rate_scale;

    const double noise_gain = std::sqrt(channel.noise_variance_per_complex_sample);
    const double receive_gain = noise_gain * std::sqrt(mm::undb(channel.block_energy_over_noise_db) / sample_count)
        / std::sqrt(capture.power.fsk_reference_mw);
    const double rho = scenario.noise_correlation;
    const double innovation_gain = std::sqrt((1. - rho) * (1. + rho));
    mm::Rng noise_rng(scenario.seed, 0), initial_noise(scenario.seed, 0x61722d7374617465ULL);
    Sample ambient = rho != 0. ? noise_sample(initial_noise) : Sample{};

    mm::Rng phases(scenario.seed, 0x6c6f2d7068617365ULL);
    const auto lo_phase = tau * phases.uniform();
    Sample interferer{}, interferer_step{1., 0.};
    if (scenario.interferer) {
        interferer = std::polar(noise_gain * std::sqrt(scenario.interferer->power_over_noise), tau * phases.uniform());
        interferer_step = std::polar(1., tau * scenario.interferer->frequency_hz / rate);
    }
    const Sample interferer_initial = interferer;

    const bool two_ray = delay > 0. || channel.doppler_separation_hz > 0.;
    datapump::modem::detail::SpreadRay spread(rate, channel.doppler_separation_hz,
                                             scenario.seed ^ 0x7261792d73707264ULL);
    std::optional<DiffuseChannel> diffuse;
    if (channel.diffuse_doppler_width_hz > 0.)
        diffuse.emplace(channel.diffuse_doppler_width_hz, scenario.seed ^ 0x646966667573652dULL);

    capture.iq.resize(blind_record_samples);
    for (std::size_t i = 0; i < capture.iq.size(); ++i) {
        ambient = innovation_gain * noise_sample(noise_rng) + rho * ambient;
        const double coordinate = (static_cast<double>(i) - source_start) / rate_scale;
        const double elapsed = (static_cast<double>(i) - data_start) / rate;
        Sample direct{}, delayed{}, signal{};
        const bool on_support = !emission.empty() && coordinate > -interpolation_support &&
            coordinate < emission.size() + delay + interpolation_support;
        if (on_support) {
            direct = sample_blind_waveform(emission, coordinate);
            delayed = delay > 0. ? sample_blind_waveform(emission, coordinate - delay) : direct;
        }
        if (diffuse) {
            if (on_support) {
                const auto gains = diffuse->at(elapsed);
                signal = equal_ray_gain * (gains[0] * direct + gains[1] * delayed);
            }
        } else {
            // Keep the deterministic second ray's clock running during the preroll and quiet suffix.
            signal = two_ray ? spread.process(direct, delayed) : direct;
        }

        const double cycles = elapsed * (channel.oscillator_offset_hz + .5 * channel.oscillator_drift_hz_per_second * elapsed);
        const auto mixed = on_support ? receive_gain * signal * std::polar(1., lo_phase + tau * std::remainder(cycles, 1.))
            : Sample{};
        const auto analog = mixed + noise_gain * ambient + interferer;
        const double rail = scenario.adc_clip;
        if (!std::isfinite(analog.real()) || !std::isfinite(analog.imag()))
            return reject(error, "Blind receive samples exceed the numeric range");
        if (rail > 0. && (std::abs(analog.real()) > rail || std::abs(analog.imag()) > rail)) {
            ++capture.clip_count;
            capture.iq[i] = {static_cast<float>(std::clamp(analog.real(), -rail, rail)),
                             static_cast<float>(std::clamp(analog.imag(), -rail, rail))};
        } else {
            if (std::abs(analog.real()) > std::numeric_limits<float>::max() ||
                std::abs(analog.imag()) > std::numeric_limits<float>::max())
                return reject(error, "Blind receive samples exceed float32 support");
            capture.iq[i] = static_cast<IqSample>(analog);
        }
        if (scenario.interferer) {
            interferer *= interferer_step;
            if ((i & 4095U) == 4095U) {
                const auto phase = std::remainder(tau * (i + 1) * scenario.interferer->frequency_hz / rate, tau);
                interferer = interferer_initial * std::polar(1., phase);
            }
        }
    }
    return true;
}

} // namespace

bool render_blind_capture(const BlindScenario& scenario, BlindCapture& output, std::string* error) {
    try {
        if (!valid_scenario(scenario, error)) return false;
        BlindCapture capture;
        std::vector<IqSample> emission;
        std::optional<std::size_t> helper_lead;
        if (pair_emission(scenario.emission) || scenario.emission == BlindEmission::SinglePilot)
            helper_lead = static_cast<std::size_t>(std::llround(scenario.helper_lead_seconds * sample_rate_hz));
        if (!render_emission(scenario, capture, emission, helper_lead.value_or(0), error) ||
            !propagate_capture(scenario, emission, helper_lead, capture, error))
            return false;
        output = std::move(capture);
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return false;
    }
}

} // namespace matrix_detector_mockup
