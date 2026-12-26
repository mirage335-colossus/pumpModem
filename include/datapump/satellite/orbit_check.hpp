#pragma once

#include <cmath>
#include <algorithm>

namespace datapump::satellite {

// Rechecks a learned trajectory against a later pass while holding its RF
// intercept fixed. A renewal needs two separated passing arcs. A clearly
// poor arc retires the trajectory instead of allowing it to age indefinitely.
// The caller remains responsible for checking spacecraft identity, source
// stability and the model's current validity before supplying observations.
struct OrbitCheck {
    enum class Result { pending, renew, retire };

    Result observe(double verified, double period_seconds, double time,
                   double rf_hz, double residual_hz) {
        if (!std::isfinite(verified) || !std::isfinite(period_seconds) ||
            !std::isfinite(time) || !std::isfinite(rf_hz) ||
            !std::isfinite(residual_hz) || period_seconds <= 0 || time <= verified)
            return Result::pending;

        const double gap = std::max(1800., .4 * period_seconds);
        if (time - last_check > gap) {
            check_start = time;
            checks = 0;
            sum_squared = 0;
            first_rf = rf_hz;
        }
        if (time - last_check < 4.) return Result::pending;
        sum_squared += residual_hz * residual_hz;
        ++checks;
        last_check = time;

        if (checks >= 4 && time - check_start >= 15. &&
            sum_squared > checks * 30. * 30.) {
            return Result::retire;
        }

        if (checks >= 6 && time - check_start >= 40. &&
            std::abs(rf_hz - first_rf) > 80. &&
            sum_squared < checks * 10. * 10. &&
            check_start - verified > gap &&
            check_start - last_confirmation > gap) {
            const bool renew = last_confirmation > verified;
            last_confirmation = time;
            return renew ? Result::renew : Result::pending;
        }
        return Result::pending;
    }

    void reset() { *this = OrbitCheck{}; }

private:
    double check_start = 0, last_check = 0, sum_squared = 0;
    unsigned checks = 0;
    double last_confirmation = 0, first_rf = 0;
};

} // namespace datapump::satellite
