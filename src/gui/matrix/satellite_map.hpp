#pragma once
#include "../bitmap.hpp"
#include "datapump/satellite/orbit.hpp"
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::gui::matrix_ui {
struct MapSatellite {
    std::string name;
    double latitude_deg=0,longitude_deg=0,altitude_km=0;
    bool enabled=false,active=false;
    int evidence=0; // 0 unconfirmed, 1 power, 2 decoded FT4/FT8
    std::vector<satellite::Site> track;
};
// Snapshots use geodetic coordinates. Footprints show geometric horizon
// coverage on a spherical Earth and do not include terrain or link margins.
BitmapSource satellite_map(std::vector<MapSatellite>,std::optional<satellite::Site>);
std::optional<std::size_t> satellite_hit(std::span<const MapSatellite>,
    unsigned x,unsigned y,unsigned width,unsigned height);
std::optional<satellite::Site> satellite_site(unsigned x,unsigned y,unsigned width,unsigned height);
}
