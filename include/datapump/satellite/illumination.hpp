#pragma once

#include "datapump/satellite/orbit.hpp"

namespace datapump::satellite {

// Visible fraction of the geometric solar disk, from a spacecraft position.
// Uses WGS-84 geodetic subpoint and ellipsoid height in km, and Unix UTC seconds.
// The result is in [0, 1]. Invalid inputs return 0 (dark).
double sunlight_fraction(const Position&, double utc);

} // namespace datapump::satellite
