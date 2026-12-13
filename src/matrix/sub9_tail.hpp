#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>

namespace datapump::matrix::detail {

// Conditional upper tail for a fixed word under independent uniform physical
// placements. The five weights in each row are fixed by the received signal.
// A word's score reaches the observed score iff its sum of deficits from the
// per-row maxima is at most the observed deficit. Round null deficits down
// and the observed threshold up, so the integer DP includes every such event.
inline double sub9_score_tail(std::span<const std::array<float, 5>> rows,
                             std::span<const unsigned> labels) {
    constexpr std::size_t visits = 32;
    constexpr unsigned bins_per_weight = 32;
    constexpr unsigned weight_limit = 7;
    constexpr std::size_t max_sum = visits * weight_limit * bins_per_weight;
    constexpr double infinity = std::numeric_limits<double>::infinity();
    if (rows.size() != visits || labels.size() != visits)
        return 1.;

    std::array<std::array<unsigned, 5>, visits> deficits;
    double observed = 0.;
    for (std::size_t i = 0; i < visits; ++i) {
        const auto& row = rows[i];
        if (labels[i] >= row.size() || !std::ranges::all_of(row, [](float weight) {
            return weight >= 0. && weight <= weight_limit;
        })) return 1.;
        const auto peak = double(*std::ranges::max_element(row));
        for (std::size_t j = 0; j < row.size(); ++j) {
            auto bins = static_cast<unsigned>((peak - row[j]) * bins_per_weight);
            // Grid endpoints and the float peak subtract exactly in double
            // here. Protect floor at a boundary if the first subtraction
            // rounded up from just below it.
            if (bins && peak - double(bins) / bins_per_weight < row[j]) --bins;
            deficits[i][j] = bins;
        }
        const auto deficit = peak - row[labels[i]];
        if (deficit > 0.)
            observed = std::nextafter(observed + std::nextafter(deficit, infinity), infinity);
    }
    const auto cutoff = std::min(max_sum, static_cast<std::size_t>(std::ceil(observed * bins_per_weight)));

    // Count paths rather than repeatedly scaling their probabilities. Since
    // each deficit is nonnegative, paths past the cutoff can never return.
    std::array<std::array<double, max_sum + 1>, 2> paths;
    paths[0][0] = 1.;
    std::size_t highest = 0;
    double outcomes = 1.;
    for (std::size_t visit = 0; visit < visits; ++visit) {
        const auto& row = deficits[visit];
        const auto& previous = paths[visit % 2];
        auto& next = paths[(visit + 1) % 2];
        const auto limit = std::min(cutoff, highest + *std::ranges::max_element(row));
        std::fill_n(next.begin(), limit + 1, 0.);
        for (std::size_t sum = 0; sum <= highest; ++sum) {
            if (previous[sum] == 0.) continue;
            for (const auto deficit : row)
                if (sum + deficit <= limit) next[sum + deficit] += previous[sum];
        }
        highest = limit;
        outcomes *= row.size();
    }

    double tail_paths = 0.;
    for (std::size_t sum = 0; sum <= highest; ++sum)
        tail_paths += paths[visits % 2][sum];
    // At most five additions per bin per visit, plus max_sum final
    // additions and visits denominator products. Pad the rounding bound.
    constexpr auto rounding = 1. + 2. * (max_sum + 6 * visits + 1) * std::numeric_limits<double>::epsilon();
    return std::min(1., (tail_paths / outcomes) * rounding);
}

} // namespace datapump::matrix::detail
