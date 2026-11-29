#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace matrix_fsk {

struct FadingNoiseFloor {
    double ambient_floor{};
    double cover_at_reference{};
    double gain_reference{};
    double nominal_floor{};

    double floor(double estimated_gain_power) const {
        if (!(estimated_gain_power >= 0.) || !std::isfinite(estimated_gain_power))
            return nominal_floor;
        const double estimate = ambient_floor + cover_at_reference * (estimated_gain_power / gain_reference);
        const double maximum = nominal_floor * 64.;
        const double minimum = std::max(std::numeric_limits<double>::min(), nominal_floor / 32.);
        return std::clamp(estimate, minimum, maximum);
    }
};

// Estimate E[|FFT bin|² | estimated |H|²] from received bins. Group medians
// resist the sparse DATA tones, narrowband interferers, and large noise draws.
// Under proper complex Gaussian noise, divide the median by ln(2) to recover
// mean power. Pilot gain units cancel against the fitted reference gain.
// A missing result means insufficient data or no resolved dependence.
inline std::optional<FadingNoiseFloor> fit_fading_noise(
        std::span<const float> estimated_gain_power, std::span<const float> bin_power, double nominal_floor) {
    if (estimated_gain_power.size() != bin_power.size() || !std::isfinite(nominal_floor)
        || nominal_floor < std::numeric_limits<double>::min()
        || nominal_floor > std::numeric_limits<double>::max() / 64.)
        return std::nullopt;

    struct Sample {
        float gain;
        float power;
    };
    constexpr std::size_t groups = 12;
    std::vector<Sample> samples;
    samples.reserve(bin_power.size());
    for (std::size_t i = 0; i < bin_power.size(); ++i) {
        const auto gain = estimated_gain_power[i];
        const auto power = bin_power[i];
        if (gain >= 0.f && std::isfinite(gain) && power >= 0.f && std::isfinite(power))
            samples.push_back({gain, power});
    }
    if (samples.size() < groups * 24) return std::nullopt;
    std::sort(samples.begin(), samples.end(), [](auto a, auto b) { return a.gain < b.gain; });
    const double reference_gain = samples[samples.size() / 2].gain;
    const double span = double(samples[3 * samples.size() / 4].gain) - samples[samples.size() / 4].gain;
    if (!(reference_gain > 0.) || span < .1 * reference_gain) return std::nullopt;

    const auto median = [](auto&& values) {
        auto mid = values.begin() + values.size() / 2;
        std::nth_element(values.begin(), mid, values.end());
        return *mid;
    };
    std::array<double, groups> gain{}, power{};
    std::vector<float> group_power;
    group_power.reserve(samples.size() / groups + 1);
    for (std::size_t group = 0; group < groups; ++group) {
        const auto begin = group * samples.size() / groups;
        const auto end = (group + 1) * samples.size() / groups;
        gain[group] = samples[begin + (end - begin) / 2].gain / reference_gain;
        group_power.clear();
        for (auto i = begin; i < end; ++i) group_power.push_back(samples[i].power);
        power[group] = median(group_power) / std::log(2.);
    }

    // Use widely separated pairs of conditional medians to keep narrow
    // gain intervals and a few contaminated groups out of the gradient.
    std::array<double, groups * (groups - 1) / 2> slopes{};
    std::size_t count = 0;
    const double minimum_separation = span / (2. * reference_gain);
    for (std::size_t i = 0; i < groups; ++i)
        for (std::size_t j = i + 1; j < groups; ++j)
            if (gain[j] - gain[i] >= minimum_separation)
                slopes[count++] = (power[j] - power[i]) / (gain[j] - gain[i]);
    if (count < groups) return std::nullopt;
    const double slope = median(std::span(slopes).first(count));
    // Flat-floor control. Compare the fitted interquartile change with
    // the approximate sampling scale of a quarter-block exponential median.
    const double relative_threshold = 3. / (std::log(2.) * std::sqrt(samples.size() / 4.));
    if (!(slope > 0.) || slope * span / reference_gain < nominal_floor * relative_threshold)
        return std::nullopt;

    std::array<double, groups> intercepts{};
    for (std::size_t i = 0; i < groups; ++i) intercepts[i] = power[i] - slope * gain[i];
    const double intercept = median(intercepts);
    const double minimum = std::max(std::numeric_limits<double>::min(), nominal_floor / 32.);
    const double ambient = std::clamp(intercept, minimum, nominal_floor);
    const double cover = std::clamp(intercept + slope - ambient, 0., nominal_floor * 64.);
    if (!(cover > 0.)) return std::nullopt;
    return FadingNoiseFloor{ambient, cover, reference_gain, nominal_floor};
}

} // namespace matrix_fsk
