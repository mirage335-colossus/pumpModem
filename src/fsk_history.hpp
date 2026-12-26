#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>
#include <span>

namespace datapump::modem::detail {

// The history owner chooses geometry and supplies aligned coefficients.
// Each look enters once, evicting the previous sample of that ring slot.
// With a single finite group the caller leaves the outgoing values zero.
// Keep the two totals independent: a frequency trial can destroy coherent
// gain without removing the energy measured at that physical position.
struct FskLookSum {
    double& energy;
    std::complex<double>& phasor;

    void accumulate(float power, std::complex<float> aligned, bool coherent,
                    float old_power = 0, std::complex<float> old_aligned = {}) const {
        energy += double(power) - old_power;
        if (coherent) phasor += std::complex<double>(aligned) - std::complex<double>(old_aligned);
    }

    double power(bool coherent) const {
        return coherent ? std::norm(phasor) : std::max(0., energy);
    }
};

// Cap the highest eighth at the kth order statistic. For white noise
// the sum is Gamma(k), since each spacing enters with multiplicity equal
// to its exponential rate. The input span is scratch and must be nonempty.
struct CoherentRowScale {
    static constexpr double cap = 8.;
    double total;
    std::size_t k;

    explicit CoherentRowScale(std::span<double> powers) {
        k = std::max<std::size_t>(1, 7 * powers.size() / 8);
        const auto limit = powers.begin() + (k - 1);
        std::nth_element(powers.begin(), limit, powers.end());
        total = std::accumulate(powers.begin(), limit, (powers.size() - k + 1) * *limit);
    }

    double bounded_power(double power) const {
        if (power == 0.) return 0.;
        if (total == 0.) return cap;
        const auto q = k * std::log1p(power / total);
        return -std::log1p(-std::expm1(-cap) * std::expm1(-q));
    }
};

} // namespace datapump::modem::detail
