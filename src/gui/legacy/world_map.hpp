#pragma once
#include "../bitmap.hpp"
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace datapump::gui::legacy_ui {
struct MapPoint {
    double latitude=0,longitude=0;
    bool authenticated=false,selected=false;
};
// Shared equirectangular projection. The viewport includes its border pixels.
struct MapViewport {unsigned x=0,y=0,width=0,height=0;};
MapViewport map_viewport(unsigned width,unsigned height,bool expanded=false);
std::optional<MapPoint> map_location(unsigned x,unsigned y,unsigned width,unsigned height,bool expanded=false);

// A bounded, immutable map snapshot. Coordinates are decimal degrees.
BitmapSource world_map(std::vector<MapPoint> points,bool expanded=false);
// Uses the same pixel layout and marker radius as world_map.
std::optional<std::size_t> map_hit(std::span<const MapPoint> points,
    unsigned x,unsigned y,unsigned width,unsigned height);
}
