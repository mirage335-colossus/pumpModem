#pragma once

#include "channel_random_process.hpp"
#include "datapump/types.hpp"
#include "triad_coordinate.hpp"

#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>

namespace datapump::triad::v3::detail {

using channel_model::detail::random_process_mix;
using channel_model::detail::random_process_uniform;
using channel_model::detail::FixedGaussianProcess;
using channel_model::detail::FixedGaussianRay;

// Bounded geometric motion: independent uniform knot values joined with C2
// smootherstep on a randomly translated physical-time grid. |tau'| <=3.75 A/T.
// The bound, not a realized trace, determines history, tails and capture guards.
class SmoothRandomDelay {
    double nominal_, amplitude_, interval_;
    std::uint64_t seed_;
    long double origin_;
public:
    static double maximum_slope(double amplitude, double interval) { return 3.75 * amplitude / interval; }
    SmoothRandomDelay(double nominal, double amplitude, double interval, std::uint64_t seed)
        : nominal_(nominal), amplitude_(amplitude), interval_(interval), seed_(seed),
          origin_(random_process_uniform(seed ^ 0x44454c41594f5247ULL, 0)) {
        if (!(std::isfinite(nominal) && nominal >= 0 && std::isfinite(amplitude) &&
              amplitude >= 0 && amplitude <= nominal && std::isfinite(interval) && interval > 0 &&
              std::isfinite(maximum_slope(amplitude, interval)) && maximum_slope(amplitude, interval) < 1))
            throw Error("random delay needs nonnegative range and maximum slope below one");
    }
    double value(long double seconds) const {
        if (amplitude_ == 0) return nominal_;
        const auto coordinate = seconds / interval_ + origin_;
        if (!(std::isfinite(coordinate) && coordinate > INT64_MIN + 2.L && coordinate < INT64_MAX - 2.L))
            throw Error("random delay coordinate overflow");
        const auto [floor, index] = floor_whole(coordinate);
        const double u = static_cast<double>(coordinate - floor);
        const double s = u*u*u*(10 + u*(-15 + 6*u));
        const double a = 2*random_process_uniform(seed_, index)-1;
        const double b = 2*random_process_uniform(seed_, index+1)-1;
        return nominal_ + amplitude_*(a+(b-a)*s);
    }
};

// Compact nonstationary two-ray realization. Independent counter-based knot
// values make the curves deterministic at fixed physical times without
// duration-sized storage or per-chunk reseeding. Quintic smootherstep joins
// knots with zero first and second derivatives at each boundary. The echo
// ratio and frequency stay inside their declared limits by construction.
class BoundedRandomSpread {
    // One curve through counter-keyed knots. A query inside the interval of
    // the previous one reuses its two knot values, which depend on the knot
    // index alone.
    class Curve {
        std::uint64_t seed_;
        double origin_;
        std::int64_t index_ = 0;
        bool known_ = false;
        double a_ = 0, b_ = 0;
    public:
        explicit Curve(std::uint64_t seed)
            : seed_(seed), origin_(random_process_uniform(seed ^ 0x4b4e4f544f524947ULL, 0)) {}
        // knots is physical seconds divided by the knot interval.
        double operator()(long double knots) {
            const long double coordinate = knots + origin_;
            if (!(std::isfinite(coordinate) && coordinate > INT64_MIN + 2.L &&
                  coordinate < INT64_MAX - 2.L))
                throw Error("bounded spread physical-time coordinate overflow");
            const auto [floor, index] = floor_whole(coordinate);
            const double u = static_cast<double>(coordinate - floor);
            const double s = u*u*u*(10 + u*(-15 + 6*u));
            if (!known_ || index != index_) {
                a_ = 2*random_process_uniform(seed_, index)-1;
                b_ = 2*random_process_uniform(seed_, index+1)-1;
                index_ = index;
                known_ = true;
            }
            return a_+(b_-a_)*s;
        }
    };
    double maximum_delay_, doppler_bound_, interval_;
    long double initial_phase_;
    double delay_;
    Curve ratio_, doppler_;
    long double previous_time_ = 0, phase_cycles_ = 0;
    double previous_doppler_ = 0;
    bool initialized_ = false;
public:
    struct State {
        double delay_seconds = 0, echo_ratio = 0, doppler_hz = 0;
        double direct_gain = 1, echo_gain = 0, phase_radians = 0;
    };

    BoundedRandomSpread(double maximum_delay, double doppler_bound,
                        double interval, std::uint64_t seed)
        : maximum_delay_(maximum_delay),
          doppler_bound_(std::abs(doppler_bound)), interval_(interval),
          initial_phase_(random_process_uniform(seed ^ 0x5350524541445048ULL, 0)),
          delay_(maximum_delay*random_process_uniform(seed ^ 0x5350524541445441ULL, 0)),
          ratio_(seed ^ 0x535052454144414dULL), doppler_(seed ^ 0x5350524541444651ULL) {
        if (!(std::isfinite(maximum_delay_) && maximum_delay_ >= 0 &&
              std::isfinite(doppler_bound_) && doppler_bound_ >= 0 &&
              std::isfinite(interval_) && interval_ > 0))
            throw Error("bounded spread requires finite nonnegative support and a positive knot interval");
    }

    State at(long double seconds) {
        if (!std::isfinite(seconds) || (initialized_ && seconds < previous_time_))
            throw Error("bounded spread physical time must be finite and increasing");
        const long double knots = seconds / interval_;
        const double ratio = .5*(ratio_(knots)+1);
        const double doppler = doppler_bound_ * doppler_(knots);
        if (initialized_) {
            phase_cycles_ = std::remainder(phase_cycles_ +
                .5L*(previous_doppler_+doppler)*(seconds-previous_time_), 1.L);
        }
        previous_time_ = seconds;
        previous_doppler_ = doppler;
        initialized_ = true;
        const double normalization = 1/std::sqrt(1+ratio*ratio);
        const double echo_weight = ratio*normalization;
        const double direct_weight = normalization;
        // phase_cycles_ is zero or a remainder, so it is already reduced.
        const double phase = std::remainder(static_cast<double>(initial_phase_+phase_cycles_), 1.0)*
            2*std::numbers::pi;
        return {delay_, ratio, doppler, direct_weight, echo_weight, phase};
    }
    double excess_delay_seconds() const { return delay_; }
};
} // namespace datapump::triad::v3::detail
