// Theoretical minimax symmetric FFT weights for a centered 0.5 Hz full
// two-sigma Gaussian spectrum with an unknown constant carrier offset.
// Run with a C++20 compiler. This program does not execute modem DSP.
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <numeric>

namespace {

constexpr unsigned modes = 11;
constexpr unsigned lags = 2048;
constexpr unsigned offsets = 212;
constexpr double maximum_offset_hz = .703001;
constexpr double tau = 2. * std::numbers::pi;
using Modes = std::array<double, modes>;
using Responses = std::array<Modes, offsets>;

double dot(const Modes& left, const Modes& right) {
    return std::inner_product(left.begin(), left.end(), right.begin(), 0.);
}

Responses spectral_responses(unsigned cells) {
    const double duration = .16 * cells;
    const double width = .5;
    const double phase_diffusion = std::numbers::pi / 360.;
    Responses responses{};
    for (unsigned lag = 0; lag < lags; ++lag) {
        const auto fraction = (lag + .5) / lags;
        const auto time = fraction * duration;
        const auto scaled_time = std::numbers::pi * width * time;
        const auto covariance = 2. * (1. - fraction) / lags *
            std::exp(-.5 * (scaled_time * scaled_time + phase_diffusion * phase_diffusion * time));
        Modes basis{};
        basis[0] = covariance;
        for (unsigned mode = 1; mode < modes; ++mode)
            basis[mode] = std::numbers::sqrt2 * covariance * std::cos(tau * mode * fraction);
        for (unsigned index = 0; index < offsets; ++index) {
            const auto offset = maximum_offset_hz * index / (offsets - 1);
            const auto rotation = std::cos(tau * offset * time);
            for (unsigned mode = 0; mode < modes; ++mode)
                responses[index][mode] += rotation * basis[mode];
        }
    }
    return responses;
}

// For symmetric unit-norm weights, the minimax response on the sampled
// grid is the distance from zero to the convex hull of spectral responses.
// Move toward the least-aligned vertex with an exact line search.
Modes closest_response(const Responses& responses) {
    auto closest = responses.back();
    for (unsigned iteration = 0; iteration < 20000; ++iteration) {
        const auto candidate = std::ranges::min_element(responses, {},
            [&](const Modes& response) { return dot(response, closest); });
        const auto gap = dot(closest, closest) - dot(*candidate, closest);
        if (gap < 1.e-10) break;
        Modes direction{};
        for (unsigned mode = 0; mode < modes; ++mode)
            direction[mode] = (*candidate)[mode] - closest[mode];
        const auto step = std::min(1., gap / dot(direction, direction));
        for (unsigned mode = 0; mode < modes; ++mode)
            closest[mode] += step * direction[mode];
    }
    return closest;
}

double gain_db(double response, unsigned cells) {
    return 10. * std::log10(std::sqrt(cells) * response) - .2;
}

} // namespace

int main() {
    std::cout << std::fixed << std::setprecision(4);
    for (const unsigned cells : {4u, 8u, 16u, 32u}) {
        const auto responses = spectral_responses(cells);
        const auto closest = closest_response(responses);
        const auto upper = std::sqrt(dot(closest, closest));
        const auto worst = std::ranges::min_element(responses, {},
            [&](const Modes& response) { return dot(response, closest); });
        const auto lower = dot(*worst, closest) / upper;
        std::cout << cells << " cells, minimum sampled gain " << gain_db(lower, cells)
                  << " dB, sampled minimax upper bound " << gain_db(upper, cells) << " dB\n";
    }
}
