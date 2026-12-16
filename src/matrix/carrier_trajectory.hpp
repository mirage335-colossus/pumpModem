#pragma once

#include "datapump/matrix/receiver.hpp"
#include "scoring.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace datapump::matrix::detail {

inline constexpr unsigned carrier_trajectory_sections = 4;
inline constexpr double carrier_wander_period_seconds = 86400.;
inline constexpr double declared_wander_fraction = .85;
inline constexpr double wide_offset_response_extent_bins = 8.;

// Bound a tone independently of its keyed position by taking the same
// nonnegative maximum over the legal pool at every requested carrier bin.
// Reject a nonfinite row even when the bad bin is outside this carrier range.
inline bool rolling_carrier_pool_maxima(std::span<const float, projection_bins> power,
                                       const Profile& profile, unsigned first_bin, std::span<float> maxima) {
    if (std::ranges::any_of(power, [](float value) { return !std::isfinite(value); })) return false;
    const auto positions = profile.position_count();
    const auto stride = 2 * profile.position_stride();
    constexpr auto mask = projection_bins - 1;
    const auto keep_max = [](float a, float b) { return std::max(a, b); };

    // Keep the direct contiguous sweep for narrow work. A full circular
    // pass costs one comparison per FFT bin for each doubling and each
    // appended position. Charge one more pass for the final extraction.
    const auto circular_passes = std::bit_width(positions) + std::popcount(positions) - 1;
    if (maxima.size() * positions <= projection_bins * circular_passes) {
        std::ranges::fill(maxima, 0.f);
        auto bin = std::size_t(first_bin);
        for (std::size_t position = 0; position < positions; ++position) {
            const auto head = std::min(maxima.size(), projection_bins - bin);
            std::ranges::transform(maxima.first(head), power.subspan(bin, head), maxima.begin(), keep_max);
            std::ranges::transform(maxima.subspan(head), power.first(maxima.size() - head),
                                   maxima.begin() + head, keep_max);
            bin = (bin + stride) & mask;
        }
        return true;
    }

    // If a row holds maxima over the first n positions, combining it
    // with the same row rotated by n positions doubles the pool. Append
    // one original power row when the next bit of the pool size is set.
    std::array<std::array<float, projection_bins>, 2> scratch;
    const float* source = power.data();
    float* next = scratch[0].data();
    std::size_t extent = 1;
    const auto combine = [&](const float* left, const float* right, std::size_t offset, float* output) {
        const auto head = projection_bins - offset;
        std::transform(left, left + head, right + offset, output, keep_max);
        std::transform(left + head, left + projection_bins, right, output + head, keep_max);
    };
    for (auto bit = std::bit_floor(positions) >> 1; bit; bit >>= 1) {
        combine(source, source, (extent * stride) & mask, next);
        extent *= 2;
        if (positions & bit) {
            combine(next, power.data(), (extent * stride) & mask, next);
            ++extent;
        }
        source = next;
        next = next == scratch[0].data() ? scratch[1].data() : scratch[0].data();
    }
    const auto head = std::min(maxima.size(), std::size_t(projection_bins - first_bin));
    const auto nonnegative = [](float value) { return std::max(0.f, value); };
    std::transform(source + first_bin, source + first_bin + head, maxima.begin(), nonnegative);
    std::transform(source, source + maxima.size() - head, maxima.begin() + head, nonnegative);
    return true;
}

struct CarrierTrajectoryPath {
    std::vector<int> offsets{};
    int first_shift = 0, last_shift = 0;
    double amplitude_hz = 0, phase = 0;
    double drift_hz_per_second = 0;
    // Extra frequency at the diagnostic origin after removing the linear drift.
    double center_delta_hz = 0;
};

struct CarrierTrajectoryGeometry {
    std::vector<CarrierTrajectoryPath> paths;
    unsigned sections_per_tone = 0;
    std::vector<unsigned> cell_edges;
    std::size_t rows() const { return paths.empty() ? 0 : paths.front().offsets.size(); }
};

struct WideOffsetHarmonicBasis {
    double half_angle, sin_scale, cos_scale, period_error_at_edge, amplitude_hz;
    double sine_step_hz;
};

struct WideOffsetTrajectory {
    double bin_hz;
    unsigned sections_per_tone;
    int slope_steps;
    double slope_step_hz_per_second;
    double residual_hz;
    int curvature_steps = 0;
    double curvature_step_hz = 0.;
    double maximum_slope_hz_per_second = 0.;
    double interpolation_error_scale_hz = 0.;
    std::optional<WideOffsetHarmonicBasis> harmonic = std::nullopt;
    bool rate_bounded = false;
};

// A rate bound does not imply a smooth or straight trajectory. For endpoints
// a and b, the distance from their chord at fractional time u is bounded by
// 2*S*T*u*(1-u). Bound the entire section, then allow for rounding the two
// endpoints and the projected section frequency (half a bin each).
inline WideOffsetTrajectory bounded_slew_trajectory(const Profile& profile, const Search& search, double bin) {
    const auto rate = double(profile.iq_rate());
    const auto duration = double(profile.block_samples()) / rate;
    const auto checkpoint = profile.acquisition_step_samples();
    const auto checkpoints = profile.tone_samples() / checkpoint;
    const auto slope = *search.carrier_slew_hz_per_second / (1. - search.clock_tolerance_ppm * 1.e-6);
    const auto max_sections = std::min<std::size_t>({checkpoints, 32, 4096 / profile.tone_count()});
    const auto sections = static_cast<unsigned>(std::clamp(
        std::ceil(2. * slope * double(profile.tone_samples()) / (bin * rate)), 1., double(max_sections)));
    const auto section_seconds = double((checkpoints + sections - 1) / sections * checkpoint) / rate;
    // A slope larger than the full offset span cannot create more endpoint pairs.
    const auto span = std::min(slope * duration, 2. * search.carrier_radius_hz);
    return {.bin_hz = bin, .sections_per_tone = sections,
        .slope_steps = int(std::ceil(span / bin)), .slope_step_hz_per_second = bin / duration,
        .residual_hz = (slope == 0. ? .5 * bin : bin) +
            std::min(.5 * slope * duration, 2. * search.carrier_radius_hz) +
            .5 * slope * section_seconds,
        .maximum_slope_hz_per_second = slope, .rate_bounded = true};
}

inline std::optional<WideOffsetTrajectory> wide_offset_trajectory(const Profile& profile, const Search& search) {
    if (!profile.wide_offset_pool() || !profile.valid_rolling_tone_hold() ||
        (profile.wide_capture_rolling_waveform() &&
         (!profile.wide_eme_capture || !search.wide_eme_carrier_bank || !search.carrier_slew_hz_per_second)) ||
        (profile.interleaved_rolling_waveform() && !search.carrier_slew_hz_per_second) ||
        !(search.carrier_radius_hz <= profile.capture_iq_edge_hz()) ||
        !(search.clock_tolerance_ppm >= 0 && search.clock_tolerance_ppm <= 1000) ||
        !(search.long_carrier_wander_hz > 0 && search.long_carrier_wander_hz <= search.carrier_radius_hz))
        return {};

    const auto bin = double(profile.iq_rate()) / projection_bins;
    if (const auto slew = search.carrier_slew_hz_per_second) {
        if (!(*slew >= 0.f && *slew <= maximum_declared_carrier_slew_hz_per_second)) return {};
        const auto bounded = bounded_slew_trajectory(profile, search, bin);
        if (bounded.residual_hz > wide_offset_response_extent_bins * profile.bin_spacing_hz()) return {};
        return bounded;
    }

    // The historical engineering stress assumes a 24-hour curve even in
    // the shorter affine and quadratic approximations of that curve.
    // Bound the common path over the entire DATA word, including all visits.
    // Section motion below still uses the duration of an individual tone.
    const auto duration = double(profile.block_samples()) / profile.iq_rate();
    const auto amplitude = declared_wander_fraction * search.long_carrier_wander_hz;
    const auto clock_scale = 1. / (1. - search.clock_tolerance_ppm * 1.e-6);
    const auto omega = 2. * std::numbers::pi * clock_scale / carrier_wander_period_seconds;
    const auto maximum_slope = amplitude * omega;
    const auto checkpoints = profile.tone_samples() / profile.acquisition_step_samples();
    const auto section_motion = [&](unsigned sections) {
        const auto longest = ((checkpoints + sections - 1) / sections) * profile.acquisition_step_samples();
        return .5 * maximum_slope * double(longest) / profile.iq_rate();
    };
    if (profile.cells_per_tone <= wide_offset_affine_max_hold) {
        const auto curvature = maximum_slope * omega * duration * duration / 8.;
        const auto step = bin / duration;
        for (unsigned sections : {1u, 2u, 4u}) {
            if (sections > checkpoints) break;
            const auto within_section = section_motion(sections);
            if (within_section > bin / 6.) continue;
            // The line through both rounded carrier endpoints is within half
            // a bin of the unrounded line. Section midpoint rounding adds
            // another half bin, and the f'' bound gives the chord error.
            const auto residual = bin + curvature + within_section;
            if (residual >= 2. * profile.bin_spacing_hz()) continue;
            return WideOffsetTrajectory{bin, sections, int(std::ceil(maximum_slope / step)), step, residual};
        }
        return {};
    }

    if (profile.daily_carrier_model()) {
        // The midpoint tunes the ordinary center grid. The two free
        // harmonic coefficients use sin and (cos-1), each scaled to unit
        // maximum excursion over this word. Search all coefficient cells
        // that could intersect the declared amplitude disk.
        constexpr auto daily_rate = 2. * std::numbers::pi / carrier_wander_period_seconds;
        const auto half_angle = daily_rate * duration / 2.;
        const auto sin_scale = std::sin(std::min(half_angle, std::numbers::pi / 2.));
        const auto cos_scale = 1. - std::cos(std::min(half_angle, std::numbers::pi));
        const auto cells = profile.cells_per_tone;
        double sine_bins = 4., cosine_bins = 4.;
        if (profile.position_pool == PositionPool::hf_full_rolling) {
            // Keep one-bin coverage for modest offsets and bound the number
            // of coefficient cells as the declared radius increases.
            sine_bins = cosine_bins = std::max(1., search.carrier_radius_hz / (8. * bin));
        } else if (cells == wide_offset_extended_two_visit_hold || wide_offset_daily_two_visit_hold(profile.copies, cells)) {
            // The deeper two-visit holds retain the established coefficient grid.
            sine_bins = 8;
            cosine_bins = 10;
        } else if (cells >= 78336) {
            sine_bins = 7;
            cosine_bins = 9;
        } else if (cells == 16384) {
            cosine_bins = 8;
        }
        const auto sine_step = sine_bins * bin / sin_scale;
        const auto cosine_step = cosine_bins * bin / cos_scale;
        const auto section_divisor = cells > 16384 ? 1.5 : 3.;
        const auto nominal_section = unsigned(std::min(double(checkpoints),
            std::floor(bin * profile.iq_rate() / (section_divisor * maximum_slope * profile.acquisition_step_samples()))));
        // Keep the per-aperture row workspace bounded for the longest
        // holds. Wider sections charge their actual extra drift below.
        const auto max_sections = 4096 / profile.tone_count();
        const auto minimum_section = (checkpoints + max_sections - 1) / max_sections;
        const auto max_section = std::max(std::size_t(nominal_section), minimum_section);
        const auto sections = unsigned((checkpoints + max_section - 1) / max_section);
        // Phase is free at the midpoint. Any clock stretch only changes
        // the subsequent angle. The sinusoid is amplitude-Lipschitz.
        const auto relative_clock_error = double(search.clock_tolerance_ppm) /
            (1.e6 - search.clock_tolerance_ppm);
        const auto period_error = amplitude * half_angle * relative_clock_error;
        const auto max_error_angle = std::min(half_angle, std::atan2(sine_step, -cosine_step));
        const auto max_coefficient_error = .5 * (sine_step * std::sin(max_error_angle) +
            cosine_step * (1. - std::cos(max_error_angle)));
        return WideOffsetTrajectory{
            .bin_hz = bin,
            .sections_per_tone = sections,
            .slope_steps = int(std::floor(amplitude / sine_step + .5)),
            .slope_step_hz_per_second = sine_step * daily_rate,
            .residual_hz = bin + max_coefficient_error + section_motion(sections) + period_error,
            .curvature_steps = int(std::floor(amplitude / cosine_step + .5)),
            .curvature_step_hz = cosine_bins * bin,
            .maximum_slope_hz_per_second = maximum_slope,
            .harmonic = WideOffsetHarmonicBasis{half_angle, sin_scale, cos_scale, period_error, amplitude, sine_bins * bin}};
    }

    // Fit f(x) = center + linear*x + quadratic*x^2 on normalized word time
    // x in [-1,1], using the three Chebyshev nodes 0 and ±sqrt(3)/2. The
    // coefficient bounds follow from the first and second divided differences.
    // Lagrange interpolation bounds the residual by the third derivative
    // times |x*(x*x - 3/4)|/6, whose polynomial factor is at most 1/4.
    const auto half_angle = omega * duration / 2.;
    const auto interpolation_error_scale = amplitude * half_angle * half_angle * half_angle / 6.;
    // Most of a word is less sensitive to coefficient error than its edges.
    // Use a wider lattice for the longer or two-visit shapes to avoid growing
    // the joint bank faster than the shared power history can be scored.
    const auto coefficient_step = (profile.copies > 1 || profile.cells_per_tone > 3200 ? 4. : 2.) * bin;
    const auto linear_steps = int(std::floor(amplitude * half_angle / coefficient_step + .5));
    const auto quadratic_steps = int(std::floor(.5 * amplitude * half_angle * half_angle / coefficient_step + .5));
    // On the wide IF, the 16-checkpoint merge can span a sixth of a bin
    // even at one stored row. Allow a quarter bin and charge the actual
    // within-section excursion to the spectral aperture below.
    const auto section_motion_limit = profile.wide_if_capture ? bin / 4. : bin / 6.;
    for (unsigned sections = 1; sections <= 32; sections *= 2) {
        const auto used_sections = std::min(sections, unsigned(checkpoints));
        const auto within_section = section_motion(used_sections);
        if (within_section <= section_motion_limit) {
            const auto residual = interpolation_error_scale / 4. + coefficient_step + bin + within_section;
            return WideOffsetTrajectory{bin, used_sections, linear_steps, 2. * coefficient_step / duration,
                residual, quadratic_steps, coefficient_step, maximum_slope, interpolation_error_scale};
        }
        if (used_sections == checkpoints) break;
    }
    return {};
}

inline std::vector<unsigned> wide_offset_trajectory_edges(const Profile& profile, unsigned sections) {
    std::vector<unsigned> edges(sections + 1);
    const auto checkpoint_cells = profile.acquisition_step_samples() / cell_samples;
    const auto checkpoints = profile.cells_per_tone / checkpoint_cells;
    for (unsigned part = 0; part <= sections; ++part)
        edges[part] = (checkpoints * part / sections) * checkpoint_cells;
    return edges;
}

inline std::vector<double> wide_offset_trajectory_midpoints(const Profile& profile, std::span<const unsigned> edges) {
    std::vector<double> midpoints;
    midpoints.reserve(profile.tone_count() * (edges.size() - 1));
    for (std::size_t tone = 0; tone < profile.tone_count(); ++tone)
        for (std::size_t part = 1; part < edges.size(); ++part)
            midpoints.push_back(profile.tone_offset(tone) + .5 * cell_samples * (edges[part - 1] + edges[part]));
    return midpoints;
}

struct WideOffsetSectionBound {
    double residual_hz, fraction;
};

inline std::pair<double, double> wide_offset_harmonic_coordinates(const WideOffsetHarmonicBasis& basis, double x) {
    const auto angle = basis.half_angle * x;
    return {std::sin(angle) / basis.sin_scale, (std::cos(angle) - 1.) / basis.cos_scale};
}

inline std::vector<WideOffsetSectionBound> wide_offset_trajectory_section_bounds_hz(
        const Profile& profile, const WideOffsetTrajectory& geometry) {
    if (geometry.curvature_step_hz == 0. && !geometry.rate_bounded) return {{geometry.residual_hz, 1.}};
    const auto edges = wide_offset_trajectory_edges(profile, geometry.sections_per_tone);
    const double samples = profile.block_samples();
    std::vector<WideOffsetSectionBound> bounds;
    bounds.reserve(profile.tone_count() * geometry.sections_per_tone);
    for (unsigned tone = 0; tone < profile.tone_count(); ++tone) {
        for (unsigned part = 0; part < geometry.sections_per_tone; ++part) {
            const auto midpoint = profile.tone_offset(tone) + .5 * cell_samples * (edges[part] + edges[part + 1]);
            const auto x = 2. * midpoint / samples - 1.;
            const auto cells = edges[part + 1] - edges[part];
            const auto seconds = double(cells * cell_samples) / profile.iq_rate();
            if (geometry.rate_bounded) {
                // Use the whole-word chord error at this section's midpoint.
                const auto slope = geometry.maximum_slope_hz_per_second;
                const auto chord = .5 * slope * (samples / profile.iq_rate()) * std::max(0., 1. - x * x);
                bounds.push_back({std::min(geometry.residual_hz, geometry.bin_hz + chord + .5 * slope * seconds),
                                  double(cells * cell_samples) / samples});
                continue;
            }
            // Half a bin each for the center and section rounding, plus
            // the basis-weighted coefficient errors at the section midpoint.
            auto coefficient_error = .5 * geometry.curvature_step_hz * (std::abs(x) + x * x);
            auto model_error = geometry.interpolation_error_scale_hz * std::abs(x * (x * x - .75));
            if (geometry.harmonic) {
                const auto& basis = *geometry.harmonic;
                const auto [sine, cosine] = wide_offset_harmonic_coordinates(basis, x);
                coefficient_error = .5 * (basis.sine_step_hz * std::abs(sine) +
                    geometry.curvature_step_hz * std::abs(cosine));
                model_error = basis.period_error_at_edge * std::abs(x);
            }
            const auto quantization = geometry.bin_hz + coefficient_error;
            const auto motion = .5 * geometry.maximum_slope_hz_per_second * seconds;
            bounds.push_back({quantization + model_error + motion, seconds * profile.iq_rate() / samples});
        }
    }
    return bounds;
}

struct WideOffsetHarmonicCell {
    int sine_index, cosine_index, first_shift, last_shift;
    double sine_hz, cosine_hz;
};

template<class Visit>
inline void visit_wide_offset_harmonic_cells(const Search& search, const WideOffsetTrajectory& geometry, Visit&& visit) {
    const auto& basis = *geometry.harmonic;
    const auto bin = geometry.bin_hz;
    const auto shifts = int(std::ceil(search.carrier_radius_hz / bin));
    const auto radius = double(search.carrier_radius_hz) + .5 * bin;
    const auto sine_step = basis.sine_step_hz / basis.sin_scale;
    const auto cosine_step = geometry.curvature_step_hz / basis.cos_scale;
    for (int slope = -geometry.slope_steps; slope <= geometry.slope_steps; ++slope) {
        const auto sine = slope * sine_step;
        const auto min_sine = std::max(0., std::abs(sine) - .5 * sine_step);
        if (min_sine > basis.amplitude_hz) continue;
        const auto max_cosine = std::sqrt((basis.amplitude_hz - min_sine) * (basis.amplitude_hz + min_sine));
        for (int curvature = -geometry.curvature_steps; curvature <= geometry.curvature_steps; ++curvature) {
            const auto cosine = curvature * cosine_step;
            const auto low_cosine = std::max(-max_cosine, cosine - .5 * cosine_step);
            const auto high_cosine = std::min(max_cosine, cosine + .5 * cosine_step);
            if (high_cosine < low_cosine) continue;
            // For any true coefficients (u,v) in this cell, the bias
            // is c-v for midpoint carrier c, and |c-v|+hypot(u,v) <= R.
            // At minimum |u|, the continuous family of center intervals
            // contains every v in its range. v ± hypot(u,v) are monotone,
            // so the union has just these two endpoints. Include half a
            // bin for center rounding.
            const int first = std::max(-shifts, int(std::ceil(
                (low_cosine + std::hypot(min_sine, low_cosine) - radius) / bin)));
            const int last = std::min(shifts, int(std::floor(
                (high_cosine - std::hypot(min_sine, high_cosine) + radius) / bin)));
            if (first <= last) visit(WideOffsetHarmonicCell{slope, curvature, first, last, sine, cosine});
        }
    }
}

struct WideOffsetTrajectoryWork {
    std::size_t paths = 0, centers = 0, rows = 0;
};

inline WideOffsetTrajectoryWork wide_offset_harmonic_work(const Profile& profile, const Search& search,
        const WideOffsetTrajectory& geometry) {
    WideOffsetTrajectoryWork work;
    if (!geometry.harmonic) return work;
    visit_wide_offset_harmonic_cells(search, geometry, [&](const WideOffsetHarmonicCell& cell) {
        ++work.paths;
        work.centers += cell.last_shift - cell.first_shift + 1;
    });
    // Every center corresponds to an in-envelope carrier in this cell.
    // Its rounded row offsets are already within radius + residual, so
    // the receiver's defensive per-row clamp cannot reduce this count.
    if (work.paths) work.rows = profile.tone_count() * geometry.sections_per_tone;
    return work;
}

inline bool wide_offset_keeps_constant_path(const WideOffsetTrajectory& geometry, const Search& search) {
    return geometry.rate_bounded || geometry.harmonic ||
        (geometry.curvature_step_hz > 0. && !search.wide_offset_section_bins.empty());
}

inline double wide_offset_center_guard_hz(const WideOffsetTrajectory& geometry) {
    // Both endpoints of the bounded chord are inside the absolute offset
    // envelope before rounding. Its projected center needs only rounding
    // room, while the signal response separately charges chord mismatch.
    return geometry.rate_bounded ? (geometry.slope_steps ? geometry.bin_hz : .5 * geometry.bin_hz) :
        geometry.residual_hz;
}

inline int wide_offset_section_shift_limit(const Search& search, const WideOffsetTrajectory& geometry) {
    // A legal real carrier can round just outside its declared endpoints.
    // Retain such a bin only within the proved approximation allowance.
    return int(std::floor((search.carrier_radius_hz + wide_offset_center_guard_hz(geometry)) / geometry.bin_hz));
}

inline std::pair<int, int> wide_offset_center_range(int first, int last, int section_limit, int minimum, int maximum) {
    return {std::max(first, -section_limit - minimum), std::min(last, section_limit - maximum)};
}

inline int round_wide_offset_shift(double offset) {
    // Half-up ties commute with integer center translations.
    return int(std::floor(offset + .5));
}

inline double wide_offset_affine_shift(double drift, double fractional_center,
        double midpoint, double samples, double rate, double bin) {
    return fractional_center + drift * ((midpoint - .5 * samples) / rate) / bin;
}

inline std::pair<int, int> wide_offset_affine_centers(const WideOffsetTrajectory& geometry,
        const Search& search, int slope, int shifts) {
    if (!geometry.rate_bounded) return {-shifts, shifts};
    // Integer endpoints of the rounded chord are themselves legal rounded
    // carrier bins. Drop only centers whose endpoint pair cannot intersect
    // the absolute offset envelope. Half-bin ties are rounded upwards.
    const auto radius = search.carrier_radius_hz / geometry.bin_hz;
    const auto low = round_wide_offset_shift(-radius);
    const auto high = round_wide_offset_shift(radius);
    const auto parity = slope % 2 != 0 ? 1 : 0;
    const auto distance = std::abs(slope);
    return {low - (parity - distance) / 2, high - (parity + distance) / 2};
}

inline double wide_offset_quadratic_shift(double step_bins, double x, int slope, int curvature) {
    return step_bins * x * (slope + curvature * x);
}

template<class Visit>
inline void visit_wide_offset_polynomial_coefficients(const WideOffsetTrajectory& geometry,
        bool keep_constant, Visit&& visit) {
    for (int slope = -geometry.slope_steps; slope <= geometry.slope_steps; ++slope)
        for (int curvature = -geometry.curvature_steps; curvature <= geometry.curvature_steps; ++curvature)
            if (keep_constant || slope || curvature) visit(slope, curvature);
}

inline WideOffsetTrajectoryWork wide_offset_polynomial_work(const Profile& profile, const Search& search,
        const WideOffsetTrajectory& geometry) {
    WideOffsetTrajectoryWork work;
    if (geometry.harmonic) return work;
    const auto edges = wide_offset_trajectory_edges(profile, geometry.sections_per_tone);
    const auto midpoints = wide_offset_trajectory_midpoints(profile, edges);
    const auto bin = geometry.bin_hz;
    const auto shifts = int(std::ceil(search.carrier_radius_hz / bin));
    const auto section_limit = wide_offset_section_shift_limit(search, geometry);
    const auto samples = double(profile.block_samples());
    const auto keep_constant = wide_offset_keeps_constant_path(geometry, search);
    const auto count = [&](int minimum, int maximum, std::pair<int, int> centers) {
        if (!keep_constant && minimum == maximum) return;
        const auto [first, last] = wide_offset_center_range(centers.first, centers.second, section_limit, minimum, maximum);
        if (first > last) return;
        ++work.paths;
        work.centers += last - first + 1;
    };
    if (geometry.curvature_step_hz == 0.) {
        const auto rate = double(profile.iq_rate());
        visit_wide_offset_polynomial_coefficients(geometry, keep_constant, [&](int slope, int) {
            const auto drift = slope * geometry.slope_step_hz_per_second;
            const auto fraction = slope % 2 ? .5 : 0.;
            const auto first = round_wide_offset_shift(wide_offset_affine_shift(
                drift, fraction, midpoints.front(), samples, rate, bin));
            const auto last = round_wide_offset_shift(wide_offset_affine_shift(
                drift, fraction, midpoints.back(), samples, rate, bin));
            count(std::min(first, last), std::max(first, last), wide_offset_affine_centers(geometry, search, slope, shifts));
        });
    } else {
        std::vector<double> coordinates;
        coordinates.reserve(midpoints.size());
        for (const auto midpoint : midpoints) coordinates.push_back(2. * midpoint / samples - 1.);
        const auto step_bins = geometry.curvature_step_hz / bin;
        visit_wide_offset_polynomial_coefficients(geometry, keep_constant, [&](int slope, int curvature) {
            const auto shifted = [&](double x) {
                return round_wide_offset_shift(wide_offset_quadratic_shift(step_bins, x, slope, curvature));
            };
            const auto first = shifted(coordinates.front());
            const auto last = shifted(coordinates.back());
            auto minimum = std::min(first, last), maximum = std::max(first, last);
            if (curvature) {
                // The polynomial is monotone on each side of its vertex.
                // Include both neighboring rows before applying the clamp.
                const auto vertex = -slope / (2. * curvature);
                const auto upper = std::ranges::lower_bound(coordinates, vertex);
                if (upper != coordinates.begin() && upper != coordinates.end()) {
                    const auto below = shifted(*(upper - 1));
                    const auto above = shifted(*upper);
                    minimum = std::min({minimum, below, above});
                    maximum = std::max({maximum, below, above});
                }
            }
            count(minimum, maximum, {-shifts, shifts});
        });
    }
    if (work.paths) work.rows = midpoints.size();
    return work;
}

inline CarrierTrajectoryGeometry wide_offset_carrier_trajectories(const Profile& profile, const Search& search) {
    CarrierTrajectoryGeometry bank;
    const auto geometry = wide_offset_trajectory(profile, search);
    if (!geometry) return bank;

    bank.sections_per_tone = geometry->sections_per_tone;
    bank.cell_edges = wide_offset_trajectory_edges(profile, bank.sections_per_tone);

    const auto bin = geometry->bin_hz;
    const auto shifts = int(std::ceil(search.carrier_radius_hz / bin));
    const auto section_shifts = wide_offset_section_shift_limit(search, *geometry);
    const auto samples = double(profile.block_samples());
    const auto rate = double(profile.iq_rate());
    const auto midpoints = wide_offset_trajectory_midpoints(profile, bank.cell_edges);

    const auto keep_constant = wide_offset_keeps_constant_path(*geometry, search);
    const auto add_path = [&](CarrierTrajectoryPath path, int first, int last, const auto& offset_at) {
        if (last < first) return;
        path.offsets.reserve(midpoints.size());
        for (std::size_t row = 0; row < midpoints.size(); ++row)
            path.offsets.push_back(round_wide_offset_shift(offset_at(row)));
        const auto [minimum, maximum] = std::ranges::minmax(path.offsets);
        if (!keep_constant && minimum == maximum) return;
        const auto range = wide_offset_center_range(first, last, section_shifts, minimum, maximum);
        path.first_shift = range.first;
        path.last_shift = range.second;
        if (path.first_shift <= path.last_shift) bank.paths.push_back(std::move(path));
    };

    if (geometry->harmonic) {
        const auto& basis = *geometry->harmonic;
        std::vector<std::pair<double, double>> coordinates;
        coordinates.reserve(midpoints.size());
        for (const auto midpoint : midpoints)
            coordinates.push_back(wide_offset_harmonic_coordinates(basis, 2. * midpoint / samples - 1.));
        const auto sine_bins = basis.sine_step_hz / bin;
        const auto cosine_bins = geometry->curvature_step_hz / bin;
        const auto sine_at_onset = -std::sin(basis.half_angle);
        const auto cosine_at_onset = std::cos(basis.half_angle);
        constexpr auto daily_rate = 2. * std::numbers::pi / carrier_wander_period_seconds;
        visit_wide_offset_harmonic_cells(search, *geometry, [&](const WideOffsetHarmonicCell& cell) {
            const auto drift = daily_rate * (cell.sine_hz * cosine_at_onset - cell.cosine_hz * sine_at_onset);
            const auto onset_delta = cell.sine_hz * sine_at_onset + cell.cosine_hz * (cosine_at_onset - 1.);
            // The receipt subtracts a midpoint-to-onset ramp. Report
            // the harmonic fit's actual onset frequency and local slope.
            add_path({.drift_hz_per_second = drift, .center_delta_hz = onset_delta + .5 * samples / rate * drift},
                cell.first_shift, cell.last_shift, [&](std::size_t row) {
                    const auto [sine_basis, cosine_basis] = coordinates[row];
                    return cell.sine_index * sine_bins * sine_basis + cell.cosine_index * cosine_bins * cosine_basis;
                });
        });
    } else if (geometry->curvature_step_hz == 0.) {
        visit_wide_offset_polynomial_coefficients(*geometry, keep_constant, [&](int slope, int) {
            const auto drift = slope * geometry->slope_step_hz_per_second;
            // Odd endpoint differences imply a half-integer midpoint. The
            // slope already fixes that fraction, so no extra center trials.
            const auto fractional_center = slope % 2 ? .5 : 0.;
            const auto [first, last] = wide_offset_affine_centers(*geometry, search, slope, shifts);
            add_path({.drift_hz_per_second = drift, .center_delta_hz = fractional_center * bin}, first, last,
                [&](std::size_t row) {
                    return wide_offset_affine_shift(drift, fractional_center, midpoints[row], samples, rate, bin);
                });
        });
    } else {
        const auto step_bins = geometry->curvature_step_hz / bin;
        visit_wide_offset_polynomial_coefficients(*geometry, keep_constant, [&](int slope, int curvature) {
            add_path({.drift_hz_per_second = slope * geometry->slope_step_hz_per_second,
                      .center_delta_hz = curvature * geometry->curvature_step_hz}, -shifts, shifts, [&](std::size_t row) {
                const auto x = 2. * midpoints[row] / samples - 1.;
                return wide_offset_quadratic_shift(step_bins, x, slope, curvature);
            });
        });
    }
    return bank;
}

// Form the exact bank shared by the planner's work estimate and the receiver.
inline CarrierTrajectoryGeometry carrier_trajectories(const Profile& profile, const Search& search) {
    if (profile.wide_offset_pool()) return wide_offset_carrier_trajectories(profile, search);
    CarrierTrajectoryGeometry bank;
    if (profile.copies > 4 || !valid_long_tone_hold(profile.copies, profile.cells_per_tone) ||
        !(search.long_carrier_wander_hz > 0)) return bank;

    constexpr double tau = 2 * std::numbers::pi;
    constexpr float bin_hz = float(sample_rate) / projection_bins;
    const auto shift_count = int(std::ceil(search.carrier_radius_hz / bin_hz));
    const auto block = profile.block_samples();
    const auto checkpoint_cells = profile.acquisition_step_samples() / cell_samples;
    const auto checkpoints = profile.cells_per_tone / checkpoint_cells;
    // Longer words add sections instead of increasing the time covered by
    // a single midpoint. The section count is independent of the interleave.
    bank.sections_per_tone = carrier_trajectory_sections * profile.long_checkpoint_factor() / profile.copies;
    bank.cell_edges.resize(bank.sections_per_tone + 1);
    for (unsigned part = 0; part <= bank.sections_per_tone; ++part)
        bank.cell_edges[part] = (checkpoints * part / bank.sections_per_tone) * checkpoint_cells;
    std::vector<double> midpoints(profile.tone_count() * bank.sections_per_tone);
    for (unsigned tone = 0; tone < profile.tone_count(); ++tone) {
        for (unsigned part = 0; part < bank.sections_per_tone; ++part) {
            const auto midpoint = profile.tone_offset(tone) +
                .5 * cell_samples * (bank.cell_edges[part] + bank.cell_edges[part + 1]);
            midpoints[tone * bank.sections_per_tone + part] = midpoint / block;
        }
    }

    const auto word_seconds = double(block) / profile.iq_rate();
    const auto aperture_phase = tau * word_seconds / carrier_wander_period_seconds;
    const auto maximum_amplitude = double(search.long_carrier_wander_hz);
    const auto amplitude_count = unsigned(std::ceil(maximum_amplitude / bin_hz));
    // Compare the complete continuous path to the physical capture
    // radius, allowing half a bin to round the unknown center.
    const auto radius = search.carrier_radius_hz + .5 * bin_hz;
    const auto add_path = [&](CarrierTrajectoryPath path, double low, double high, const auto& offset_at) {
        path.first_shift = std::max(-shift_count, int(std::ceil((-radius - low) / bin_hz)));
        path.last_shift = std::min(shift_count, int(std::floor((radius - high) / bin_hz)));
        if (path.first_shift > path.last_shift) return;
        path.offsets.resize(midpoints.size());
        for (std::size_t row = 0; row < midpoints.size(); ++row)
            path.offsets[row] = int(std::lround(offset_at(midpoints[row]) / bin_hz));
        // A constant integer correction is in the ordinary center search.
        if (std::ranges::all_of(path.offsets, [&](int offset) { return offset == path.offsets.front(); })) return;
        bank.paths.push_back(std::move(path));
    };
    for (unsigned step = 1; step <= amplitude_count; ++step) {
        const auto amplitude = std::min(double(bin_hz) * step, maximum_amplitude);
        for (int direction : {-1, 1}) {
            const auto signed_amplitude = direction * amplitude;
            add_path(CarrierTrajectoryPath{.drift_hz_per_second = 2 * signed_amplitude / word_seconds},
                     -amplitude, amplitude, [=](double t) { return signed_amplitude * (2 * t - 1); });
        }
        const auto phase_count = std::max(8u, std::bit_ceil(unsigned(std::ceil(tau * amplitude / bin_hz))));
        for (unsigned trial = 0; trial < phase_count; ++trial) {
            const auto phase = tau * trial / phase_count;
            const auto final_phase = phase + aperture_phase;
            const auto contains = [&](double extremum) {
                return extremum + std::ceil((phase - extremum) / tau) * tau <= final_phase;
            };
            const auto first_value = std::sin(phase);
            const auto last_value = std::sin(final_phase);
            const auto low = amplitude * (contains(-tau / 4) ? -1. : std::min(first_value, last_value));
            const auto high = amplitude * (contains(tau / 4) ? 1. : std::max(first_value, last_value));
            add_path(CarrierTrajectoryPath{.amplitude_hz = amplitude, .phase = phase}, low, high,
                     [=](double t) { return amplitude * std::sin(phase + aperture_phase * t); });
        }
    }
    return bank;
}

// Charge the extra trajectories using a Gaussian-tail union approximation.
// This is a provisional cutoff and has no calibrated false-admission rate.
inline float carrier_trajectory_cutoff(float stationary_cutoff, std::size_t path_count) {
    return std::sqrt(stationary_cutoff * stationary_cutoff + 2.f * std::log1p(float(path_count)));
}

// Time splits and distinct before/after centers are separate false-alarm
// opportunities even though the raw power search factors the pair.
inline float carrier_restart_cutoff(float stationary, unsigned tones, unsigned centers, unsigned planes) {
    return carrier_trajectory_cutoff(stationary, std::size_t(tones - 1) * centers * (centers - 1) * planes);
}

// The coarser blind aperture increases the number of UTC addresses per
// onset by at most its checkpoint factor. Use the same provisional
// Gaussian-tail allowance as for the additional carrier paths.
inline float long_utc_acquisition_cutoff(const Profile& profile, float cutoff) {
    const auto factor = profile.long_checkpoint_factor();
    return profile.address_mode == AddressMode::utc && factor > 1 ?
        carrier_trajectory_cutoff(cutoff, factor - 1) : cutoff;
}

} // namespace datapump::matrix::detail
