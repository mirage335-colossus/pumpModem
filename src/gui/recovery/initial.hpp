#pragma once

#include "datapump/satellite/orbit.hpp"
#include <array>
#include <span>
#include <stop_token>
#include <vector>

namespace datapump::gui::recovery_ui {

// Each track uses a positive equivalent Doppler scale. Measurements
// retain their original Hz precision, even for a mixed VHF/HF fit.
using BandsHz=std::array<double,2>;
struct Reading {
    double utc,hz;
    unsigned band=0;
    // Used for within-pass separation only. The orbit fit still uses
    // measured carrier frequencies, never the derivative as a second vote.
    double drift=0;
    bool ft8=false;
};
using Arc=std::vector<Reading>;
inline constexpr double arc_history_seconds=42.*86400.;
inline constexpr unsigned maximum_arcs=12;
struct InitialOrbit {
    satellite::Orbit orbit;
    BandsHz bias_hz;
    double rms_hz;
    unsigned trained_mask;
};

std::vector<InitialOrbit> fit_initial(int norad,satellite::Site site,BandsHz reference_hz,
                                      std::span<const Arc> arcs,std::stop_token stop={});
inline std::vector<InitialOrbit> fit_initial(int norad,satellite::Site site,double reference_hz,
                                             std::span<const Arc> arcs,std::stop_token stop={}) {
    return fit_initial(norad,site,BandsHz{reference_hz,0},arcs,stop);
}
}
