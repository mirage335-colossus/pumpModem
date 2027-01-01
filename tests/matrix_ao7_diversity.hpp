#pragma once

#include "../src/gui/matrix/ao7_diversity.hpp"

namespace {
void check_ao7_diversity() {
    using namespace datapump;
    using namespace datapump::satellite;
    using namespace datapump::gui::matrix_ui;
    std::optional<std::size_t> a, b, rs44;
    for (std::size_t i = 0; i < catalog().size(); ++i) {
        const auto& m = catalog()[i];
        if (m.norad == 7530) (m.inverting ? b : a) = i;
        if (m.norad == 44909) rs44 = i;
    }
    require(a && b && rs44 && *a != *b, "AO-7 alternatives are missing from the catalog");

    const auto elements = builtin_elements().at(7530);
    const Orbit orbit(elements.line1, elements.line2);
    const Site site{30.5129, -97.8187, 0};
    const double now = orbit.epoch_utc();
    const auto passes = predict_passes(orbit, site, now, 5 * 86400.);
    require(!passes.empty(), "No AO-7 pass for diversity planning");

    SatelliteSettings settings{4, 24, 0};
    settings.fill_pass = true;
    bool found = false;
    for (const auto& pass : passes) {
        if (pass.peak_elevation_deg < 35 || pass.end_utc - pass.start_utc < 90) continue;
        SatelliteOpportunity opportunity{*a, pass, 0, {}};
        const auto pair = plan_ao7_mode_diversity(orbit, opportunity, site, site, settings,
                                                  now, 1, matrix::satellite_quiet_slots);
        if (!pair) continue;
        const auto& left = pair->mode_a;
        const auto& right = pair->mode_b;
        require(left.index == *a && right.index == *b && left.schedule == SatelliteSchedule::conditional &&
                right.schedule == SatelliteSchedule::conditional && left.payload_words == 1 &&
                right.payload_words == left.payload_words && left.end_utc <= right.start_utc &&
                right.start_utc - left.latest_end_utc + 1.e-6 >= pair->switch_guard_seconds +
                    left.quiet * left.link.plan.profile.max_word_samples() / left.link.plan.profile.iq_rate_hz() &&
                left.end_utc <= pass.peak_utc - pair->switch_guard_seconds * .5 + 1.e-6 &&
                right.start_utc >= pass.peak_utc + pair->switch_guard_seconds * .5 - 1.e-6,
                "AO-7 alternatives overlap or cross their switch guard");
        require(std::abs(left.link.inputs.carrier_hz.value() - catalog()[*a].uplink_hz -
                         matrix_channel(catalog()[*a]).offset_hz) < .01 &&
                std::abs(right.link.inputs.carrier_hz.value() - catalog()[*b].uplink_hz -
                         matrix_channel(catalog()[*b]).offset_hz) < .01 &&
                left.link.effective_watts <= settings.watts && right.link.effective_watts <= settings.watts &&
                left.min_margin_db >= settings.margin_db && right.min_margin_db >= settings.margin_db,
                "AO-7 plan did not retain separate legal links and power ceilings");
        // A and B share one spacecraft bus. A receiving station might hear
        // only one branch. Each branch is a complete, standalone word
        // calendar with all requested physically scored quiet slots.
        require(left.quiet == matrix::satellite_quiet_slots &&
                right.quiet == matrix::satellite_quiet_slots &&
                left.link.plan.profile.address_mode == matrix::AddressMode::utc &&
                right.link.plan.profile.address_mode == matrix::AddressMode::utc,
                "AO-7 branch cannot be independently received and closed");
        found = true;
        break;
    }
    require(found, "No complete AO-7 alternative pair fits the real pass");

    bool multiword = false;
    for (const auto& pass : passes) {
        if (pass.peak_elevation_deg < 35.) continue;
        const auto pair = plan_ao7_mode_diversity(orbit, {*a, pass, 0, {}}, site, site, settings,
                                                 now, 4, matrix::satellite_quiet_slots, 30.);
        if (!pair) continue;
        const auto& left = pair->mode_a;
        const auto& profile = left.link.plan.profile;
        const auto tail = profile.receive_tail_slots(4, left.quiet);
        const double available = pair->mode_b.start_utc - left.latest_end_utc - pair->switch_guard_seconds;
        require(tail > left.quiet && left.payload_words == 4 && pair->mode_b.payload_words == 4 &&
                profile.mfsk_group(4, 0).depth > 1 &&
                available * profile.iq_rate_hz() >= tail * profile.max_word_samples() + 2 * profile.tone_samples(),
                "AO-7 switch interrupted a possible continuation or its final quiet fit");
        multiword = true;
        break;
    }
    require(multiword, "No multiword AO-7 pair fits with the full RX tail");

    // Moving the listener changes its own switch and link estimates.
    // Compare against exactly the same broadcast with no receiver filter.
    const Site remote{36.5, -93., 0};
    bool remote_pair = false;
    for (const auto& pass : passes) {
        if (pass.peak_elevation_deg < 35.) continue;
        SatelliteOpportunity op{*a, pass, 0, {}};
        op.check_receiver = false;
        const auto broadcast = plan_ao7_mode_diversity(orbit, op, site, site, settings,
                                                       now, 1, matrix::satellite_quiet_slots);
        if (!broadcast) continue;
        const auto local = predict_passes(orbit, remote, pass.peak_utc - 1800., 3600.);
        if (local.size() != 1 || std::abs(local.front().peak_utc - pass.peak_utc) < 20.) continue;
        const double boundary = local.front().peak_utc;
        if (local.front().start_utc > broadcast->mode_a.start_utc ||
            local.front().end_utc < broadcast->mode_b.latest_end_utc ||
            boundary < broadcast->mode_a.latest_end_utc + 10. ||
            boundary > broadcast->mode_b.start_utc - 10.) continue;
        op.check_receiver = true;
        bool rejected = false;
        const auto pair = plan_ao7_mode_diversity(orbit, op, site, remote, settings, now,
                                                   1, matrix::satellite_quiet_slots, 20., {}, &rejected);
        const auto unchanged = [](const SatelliteTransfer& before, const SatelliteTransfer& after) {
            return before.opening == after.opening && before.start_utc == after.start_utc &&
                   before.end_utc == after.end_utc && before.latest_end_utc == after.latest_end_utc &&
                   before.link.plan.profile.channel_address() == after.link.plan.profile.channel_address() &&
                   before.repeats == after.repeats && before.quiet == after.quiet &&
                   before.min_margin_db == after.min_margin_db &&
                   !before.receiver_margin_db && after.receiver_margin_db.has_value();
        };
        require(pair && !rejected && unchanged(broadcast->mode_a, pair->mode_a) &&
                unchanged(broadcast->mode_b, pair->mode_b),
                "AO-7 receiver retimed or changed a frozen broadcast branch");
        require(pair->mode_a.latest_end_utc <= boundary - 10. &&
                pair->mode_b.start_utc >= boundary + 10.,
                "AO-7 branch crossed the remote receiver's switch time");
        // The receiver can switch in the gap but loses A at one site
        // and B at another. A new pair could fit by sliding the split.
        const auto loses_branch = [&](Site receiver, bool misses_a) {
            const auto windows = predict_passes(orbit, receiver, pass.peak_utc - 1800., 3600.);
            require(windows.size() == 1, "Missing AO-7 single-branch coverage fixture");
            const auto& window = windows.front();
            require(window.peak_utc >= pair->mode_a.latest_end_utc + 10. &&
                    window.peak_utc <= pair->mode_b.start_utc - 10. &&
                    (window.start_utc > pair->mode_a.start_utc) == misses_a &&
                    (window.end_utc < pair->mode_b.latest_end_utc) == !misses_a,
                    "AO-7 single-branch fixture no longer isolates a missed train");
            rejected = false;
            require(!plan_ao7_mode_diversity(orbit, op, site, receiver, settings, now,
                                             1, matrix::satellite_quiet_slots, 20., {}, &rejected) && rejected,
                    "AO-7 receiver moved a branch or accepted only one complete train");
        };
        loses_branch({26., -98., 0}, true);
        loses_branch({42., -98., 0}, false);

        // Both trains clear the receiver's RF budget, but B starts less
        // than half a switch guard after this receiver's culmination.
        const Site late_peak{24., -98., 0};
        const double ready = pass.peak_utc - 350.;
        op.check_receiver = false;
        auto late = plan_ao7_mode_diversity(orbit, op, site, site, settings, ready,
                                             1, matrix::satellite_quiet_slots);
        const auto rx = predict_passes(orbit, late_peak, pass.peak_utc - 1800., 3600.);
        op.check_receiver = true;
        auto second = op;
        second.index = *b;
        require(late && rx.size() == 1 &&
                late->mode_b.start_utc > rx.front().peak_utc &&
                late->mode_b.start_utc < rx.front().peak_utc + 10. &&
                check_broadcast_receiver(orbit, op, site, late_peak, settings, late->mode_a) &&
                check_broadcast_receiver(orbit, second, site, late_peak, settings, late->mode_b),
                "AO-7 fixture no longer isolates the receiver switch guard");
        rejected = false;
        require(!plan_ao7_mode_diversity(orbit, op, site, late_peak, settings, ready,
                                         1, matrix::satellite_quiet_slots, 20., {}, &rejected) && rejected,
                "AO-7 retimed or accepted a pair across the receiver switch guard");
        op.reception_radius_miles = 5000;
        rejected = false;
        require(!plan_ao7_mode_diversity(orbit, op, site, remote, settings, now,
                                         1, matrix::satellite_quiet_slots, 20., {}, &rejected) && rejected,
                "AO-7 accepted a receiver disk beyond the frozen pair's coverage");
        remote_pair = true;
        break;
    }
    require(remote_pair, "No accepted AO-7 pair exercised displaced station peaks");

    auto short_pass = SatelliteOpportunity{*a, {now, now + 10, now + 5, 90}, 0, {}};
    require(!plan_ao7_mode_diversity(orbit, short_pass, site, site, settings, now, 1,
                                     matrix::satellite_quiet_slots),
            "AO-7 pair accepted an interval too short for its full branches");
    require(!plan_ao7_mode_diversity(orbit, short_pass, site, site, settings, now, 1,
                                     matrix::satellite_quiet_slots, 19),
            "AO-7 pair accepted an undersized mode-switch guard");
    const auto rs_elements = builtin_elements().at(44909);
    const Orbit rs_orbit(rs_elements.line1, rs_elements.line2);
    require(!plan_ao7_mode_diversity(rs_orbit, short_pass, site, site, settings, now, 1,
                                     matrix::satellite_quiet_slots),
            "AO-7 pairing accepted a different spacecraft orbit");
}
}
