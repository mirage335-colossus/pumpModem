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
    const auto passes = predict_common_passes(orbit, site, site, now, 5 * 86400.);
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

    // A displaced RX site must not switch at the transmitter's
    // culmination or at the peak of the two-site visibility curve.
    const Site remote{36.5, -93., 0};
    bool remote_pair = false;
    for (const auto& pass : predict_common_passes(orbit, site, remote, now, 5 * 86400.)) {
        if (pass.peak_elevation_deg < 20.) continue;
        const auto pair = plan_ao7_mode_diversity(orbit, {*a, pass, 0, {}}, site, remote, settings,
                                                  now, 1, matrix::satellite_quiet_slots);
        if (!pair) continue;
        const auto local = predict_passes(orbit, remote, pass.peak_utc - 1800., 3600.);
        if (local.size() != 1 || std::abs(local.front().peak_utc - pass.peak_utc) < 20.) continue;
        const double boundary = local.front().peak_utc;
        require(pair->mode_a.latest_end_utc <= boundary - 9.9 &&
                pair->mode_b.start_utc >= boundary + 9.9,
                "AO-7 branch crossed the remote receiver's switch time");
        remote_pair = true;
        break;
    }
    require(remote_pair, "No displaced AO-7 pair exercised different local and common peaks");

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
