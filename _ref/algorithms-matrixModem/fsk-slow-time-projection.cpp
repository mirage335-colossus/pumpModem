// Conditional projection study. The native receiver does not run this fine bank.
#include "search_fft.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <vector>

namespace {
namespace fft = datapump::modem::detail::search_fft;
using Complex = std::complex<double>;
using Sample = std::complex<float>;

constexpr int cell_samples = 512;
constexpr int coarse_bins = 1024;
constexpr double sample_rate = 3200.;
constexpr double tau = 2 * std::numbers::pi;
constexpr double cell_midpoint = (cell_samples - 1) * .5;
constexpr double coarse_bin_hz = sample_rate / coarse_bins;
constexpr double clock_allowance_hz = .1097;

double centered_response(int samples, double offset_hz) {
    const auto angle = std::numbers::pi * offset_hz / sample_rate;
    return angle == 0 ? 1. : std::sin(samples * angle) / (samples * std::sin(angle));
}

struct BinWeights {
    double lower, upper, noise_variance;
};

BinWeights bin_weights(double fraction) {
    const auto cross = centered_response(cell_samples, coarse_bin_hz);
    const auto lower = centered_response(cell_samples, fraction * coarse_bin_hz);
    const auto upper = centered_response(cell_samples, (1 - fraction) * coarse_bin_hz);
    const auto determinant = 1 - cross * cross;
    return {(lower - cross * upper) / determinant, (upper - cross * lower) / determinant,
            (lower * lower + upper * upper - 2 * cross * lower * upper) / determinant};
}

double diffuse_power(int cells, double fraction, double residual_hz, bool interpolated) {
    constexpr int steps = 1024;
    constexpr double spread_sigma = .25; // 0.50 Hz full two-sigma width.
    constexpr double integration_limit = spread_sigma * 7;
    double weighted_power = 0, density_integral = 0;
    const auto weights = bin_weights(fraction);
    for (int step = 0; step < steps; ++step) {
        const auto offset_hz = residual_hz - integration_limit + 2 * integration_limit * (step + .5) / steps;
        const auto density = std::exp(-.5 * std::pow((offset_hz - residual_hz) / spread_sigma, 2));
        const auto direct = centered_response(cell_samples * cells, offset_hz);
        const auto lower = centered_response(cell_samples, offset_hz + fraction * coarse_bin_hz);
        const auto upper = centered_response(cell_samples, offset_hz - (1 - fraction) * coarse_bin_hz);
        const auto combined = (weights.lower * lower + weights.upper * upper) *
            centered_response(cells, offset_hz * cell_samples) / std::sqrt(weights.noise_variance);
        weighted_power += density * (interpolated ? combined * combined : direct * direct);
        density_integral += density;
    }
    return weighted_power / density_integral;
}

void compare_with_native_fft(int cells) {
    const int fine_bins = cells * coarse_bins;
    const fft::FloatPlan long_plan(fine_bins), short_plan(coarse_bins), slow_plan(2 * cells);
    std::mt19937 random(58413);
    std::normal_distribution<float> noise;
    double max_anchor_error = 0, noise_error_power = 0, direct_noise_power = 0, combined_noise_power = 0;
    for (int test = 0; test < 24; ++test) {
        std::vector<Sample> record(fine_bins);
        for (int sample = 0; sample < cell_samples * cells; ++sample)
            record[sample] = {noise(random), noise(random)};
        auto reference = record;
        fft::fft(reference, false, long_plan);

        std::vector<std::vector<Sample>> cell_spectra(cells, std::vector<Sample>(coarse_bins));
        for (int cell = 0; cell < cells; ++cell) {
            std::copy_n(record.begin() + cell * cell_samples, cell_samples, cell_spectra[cell].begin());
            fft::fft(cell_spectra[cell], false, short_plan);
        }
        std::vector<std::vector<Sample>> slow_spectra(coarse_bins, std::vector<Sample>(2 * cells));
        for (int bin = 0; bin < coarse_bins; ++bin) {
            // Rotate each bin to the short aperture midpoint before interpolation.
            const auto phase = std::polar(1., tau * bin * cell_midpoint / coarse_bins);
            for (int cell = 0; cell < cells; ++cell)
                slow_spectra[bin][cell] = Sample(Complex(cell_spectra[cell][bin]) * phase);
            fft::fft(slow_spectra[bin], false, slow_plan);
        }

        // Compare every fine bin, including wrapped negative frequencies.
        for (int bin = 0; bin < coarse_bins; ++bin) {
            for (int sub_bin = 0; sub_bin < cells; ++sub_bin) {
                const int fine_bin = cells * bin + sub_bin;
                const int slow_bin = fine_bin % (2 * cells);
                const auto direct = Complex(reference[fine_bin]) * std::polar(1., tau * fine_bin * cell_midpoint / fine_bins);
                const auto weights = bin_weights(double(sub_bin) / cells);
                // A coarse bin wrapping to bin zero contributes an extra sign
                // because the projection is centered on a half-integer sample.
                const auto upper = Complex(slow_spectra[(bin + 1) % coarse_bins][slow_bin]) *
                    (bin + 1 == coarse_bins ? -1. : 1.);
                const auto combined = (weights.lower * Complex(slow_spectra[bin][slow_bin]) + weights.upper * upper) /
                    std::sqrt(weights.noise_variance);
                if (sub_bin == 0) {
                    max_anchor_error = std::max(max_anchor_error,
                        std::abs(combined - direct) / std::sqrt(cell_samples * cells * 2.));
                } else {
                    noise_error_power += std::norm(combined - direct);
                    direct_noise_power += std::norm(direct);
                    combined_noise_power += std::norm(combined);
                }
            }
        }
    }
    std::cout << "B=" << cells << " canonical anchor normalized difference " << max_anchor_error
              << " ensemble white-noise rms normalized difference " << std::sqrt(noise_error_power / direct_noise_power)
              << " white-noise alternate/reference power " << combined_noise_power / direct_noise_power << '\n';
}

void report_diffuse_gain(int cells, double baseline) {
    for (double drift_hz : {0., .1, .25, .5}) {
        const auto bound_hz = sample_rate / (2 * coarse_bins * cells) + clock_allowance_hz + drift_hz;
        double min_power = 10, min_ratio = 10, max_ratio = 0;
        for (int sub_bin = 0; sub_bin < cells; ++sub_bin) {
            for (int step = -100; step <= 100; ++step) {
                const auto residual_hz = bound_hz * step / 100.;
                const auto fraction = double(sub_bin) / cells;
                const auto combined = diffuse_power(cells, fraction, residual_hz, true);
                const auto direct = diffuse_power(cells, fraction, residual_hz, false);
                min_power = std::min(min_power, combined);
                min_ratio = std::min(min_ratio, combined / direct);
                max_ratio = std::max(max_ratio, combined / direct);
            }
        }
        const auto improvement_db = 10 * std::log10(std::sqrt(cells) * min_power / baseline);
        std::cout << "  extra residual " << drift_hz << " total " << bound_hz << " gain " << improvement_db
                  << " and approximate/direct power ratio [" << min_ratio << ',' << max_ratio
                  << "] 8/16/32x total reserve gains " << improvement_db + 5 * std::log10(8.) << ' '
                  << improvement_db + 5 * std::log10(16.) << ' ' << improvement_db + 5 * std::log10(32.) << '\n';
    }
}
} // namespace

int main() {
    const auto baseline = diffuse_power(1, 0, .5 * coarse_bin_hz + clock_allowance_hz, false);
    std::cout << std::fixed << std::setprecision(6) << "short baseline " << baseline << '\n';
    for (const int cells : {4, 8}) {
        compare_with_native_fft(cells);
        report_diffuse_gain(cells, baseline);
    }
}
