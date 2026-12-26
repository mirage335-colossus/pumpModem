#pragma once

#include "satellite_transfer.hpp"
#include "datapump/satellite/passes.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace datapump::gui::matrix_ui {

// The AO-7 A and B entries are alternative spacecraft modes. This forecast
// gives the operator a complete, independently keyed train plan for each RF
// path in separate portions of one visible pass. It does not assert that both
// modes will be active during that pass and cannot arm or start either train.
struct Ao7ModeDiversityPlan {
    SatelliteTransfer mode_a;
    SatelliteTransfer mode_b;
    double switch_guard_seconds = 0;
};

inline std::optional<Ao7ModeDiversityPlan> plan_ao7_mode_diversity(
    const satellite::Orbit& orbit, SatelliteOpportunity opportunity,
    satellite::Site station, satellite::Site peer, SatelliteSettings settings,
    double utc, std::size_t words, unsigned quiet,
    double switch_guard_seconds = 20., std::optional<unsigned> repeats = {}) {
    using namespace satellite;
    if (orbit.norad() != 7530 || !std::isfinite(utc) || !std::isfinite(switch_guard_seconds) ||
        switch_guard_seconds < 20. || switch_guard_seconds > 120. || !words ||
        opportunity.index >= catalog().size() || catalog()[opportunity.index].norad != 7530 ||
        opportunity.window.continuous ||
        !(std::isfinite(opportunity.window.start_utc) &&
          std::isfinite(opportunity.window.end_utc) &&
          std::isfinite(opportunity.window.peak_utc)) ||
        opportunity.window.end_utc <= opportunity.window.start_utc ||
        opportunity.window.peak_utc <= opportunity.window.start_utc ||
        opportunity.window.peak_utc >= opportunity.window.end_utc)
        return {};

    std::optional<std::size_t> a, b;
    for (std::size_t i = 0; i < catalog().size(); ++i) {
        const auto& mode = catalog()[i];
        if (mode.norad != 7530) continue;
        if (mode.inverting) b = i;
        else a = i;
    }
    if (!a || !b || *a == *b) return {};

    // The listener switches on *its own* culmination. The peak of
    // common visibility may be minutes earlier or later on long paths.
    // Include the full local pass even if the shared interval is clipped.
    const auto passes = predict_passes(orbit, peer, opportunity.window.peak_utc - 2400.,
                                       4800., opportunity.correction);
    const auto rx = std::ranges::find_if(passes, [&](const Pass& pass) {
        return pass.peak_utc > opportunity.window.start_utc &&
               pass.peak_utc < opportunity.window.end_utc;
    });
    if (rx == passes.end()) return {};
    const double boundary = rx->peak_utc;
    const double split = switch_guard_seconds * .5;
    SatelliteOpportunity first = opportunity, second = opportunity;
    first.index = *a;
    second.index = *b;
    first.offset = matrix_channel(catalog()[*a]).offset_hz;
    second.offset = matrix_channel(catalog()[*b]).offset_hz;

    // Forecast each branch on its own clipped interval. The synthetic peak
    // is only a deterministic planning reference inside that interval.
    // plan_transfer rechecks visibility, illumination, margin, power ceiling
    // and all chosen DATA plus physical quiet time over the entire interval.
    first.window.end_utc = boundary - split;
    second.window.start_utc = boundary + split;
    second.window.peak_utc = .5 * (second.window.start_utc + second.window.end_utc);
    if (first.window.end_utc <= first.window.start_utc ||
        second.window.end_utc <= second.window.start_utc ||
        utc >= first.window.end_utc || utc >= second.window.end_utc)
        return {};

    // Reserve the *latest* end of A including launch slack, and the
    // entire RX tail. Five quiet decisions can require more than five
    // word periods when a wider continuation is still possible. Requote a shorter complete A calendar
    // when necessary, never shorten quiet or truncate a word.
    const auto right = plan_transfer(orbit, second, station, peer, settings, utc, words, quiet,
                                     repeats, SatelliteSchedule::conditional);
    if (!right || right->start_utc < second.window.start_utc ||
        right->latest_end_utc > second.window.end_utc) return {};
    const auto earliest = std::max(utc, first.window.start_utc);
    for (unsigned attempt = 0; attempt < 6 && first.window.end_utc > earliest; ++attempt) {
        first.window.peak_utc = .5 * (earliest + first.window.end_utc);
        const auto left = plan_transfer(orbit, first, station, peer, settings, utc, words, quiet,
                                        repeats, SatelliteSchedule::conditional);
        if (!left || left->latest_end_utc > first.window.end_utc) return {};
        const auto& p = left->link.plan.profile;
        const auto& search = left->link.plan.search;
        const auto slots = p.receive_tail_slots(words, quiet);
        // Allow for both fit neighborhoods and the declared clock slip
        // through the final group and scored tail, as in the simulator.
        const auto step = p.acquisition_step_samples();
        const double support = (p.long_tone_energy() ? step : p.tone_samples()) +
                               double(search.tracking_radius_steps(p)) * step;
        const double clock = std::max(search.clock_trial_ppm, search.clock_tolerance_ppm) * 1.e-6;
        const double slot = p.max_word_samples();
        const double slip = (p.mfsk_interleave_depth() + slots) * slot * clock / (1. - clock);
        const double hold = (slots * slot + 2. * support + slip) / p.iq_rate_hz();
        if (left->latest_end_utc + hold + switch_guard_seconds <= right->start_utc)
            return Ao7ModeDiversityPlan{*left, *right, switch_guard_seconds};
        first.window.end_utc = earliest + .6 * (first.window.end_utc - earliest);
    }
    return {};
}

} // namespace datapump::gui::matrix_ui
