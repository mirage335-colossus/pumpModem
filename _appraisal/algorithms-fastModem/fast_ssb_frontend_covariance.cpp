#include "fast/ssb_frontend.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace datapump::fast::detail;
using Complex = std::complex<double>;

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

double dense_energy(std::span<const Complex> x, std::span<const Complex> covariance) {
    Complex result{};
    for (std::size_t i = 0; i < x.size(); ++i)
        for (std::size_t j = 0; j < x.size(); ++j) {
            const auto lag = i < j ? j - i : i - j;
            if (lag >= covariance.size()) continue;
            const auto entry = i <= j ? covariance[lag] : std::conj(covariance[lag]);
            result += std::conj(x[i]) * entry * x[j];
        }
    require(std::abs(result.imag()) < 1e-10 * std::max(1., std::abs(result.real())),
        "Dense Hermitian covariance energy acquired an imaginary component");
    return result.real();
}

void check_frontend_covariance() {
    const auto geometry = make_ssb_frontend_geometry(48000, 1500., 1200., 16);
    constexpr double derotation = 125.;
    const auto covariance = ssb_frontend_noise_covariance(geometry, derotation);
    require(!covariance.empty() && covariance.front() == Complex{1., 0.},
        "Fast SSB covariance did not normalize lag zero");
    double energy = 0., one_lag = 0.;
    for (const auto tap : geometry.taps) energy += tap * tap;
    for (std::size_t k = geometry.decimation; k < geometry.taps.size(); ++k)
        one_lag += geometry.taps[k] * geometry.taps[k - geometry.decimation];
    const auto phase = 2. * std::numbers::pi * derotation * geometry.decimation / geometry.input_rate;
    const auto expected_lag = (one_lag / energy) * std::polar(1., phase);
    require(std::abs(covariance[1] - expected_lag) < 1e-14 && covariance[1].imag() > 0.,
        "Fast SSB covariance lost the positive residual-derotation phase");

    std::vector<Complex> x(29);
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = {std::sin(.31 * i) + .02 * i, std::cos(.17 * i) - .01 * i};
    const auto actual = ssb_noise_covariance_energy(x, covariance);
    require(actual && std::abs(*actual - dense_energy(x, covariance)) <
        1e-11 * std::max(1., *actual),
        "Fast SSB finite-lag energy differs from dense Hermitian covariance form");
}

void check_invalid_inputs_and_cancellation() {
    auto geometry = make_ssb_frontend_geometry(48000, 1500., 1200., 16);
    const auto rejects = [](const auto& operation) {
        try { operation(); } catch (const std::invalid_argument&) { return true; }
        return false;
    };
    require(rejects([&] { (void)ssb_frontend_noise_covariance(geometry,
            std::numeric_limits<double>::infinity()); }), "Nonfinite residual frequency was accepted");
    auto asymmetric = geometry;
    asymmetric.taps.front() += .01;
    require(rejects([&] { (void)ssb_frontend_noise_covariance(asymmetric, 0.); }),
        "Asymmetric frontend taps were accepted for covariance");
    auto nonfinite = geometry;
    nonfinite.taps[0] = std::numeric_limits<double>::quiet_NaN();
    require(rejects([&] { (void)ssb_frontend_noise_covariance(nonfinite, 0.); }),
        "Nonfinite frontend taps were accepted for covariance");
    auto bad_rate = geometry;
    bad_rate.decimation = 0;
    require(rejects([&] { (void)ssb_frontend_noise_covariance(bad_rate, 0.); }),
        "Invalid frontend geometry was accepted for covariance");

    const std::array<Complex, 2> x{{{1., 0.}, {-1., 0.}}};
    const std::array<Complex, 0> empty_covariance{};
    require(!ssb_noise_covariance_energy(x, empty_covariance), "Empty covariance was accepted");
    const std::array<Complex, 2> invalid_covariance{{{1., 0.},
        {std::numeric_limits<double>::infinity(), 0.}}};
    require(!ssb_noise_covariance_energy(x, invalid_covariance), "Nonfinite covariance was accepted");
    auto invalid_x = x;
    invalid_x[0] = {std::numeric_limits<double>::quiet_NaN(), 0.};
    const std::array<Complex, 1> diagonal{{{1., 0.}}};
    require(!ssb_noise_covariance_energy(invalid_x, diagonal), "Nonfinite signal vector was accepted");

    const std::array<Complex, 2> materially_indefinite{{{1., 0.}, {2., 0.}}};
    require(!ssb_noise_covariance_energy(x, materially_indefinite),
        "Materially negative covariance energy was accepted");
    const std::array<Complex, 2> roundoff_negative{{{1., 0.}, {1. + 1e-15, 0.}}};
    const auto clamped = ssb_noise_covariance_energy(x, roundoff_negative);
    require(clamped && *clamped == 0., "Tiny negative covariance roundoff was not clamped to zero");

    std::stop_source stop;
    stop.request_stop();
    require(!ssb_noise_covariance_energy(x, diagonal, stop.get_token()),
        "Cancelled covariance energy evaluation continued");
}
} // namespace

int main() {
    try {
        check_frontend_covariance();
        check_invalid_inputs_and_cancellation();
        std::cout << "Fast SSB frontend covariance contract passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
