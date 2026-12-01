// Reproduce the ideal static four-monitor counterexample and analytic
// four-monitor interpolation remainder. These are not receiver measurements.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>

namespace {
using Real = long double;
using Phasor = std::complex<Real>;
constexpr auto pi = std::numbers::pi_v<Real>;
constexpr std::array marker{-250.L, -125.L, 125.L, 250.L};
constexpr Real maximum_delay = .001001L;
constexpr Real burst_delay = 12.L / 48000.L;
constexpr Real maximum_clock_fraction = 100.011e-6L;

Phasor atom(Real hertz) {
    return std::polar(1.L, -2.L * pi * hertz * burst_delay);
}

std::array<Phasor, 5> counterexample(Real legal) {
    std::array<Phasor, 5> polynomial{1.L};
    unsigned degree = 0;
    Phasor denominator = 1.L;
    for (const auto hertz : marker) {
        const auto z = atom(hertz);
        denominator *= atom(legal) - z;
        for (auto j = ++degree; j > 0; --j)
            polynomial[j] = polynomial[j - 1] - z * polynomial[j];
        polynomial.front() *= -z;
    }
    for (auto& tap : polynomial)
        tap /= -denominator;
    polynomial.front() += 1.L;
    return polynomial;
}

Phasor evaluate(const std::array<Phasor, 5>& taps, Real hertz) {
    Phasor sum{};
    const auto z = atom(hertz);
    for (auto it = taps.rbegin(); it != taps.rend(); ++it)
        sum = sum * z + *it;
    return sum;
}

Real existing_two_ray_lower(Real legal) {
    // Same ideal unit-monitor inputs and analytic coefficients as TransferPower.
    const auto sinc = [](Real x) {return std::sin(x) / x;};
    const auto q = std::abs(legal / 125.L);
    const auto r = 2.L * pi * 125.L * maximum_delay;
    const auto even_low = (1.L - q*q) * sinc(r*(1.L+q)/2.L) * sinc(r*(1.L-q)/2.L) / 3.L;
    const auto even_high = (1.L - q*q) / (3.L * sinc(1.5L*r) * sinc(.5L*r));
    const auto odd_low = q * sinc(r*q);
    const auto odd_high = q / sinc(r);
    return std::sqrt(1.L + even_low - even_high - (odd_high - odd_low)/2.L - .00225L - 1.e-12L);
}

Real remainder(Real legal, Real delay) {
    auto product = 1.L;
    for (const auto hertz : marker)
        product *= std::abs(legal - hertz);
    return std::pow(pi * delay, 4) * product / 24.L;
}

Real cubic_l1() {
    const auto u = (4.L - std::sqrt(7.L)) / 3.L;
    return 1.L + u * (1.L - u) * (3.L - u);
}
}

int main() {
    std::cout << std::setprecision(12);
    bool verified = true;
    for (const auto legal : {-46.875L, -15.625L, 15.625L, 46.875L}) {
        const auto taps = counterexample(legal);
        Real marker_error{}, realized_energy{};
        for (const auto hertz : marker)
            marker_error = std::max(marker_error, std::abs(evaluate(taps, hertz) - 1.L));
        for (const auto tap : taps)
            realized_energy += std::norm(tap);
        const auto legal_abs = std::abs(evaluate(taps, legal));
        const auto lower = existing_two_ray_lower(legal);
        // At most 50 native causal lags for the modeled physical 1 ms.
        // A single fractional atom combines those integer-delay responses
        // with the exact bounded L1 of the native four-tap interpolation.
        const auto native = cubic_l1() * remainder(legal, 50.L / (48000.L * (1.L - maximum_clock_fraction)));
        verified &= marker_error < 1.e-9L && legal_abs < 1.e-9L && lower > .93L;
        std::cout << "legal_offset_hz=" << legal << " marker_error=" << marker_error
            << " legal_abs=" << legal_abs << " two_ray_lower=" << lower
            << " witness_tap_energy=" << realized_energy
            << " ideal_atom_remainder=" << remainder(legal, maximum_delay)
            << " native_cubic_before_source_and_phase_remainder=" << native << '\n';
    }
    return verified ? 0 : 1;
}
