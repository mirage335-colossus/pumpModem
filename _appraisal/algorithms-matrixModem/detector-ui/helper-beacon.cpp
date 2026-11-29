#include "helper-beacon.hpp"

#include "replay.hpp"
#include "datapump/helper_carrier.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <exception>
#include <numbers>
#include <optional>
#include <utility>

namespace matrix_detector_mockup {
namespace {

namespace helper = datapump::helper;
namespace native_fft = datapump::modem::detail::search_fft;
using Sample = std::complex<double>;
constexpr unsigned generator_rate_hz = 2 * sample_rate_hz;
constexpr double center_hz = first_frequency_hz + frequency_step_hz * (position_count / 2);
constexpr double tau = 2. * std::numbers::pi;
constexpr std::size_t nominal_burst_samples = 2 * sample_count;
constexpr std::size_t maximum_burst_samples = 4 * sample_count;

struct UnitBeacon {
    std::vector<Sample> pilots, auxiliary;
    double high_mean{};
    double pilot_peak{};
    double auxiliary_mean{};
    double auxiliary_peak{};
};

UnitBeacon render_unit_beacon(std::size_t count) {
    constexpr double unscaled_gain = .5;
    helper::Plan plan{helper_mockup_high_pilot_hz, unscaled_gain, 0., 0., 0., 0., false};
    const helper::Generator high({}, plan);
    plan.low_frequency_hz = helper::low_pilot_frequency_hz;
    const helper::Generator pair({}, plan);
    plan.auxiliary_frequency_hz = helper::auxiliary_frequency_hz;
    const helper::Generator all({}, plan);

    UnitBeacon result;
    result.pilots.resize(count);
    result.auxiliary.resize(count);
    const long double duration = static_cast<long double>(count) / sample_rate_hz;
    const double pilot_gain = unscaled_gain * helper::pilot_amplitude_fraction;
    const double auxiliary_gain = unscaled_gain * helper::auxiliary_amplitude_fraction;
    for (std::size_t i = 0; i < count; ++i) {
        const auto time = static_cast<long double>(i) / sample_rate_hz;
        const auto shift = std::polar(1., tau * static_cast<double>(std::fmod(-center_hz * time, 1.L)));
        const auto pair_sample = pair.mix_analytic({}, time, generator_rate_hz, duration, 0.L);
        const auto all_sample = all.mix_analytic({}, time, generator_rate_hz, duration, 0.L);
        const auto high_sample = high.mix_analytic({}, time, generator_rate_hz, duration, 0.L);
        // Extract the canonical metadata in double precision before applying
        // the potentially very large difference in component amplitudes.
        result.pilots[i] = pair_sample * shift / pilot_gain;
        result.auxiliary[i] = (all_sample - pair_sample) * shift / auxiliary_gain;
        result.high_mean += std::norm(high_sample / pilot_gain);
        result.pilot_peak = std::max(result.pilot_peak, std::abs(result.pilots[i]));
        result.auxiliary_mean += std::norm(result.auxiliary[i]);
        result.auxiliary_peak = std::max(result.auxiliary_peak, std::norm(result.auxiliary[i]));
    }
    result.high_mean /= count;
    result.auxiliary_mean /= count;
    // The canonical gates and metadata magnitude are bounded by one. A tiny
    // numerical excursion from subtracting the two renders must not exceed
    // the configured straight carrier ceiling.
    if (result.auxiliary_peak > 1.) {
        const double backoff = 1. / std::sqrt(result.auxiliary_peak);
        for (auto& sample : result.auxiliary) sample *= backoff;
        result.auxiliary_mean /= result.auxiliary_peak;
        result.auxiliary_peak = 1.;
    }
    return result;
}

const UnitBeacon& nominal_beacon() {
    static const UnitBeacon beacon = render_unit_beacon(nominal_burst_samples);
    return beacon;
}

struct BeaconSpectrum {
    std::vector<Sample> pilots, auxiliary;
    double normalization{};
};

BeaconSpectrum beacon_spectrum(const UnitBeacon& unit) {
    const std::size_t size = std::bit_ceil(unit.pilots.size());
    BeaconSpectrum spectrum{unit.pilots, unit.auxiliary, double(size) * unit.pilots.size()};
    spectrum.pilots.resize(size);
    spectrum.auxiliary.resize(size);
    const native_fft::DoublePlan plan(size);
    native_fft::fft(spectrum.pilots, false, plan);
    native_fft::fft(spectrum.auxiliary, false, plan);
    return spectrum;
}

const BeaconSpectrum& nominal_spectrum() {
    static const BeaconSpectrum spectrum = beacon_spectrum(nominal_beacon());
    return spectrum;
}

struct StrayComponents {
    double pilots{};
    double auxiliary{};
    double real_cross{};

    double combined(double pilot_gain, double auxiliary_gain) const {
        return std::max(0., pilot_gain * pilot_gain * pilots + auxiliary_gain * auxiliary_gain * auxiliary +
                            2. * pilot_gain * auxiliary_gain * real_cross);
    }
};

std::pair<int, int> protected_bins(std::size_t fft_size, const RadioCoverBand& band) {
    const double bins_per_hz = double(fft_size) / sample_rate_hz;
    return {static_cast<int>(std::ceil((band.flat_lower_hz - band.transition_hz - center_hz) * bins_per_hz)),
            static_cast<int>(std::floor((band.flat_upper_hz + band.transition_hz - center_hz) * bins_per_hz))};
}

std::size_t spectrum_index(int bin, std::size_t fft_size) {
    return bin < 0 ? fft_size - std::size_t(-bin) : std::size_t(bin);
}

StrayComponents stray_components(const BeaconSpectrum& spectrum, const RadioCoverBand& band) {
    // Full-burst Parseval normalization gives average mW after the component
    // gains are applied. The protected interval includes the two cover skirts.
    StrayComponents result;
    const auto [first, last] = protected_bins(spectrum.pilots.size(), band);
    for (int bin = first; bin <= last; ++bin) {
        const auto index = spectrum_index(bin, spectrum.pilots.size());
        const auto pilot = spectrum.pilots[index];
        const auto auxiliary = spectrum.auxiliary[index];
        result.pilots += std::norm(pilot);
        result.auxiliary += std::norm(auxiliary);
        result.real_cross += std::real(std::conj(pilot) * auxiliary);
    }
    result.pilots /= spectrum.normalization;
    result.auxiliary /= spectrum.normalization;
    result.real_cross /= spectrum.normalization;
    return result;
}

double power_ratio_db(double power_mw, double reference_mw) {
    return 10. * (std::log10(power_mw) - std::log10(reference_mw));
}

double sampled_stray_power(std::span<const IqSample> samples, const RadioCoverBand& band) {
    const auto size = std::bit_ceil(samples.size());
    const native_fft::DoublePlan plan(size);
    std::vector<Sample> transformed(samples.begin(), samples.end());
    transformed.resize(size);
    native_fft::fft(transformed, false, plan);
    double power = 0.;
    const auto [first, last] = protected_bins(size, band);
    for (int bin = first; bin <= last; ++bin)
        power += std::norm(transformed[spectrum_index(bin, size)]);
    return power / (double(size) * samples.size());
}

// Pilot power is additionally bounded with DATA absent so constructive or
// destructive interaction with a particular payload cannot raise its ceiling.
double max_pilot_gain(const UnitBeacon& unit, std::span<const IqSample> base,
                      double pilot_reference_mw, double power_limit_mw, double auxiliary_gain) {
    const double ceiling = std::sqrt(power_limit_mw);
    // Allow for conversion to float and the subsequent separate FSK addition.
    const double working_ceiling = ceiling * (1. - 4. * std::numeric_limits<float>::epsilon());
    double gain = std::min(std::sqrt(pilot_reference_mw), working_ceiling) / (working_ceiling * unit.pilot_peak);
    for (std::size_t i = 0; i < base.size(); ++i) {
        const auto background = (Sample(base[i]) + auxiliary_gain * unit.auxiliary[i]) / working_ceiling;
        const double remaining = 1. - std::norm(background);
        if (remaining < 0.) return 0.;
        const auto pilot = unit.pilots[i];
        if (std::norm(background + gain * pilot) <= 1.) continue;

        // |b + a p|^2 <= 1. The feasible interval starts at a=0. Use the
        // stable form of the upper root when the linear term is positive.
        const double power = std::norm(pilot);
        const double projection = std::real(std::conj(pilot) * background);
        const double root = std::sqrt(std::fma(power, remaining, projection * projection));
        const double upper = projection < 0. ? (root - projection) / power
                           : root + projection > 0. ? remaining / (root + projection) : 0.;
        gain = std::min(gain, upper);
    }
    return gain * working_ceiling;
}

bool valid_band(const RadioCoverBand& band) {
    return std::isfinite(band.flat_lower_hz) && std::isfinite(band.flat_upper_hz) &&
        std::isfinite(band.transition_hz) && band.transition_hz >= 0. &&
        band.flat_lower_hz < band.flat_upper_hz &&
        band.flat_lower_hz - band.transition_hz >= center_hz - sample_rate_hz / 2. &&
        band.flat_upper_hz + band.transition_hz < center_hz + sample_rate_hz / 2.;
}

} // namespace

bool make_helper_beacon(std::span<const IqSample> base, const RadioPowerPlan& plan,
                        HelperBeacon& output, std::string* error) {
    const auto reject = [error](const char* message) {
        if (error) *error = message;
        return false;
    };
    if (base.empty() || base.size() > maximum_burst_samples ||
        !std::isfinite(plan.full_output_mw) || !(plan.full_output_mw > 0.) ||
        !std::isfinite(plan.pilot_reference_mw) || plan.pilot_reference_mw < 0. ||
        !std::isfinite(plan.auxiliary_straight_mw) || plan.auxiliary_straight_mw < 0.) {
        return reject("Helper simulation requires a bounded burst and finite component powers");
    }
    for (const auto sample : base)
        if (!std::isfinite(sample.real()) || !std::isfinite(sample.imag()))
            return reject("Helper simulation requires finite DATA and cover samples");

    try {
        HelperBeacon beacon;
        beacon.samples.resize(base.size());
        if (plan.pilot_reference_mw > 0. || plan.auxiliary_straight_mw > 0.) {
            std::optional<UnitBeacon> short_beacon;
            if (base.size() != nominal_burst_samples) short_beacon.emplace(render_unit_beacon(base.size()));
            const auto& unit = short_beacon ? *short_beacon : nominal_beacon();
            const double auxiliary_gain = std::sqrt(plan.auxiliary_straight_mw);
            const double pilot_gain = unit.pilot_peak > 0. ? max_pilot_gain(unit, base, plan.pilot_reference_mw,
                plan.full_output_mw, auxiliary_gain) : 0.;
            beacon.high_pilot_straight_mw = pilot_gain * pilot_gain;
            beacon.high_pilot_mw = beacon.high_pilot_straight_mw * unit.high_mean;
            beacon.low_pilot_mw = beacon.high_pilot_mw * helper::low_pilot_relative_power;
            beacon.auxiliary_straight_mw = plan.auxiliary_straight_mw;
            beacon.auxiliary_mean_mw = beacon.auxiliary_straight_mw * unit.auxiliary_mean;
            beacon.auxiliary_peak_mw = beacon.auxiliary_straight_mw * unit.auxiliary_peak;
            beacon.pilot_peak_mw = std::pow(pilot_gain * unit.pilot_peak, 2.);
            beacon.pilot_admitted = pilot_gain > 0.;
            for (std::size_t i = 0; i < base.size(); ++i) {
                beacon.samples[i] = static_cast<IqSample>(pilot_gain * unit.pilots[i] + auxiliary_gain * unit.auxiliary[i]);
                if (!std::isfinite(beacon.samples[i].real()) || !std::isfinite(beacon.samples[i].imag()))
                    return reject("calibrated Helper waveform exceeds the floating-point range");
            }
        }
        output = std::move(beacon);
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return false;
    }
}

RadioLayout radio_layout(const RadioPowerSettings& settings) {
    if (settings.beacon == BeaconMode::Off) return {};
    RadioLayout unresolved{shared_radio_cover_band, false, std::numeric_limits<double>::infinity()};
    auto helper_settings = settings;
    helper_settings.cover_mode = CoverPowerMode::Off;
    RadioPowerPlan plan;
    if (!std::isfinite(settings.fsk_stray_limit_db) || !resolve_radio_power(helper_settings, plan)) return unresolved;
    const auto& unit = nominal_beacon();
    const auto& spectrum = nominal_spectrum();
    const double pilot_ceiling = std::sqrt(plan.pilot_reference_mw);
    const double pilot_gain = pilot_ceiling / unit.pilot_peak;
    const double auxiliary_gain = std::sqrt(plan.auxiliary_straight_mw);
    // A projection cannot increase the total sample-rounding error. Include
    // that error in the amplitude sum when screening very large ratios.
    const double storage_error = std::numeric_limits<float>::epsilon() * (pilot_ceiling + auxiliary_gain);
    constexpr std::array candidates{
        shared_radio_cover_band,
        RadioCoverBand{1675., 2075., 50.},
        RadioCoverBand{1775., 1975., 50.},
        RadioCoverBand{1825., 1925., 50.}
    };
    for (const auto& band : candidates) {
        if (band.flat_lower_hz - band.transition_hz < helper::auxiliary_frequency_hz + 450. ||
            band.flat_upper_hz + band.transition_hz > helper_mockup_high_pilot_hz - 450.) continue;
        const auto stray = stray_components(spectrum, band);
        const double amplitude = pilot_gain * std::sqrt(stray.pilots) + auxiliary_gain * std::sqrt(stray.auxiliary) + storage_error;
        const double stray_mw = amplitude * amplitude;
        const double stray_db = power_ratio_db(stray_mw, plan.fsk_reference_mw);
        if (stray_db <= settings.fsk_stray_limit_db) return {band, true, stray_db};
        if (band.flat_lower_hz == shared_radio_cover_band.flat_lower_hz) unresolved.sampled_stray_db = stray_db;
    }
    return unresolved;
}

HelperStrayMeasurement measure_helper_stray(const HelperBeacon& beacon,
                                           const RadioCoverBand& band, double fsk_reference_mw) {
    if (beacon.samples.empty() || !std::isfinite(fsk_reference_mw) || !(fsk_reference_mw > 0.) || !valid_band(band))
        return {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    if (beacon.high_pilot_straight_mw == 0. && beacon.auxiliary_straight_mw == 0.) return {};
    std::optional<BeaconSpectrum> short_spectrum;
    if (beacon.samples.size() != nominal_burst_samples)
        short_spectrum.emplace(beacon_spectrum(render_unit_beacon(beacon.samples.size())));
    const auto& spectrum = short_spectrum ? *short_spectrum : nominal_spectrum();
    const auto stray = stray_components(spectrum, band);
    const double pilot_gain = std::sqrt(beacon.high_pilot_straight_mw);
    const double legacy_gain = std::sqrt(helper::auxiliary_relative_power) * pilot_gain;
    return {power_ratio_db(sampled_stray_power(beacon.samples, band), fsk_reference_mw),
            power_ratio_db(stray.combined(pilot_gain, legacy_gain), fsk_reference_mw)};
}

} // namespace matrix_detector_mockup
