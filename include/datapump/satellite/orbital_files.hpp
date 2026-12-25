#pragma once

#include "datapump/satellite/catalog.hpp"

namespace datapump::satellite {

// File exchange and the standalone updater share one bounded numeric codec.
// A TLE name is allowed as a separator only. It never enters Elements.
inline constexpr std::size_t max_orbit_bytes = 4 * 1024 * 1024;
inline constexpr std::size_t max_orbit_records = 8192;
std::map<int, Elements> parse_tle_file(std::string_view input);
bool is_gp_kvn(std::string_view input);

struct OrbitalFiles {
    std::string tle, kvn;
};
// The updater regenerates even the TLE's non-dynamical fields from local
// defaults. An explicit editor save preserves the operator's checked TLE.
OrbitalFiles orbital_files(const std::map<int, Elements>& elements, bool regenerate_tle);

} // namespace datapump::satellite
