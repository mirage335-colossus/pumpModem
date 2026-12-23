#pragma once

#include "datapump/satellite/orbit.hpp"
#include <optional>

namespace datapump::satellite {

// Unit vector toward the Sun in Earth-fixed coordinates. X is the Greenwich
// equator, Y is the 90° east equator and Z is the north pole. The approximate
// ephemeris is valid from 1900 through 2100 UTC.
struct SolarDirection {double x,y,z;};
std::optional<SolarDirection> solar_direction(double utc);

// Visible fraction of the geometric solar disk, from a spacecraft position.
// Uses WGS-84 geodetic subpoint and ellipsoid height in km, and Unix UTC seconds.
// The result is in [0, 1]. Invalid inputs return 0 (dark).
double sunlight_fraction(const Position&, double utc);

} // namespace datapump::satellite
