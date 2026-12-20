#pragma once

#include "datapump/satellite/orbit.hpp"

#include <array>

namespace datapump::satellite {

inline constexpr std::array<unsigned, 7> region_miles{5, 10, 25, 50, 100, 250, 500};

struct RegionBounds {
    double rate_error_km_s;
    double elevation_error_deg;
};

// Conservative *instantaneous* changes relative to the center observation
// anywhere in a WGS-84 surface-distance disk. Assumes a stationary observer
// at a common ellipsoid height |h| <= 10 km, an Earth-bound satellite with
// inertial speed <= escape speed, and a time correction |rate| <= 0.003.
// Bounds do not include satellite/clock/oscillator errors or observer motion.
// Invalid inputs return infinity. Convert km/s to Hz with frequency/c.
RegionBounds region_bounds(const Position& center, double radius_miles);

// Same place for a repeated click on an equirectangular map. Dimensions are
// those of the actual map viewport, in pixels, excluding any letterboxing.
// Uses wrapped longitude and a four-pixel distance, with a minimum five-mile
// great-circle tolerance on the mean-radius Earth. Height is ignored.
bool same_region_click(Site previous, Site candidate, unsigned map_width, unsigned map_height);

} // namespace datapump::satellite
