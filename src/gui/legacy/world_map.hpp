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
// Draw reports above a flat, unstretched map that supplies RGB damage rows.
// Keep the same report hit positions, signature colors and selection rings.
BitmapSource world_map_reports(BitmapSource background,std::vector<MapPoint> points);
// Show a coarse receiver area over the ordinary world map or over an
// existing RGB satellite preview. The radius is an uncertainty bound in mi.
BitmapSource world_map_region(std::optional<BitmapSource> background,
    std::vector<MapPoint> points,double latitude_deg,double longitude_deg,
    unsigned radius_miles);
// Uses the same pixel layout and marker radius as world_map.
std::optional<std::size_t> map_hit(std::span<const MapPoint> points,
    unsigned x,unsigned y,unsigned width,unsigned height);

// Orthographic globe in pixel coordinates. The center is the view direction,
// with geographic north up and east to the right.
struct EarthDisk {double x=0,y=0,radius=0,latitude_deg=0,longitude_deg=0;};
// Paint Earth and its thin atmospheric limb into an existing RGB row. Pixels
// in space outside the limb are left untouched. left is the row's global x.
void earth_row(const EarthDisk& disk,unsigned left,unsigned y,std::span<unsigned char> rgb);
}
