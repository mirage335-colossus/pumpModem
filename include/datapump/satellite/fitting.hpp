#pragma once

#include "datapump/satellite/orbit.hpp"
#include <array>
#include <span>
#include <stop_token>
#include <utility>
#include <vector>

namespace datapump::satellite::fitting {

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
    // Verified forecast interval beyond the last training sample. Zero
    // for a solution that has not been tested against two later passes.
    double tested_span_seconds=0;
};

// Separate output for an unusually fast apparent change in mean motion.
// Its validity is local and short. Never put it in a saved or TX model.
struct ReceiveCurve {
    satellite::Orbit orbit;
    double bias_hz,verified,expires;
};

// A packet reference may reconfirm an unchanged publication on six
// well-sampled passes. Neither check relaxes the orbital refit gates.
enum class PublicationCheck { none, narrow, packet };

// One screened reference, in chronological {UTC, absolute RF Hz} order.
// Fit only to earlier arcs. A result has passed two later passes with a
// frozen frequency intercept. An optional earlier orbit can initialize the
// search, but the independent checks still compare to the active parent.
// confirm_unchanged permits a bounded local confirmation of an older
// publication that already agrees on every arc, without changing its epoch.
std::optional<InitialOrbit> refresh_orbit(const satellite::Orbit& parent,satellite::Site site,
    double reference_hz,std::span<const std::pair<double,double>> samples,
    std::stop_token stop={},const satellite::Orbit* seed=nullptr,
    std::optional<ReceiveCurve>* receive=nullptr,PublicationCheck confirmation=PublicationCheck::none);

// One packet reference with screened two-burst visits interspersed among
// complete passes. Pairs are downweighted training only. The newest two
// passes must be complete, with a single intercept held fixed throughout.
std::optional<InitialOrbit> refresh_packet_orbit(const Orbit& parent,Site site,
    double frequency,std::span<const std::pair<double,double>> samples,
    const Orbit* seed=nullptr);

// Two independent, screened RF references on the same spacecraft. Merge
// complete histories in UTC order, retaining the absolute RF and band (0/1)
// of each reading. A pass on both bands counts once. Each intercept must
// be supported in training and independently checked on a later pass.
// A returned receive-only curve carries the bias of reference 0 only.
std::optional<InitialOrbit> refresh_orbit_pair(const satellite::Orbit& parent,satellite::Site site,
    BandsHz reference_hz,std::span<const Reading> samples,
    std::stop_token stop={},const satellite::Orbit* seed=nullptr,
    std::optional<ReceiveCurve>* receive=nullptr,bool confirm_unchanged=false);

std::vector<InitialOrbit> fit_initial(int norad,satellite::Site site,BandsHz reference_hz,
                                      std::span<const Arc> arcs,std::stop_token stop={});
inline std::vector<InitialOrbit> fit_initial(int norad,satellite::Site site,double reference_hz,
                                             std::span<const Arc> arcs,std::stop_token stop={}) {
    return fit_initial(norad,site,BandsHz{reference_hz,0},arcs,stop);
}
}
