#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>

namespace datapump::matrix::detail {

// Conditional random-placement tail for a keyed sequence of per-row marks.
// Each row is held fixed and the null model chooses one of its positions
// uniformly and independently. Callers own detector normalization and any
// candidate-generation/look-elsewhere correction; this class only evaluates
// that conditional placement model.
//
// The fixed powers-of-two tilt grid spans weak, distributed evidence through
// the sharp limit where the observed placement is the unique row maximum.
// Log-sum-exp keeps exp arguments nonpositive, even for long holds and large
// marks. A small outward numerical allowance is added to each row's log MGF;
// it is intended to avoid gaining evidence from ordinary floating-point
// rounding, not to replace calibration of the statistical model.
class KeyedPlacementTail {
public:
    bool add(std::span<const float> marks, unsigned selected) noexcept {
        if (invalid_) return false;
        if (marks.empty() || selected >= marks.size()) return invalidate();

        const float observed = marks[selected];
        if (!std::isfinite(observed) || observed < 0.f) return invalidate();
        for (const float mark : marks)
            if (!std::isfinite(mark) || mark < 0.f) return invalidate();

        const double observed_value = static_cast<double>(observed);
        const double count = static_cast<double>(marks.size());
        const double log_count = std::log(count);
        float row_maximum = observed;
        for (const float mark : marks) row_maximum = std::max(row_maximum, mark);
        const double maximum_offset = static_cast<double>(row_maximum) - observed_value;
        if (!std::isfinite(log_count) || !std::isfinite(maximum_offset)) return invalidate();

        for (std::size_t tilt_index = 0; tilt_index < tilts_.size(); ++tilt_index) {
            const double tilt = tilts_[tilt_index];
            const double centered_offset = tilt * maximum_offset;
            if (!std::isfinite(centered_offset)) return invalidate();
            // Center once per row. Float marks convert exactly to double, and
            // power-of-two tilts preserve their small differences while
            // keeping every exponential argument nonpositive.
            double sum = 0.0;
            for (const float mark : marks) {
                const double exponent = tilt *
                    (static_cast<double>(mark) - static_cast<double>(row_maximum));
                const double term = std::exp(exponent);
                if (!std::isfinite(term) || term < 0.0) return invalidate();
                sum += term;
                if (!std::isfinite(sum)) return invalidate();
            }
            if (!(sum >= 1.0)) return invalidate();

            const double log_sum = std::log(sum);
            double row_log_mgf = (centered_offset + log_sum) - log_count;
            if (!std::isfinite(row_log_mgf)) return invalidate();

            // Outwardly pad the null log-MGF before accumulating it. The
            // allowance scales with the intermediate magnitudes and row size.
            const double eps = std::numeric_limits<double>::epsilon();
            const double magnitude = 1.0 + std::abs(centered_offset) +
                std::abs(log_sum) + std::abs(log_count);
            const double allowance = 64.0 * eps * magnitude *
                (1.0 + static_cast<double>(marks.size()));
            row_log_mgf = std::nextafter(row_log_mgf + allowance,
                                         std::numeric_limits<double>::infinity());
            if (!std::isfinite(row_log_mgf)) return invalidate();

            log_tail_upper_[tilt_index] += row_log_mgf;
            if (!std::isfinite(log_tail_upper_[tilt_index])) return invalidate();
        }
        ++rows_;
        return true;
    }

    // Returns max(0, -log(min_lambda ChernoffBound(lambda))). Equivalently,
    // this is the greatest nonnegative evidence across the fixed tilts.
    // Invalid or empty input deliberately returns no evidence.
    [[nodiscard]] double negative_log_bound() const noexcept {
        if (invalid_ || rows_ == 0) return 0.0;
        long double best = 0.L;
        for (const long double log_tail : log_tail_upper_)
            best = std::max(best, -log_tail);
        if (!(best > 0.L)) return 0.0;
        const double result = static_cast<double>(best);
        if (!std::isfinite(result)) return 0.0;
        // Return a downward-rounded evidence value.
        return std::nextafter(result, 0.0);
    }

    [[nodiscard]] std::size_t rows() const noexcept { return rows_; }

private:
    static constexpr std::array<double, 14> tilts_{
        1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0,
        128.0, 256.0, 512.0, 1024.0, 2048.0, 4096.0, 8192.0
    };

    bool invalidate() noexcept {
        invalid_ = true;
        log_tail_upper_.fill(0.L);
        rows_ = 0;
        return false;
    }

    std::array<double, tilts_.size()> log_tail_upper_{};
    std::size_t rows_{};
    bool invalid_{};
};

} // namespace datapump::matrix::detail
