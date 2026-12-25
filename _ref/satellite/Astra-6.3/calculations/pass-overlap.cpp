// Theoretical LEO timing comparison. See ../contact-planning.md.
// Receiver sites are distributed by bearing, not by population.
#include "datapump/satellite/passes.hpp"
#include "satellite_link.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <set>
#include <vector>

using namespace datapump::satellite;
using datapump::gui::matrix_ui::pass_data_target;

namespace {
Site destination(Site from, double km, int degrees) {
    constexpr double rad = std::numbers::pi / 180.;
    const double a = km / 6371., b = degrees * rad, lat = from.latitude_deg * rad;
    const double north = std::asin(std::sin(lat)*std::cos(a) + std::cos(lat)*std::sin(a)*std::cos(b));
    const double east = std::atan2(std::sin(b)*std::sin(a)*std::cos(lat),
                                  std::cos(a) - std::sin(lat)*std::sin(north));
    return {north/rad, std::remainder(from.longitude_deg + east/rad, 360.)};
}

struct Counts {
    unsigned seen = 0, half = 0, full = 0, longer = 0, centered = 0;
};
}

int main() {
    const auto elements = builtin_elements();
    std::set<int> seen;
    constexpr std::array ranges{500, 1500, 3000};
    std::puts("norad,passes,median_s,target_s,range_km,any_overlap,half_target,target,one_and_half_target,centered_target");
    for (const auto& mode : catalog()) {
        const auto target = pass_data_target(mode);
        if (!target || !seen.insert(mode.norad).second) continue;
        const auto& tle = elements.at(mode.norad);
        const Orbit orbit(tle.line1, tle.line2);
        std::array<Counts, ranges.size()> counts{};
        std::vector<double> durations;
        for (const double lat : {0., 30., 50., 65.}) {
            const Site tx{lat,-97.};
            for (int week = 0; week < 2; ++week) {
                const auto start = orbit.epoch_utc() + week*pass_forecast_seconds;
                for (const auto& p : predict_passes(orbit, tx, start)) {
                    // The predictor retains the true rise and set of passes
                    // straddling a window boundary. Count each rise once.
                    if (p.start_utc < start || p.start_utc >= start + pass_forecast_seconds) continue;
                    const double duration = p.end_utc - p.start_utc;
                    durations.push_back(duration);
                    const double middle = (p.start_utc+p.end_utc)/2.;
                    for (std::size_t i = 0; i < ranges.size(); ++i) {
                        for (int bearing = 0; bearing < 360; bearing += 30) {
                            const Site rx = destination(tx, ranges[i], bearing);
                            double span = 0.;
                            bool centered = false;
                            for (const auto& q : predict_passes(orbit, rx, p.start_utc, duration)) {
                                const double first = std::max(p.start_utc, q.start_utc);
                                const double last = std::min(p.end_utc, q.end_utc);
                                span = std::max(span, last-first);
                                centered |= first <= middle-target/2 && last >= middle+target/2;
                            }
                            auto& count = counts[i];
                            count.seen += span > 0.;
                            count.half += span >= target*.5;
                            count.full += span >= target;
                            count.longer += span >= target*1.5;
                            count.centered += centered;
                        }
                    }
                }
            }
        }
        if (durations.empty()) return 1;
        std::ranges::sort(durations);
        const auto n = durations.size();
        for (std::size_t i = 0; i < ranges.size(); ++i) {
            const auto& c = counts[i];
            std::printf("%d,%zu,%.2f,%.0f,%d,%u,%u,%u,%u,%u\n", mode.norad, n,
                .5*(durations[n/2]+durations[(n-1)/2]), target, ranges[i],
                c.seen, c.half, c.full, c.longer, c.centered);
        }
        std::fflush(stdout);
    }
}
