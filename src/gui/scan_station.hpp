#pragma once

#include "datapump/satellite/orbit.hpp"

#include <chrono>

namespace datapump::gui {

// A local receive site with an uncertainty radius. Only an applied
// operator choice carries a timestamp for comparing the two panels.
struct ScanStation {
    satellite::Site site;
    unsigned radius_miles=5;
    std::chrono::steady_clock::time_point chosen{};
};

} // namespace datapump::gui
