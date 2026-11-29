#include "radio-power.hpp"

#include "search_fft.hpp"

#include <bit>
#include <vector>

namespace matrix_detector_mockup {

std::optional<RadioDrivePlan> estimate_radio_drive(std::span<const std::complex<float>> emitted,
                                                  const RadioPowerPlan& power, RadioPeakModel model) {
    constexpr unsigned oversampling = 8;
    constexpr std::size_t maximum_shaped_samples = 131072;
    const auto count = emitted.size();
    const bool shaped = model == RadioPeakModel::ShapedBurst;
    if (emitted.empty() || !std::isfinite(power.full_output_mw) || power.full_output_mw <= 0. ||
        !std::isfinite(power.fsk_mw) || power.fsk_mw <= 0. || !std::isfinite(power.cover_mw) ||
        power.cover_mw < 0. || power.pilot_reference_mw != 0. || power.auxiliary_straight_mw != 0. ||
        (shaped && (count < 2 || count > maximum_shaped_samples || !std::has_single_bit(count)))) {
        return std::nullopt;
    }

    RadioDrivePlan result{.power = power};
    double sum_mw = 0.;
    for (const auto sample : emitted) {
        const double sample_mw = std::norm(std::complex<double>{sample});
        if (!std::isfinite(sample_mw)) return std::nullopt;
        sum_mw += sample_mw;
        result.sampled_peak_mw = std::max(result.sampled_peak_mw, sample_mw);
    }
    if (!std::isfinite(sum_mw) || sum_mw <= 0.) return std::nullopt;
    result.mean_mw = sum_mw / count;
    result.required_pep_mw = result.sampled_peak_mw;
    if (!shaped) return result;

    using datapump::modem::detail::search_fft::FloatPlan;
    using datapump::modem::detail::search_fft::fft;
    std::vector<std::complex<float>> interpolated(count * oversampling);
    auto spectrum = std::span(interpolated).first(count);
    const double peak_gain = 1. / std::sqrt(result.sampled_peak_mw);
    for (std::size_t index = 0; index < count; ++index)
        spectrum[index] = static_cast<std::complex<float>>(std::complex<double>{emitted[index]} * peak_gain);
    const FloatPlan plan(interpolated.size());
    fft(spectrum, false, plan);

    // Extend the signed-frequency spectrum. The even-length source's
    // Nyquist bin follows the negative frequencies for complex IQ.
    const auto half = count / 2;
    std::copy(spectrum.begin() + half, spectrum.end(), interpolated.end() - half);
    std::fill(spectrum.begin() + half, spectrum.end(), std::complex<float>{});
    fft(interpolated, true, plan);

    // Inverse FFT scales by the denser transform length. Restore the change
    // in normalization before converting the peak back to physical power.
    double reconstructed_peak = 0.;
    for (const auto sample : interpolated)
        reconstructed_peak = std::max(reconstructed_peak, std::norm(std::complex<double>{sample}));
    const double reconstructed_mw = result.sampled_peak_mw * reconstructed_peak * oversampling * oversampling;
    result.required_pep_mw = std::max(result.sampled_peak_mw, reconstructed_mw);
    result.peak_oversampling = oversampling;
    return result;
}

} // namespace matrix_detector_mockup
