#pragma once

#include "datapump/satellite/orbit.hpp"
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::gui::recovery_ui {

// No catalog elements, predicted pass times or simulated observables enter
// the fit. The transponder frequency is a reference with an unknown bias.
// Each arc is an ordered set of measured tone-zero frequencies.
struct Reading {double utc,hz;};
using Arc=std::vector<Reading>;
struct InitialOrbit {
    satellite::Orbit orbit;
    double bias_hz,rms_hz;
};

std::vector<InitialOrbit> fit_initial(int norad,satellite::Site site,double reference_hz,
                                      std::span<const Arc> arcs,std::stop_token stop={});
}
