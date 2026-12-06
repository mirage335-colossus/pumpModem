// Theoretical ideal bitwise rates for uniform square Gray QAM in AWGN.
// This calculation assumes perfect timing and channel knowledge, independent
// noise in the two axes and unit mean complex symbol energy. It does not
// model a real cable, the finite LDPC block, or Fast's framing overhead.
// Run with a C++20 compiler. The columns are Es/N0 in dB, constellation
// size, matched bits/use, max-log bits/use, and hard symbol success rate.
// See Alvarado et al., https://arxiv.org/abs/1709.10393.

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <vector>

double log_one_plus_exp(double value) {
    return value > 0. ? value + std::log1p(std::exp(-value)) : std::log1p(std::exp(value));
}

void report_rate(double snr_db, unsigned side) {
    constexpr double step = 1. / 32.;
    constexpr int last_tick = 8 * 32;
    constexpr auto infinity = std::numeric_limits<double>::infinity();
    constexpr std::array metric_scales{.90, .95, 1., 1.05, 1.10};
    const auto bits = std::countr_zero(side);
    const auto esn0 = std::pow(10., snr_db / 10.);
    const auto noise_sd = std::sqrt(.5 / esn0);
    const auto normalize = std::sqrt(1.5 / (side * side - 1));
    std::vector<double> axis(side);
    std::vector<unsigned> labels(side);
    for (unsigned point = 0; point < side; ++point) {
        axis[point] = (2. * point + 1. - side) * normalize;
        labels[point] = point ^ (point >> 1);
    }

    double matched_entropy = 0.;
    std::array<double, metric_scales.size()> max_log_entropy{};
    for (unsigned point = 0; point < side; ++point) {
        for (int tick = -last_tick; tick <= last_tick; ++tick) {
            const auto z = tick * step;
            const auto weight = step * std::exp(-z * z / 2.) /
                (std::sqrt(2. * std::numbers::pi) * side);
            const auto observed = axis[point] + noise_sd * z;
            std::array<std::array<double, 2>, 8> likelihoods{};
            std::array<std::array<double, 2>, 8> distances;
            distances.fill({infinity, infinity});
            for (unsigned candidate = 0; candidate < side; ++candidate) {
                const auto error = observed - axis[candidate];
                const auto distance = error * error * esn0;
                const auto likelihood = std::exp(-distance);
                for (int bit = 0; bit < bits; ++bit) {
                    const auto label = (labels[candidate] >> bit) & 1U;
                    likelihoods[bit][label] += likelihood;
                    distances[bit][label] = std::min(distances[bit][label], distance);
                }
            }
            for (int bit = 0; bit < bits; ++bit) {
                const auto sent = (labels[point] >> bit) & 1U;
                const auto other = 1U - sent;
                const auto log_ratio = std::log(likelihoods[bit][other]) - std::log(likelihoods[bit][sent]);
                const auto max_log_ratio = distances[bit][sent] - distances[bit][other];
                matched_entropy += weight * log_one_plus_exp(log_ratio);
                for (std::size_t i = 0; i < metric_scales.size(); ++i)
                    max_log_entropy[i] += weight * log_one_plus_exp(metric_scales[i] * max_log_ratio);
            }
        }
    }
    const auto rate = [bits](double entropy) { return 2. * (bits - entropy / std::numbers::ln2); };
    const auto axis_success = 1. - (1. - 1. / side) *
        std::erfc(std::sqrt(1.5 * esn0 / (side * side - 1)));
    std::cout << std::setprecision(7) << snr_db << '\t' << side * side << '\t'
        << rate(matched_entropy) << '\t' << rate(*std::ranges::min_element(max_log_entropy))
        << '\t' << axis_success * axis_success << '\n';
}

int main() {
    // 35.95079 and 44.89269 are the 40 and 50 dB cable budgets at
    // 17,647.06 symbols/s with 18 kHz occupied bandwidth and zero loss.
    for (const double snr_db : {35.85, 35.95079, 36., 38., 40., 44.763, 44.807, 44.89269, 50.})
        for (const unsigned side : {32U, 64U, 128U, 256U})
            report_rate(snr_db, side);
}
