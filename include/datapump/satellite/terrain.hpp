#pragma once

namespace datapump::satellite {

// Approximate ground height in metres above mean sea level (EGM2008).
// East-positive longitude. Invalid coordinates and marine cells return 0.
// This is an editable station default, not a horizon or obstruction model.
double terrain_height_m(double latitude_deg, double longitude_deg) noexcept;

} // namespace datapump::satellite
