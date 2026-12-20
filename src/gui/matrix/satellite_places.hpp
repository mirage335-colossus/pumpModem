#pragma once

#include "datapump/satellite/orbit.hpp"
#include <array>
#include <string_view>

namespace datapump::gui::matrix_ui {
struct SatellitePlace {
    std::string_view name;
    satellite::Site site;
};

// Approximate city centres, east-positive longitudes. A preset supplies no
// surveyed station elevation. Operators can refine all three coordinates.
inline constexpr std::array satellite_places{
    SatellitePlace{"Austin TX",      { 30.2672, -97.7431, 0}},
    SatellitePlace{"Cedar Park TX",  { 30.5129, -97.8187, 0}},
    SatellitePlace{"New York NY",    { 40.7130, -74.0060, 0}},
    SatellitePlace{"Purcellville VA",{ 39.1368, -77.7147, 0}},
    SatellitePlace{"Amsterdam",      { 52.3670,   4.9000, 0}},
    SatellitePlace{"London",         { 51.5070,  -0.1280, 0}},
    SatellitePlace{"Nairobi",        { -1.2920,  36.8220, 0}},
    SatellitePlace{"São Paulo",      {-23.5510, -46.6330, 0}},
    SatellitePlace{"Sydney",         {-33.8690, 151.2090, 0}},
    SatellitePlace{"Tokyo",          { 35.6760, 139.6500, 0}},
};
} // namespace datapump::gui::matrix_ui
