// Projected-data study of a known covariance shape under proper complex AWGN.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <utility>

namespace {
using Complex = std::complex<double>;
constexpr double spread_width_hz = .5, aperture_seconds = .16;
constexpr double received_cn0 = .025118864315095794; // −16 dB-Hz.
constexpr unsigned max_looks = 16, draws = 80'000;
using Observation = std::array<Complex, max_looks>;
using Matrix = std::array<Observation, max_looks>;

struct Statistics {
    double sum = 0., squared_sum = 0.;

    void add(double value) {
        sum += value;
        squared_sum += value * value;
    }

    double mean() const { return sum / draws; }
    double deviation() const { return std::sqrt((squared_sum - sum * sum / draws) / (draws - 1)); }
};

Matrix projected_covariance(unsigned looks, double residual_hz) {
    // Integrate the unit-power Doppler spectrum after rectangular projections.
    // The disjoint projection apertures give independent white-noise looks.
    constexpr double limit_hz = 8. * spread_width_hz / 2.;
    constexpr int nodes = 4096;
    Observation correlation{};
    double total = 0.;
    for (int index = 0; index < nodes; ++index) {
        const auto hz = -limit_hz + 2 * limit_hz * (index + .5) / nodes;
        const auto spectral_weight = std::exp(-.5 * std::pow(hz / (spread_width_hz * .5), 2.));
        const auto angle = std::numbers::pi * (hz + residual_hz) * aperture_seconds;
        const auto sinc = angle == 0. ? 1. : std::sin(angle) / angle;
        const auto phase = std::polar(1., 2. * angle);
        Complex rotation{1.};
        for (unsigned lag = 0; lag < looks; ++lag) {
            correlation[lag] += spectral_weight * sinc * sinc * rotation;
            rotation *= phase;
        }
        total += spectral_weight;
    }
    Matrix covariance{};
    for (unsigned row = 0; row < looks; ++row)
        for (unsigned column = 0; column < looks; ++column)
            covariance[row][column] = (row >= column ? correlation[row - column] :
                std::conj(correlation[column - row])) / total;
    return covariance;
}

Matrix cholesky(const Matrix& covariance, unsigned looks) {
    Matrix lower{};
    for (unsigned row = 0; row < looks; ++row) {
        for (unsigned column = 0; column <= row; ++column) {
            auto value = covariance[row][column];
            for (unsigned index = 0; index < column; ++index)
                value -= lower[row][index] * std::conj(lower[column][index]);
            if (row == column) lower[row][column] = std::sqrt(std::max(1e-14, value.real()));
            else lower[row][column] = value / lower[column][column].real();
        }
    }
    return lower;
}

double independent_power(const Observation& input, unsigned looks) {
    double power = 0.;
    for (unsigned look = 0; look < looks; ++look) power += std::norm(input[look]);
    return power;
}

double covariance_power(const Observation& input, const Matrix& weights, unsigned looks) {
    double power = 0.;
    for (unsigned row = 0; row < looks; ++row) {
        power += weights[row][row].real() * std::norm(input[row]);
        for (unsigned column = 0; column < row; ++column)
            power += 2. * (std::conj(input[row]) * weights[row][column] * input[column]).real();
    }
    return power;
}

void compare_scores(unsigned looks, double residual_hz, bool tracked, const Matrix& centered,
                    std::normal_distribution<double>& normal) {
    const auto offset = projected_covariance(looks, residual_hz);
    const auto& weights = tracked ? offset : centered;
    auto covariance = offset;
    for (auto& row : covariance)
        for (auto& value : row) value *= received_cn0 * aperture_seconds;
    const auto lower = cholesky(covariance, looks);

    double independent_mean = 0., covariance_mean = 0., covariance_null_variance = 0., max_factor_error = 0.;
    for (unsigned row = 0; row < looks; ++row) {
        independent_mean += covariance[row][row].real();
        for (unsigned column = 0; column < looks; ++column) {
            covariance_null_variance += std::norm(weights[row][column]);
            covariance_mean += (weights[row][column] * covariance[column][row]).real();
            Complex product{};
            for (unsigned index = 0; index <= std::min(row, column); ++index)
                product += lower[row][index] * std::conj(lower[column][index]);
            max_factor_error = std::max(max_factor_error, std::abs(product - covariance[row][column]));
        }
    }

    std::mt19937_64 noise_random(71941), signal_random(90317);
    Statistics null_independent, null_covariance, paired_independent, paired_covariance;
    Statistics single_independent, single_covariance;
    double single_cross = 0.;
    for (unsigned draw = 0; draw < draws; ++draw) {
        Observation white_signal{}, noise{}, added{}, subtracted{};
        for (unsigned look = 0; look < looks; ++look)
            noise[look] = {normal(noise_random), normal(noise_random)};
        for (unsigned look = 0; look < looks; ++look)
            white_signal[look] = {normal(signal_random), normal(signal_random)};
        for (unsigned row = 0; row < looks; ++row) {
            Complex signal{};
            for (unsigned column = 0; column <= row; ++column)
                signal += lower[row][column] * white_signal[column];
            added[row] = noise[row] + signal;
            subtracted[row] = noise[row] - signal;
        }
        const auto noise_independent = independent_power(noise, looks);
        const auto noise_covariance = covariance_power(noise, weights, looks);
        const auto added_independent = independent_power(added, looks) - noise_independent;
        const auto added_covariance = covariance_power(added, weights, looks) - noise_covariance;
        const auto subtracted_independent = independent_power(subtracted, looks) - noise_independent;
        const auto subtracted_covariance = covariance_power(subtracted, weights, looks) - noise_covariance;
        null_independent.add(noise_independent);
        null_covariance.add(noise_covariance);
        single_independent.add(added_independent);
        single_covariance.add(added_covariance);
        single_cross += added_independent * added_covariance;
        // Averaging (+signal, −signal) differences cancels the cross term.
        paired_independent.add(.5 * (added_independent + subtracted_independent));
        paired_covariance.add(.5 * (added_covariance + subtracted_covariance));
    }

    const auto independent_theory = independent_mean / std::sqrt(looks);
    const auto covariance_theory = covariance_mean / std::sqrt(covariance_null_variance);
    const auto independent_observed = paired_independent.mean() / null_independent.deviation();
    const auto covariance_observed = paired_covariance.mean() / null_covariance.deviation();
    const auto independent_single = single_independent.mean() / null_independent.deviation();
    const auto covariance_single = single_covariance.mean() / null_covariance.deviation();
    const auto single_independent_mean = single_independent.mean(), single_covariance_mean = single_covariance.mean();
    const auto relative_independent_var = std::pow(single_independent.deviation() / single_independent_mean, 2);
    const auto relative_covariance_var = std::pow(single_covariance.deviation() / single_covariance_mean, 2);
    const auto relative_cross = 2 * (single_cross - draws * single_independent_mean * single_covariance_mean) /
        (draws - 1) / (single_independent_mean * single_covariance_mean);
    const auto radius95 = 1.96 * 10 / std::log(10.) *
        std::sqrt(std::max(0., relative_independent_var + relative_covariance_var - relative_cross) / draws);
    std::cout << looks << ' ' << residual_hz << ' ' << tracked << ' ' << independent_theory << ' ' << covariance_theory
              << ' ' << 10 * std::log10(covariance_theory / independent_theory) << ' '
              << independent_observed << ' ' << covariance_observed << ' '
              << 10 * std::log10(covariance_observed / independent_observed) << ' ' << radius95 << ' '
              << 10 * std::log10(covariance_single / independent_single) << ' '
              << std::pow(null_independent.deviation(), 2) / looks << ' '
              << std::pow(null_covariance.deviation(), 2) / covariance_null_variance << ' ' << max_factor_error << '\n';
}

void benchmark(const std::array<Observation, 1024>& bank, unsigned looks, auto score) {
    double checksum = 0.;
    constexpr unsigned repeats = 600;
    const auto started = std::chrono::steady_clock::now();
    for (unsigned repeat = 0; repeat < repeats; ++repeat)
        for (const auto& observation : bank) checksum += score(observation, looks);
    const auto elapsed = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - started).count();
    std::cout << elapsed / (repeats * bank.size()) << " ns/group checksum=" << checksum << '\n';
}
} // namespace

int main() {
    const auto started = std::chrono::steady_clock::now();
    std::normal_distribution<double> normal(0., std::sqrt(.5));
    constexpr std::array<std::pair<double, bool>, 7> cases{{
        {0., false}, {.10, false}, {.20, false}, {.30, false}, {.40, false}, {1.66, false}, {1.66, true}}};
    std::cout << std::fixed << std::setprecision(5)
              << "looks residual tracked theo_independent_d theo_covariance_d theo_gain obs_independent_d "
                 "obs_covariance_d obs_gain halfwidth_raw_pair_dB raw_pair_gain nullVarInd nullVarCov factor_error\n";
    for (const unsigned looks : {8, 16}) {
        const auto centered = projected_covariance(looks, 0.);
        for (const auto [residual_hz, tracked] : cases)
            compare_scores(looks, residual_hz, tracked, centered, normal);
    }
    std::cout << "MC seconds " << std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() << '\n';

    std::mt19937_64 random(64713);
    std::array<Observation, 1024> bank{};
    for (auto& row : bank)
        for (auto& sample : row) sample = {normal(random), normal(random)};
    for (const unsigned looks : {8, 16}) {
        const auto weights = projected_covariance(looks, 0.);
        std::cout << looks << " looks independent ";
        benchmark(bank, looks, independent_power);
        std::cout << looks << " looks dense covariance ";
        benchmark(bank, looks, [&](const auto& observation, unsigned count) {
            return covariance_power(observation, weights, count);
        });
    }
}
