#pragma once

#include "datapump/satellite/orbit.hpp"
#include <cstdint>
#include <string>
#include <string_view>

namespace datapump::satellite {

struct StationClock {
    std::string_view zone="Etc/UTC";
    std::string_view abbreviation="UTC";
    std::int32_t offset_seconds=0;
    enum Status { local, boundary_or_ocean, invalid_site, outside_dates } status=boundary_or_ocean;
    bool resolved=false;
};

// Offline civil time at the station, using bundled boundary and IANA data.
// Coverage is 1970-01-01 <= UTC < 2101-01-01. Near unresolved boundaries
// and outside mapped land, return an explicit UTC fallback. The caller keeps
// UTC for propagation, scheduling, FT timing and stored records.
StationClock station_clock(Site,double utc);

// Format YYYY-MM-DD HH:MM:SS ZONE (UTC+hh:mm), omitting the date when false.
// Every fallback includes its reason. Invalid instants return "Time unavailable".
std::string station_time(Site,double utc,bool date=true);

}
