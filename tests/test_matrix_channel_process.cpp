// Matrix projects the same diffuse channel in scalar and batched windows.
// Keep random access and resource limits independent of projection order.
#include "channel_random_process.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
namespace d = datapump::channel_model::detail;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class F> void rejects(F action) {
    try {
        action();
    } catch (const datapump::Error&) {
        return;
    }
    throw std::runtime_error("fixed Gaussian process accepted an unrepresentable or over-budget window");
}

void fixed_gaussian_variance_matches_covariance() {
    for (const double width : {0x1p-500, .5, 0x1p+500}) {
        d::FixedGaussianProcess process(width, 0x179567a7);
        const auto rate = process.knot_rate_hz();
        std::vector<double> storage;
        for (const int interval : {-7, 0, 11}) {
            const auto window = process.knot_window((interval - 1.L) / rate, (interval + 2.L) / rate, 16, storage);
            for (unsigned part = 0; part <= 128; ++part) {
                const auto seconds = (interval + part / 128.L - window.origin) / rate;
                const auto coordinate = seconds * rate + window.origin;
                const auto whole = std::floor(coordinate);
                const auto u = static_cast<double>(coordinate - whole);
                const auto u2 = u * u, u3 = u2 * u;
                const std::array<double, 4> weights{-.5 * u + u2 - .5 * u3,
                    1 - 2.5 * u2 + 1.5 * u3, .5 * u + 2 * u2 - 1.5 * u3, -.5 * u2 + .5 * u3};
                const auto first = static_cast<std::int64_t>(whole) - 1 - window.first;
                check(first >= 0 && static_cast<std::size_t>(first) + weights.size() <= window.knots.size(),
                      "fixed Gaussian fixture lacks its interpolation knots");
                double value = 0, variance = 0;
                for (int i = 0; i < 4; ++i) {
                    value += weights[i] * window.knots[first + i];
                    for (int j = 0; j < 4; ++j) variance += weights[i] * weights[j] * window.covariance[std::abs(i - j)];
                }
                const auto expected = value / std::sqrt(variance);
                check(std::abs(process.value(seconds) - expected) <= 8e-15 * std::max(1., std::abs(expected)),
                      "fixed Gaussian interpolation changed its finite-kernel variance");
            }
        }
    }
}

void fixed_gaussian_windows_match_scalar_knots() {
    constexpr auto seed = 0x5906199959ULL;
    const auto same = [](double a, double b) {
        return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b);
    };
    for (const double width : {.001, 55.}) {
        d::FixedGaussianProcess process(width, seed), reference(width, seed);
        const long double rate = process.knot_rate_hz();
        std::vector<double> storage, scalar;
        for (const long double position : {-83.L, 131.L, 0x1p51L, -0x1p51L, 129.L}) {
            const auto first = position / rate;
            const auto last = (position + 256.L) / rate;
            const auto offset = (position - 1033.L) / rate;
            check(same(process.value(offset), reference.value(offset)),
                  "fixed Gaussian batch changed a preceding random access");
            const auto window = process.knot_window(first, last, 300, storage);
            check(window.knots.size() > 256, "fixed Gaussian fixture omitted its extended knot window");
            for (std::size_t i = 0; i < window.knots.size(); ++i) {
                const auto index = window.first + static_cast<std::int64_t>(i);
                const auto seconds = (static_cast<long double>(index) - window.origin) / rate;
                const auto single = reference.knot_window(seconds, seconds, 6, scalar);
                const auto scalar_index = index - single.first;
                check(scalar_index >= 0 && std::size_t(scalar_index) < single.knots.size(),
                      "fixed Gaussian scalar fixture omitted its reference knot");
                check(same(window.knots[i], single.knots[scalar_index]),
                      "fixed Gaussian batch changed ordered FIR results");
            }
            check(same(process.value(offset), reference.value(offset)),
                  "fixed Gaussian batch changed a subsequent random access");
            rejects([&] { process.knot_window(first, last, window.knots.size() - 1, storage); });
        }
    }
    d::FixedGaussianProcess process(1., seed);
    std::vector<double> storage;
    const auto edge = (0x1p63L - 4096.L) / process.knot_rate_hz();
    for (const auto first : {-edge, edge - 2048.L})
        check(process.knot_window(first, first + 1024.L, 18000, storage).knots.size() > 16000,
              "fixed Gaussian batch lost a representable signed window");
    rejects([&] { process.knot_window(-edge, edge, std::numeric_limits<std::size_t>::max(), storage); });
}

} // namespace

int main() {
    try {
        fixed_gaussian_variance_matches_covariance();
        fixed_gaussian_windows_match_scalar_knots();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
