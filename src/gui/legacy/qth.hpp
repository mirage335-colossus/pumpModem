#pragma once
#include "datapump/legacy/modem.hpp"
#include <optional>
#include <string>
#include <string_view>

namespace datapump::gui::legacy_ui {
// A reported location. A locator denotes its cell center. Callsign is empty
// when the statement does not identify a transmitter.
struct Qth {
    double latitude=0,longitude=0;
    std::string locator,callsign;
};
std::optional<Qth> parse_qth(legacy::Mode,std::string_view);
}
