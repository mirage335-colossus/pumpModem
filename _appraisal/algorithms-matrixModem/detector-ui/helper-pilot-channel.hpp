#pragma once

#include "helper-beacon.hpp"
#include "replay.hpp"
#include "datapump/helper_carrier.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace matrix_detector_mockup {

struct HelperPilotReference {
    // Capture samples from the Helper phase epoch to the analysis origin.
    double phase_offset_samples{};
    double clock_ratio{1.}; // Capture samples per nominal sample.
    bool allow_flat_single_phase{}; // Still requires independent detection of both pilots.
};

// A narrowband estimate from the received Helper pilots. The complex taps
// include the common unknown pilot amplitude. A DATA fit must account for its
// own complex amplitude. The receiver supplies the analysis origin and an
// assumed excess delay for the second tap.
class HelperPilotChannel {
public:
    using Complex = std::complex<double>;
    using Paths = std::array<Complex, 2>;
    static constexpr std::size_t aperture_samples = 128;
    static constexpr std::size_t medium_aperture_samples = 1024;
    static constexpr std::size_t long_aperture_samples = 2048;
    static constexpr std::size_t long_stride_samples = 256;

    // Coordinate in the original whole-band capture. A clear short estimate
    // takes priority. Optional long estimates only fill a missing aperture.
    [[nodiscard]] std::optional<Paths> paths_at(double coordinate) const {
        const double relative = coordinate - static_cast<double>(origin_);
        const auto fast = interpolate(relative, short_, aperture_samples, aperture_samples);
        if (fast) return fast;
        return interpolate(relative, long_, extended_samples_, long_stride_samples);
    }

    [[nodiscard]] std::size_t accepted_apertures() const { return short_accepted_; }
    [[nodiscard]] std::size_t accepted_long_apertures() const { return long_accepted_; }
    [[nodiscard]] double excess_delay_seconds() const { return delay_seconds_; }

private:
    static std::optional<Paths> interpolate(double relative, std::span<const std::optional<Paths>> path,
                                            std::size_t aperture, std::size_t stride) {
        if (path.empty() || !(relative >= 0. && relative < (path.size() - 1) * stride + aperture))
            return std::nullopt;
        const double grid_coordinate = (relative - (aperture - 1.) / 2.) / stride;
        const auto index = static_cast<std::size_t>(std::clamp(std::round(grid_coordinate), 0.,
                                                               static_cast<double>(path.size() - 1)));
        const auto& current = path[index];
        if (!current) return std::nullopt;
        const double from_center = grid_coordinate - static_cast<double>(index);
        const auto neighbor = from_center < 0. ? (index == 0 ? index : index - 1)
                                               : std::min(index + 1, path.size() - 1);
        if (!path[neighbor]) return current;
        const auto& other = *path[neighbor];
        const double weight = std::abs(from_center);
        return Paths{(*current)[0] + weight * (other[0] - (*current)[0]),
                     (*current)[1] + weight * (other[1] - (*current)[1])};
    }

    std::size_t origin_{};
    std::size_t short_accepted_{}, long_accepted_{};
    std::size_t extended_samples_{};
    double delay_seconds_{};
    std::vector<std::optional<Paths>> short_, long_;

    friend std::optional<HelperPilotChannel> estimate_helper_pilot_channel(
        std::span<const IqSample> samples, std::size_t source_origin, double excess_delay_seconds,
        double diffuse_width_hz, HelperPilotReference reference);
};

namespace detail {

inline constexpr double pilot_iq_center_hz = first_frequency_hz + frequency_step_hz * (position_count / 2);
inline constexpr double helper_high_baseband_hz = helper_mockup_high_pilot_hz - pilot_iq_center_hz;
inline constexpr double helper_low_baseband_hz = datapump::helper::low_pilot_frequency_hz - pilot_iq_center_hz;
inline constexpr double pilot_tau = 2. * std::numbers::pi;
inline constexpr std::array pilot_side_bins{-4, -3, 3, 4};

// The two pilots have an integral number of cycles per window. Align all
// apertures to the same nominal phase epoch; a Hann taper limits remote
// leakage, and the side probes skip its main lobe.
template<std::size_t samples>
const auto& pilot_projection_weights() {
    constexpr double high_bin = helper_high_baseband_hz * samples / sample_rate_hz;
    constexpr double low_bin = helper_low_baseband_hz * samples / sample_rate_hz;
    static_assert(high_bin == static_cast<int>(high_bin) && low_bin == static_cast<int>(low_bin));
    static const auto weights = [] {
        std::array<std::array<HelperPilotChannel::Complex, samples>, 2 * (1 + pilot_side_bins.size())> result{};
        for (std::size_t i = 0; i < samples; ++i) {
            const double time = static_cast<double>(i) / samples;
            const double window = (1. - std::cos(pilot_tau * (time + .5 / samples))) / samples;
            for (std::size_t pilot = 0; pilot < 2; ++pilot) {
                const double bin = pilot == 0 ? high_bin : low_bin;
                const auto base = pilot * (1 + pilot_side_bins.size());
                result[base][i] = std::polar(window, -pilot_tau * bin * time);
                for (std::size_t side = 0; side < pilot_side_bins.size(); ++side)
                    result[base + 1 + side][i] = std::polar(window, -pilot_tau * (bin + pilot_side_bins[side]) * time);
            }
        }
        return result;
    }();
    return weights;
}

template<std::size_t aperture_samples, std::size_t stride_samples>
std::vector<std::optional<HelperPilotChannel::Paths>> track_helper_pilot_apertures(
    std::span<const IqSample> samples, HelperPilotChannel::Complex high_phase,
    HelperPilotChannel::Complex low_phase, bool flat, double minimum_pilot_contrast,
    double minimum_prediction_contrast, std::size_t& accepted, HelperPilotReference reference) {
    using Complex = HelperPilotChannel::Complex;
    using Paths = HelperPilotChannel::Paths;
    constexpr std::size_t low_center = 1 + pilot_side_bins.size();
    constexpr double high_cycles = helper_high_baseband_hz * stride_samples / sample_rate_hz;
    constexpr double low_cycles = helper_low_baseband_hz * stride_samples / sample_rate_hz;
    static_assert(high_cycles == static_cast<int>(high_cycles) && low_cycles == static_cast<int>(low_cycles));
    if (samples.size() < aperture_samples) return {};
    const auto determinant = high_phase - low_phase;
    const double low_scale = std::sqrt(datapump::helper::low_pilot_relative_power);
    const bool reference_adjusted = reference.phase_offset_samples != 0. || reference.clock_ratio != 1.;
    const auto& weights = pilot_projection_weights<aperture_samples>();
    std::vector<std::optional<Paths>> path(1 + (samples.size() - aperture_samples) / stride_samples);
    for (std::size_t tile = 0; tile < path.size(); ++tile) {
        const auto input = samples.subspan(tile * stride_samples, aperture_samples);
        std::array<Complex, 2 * low_center> projected{};
        for (std::size_t bin = 0; bin < projected.size(); ++bin)
            for (std::size_t i = 0; i < aperture_samples; ++i)
                projected[bin] += Complex(input[i]) * weights[bin][i];
        Complex high = projected[0], low = projected[low_center] / low_scale;
        if (reference_adjusted) {
            // Nominal projection weights assume integral cycles per stride.
            // Remove the phase of each pilot at the center of this aperture
            // using its own frequency and the independent Helper epoch.
            const double center = tile * stride_samples + (aperture_samples - 1.) / 2.;
            const double phase_samples = (reference.phase_offset_samples - center * (reference.clock_ratio - 1.))
                / reference.clock_ratio;
            const double radians_per_hz = -pilot_tau * (phase_samples / sample_rate_hz);
            high *= std::polar(1., radians_per_hz * helper_high_baseband_hz);
            low *= std::polar(1., radians_per_hz * helper_low_baseband_hz);
        }
        const double high_power = std::norm(high), low_power = std::norm(low);
        if (!std::isfinite(high_power) || !std::isfinite(low_power))
            continue;
        double high_floor = 0., low_floor = 0.;
        for (std::size_t side = 1; side < low_center; ++side) {
            high_floor += std::norm(projected[side]);
            low_floor += std::norm(projected[low_center + side]);
        }
        high_floor /= pilot_side_bins.size();
        low_floor /= pilot_side_bins.size() * datapump::helper::low_pilot_relative_power;
        // Gates require both narrow pilots independently. The deterministic
        // float floor covers numerical residue in an otherwise quiet sideband.
        const double arithmetic_floor = 1e-12 * std::max(high_power, low_power);
        high_floor = std::max(high_floor, arithmetic_floor);
        low_floor = std::max(low_floor, arithmetic_floor);
        if (!(high_power > minimum_pilot_contrast * high_floor && low_power > minimum_pilot_contrast * low_floor))
            continue;

        Paths estimate{};
        const double observation_error = high_floor + low_floor;
        if (flat) {
            if (std::norm(high - low) <= 16. * observation_error) {
                estimate[0] = (low_floor * high + high_floor * low) / observation_error;
            } else {
                if (!reference.allow_flat_single_phase) continue;
                // A fixed phase error is absorbed by the unknown DATA
                // amplitude. Use the same pilot when relative phase disagrees.
                estimate[0] = high;
            }
        } else {
            estimate[1] = (high - low) / determinant;
            estimate[0] = low - estimate[1] * low_phase;
            const double maximum_prediction_error = 4. * observation_error / std::norm(determinant);
            if (!(std::norm(estimate[0]) + std::norm(estimate[1]) >
                  minimum_prediction_contrast * maximum_prediction_error)) continue;
        }
        path[tile] = estimate;
        ++accepted;
    }
    return path;
}

constexpr bool narrow_pilot_doppler(double width_hz) {
    return width_hz > 0. && width_hz <= 1.;
}

} // namespace detail

// Bound the latest sample that can support an interpolated estimate. Include
// the first centered aperture at the start of the configured calendar.
constexpr int helper_pilot_lookahead_samples(double diffuse_width_hz) {
    if (!detail::narrow_pilot_doppler(diffuse_width_hz)) return 2 * HelperPilotChannel::aperture_samples;
    return diffuse_width_hz <= .5 ? HelperPilotChannel::long_aperture_samples
                                 : HelperPilotChannel::medium_aperture_samples;
}

// The capture is full-band IQ at the nominal or estimated Matrix sample rate.
// The pilot phases share a Helper epoch and their steady power ratio is public.
// Keep only aperture statistics from this same received stream, including quiet
// intervals. The default phase reference places the Helper at source_origin.
inline std::optional<HelperPilotChannel> estimate_helper_pilot_channel(
    std::span<const IqSample> samples, std::size_t source_origin, double excess_delay_seconds,
    double diffuse_width_hz = 0., HelperPilotReference reference = {}) {
    if (source_origin > samples.size() || samples.size() - source_origin < HelperPilotChannel::aperture_samples
        || !std::isfinite(excess_delay_seconds) || excess_delay_seconds < 0.
        || excess_delay_seconds > tone_duration_seconds || !std::isfinite(reference.phase_offset_samples)
        || !std::isfinite(reference.clock_ratio) || reference.clock_ratio <= 0.)
        return std::nullopt;
    const auto high_phase = std::polar(1., -detail::pilot_tau * detail::helper_high_baseband_hz * excess_delay_seconds);
    const auto low_phase = std::polar(1., -detail::pilot_tau * detail::helper_low_baseband_hz * excess_delay_seconds);
    const bool flat = excess_delay_seconds == 0.;
    constexpr double maximum_condition = 8.;
    // Singular-value ratio of the two-pilot steering matrix. A real path may
    // have more than two taps; two pilots alone cannot test that assumption.
    if (!flat && (2. + std::abs(high_phase + low_phase)) > maximum_condition * std::abs(high_phase - low_phase))
        return std::nullopt;

    HelperPilotChannel channel;
    channel.origin_ = source_origin;
    channel.delay_seconds_ = excess_delay_seconds;
    const auto input = samples.subspan(source_origin);
    constexpr auto short_samples = HelperPilotChannel::aperture_samples;
    channel.short_ = detail::track_helper_pilot_apertures<short_samples, short_samples>(
        input, high_phase, low_phase, flat, 16., 16., channel.short_accepted_, reference);
    if (detail::narrow_pilot_doppler(diffuse_width_hz)) {
        // A weak stationary pilot can be visible over a longer aperture. The
        // narrower sidebands still exclude expected scatter in these profiles.
        // Require a 9 dB pilot margin and keep predicted reconstruction noise
        // below one quarter of the observed tap power scale.
        constexpr auto stride = HelperPilotChannel::long_stride_samples;
        if (diffuse_width_hz <= .5) {
            channel.extended_samples_ = HelperPilotChannel::long_aperture_samples;
            channel.long_ = detail::track_helper_pilot_apertures<HelperPilotChannel::long_aperture_samples, stride>(
                input, high_phase, low_phase, flat, 8., 4., channel.long_accepted_, reference);
        } else {
            channel.extended_samples_ = HelperPilotChannel::medium_aperture_samples;
            channel.long_ = detail::track_helper_pilot_apertures<HelperPilotChannel::medium_aperture_samples, stride>(
                input, high_phase, low_phase, flat, 8., 4., channel.long_accepted_, reference);
        }
    }
    return channel.short_accepted_ || channel.long_accepted_
        ? std::optional<HelperPilotChannel>{std::move(channel)} : std::nullopt;
}

} // namespace matrix_detector_mockup
