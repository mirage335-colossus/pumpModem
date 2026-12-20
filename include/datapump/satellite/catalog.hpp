#pragma once

#include <map>
#include <span>
#include <string>
#include <string_view>

namespace datapump::satellite {

// Nominal spacecraft-frame frequencies, in Hz. A mode covers a symmetric
// passband centered on each frequency. Positive uplink displacement maps to
// negative downlink displacement when inverting is true. Beacon 0 means no
// usable nominal reference is known.
struct Mode {
    int norad;
    std::string_view name;
    double uplink_hz;
    double downlink_hz;
    double bandwidth_hz;
    bool inverting;
    double beacon_hz;
    std::string_view advisory;
};

struct Elements {
    std::string line1, line2;
};

// Includes conditionally available modes, with caveats in advisory. A catalog
// entry is a frequency plan, not a statement that a transponder is on.
std::span<const Mode> catalog();

// Dated fallback TLEs. A locally supplied newer valid revision may replace them.
std::map<int, Elements> builtin_elements();

} // namespace datapump::satellite
