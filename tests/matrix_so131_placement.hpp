#pragma once
#include "matrix_fm_placement.hpp"

namespace {
void check_so131_placement() {
    const auto mode=std::ranges::find(catalog(),101101,&Mode::norad);
    require(mode!=catalog().end(),"Missing SO-131 placement fixture");
    const Orbit orbit(builtin_elements().at(101101));
    SatelliteSettings settings;
    settings.fill_pass=true;
    settings.minimum_word_seconds=20.;
    settings.shared_cn0_db_hz=55.;
    settings.peer_gain_db=20.; // Calibrated high-gain receiver for the 55 dB-Hz calendar.
    settings.watts=50.;
    settings.automatic_power=true;
    auto gap=matrix_interruption(*mode,settings.gap_seconds);
    gap.minimum_word_seconds=settings.minimum_word_seconds;
    const auto plan=shared_satellite_plan(matrix::SatelliteChannel::scheduled(mode->norad),
        mode->uplink_hz,*settings.shared_cn0_db_hz,settings.margin_db,gap,satellite_page_depth,false);
    require(plan.fits&&plan.profile.so131_narrow&&!plan.profile.packed(),
            "Missing fixed SO-131 calendar");
    for(double shift:{70.,150.})
        check_fm_placement(std::size_t(mode-catalog().begin()),orbit,settings,plan,shift,160.,15.);
}
}
