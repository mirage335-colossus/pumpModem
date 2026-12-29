#pragma once
// Shared offline station and direct PEP assumptions for the two studies.
#include "datapump/satellite/uplink.hpp"
#include <numbers>
#include <stdexcept>

namespace field {
namespace sat = datapump::satellite;
constexpr sat::Site tx{30.5052, -97.8203, 240.}, rx{32.74884, -105.9776, 1234.};
constexpr long day_start = 1798416000; // 2026-12-28 UTC
constexpr double rad = std::numbers::pi / 180.;

inline double proposed(double el) {
    if (el < -5 || el > 90) throw std::runtime_error("elevation outside proposal");
    if (el < 10) return 35;
    if (el < 15) return 25;
    if (el < 30) return 20;
    if (el < 60) return 25;
    return 35;
}

inline double step(double hz, double w) {
    return sat::ic7100_power_percent(hz, w) * sat::ic7100_power_scale_watts(hz) / 100;
}

inline double vertical(const sat::Position& p, double tilt=0, double heading=0) {
    using namespace std;
    const double e=p.elevation_deg*rad, t=tilt*rad;
    const double u=sin(e)*cos(t)+cos(e)*sin(t)*cos((p.azimuth_deg-heading)*rad);
    if (abs(u)>=1.) throw std::runtime_error("exact antenna null");
    return 20*log10(cos(numbers::pi*u/2)/sqrt(1-u*u));
}
} // namespace field
