#pragma once

#include "datapump/satellite/orbit.hpp"
#include <filesystem>
#include <optional>
#include <vector>

namespace datapump::gui::recovery_ui {

inline constexpr unsigned discovery_min_arcs=4,discovery_min_slots=4;
inline constexpr double discovery_max_rms_hz=35.,discovery_max_check_hz=100.;

// Anonymous, receiver-local candidate. id is a local store key only; it is
// never a NORAD number or an assertion of spacecraft identity.
struct DiscoveryOrbit {
    int id=0;
    satellite::Orbit orbit;
    satellite::Site site;
    double reference_hz=0,verified_utc=0,rms_hz=0,worst_hz=0;
    unsigned arcs=0,checks=0;
    bool ft8=false,reversed=false; // Observed tone order, independent of relay identity.
};

// Apply the same evidence, epoch and physical limits to every public copy.
bool verified_discovery(const DiscoveryOrbit&,double now);

// Append one independently verified LEO candidate beneath directory/discovery.
// Returns the private record path. Sibling TLE and KVN files carry the
// checked geometry under a temporary tracker number, without site data.
std::filesystem::path save_discovery(const std::filesystem::path& directory,
                                     const DiscoveryOrbit&,double now,int temporary_number=0);
// Bounded replay, newest valid record per local ID, at most 32 candidates.
std::vector<DiscoveryOrbit> load_discoveries(const std::filesystem::path& directory,double now);

}
