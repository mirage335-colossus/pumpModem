#pragma once

#include "datapump/satellite/region.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <optional>

namespace datapump::gui {

inline bool valid_map_site(satellite::Site site) {
    return std::abs(site.latitude_deg)<=90&&std::abs(site.longitude_deg)<=180&&
        site.altitude_m>=-1000&&site.altitude_m<=10000;
}

// A local receive site with an uncertainty radius. Only an applied
// operator choice carries a timestamp for comparing satellite maps.
struct ScanStation {
    satellite::Site site;
    unsigned radius_miles=5;
    std::chrono::steady_clock::time_point chosen{};
    bool operator==(const ScanStation&) const =default;
    bool applied() const {
        return chosen!=std::chrono::steady_clock::time_point{}&&valid_map_site(site)&&
            (!radius_miles||std::ranges::binary_search(satellite::region_miles,radius_miles));
    }
};

// An empty site with a timestamp is an explicit return to local coverage.
// Keep this independent of Self so editing one endpoint cannot undo the other.
struct StationDestination {
    // A reception area can be much wider than the uncertainty at Self.
    static constexpr std::array<unsigned,15> radii{5,10,25,50,100,150,250,500,750,1000,1500,2000,3000,4000,5000};
    std::optional<satellite::Site> site;
    unsigned radius_miles=0;
    std::chrono::steady_clock::time_point chosen{};
    bool operator==(const StationDestination&) const =default;
    bool applied() const {
        return chosen!=std::chrono::steady_clock::time_point{}&&(!site||valid_map_site(*site))&&
            (!radius_miles||(site&&std::ranges::binary_search(radii,radius_miles)));
    }
};

} // namespace datapump::gui
