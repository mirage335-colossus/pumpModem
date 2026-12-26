#pragma once

#include <cmath>
#include <algorithm>

namespace datapump::satellite {

// Rechecks a learned trajectory against a later pass while holding its RF
// intercept fixed. Renewal needs two dense arcs or at least four sparse
// packet-only arcs with the same minimum total sample count. A clearly
// poor arc retires the trajectory instead of allowing it to age indefinitely.
// The caller remains responsible for checking spacecraft identity, source
// stability and the model's current validity before supplying observations.
struct OrbitCheck {
    enum class Result { pending, renew, retire };

    Result observe(double verified, double period_seconds, double time,
                   double rf_hz, double residual_hz, bool sparse_packets = false) {
        if (!std::isfinite(verified) || !std::isfinite(period_seconds) ||
            !std::isfinite(time) || !std::isfinite(rf_hz) ||
            !std::isfinite(residual_hz) || period_seconds <= 0 || time <= verified)
            return Result::pending;

        const double gap = std::max(1800., .4 * period_seconds);
        if (time - last_check > gap) {
            check_start = time;
            arc_credit = 0;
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

        // Keep the dense criterion. A sparse arc needs more span and
        // smaller residuals, and only earns half as much evidence. Do
        // not double count an arc that subsequently becomes dense.
        const bool dense = checks >= 6 && time - check_start >= 40. &&
                           sum_squared < checks * 10. * 10.;
        const bool sparse = sparse_packets && checks >= 3 && time - check_start >= 70. &&
                            sum_squared < checks * 6. * 6.;
        const unsigned credit = dense ? 2 : sparse ? 1 : 0;
        if (credit > arc_credit && std::abs(rf_hz - first_rf) > 80. &&
            check_start - verified > gap && (arc_credit || check_start - last_confirmation > gap)) {
            if (last_confirmation <= verified) total_credit = 0;
            total_credit += credit - arc_credit;
            arc_credit = credit;
            last_confirmation = time;
            if (total_credit >= 4) return Result::renew;
        }
        return Result::pending;
    }

    void reset() { *this = OrbitCheck{}; }

private:
    double check_start = 0, last_check = 0, sum_squared = 0;
    unsigned checks = 0, arc_credit = 0, total_credit = 0;
    double last_confirmation = 0, first_rf = 0;
};

} // namespace datapump::satellite
