#pragma once

#include "datapump/satellite/orbit.hpp"

#include <array>
#include <optional>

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
// These exclude satellite/clock/oscillator errors and observer motion.
// Invalid inputs return infinity. Convert km/s to Hz with frequency/c.
RegionBounds region_bounds(const Position& center, double radius_miles);

// Common-height RX search only. Intersect the speed-only bound with the
// Earth-fixed velocity projection when available. Uplink and overlap checks
// keep the original region_bounds allowance.
RegionBounds rx_region_bounds(const Position& center, double radius_miles);

// Change in range rate due solely to the sight line rotating when either
// endpoint is displaced within a 3-D ball. Assumes an unchanged velocity.
double sight_rate_error_km_s(const Position&, double displacement_km);

// Instantaneous radial-velocity change for a stationary receive area with
// uncertain height (-1 to +10 km, including the center). The radius is an
// arc on the mean-radius Earth. Requires the actual Earth-fixed velocity
// projections from Orbit::at. Returns infinity if those are unavailable.
double projected_rate_error_km_s(const Position& center, double radius_miles);

// Pessimistic virtual downlink for a circular reception area. The radius
// follows the map's mean-Earth great circle on geodetic normals. For a
// nonzero radius, range and elevation bound every stationary WGS-84 site
// in the disk with ellipsoid height from -1 to +10 km. The remaining fields
// are copied from the center observation and must not be used as bounds on
// azimuth or Doppler. Zero radius preserves the exact point observation.
// Invalid inputs or heights outside the supported interval return nullopt.
std::optional<Position> reception_bound(const Position& center_observation,
                                        Site center, unsigned radius_miles);

// Same place for a repeated click on an equirectangular map. Dimensions are
// those of the actual map viewport, in pixels, excluding any letterboxing.
// Uses wrapped longitude and a four-pixel distance, with a minimum five-mile
// great-circle tolerance on the mean-radius Earth. Height is ignored.
bool same_region_click(Site previous, Site candidate, unsigned map_width, unsigned map_height);

} // namespace datapump::satellite
