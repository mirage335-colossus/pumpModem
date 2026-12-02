#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

namespace datapump::fast::detail {

// Upper confidence sequence for the mean conditional expectation of held
// scores in [0, 1]. The receiver must fix the scoring rule before revealing its
// held samples, check the complete candidate family, and interrupt on an
// unscored required opportunity. An observed upper bound on the fixed
// score can be submitted, including 1 when only a trivial bound is known.
// These are scored apertures. Continuous physical capture is checked by
// the caller, including any gaps between apertures.
class HeldLockConfidence {
public:
    bool observe(std::uint64_t first, std::uint64_t past_last, double score_upper) noexcept {
        if (restarts_ == std::numeric_limits<std::uint64_t>::max() ||
            first < past_last_ || first >= past_last ||
            !std::isfinite(score_upper) || score_upper < 0. || score_upper > 1.) {
            interrupt();
            return false;
        }
        past_last_ = past_last;
        total_ += score_upper;
        ++observations_;
        return true;
    }

    void interrupt() noexcept {
        if (observations_ != 0) abandon_attempt();
    }

    // A chosen observation can invalidate an attempt before its first
    // score. Spend its allocation even when there are no scores to keep.
    void abandon_attempt() noexcept {
        if (restarts_ < std::numeric_limits<std::uint64_t>::max()) ++restarts_;
        observations_ = 0;
        total_ = 0.;
        // Keep the watermark so a fresh attempt cannot rescore old PCM.
    }

    std::optional<double> upper_mean() const noexcept {
        if (observations_ == 0) return std::nullopt;
        const auto n = static_cast<long double>(observations_);
        const auto attempt = static_cast<long double>(restarts_) + 1.;
        // Allocate 0.05 / (attempt * (attempt + 1)) to each segment.
        // The normal-mixture boundary is uniform over all looks within it.
        const auto log_inverse_error = std::log(20.L) + std::log(attempt) + std::log1p(attempt);
        constexpr long double mixture_precision = 1.;
        const auto variance = n / 4. + mixture_precision; // Hoeffding for [0, 1].
        const auto deviation = std::sqrt(variance * (std::log(variance / mixture_precision) +
            2. * log_inverse_error));
        const auto bound = static_cast<double>((total_ + deviation) / n);
        return std::min(1., std::nextafter(bound, 1.));
    }

private:
    std::uint64_t past_last_ = 0;
    std::uint64_t observations_ = 0;
    std::uint64_t restarts_ = 0;
    long double total_ = 0.;
};

} // namespace datapump::fast::detail
