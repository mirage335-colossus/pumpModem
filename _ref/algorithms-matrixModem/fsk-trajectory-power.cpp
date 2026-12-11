// Idealized lower bound on mean projected signal power for the 25,600-cell
// oscillator stress. Uses the native bank's geometry without linking the modem.
#include "matrix/carrier_trajectory.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <numeric>
#include <vector>

namespace {
using namespace datapump::matrix;
using namespace datapump::matrix::detail;

constexpr Profile profile{.copies = 1, .cells_per_tone = 25600};
constexpr double tau = 2 * std::numbers::pi;
constexpr double spacing = profile.bin_spacing_hz();
constexpr double search_bin = spacing / 2;
constexpr double rf_bound = 30.;
constexpr double clock_ppm = 100.;
constexpr double relative_clock = clock_ppm / 1.e6;
constexpr double audio_edge = profile.position_hz(grid_positions - 1) + grid_center_hz;
constexpr double radius = rf_bound + relative_clock * audio_edge;
constexpr double audio_center_error = relative_clock * grid_center_hz;
constexpr double audio_grid_error = relative_clock / (1 - relative_clock) * (grid_positions - 1) * spacing / 2;
constexpr double minimum_amplitude = declared_wander_fraction * (rf_bound - audio_center_error);
constexpr double maximum_amplitude = declared_wander_fraction * radius;
constexpr double maximum_bias = (1 - declared_wander_fraction) * radius;
constexpr double word_seconds = double(profile.block_samples()) / profile.iq_rate();
constexpr double phase_per_word = tau * word_seconds / carrier_wander_period_seconds;
constexpr unsigned section_count = symbols * carrier_trajectory_sections;
constexpr unsigned time_points = 20;
constexpr unsigned lag_points = 128;
constexpr unsigned millihertz_per_hertz = 1000;
constexpr double gain_slope_limit = tau / (3 * spacing);
constexpr int table_radius = int(radius / search_bin) + 4;
constexpr double target_gain = .655;

struct Section {
    double start;
    double length;
};

using Sections = std::array<Section, section_count>;

Sections sections(const CarrierTrajectoryGeometry& bank) {
    Sections result{};
    for (unsigned tone = 0; tone < symbols; ++tone) {
        for (unsigned part = 0; part < carrier_trajectory_sections; ++part) {
            const auto start = profile.tone_offset(tone) + bank.cell_edges[part] * cell_samples;
            const auto length = (bank.cell_edges[part + 1] - bank.cell_edges[part]) * cell_samples;
            result[tone * carrier_trajectory_sections + part] =
                {double(start) / profile.block_samples(), double(length) / profile.block_samples()};
        }
    }
    return result;
}

class GaussianCellGain {
public:
    GaussianCellGain() {
        constexpr double doppler_width = .5; // Full two-sigma Doppler width in Hz.
        constexpr auto spread = std::numbers::pi * doppler_width / spacing;
        for (unsigned bin = 0; bin < table_.size(); ++bin) {
            const auto phase = tau * bin / (millihertz_per_hertz * spacing);
            for (unsigned step = 0; step < lag_points; ++step) {
                const auto lag = (step + .5) / lag_points;
                const auto scaled_lag = spread * lag;
                table_[bin] += 2 * (1 - lag) * std::cos(phase * lag) *
                               std::exp(-.5 * scaled_lag * scaled_lag) / lag_points;
            }
        }
    }

    double lower(double residual) const {
        residual = std::abs(residual);
        if (residual >= spacing) return 0.;
        const auto bin = std::lround(residual * millihertz_per_hertz);
        // Subtract the positive gain at the first null of the flat model
        // so the underlying lower function is continuous at the cutoff.
        // .0008 bounds both lag integrations and residual lookup rounding.
        const auto gain = table_[bin] - table_.back() - gain_slope_limit * audio_grid_error - .0008;
        return std::max(0., gain);
    }

private:
    std::array<double, unsigned(spacing * millihertz_per_hertz) + 1> table_{};
};

struct Carrier {
    double amplitude, bias, phase;
};

double midpoint_gain(const Carrier& carrier, const Sections& time,
                     const CarrierTrajectoryGeometry& bank, const GaussianCellGain& gain) {
    std::array<std::array<double, 2 * table_radius + 1>, section_count> powers{};
    for (unsigned row = 0; row < time.size(); ++row) {
        const auto [start, length] = time[row];
        const auto step = length / time_points;
        for (unsigned point = 0; point < time_points; ++point) {
            const auto position = start + (point + .5) * step;
            const auto received = carrier.bias + carrier.amplitude * std::sin(carrier.phase + phase_per_word * position);
            const auto first = std::max(-table_radius, int(std::ceil((received - spacing) / search_bin)));
            const auto last = std::min(table_radius, int(std::floor((received + spacing) / search_bin)));
            for (auto correction = first; correction <= last; ++correction) {
                powers[row][correction + table_radius] += step * gain.lower(received - correction * search_bin);
            }
        }
    }

    double best = 0.;
    const auto bias_center = int(std::lround(carrier.bias / search_bin));
    for (const auto& path : bank.paths) {
        // A lower bound needs only one legal correction. Try a nearby
        // subset of the sinusoidal paths, excluding the linear ramps.
        if (path.drift_hz_per_second != 0. || std::abs(path.amplitude_hz - carrier.amplitude) > 2 * search_bin ||
            std::abs(std::remainder(path.phase - carrier.phase, tau)) > tau / 16) continue;
        const auto first = std::max(path.first_shift, bias_center - 2);
        const auto last = std::min(path.last_shift, bias_center + 2);
        for (auto center = first; center <= last; ++center) {
            double power = 0.;
            for (unsigned row = 0; row < time.size(); ++row) {
                power += powers[row][center + path.offsets[row] + table_radius];
            }
            best = std::max(best, power);
        }
    }
    return best;
}

struct ParameterBox {
    Carrier first, last;
    unsigned depth = 0;

    Carrier middle() const {
        return {std::midpoint(first.amplitude, last.amplitude), std::midpoint(first.bias, last.bias),
                std::midpoint(first.phase, last.phase)};
    }
};
} // namespace

int main() {
    const auto started = std::chrono::steady_clock::now();
    Search search;
    search.carrier_radius_hz = float(radius);
    search.long_carrier_wander_hz = float(radius);
    const auto bank = carrier_trajectories(profile, search);
    const auto time = sections(bank);
    const auto time_error = std::accumulate(time.begin(), time.end(), 0., [](double error, const Section& section) {
        return error + section.length * section.length * maximum_amplitude * phase_per_word * gain_slope_limit /
                       (4 * time_points);
    });
    const GaussianCellGain gain;
    std::vector<ParameterBox> pending{{{minimum_amplitude, -maximum_bias, 0.}, {maximum_amplitude, maximum_bias, tau}}};
    std::size_t covered = 0;
    unsigned greatest_depth = 0;
    double lowest_bound = 1.;
    while (!pending.empty()) {
        auto box = pending.back();
        pending.pop_back();
        const auto middle = box.middle();
        const auto amplitude_error = box.last.amplitude - middle.amplitude;
        const auto bias_error = box.last.bias - middle.bias;
        const auto phase_error = 2 * box.last.amplitude * std::sin((box.last.phase - box.first.phase) / 4);
        const auto lower = midpoint_gain(middle, time, bank, gain) - time_error -
                           gain_slope_limit * (amplitude_error + bias_error + phase_error);
        greatest_depth = std::max(greatest_depth, box.depth);
        if (lower >= target_gain) {
            ++covered;
            lowest_bound = std::min(lowest_bound, lower);
            continue;
        }
        if (box.depth == 32) {
            std::cerr << "Uncovered box at A=" << middle.amplitude << ", B=" << middle.bias << ", phase="
                      << middle.phase << ", lower bound=" << lower << '\n';
            return 1;
        }
        ++box.depth;
        auto upper = box;
        if (phase_error >= amplitude_error && phase_error >= bias_error) {
            box.last.phase = upper.first.phase = middle.phase;
        } else if (bias_error >= amplitude_error) {
            box.last.bias = upper.first.bias = middle.bias;
        } else {
            box.last.amplitude = upper.first.amplitude = middle.amplitude;
        }
        pending.push_back(box);
        pending.push_back(upper);
    }
    const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    const auto static_phase = std::numbers::pi * (.25 + audio_grid_error / spacing);
    const auto static_gain = std::pow(std::sin(static_phase) / static_phase, 2);
    std::cout << std::setprecision(8) << "Projected gain >= " << lowest_bound << " across " << covered
              << " boxes (maximum depth " << greatest_depth << ")\n"
              << "Static gain " << static_gain << ", required after 0.8 dB allowance "
              << static_gain * std::pow(10., -.8 / 10) << '\n'
              << "Time quadrature allowance " << time_error << ", elapsed " << seconds << " s\n";
}
