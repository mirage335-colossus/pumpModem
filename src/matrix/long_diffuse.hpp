#pragma once

#include "matrix/scoring.hpp"
#include "search_fft.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <stdexcept>
#include <stop_token>

namespace datapump::matrix::detail {

inline constexpr unsigned long_diffuse_side_bins = 8;
// Variance of min(Exp(1), 8): 1 - 16 exp(-8) - exp(-16).
inline constexpr double long_diffuse_clip_variance = 1. - 16. * .00033546262790251185 - .00000011253517471925912;

struct LongDiffusePlan {
    unsigned cells_per_look = long_tone_checkpoint_cells;
    unsigned side_bins = 1;
    std::array<double, long_diffuse_side_bins + 1> weights{1., .203822695524421 / .499666243410284};
    double noise_scale = 3.474139162946398;
    double gain_db = 3.45;
};

// One cell per look for the wide-offset bank. Short looks limit loss
// from its coarse carrier grid and motion before the trajectory sum.
inline constexpr LongDiffusePlan wide_offset_power_plan{
    .cells_per_look = 1, .side_bins = 0, .weights = {1.}, .noise_scale = 1., .gain_db = 0.};

struct LongDiffuseDevicePlan {
    LongDiffusePlan config;
    unsigned reference_begin;
    unsigned reference_count;
    unsigned checkpoint_cells = long_tone_checkpoint_cells;
};

// Integrate the time-pair covariance of a rectangular FFT look. Symmetric
// weights make the frequency kernel real. Bound the phase of each time pair
// using the declared carrier excursion, including a carrier that moves
// within the look. Phase diffusion enters the covariance in expectation.
inline LongDiffusePlan plan_long_diffuse(unsigned iq_rate, double doppler_hz, double carrier_error_hz,
                                        double phase_rad_sqrt_s = 0.) {
    if (!iq_rate || !(doppler_hz >= 0. && doppler_hz <= 55.) ||
        !(carrier_error_hz >= 0. && carrier_error_hz <= std::max(double(.01f), doppler_hz / 4.)) ||
        !(phase_rad_sqrt_s >= 0.) || !std::isfinite(phase_rad_sqrt_s))
        throw std::invalid_argument("Matrix diffuse projection parameters exceed the declared model");
    const auto cell_seconds = double(cell_samples) / iq_rate;
    if (iq_rate == sample_rate && doppler_hz == .5) {
        // Preserve the original qualified 0.5 Hz statistic and its planning
        // allowance. Charge oscillator phase over the full 16-cell look.
        LongDiffusePlan legacy;
        legacy.gain_db -= (5. / std::log(10.)) * phase_rad_sqrt_s * phase_rad_sqrt_s *
            legacy.cells_per_look * cell_seconds;
        return legacy;
    }

    constexpr unsigned points = 512;
    static const auto cosines = [] {
        std::array<std::array<double, long_diffuse_side_bins + 1>, points> values{};
        for (unsigned i = 0; i < points; ++i)
            for (unsigned k = 0; k <= long_diffuse_side_bins; ++k)
                values[i][k] = std::cos(2. * std::numbers::pi * (i + .5) * k / points);
        return values;
    }();
    LongDiffusePlan best;
    best.gain_db = -std::numeric_limits<double>::infinity();
    for (auto cells = long_tone_checkpoint_cells; cells; cells /= 2) {
        const auto duration = cells * cell_seconds;
        const auto pi_width = std::numbers::pi * doppler_hz * duration;
        const auto phase_decay = .5 * phase_rad_sqrt_s * phase_rad_sqrt_s * duration;
        const auto max_phase = 2. * std::numbers::pi * carrier_error_hz * duration;
        std::array<double, points> covariance;
        std::array<double, long_diffuse_side_bins + 1> weights{};
        for (unsigned i = 0; i < points; ++i) {
            const auto u = (i + .5) / points;
            const auto scaled_lag = pi_width * u;
            const auto value = 2. * (1. - u) * std::exp(-.5 * scaled_lag * scaled_lag - phase_decay * u) / points;
            covariance[i] = value;
            for (unsigned k = 0; k <= long_diffuse_side_bins; ++k)
                weights[k] += value * cosines[i][k];
        }
        // Omit modes with negligible power. The gain calculation uses the
        // weights actually retained, so the cutoff carries no hidden credit.
        const auto center = weights[0];
        if (!(center > 0.)) continue;
        LongDiffusePlan candidate;
        candidate.cells_per_look = cells;
        candidate.side_bins = 0;
        candidate.weights = {};
        candidate.weights[0] = 1.;
        double weight_energy = 1.;
        for (unsigned k = 1; k <= long_diffuse_side_bins; ++k) {
            const auto relative_power = weights[k] / center;
            if (relative_power < .01) continue;
            candidate.side_bins = k;
            candidate.weights[k] = relative_power;
            weight_energy += 2. * relative_power * relative_power;
        }
        double response = 0.;
        for (unsigned i = 0; i < points; ++i) {
            double kernel = 1.;
            for (unsigned k = 1; k <= candidate.side_bins; ++k)
                kernel += 2. * candidate.weights[k] * cosines[i][k];
            if (kernel > 0.)
                kernel *= std::cos(std::min(std::numbers::pi, max_phase * (i + .5) / points));
            response += kernel * covariance[i];
        }

        // Against independent, perfectly matched cell powers, the relative
        // deflection is sqrt(cells) times the weighted spectral response.
        // Leave allowance for robust scale estimation, clipping and model
        // approximation. A negative result charges a broad-spectrum loss.
        if (!(response > 0.)) continue;
        candidate.gain_db = 10. * std::log10(std::sqrt(cells / weight_energy) * response) - .2;
        candidate.noise_scale = std::sqrt(cells / (weight_energy * long_diffuse_clip_variance));
        if (candidate.gain_db > best.gain_db) best = candidate;
    }
    if (!std::isfinite(best.gain_db))
        throw std::invalid_argument("Matrix diffuse projection cannot cover the declared model");
    return best;
}

// A checkpoint contains independent FFT looks. All addresses and payloads
// share their weighted powers. The look normalization gives unit variance
// per base cell under white noise before finite-pool scale estimation.
class LongDiffuse {
public:
    static constexpr unsigned cells_per_checkpoint = long_tone_checkpoint_cells;
    static constexpr unsigned samples_per_checkpoint = cells_per_checkpoint * cell_samples;
    static constexpr unsigned translated_planes = 3;
    static constexpr unsigned translated_bins = translated_planes * grid_positions;
    static constexpr double translated_step_hz = double(sample_rate) / samples_per_checkpoint;

    LongDiffuse() : LongDiffuse(Profile{}, LongDiffusePlan{}) {}
    LongDiffuse(const Profile& profile, double doppler_hz, double carrier_hz = 0., double phase_rad_sqrt_s = 0.)
        : LongDiffuse(profile, plan_long_diffuse(profile.iq_rate(), doppler_hz, carrier_hz, phase_rad_sqrt_s)) {}
    LongDiffuse(const Profile& profile, const LongDiffusePlan& config)
        : config_(checked_plan(config)), look_samples_(config_.cells_per_look * cell_samples),
          checkpoint_cells_(profile.rolling_checkpoint_cells()),
          fft_size_(std::max(look_samples_, projection_bins)),
          // Use only retained live I/Q bins for the noise reference, and
          // keep it fixed as the occupied tone pool follows a carrier path.
          reference_begin_(profile.wide_offset_pool() ? grid_positions / 2 - 96 :
                           static_cast<unsigned>(profile.position_begin())),
          reference_count_(profile.wide_offset_pool() ? 192 : static_cast<unsigned>(profile.position_extent())),
          clamp_needed_(needs_clipping(config_)),
          guard_sidelobes_(profile.wide_offset_pool() && profile.iq_rate() == 8000 && look_samples_ == cell_samples),
          plan_(fft_size_) {
        if (look_samples_ > checkpoint_cells_ * cell_samples)
            throw std::invalid_argument("Matrix diffuse look exceeds its rolling checkpoint");
    }

    unsigned checkpoint_cells() const noexcept { return checkpoint_cells_; }

    LongDiffuseDevicePlan device_plan() const noexcept {
        return {config_, reference_begin_, reference_count_, checkpoint_cells_};
    }

    void project(std::span<const Sample> input,
                 std::span<double, projection_bins> centered, std::stop_token stop) const {
        std::array<Sample, samples_per_checkpoint> spectrum;
        const auto active = std::span(spectrum).first(fft_size_);
        const auto transform_look = [&](unsigned first, auto result) {
            std::ranges::copy(input.subspan(first, look_samples_), active.begin());
            std::ranges::fill(active.subspan(look_samples_), Sample{});
            modem::detail::search_fft::fft(active, false, plan_, stop);
            project_look(active, result);
        };
        transform_look(0, centered);
        if (look_samples_ < input.size()) {
            std::array<double, projection_bins> additional;
            for (unsigned first = look_samples_; first < input.size(); first += look_samples_) {
                transform_look(first, std::span<double, projection_bins>(additional));
                for (unsigned bin = 0; bin < projection_bins; ++bin) centered[bin] += additional[bin];
            }
        }
        if (clamp_needed_)
            for (auto& value : centered) value = std::clamp(value, -checkpoint_cap, checkpoint_cap);
    }

    // Store only keyed positions on each translated plane. A single FFT
    // supplies neighboring modes for all three hypotheses and one floor.
    // The center plane is the original projection at the even 1024-grid bins.
    void project_translated(std::span<const Sample, samples_per_checkpoint> input,
                            std::span<double, translated_bins> centered, std::stop_token stop) const {
        if (look_samples_ != samples_per_checkpoint || reference_begin_ != 0 || reference_count_ != grid_positions ||
            config_.side_bins != 1 || config_.weights[1] != LongDiffusePlan{}.weights[1] ||
            config_.noise_scale != LongDiffusePlan{}.noise_scale)
            throw std::invalid_argument("Matrix translated diffuse projection requires the standard 0.5 Hz plan");

        std::array<Sample, samples_per_checkpoint> spectrum;
        std::ranges::copy(input, spectrum.begin());
        modem::detail::search_fft::fft(spectrum, false, plan_, stop);
        const auto floor = estimate_floor(spectrum);
        const auto normalized = [&](unsigned k) {
            return std::min(std::norm(spectrum[k]), clip * floor) / floor;
        };
        constexpr unsigned mask = samples_per_checkpoint - 1;
        const auto side_weight = config_.weights[1];
        std::array<double, translated_planes> mean{};
        for (unsigned position = 0; position < grid_positions; ++position) {
            const auto k = fine_bin(physical_bin(position));
            const auto below = normalized((k - 2) & mask);
            const auto low = normalized((k - 1) & mask);
            const auto mid = normalized(k);
            const auto high = normalized((k + 1) & mask);
            const auto above = normalized((k + 2) & mask);
            const std::array weighted{
                low + side_weight * (below + mid),
                mid + side_weight * (low + high),
                high + side_weight * (mid + above)
            };
            for (unsigned plane = 0; plane < translated_planes; ++plane) {
                centered[plane * grid_positions + position] = weighted[plane];
                mean[plane] += weighted[plane];
            }
        }
        for (unsigned plane = 0; plane < translated_planes; ++plane) {
            const auto bias = mean[plane] / grid_positions;
            for (auto& value : centered.subspan(plane * grid_positions, grid_positions))
                value = config_.noise_scale * (value - bias);
        }
    }

private:
    static LongDiffusePlan checked_plan(const LongDiffusePlan& config) {
        if (!std::has_single_bit(config.cells_per_look) || config.cells_per_look > cells_per_checkpoint ||
            config.side_bins > long_diffuse_side_bins || !(config.noise_scale > 0.) ||
            !std::isfinite(config.noise_scale) || config.weights[0] != 1. ||
            !std::ranges::all_of(config.weights, [](auto value) { return value >= 0. && std::isfinite(value); }))
            throw std::invalid_argument("Matrix diffuse projection has unsupported checkpoint geometry");
        return config;
    }

    static bool needs_clipping(const LongDiffusePlan& config) {
        double weight_total = 1.;
        for (unsigned side = 1; side <= config.side_bins; ++side)
            weight_total += 2. * config.weights[side];
        const auto look_count = cells_per_checkpoint / config.cells_per_look;
        return clip * weight_total * config.noise_scale * look_count >= checkpoint_cap;
    }

    static constexpr unsigned physical_bin(unsigned position) {
        return unsigned(2 * (first_bin + int(position))) & (projection_bins - 1);
    }

    unsigned fine_bin(unsigned bin) const { return bin * (fft_size_ / projection_bins); }

    float estimate_floor(std::span<const Sample> spectrum) const {
        std::array<float, grid_positions> reference{};
        for (unsigned p = 0; p < reference_count_; ++p)
            reference[p] = std::norm(spectrum[fine_bin(physical_bin(reference_begin_ + p))]);
        const auto median = reference.begin() + reference_count_ / 2;
        std::nth_element(reference.begin(), median, reference.begin() + reference_count_);
        return std::max(*median / std::numbers::ln2_v<float>, 1.e-24f);
    }

    void project_look(std::span<const Sample> spectrum,
                      std::span<double, projection_bins> result) const {
        const auto floor = estimate_floor(spectrum);
        const auto normalized = [&](unsigned k) {
            return std::min(std::norm(spectrum[k]), clip * floor) / floor;
        };

        // At one base cell the FFT is zero padded. Use alternate bins to
        // preserve the independent modes used by the variance normalization.
        const auto mode_step = fft_size_ / look_samples_;
        const auto mask = fft_size_ - 1;
        if (config_.side_bins == 0) {
            float peak = 0.;
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                const auto power = std::norm(spectrum[fine_bin(bin)]);
                peak = std::max(peak, power);
                result[bin] = std::min(power, clip * floor) / floor;
            }
            // A strong off-grid tone can clip even its distant rectangular
            // sidelobes across the compact DATA pool. For these exceptional
            // looks (also flagged by the Vulkan reference guard), apply a
            // cubed periodic Hann via its finite Fourier series. The
            // adjacent unpadded modes are two FFT bins apart here.
            // Re-estimate the floor before applying the same bounded clip.
            if (guard_sidelobes_ && peak > 4096.f * floor) {
                std::array<Sample, projection_bins> tapered;
                for (unsigned k = 0; k < projection_bins; ++k) {
                    const auto pair = [&](unsigned d) {
                        return spectrum[(k - d * mode_step) & mask] + spectrum[(k + d * mode_step) & mask];
                    };
                    tapered[k] = spectrum[k] - .75f * pair(1) + .30f * pair(2) - .05f * pair(3);
                }
                const auto noise = estimate_floor(tapered);
                for (unsigned k = 0; k < projection_bins; ++k)
                    result[k] = std::min(std::norm(tapered[k]), clip * noise) / noise;
            }
        } else if (config_.side_bins == 1) {
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                const auto k = fine_bin(bin);
                result[bin] = normalized(k) + config_.weights[1] *
                    (normalized((k - mode_step) & mask) + normalized((k + mode_step) & mask));
            }
        } else {
            std::array<float, samples_per_checkpoint> powers;
            for (unsigned k = 0; k < fft_size_; ++k) powers[k] = normalized(k);
            for (unsigned bin = 0; bin < projection_bins; ++bin) {
                const auto k = fine_bin(bin);
                double value = powers[k];
                for (unsigned side = 1; side <= config_.side_bins; ++side) {
                    const auto offset = side * mode_step;
                    value += config_.weights[side] * (powers[(k - offset) & mask] + powers[(k + offset) & mask]);
                }
                result[bin] = value;
            }
        }

        // Center the two carrier-bin parities independently, preserving
        // the power detector's baseline within the waveform's audio span.
        std::array<double, 2> mean{};
        for (unsigned p = 0; p < reference_count_; ++p) {
            const auto bin = physical_bin(reference_begin_ + p);
            mean[0] += result[bin];
            mean[1] += result[bin + 1];
        }
        for (auto& value : mean) value /= reference_count_;
        for (unsigned bin = 0; bin < projection_bins; ++bin)
            result[bin] = config_.noise_scale * (result[bin] - mean[bin & 1u]);
    }

    static constexpr float clip = 8.f;
    static constexpr double checkpoint_cap = clip * cells_per_checkpoint;
    static_assert(sample_rate == 3200 && samples_per_checkpoint == 8192);
    static_assert(LongDiffusePlan{}.noise_scale * clip * (1. + 2. * LongDiffusePlan{}.weights[1]) < checkpoint_cap);

    const LongDiffusePlan config_;
    const unsigned look_samples_, checkpoint_cells_, fft_size_, reference_begin_, reference_count_;
    const bool clamp_needed_, guard_sidelobes_;
    modem::detail::search_fft::FloatPlan plan_;
};

} // namespace datapump::matrix::detail
