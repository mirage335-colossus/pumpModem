#include "helper-beacon.hpp"

#include "replay.hpp"
#include "datapump/helper_carrier.hpp"

#include <array>
#include <cmath>
#include <exception>
#include <numbers>
#include <utility>

namespace matrix_detector_mockup {
namespace {

namespace helper = datapump::helper;
constexpr unsigned generator_rate_hz = 2 * sample_rate_hz;

}

bool make_helper_beacon(std::size_t count, double helper_mw, std::vector<IqSample>& output,
                        std::string* error) {
    if (count == 0 || count > 2 * sample_count || !std::isfinite(helper_mw) || helper_mw < 0.) {
        if (error) *error = "Helper simulation requires a bounded burst and finite nonnegative power";
        return false;
    }
    try {
        std::vector<IqSample> beacon(count);
        if (helper_mw > 0.) {
            constexpr double center_hz = first_frequency_hz + frequency_step_hz * (position_count / 2);
            const long double duration = static_cast<long double>(count) / sample_rate_hz;
            // Preserve the canonical envelope and metadata. Evaluate the
            // analytic source on the Matrix grid after translating to IQ.
            const helper::Plan plan{helper_mockup_high_pilot_hz, .5, 0., helper_mw / 1000.,
                helper::auxiliary_frequency_hz, helper::low_pilot_frequency_hz, false};
            const helper::Generator generator(helper::Options{}, plan);
            double sum = 0.;
            for (std::size_t index = 0; index < count; ++index) {
                const auto time = static_cast<long double>(index) / sample_rate_hz;
                const auto sample = generator.mix_analytic({}, time, generator_rate_hz, duration, 0.L);
                const auto shift_cycles = std::fmod(-center_hz * time, 1.L);
                beacon[index] = static_cast<IqSample>(sample * std::polar(1.,
                    2. * std::numbers::pi * static_cast<double>(shift_cycles)));
                sum += std::norm(std::complex<double>(beacon[index]));
            }
            const double mean = sum / static_cast<double>(count);
            if (!(mean > 0.) || !std::isfinite(mean)) {
                if (error) *error = "Helper waveform contains no finite energy in its burst";
                return false;
            }
            const float gain = static_cast<float>(std::sqrt(helper_mw / mean));
            if (!(gain > 0.) || !std::isfinite(gain)) {
                if (error) *error = "Helper power is outside the floating-point range";
                return false;
            }
            for (auto& sample : beacon) {
                sample *= gain;
                if (!std::isfinite(sample.real()) || !std::isfinite(sample.imag())) {
                    if (error) *error = "calibrated Helper waveform exceeds the floating-point range";
                    return false;
                }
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
    const RadioLayout unresolved{shared_radio_cover_band, false};
    if (!(settings.fsk_mw > 0.) || !(settings.full_output_mw > 0.) ||
        settings.full_output_mw / settings.fsk_mw > 1e9) return unresolved;

    helper::Options options;
    options.power_w = settings.full_output_mw / 1000. + settings.fsk_mw / 1000.;
    options.data_power_w = settings.fsk_mw / 1000.;
    if (!std::isfinite(options.power_w) || !(options.data_power_w > 0.)) return unresolved;
    helper::PowerReference reference;
    reference.helper_start_seconds = 0.L;
    reference.helper_end_seconds = 2.L * sample_count / sample_rate_hz;
    const helper::PlacementGuard guard(options, false, &reference);
    constexpr std::array candidates{
        shared_radio_cover_band,
        RadioCoverBand{1675., 2075., 50.},
        RadioCoverBand{1775., 1975., 50.},
        RadioCoverBand{1825., 1925., 50.}
    };
    for (const auto& band : candidates) {
        const double width = band.flat_upper_hz - band.flat_lower_hz;
        const helper::PlacementBand interval{band.flat_lower_hz + width / 2., width, 2. * band.transition_hz};
        try {
            if (guard.high_pilot_hz(interval, generator_rate_hz, helper_mockup_high_pilot_hz) == helper_mockup_high_pilot_hz)
                return {band, true};
        } catch (const datapump::Error&) {
            // A too-wide interval can fail on either side of the DATA band.
        }
    }
    return unresolved;
}

} // namespace matrix_detector_mockup
