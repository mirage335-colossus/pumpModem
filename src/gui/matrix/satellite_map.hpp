#pragma once
#include "../bitmap.hpp"
#include "datapump/satellite/orbit.hpp"
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::gui::matrix_ui {
// Presentation only. Altitudes stay in physical units in the snapshot.
double visibility_radius(double altitude_km,double minimum_deg);
struct MapView {
    bool globe=false;
    double latitude_deg=0,longitude_deg=0;
};
struct MapSatellite {
    std::string name;
    double latitude_deg=0,longitude_deg=0,altitude_km=0;
    bool enabled=false,active=false;
    int evidence=0; // -1 geometry only, 0 unconfirmed, 1 power, 2 decoded FT4/FT8
    std::vector<satellite::Site> track;
    // Coverage radius between geodetic normals in radians. Matrix supplies
    // its LEO link radius. GEO and Legacy use elevation. Zero hides it.
    double coverage_rad=0;
    bool relay_off=false; // Simulated outage. The dashed ring shows potential range.
};
// Scheduling destination. Independent of the station's position uncertainty
// and the satellites' nominal coverage footprints.
struct MapReception {
    satellite::Site center;
    unsigned radius_miles=0;
};
// Sample only the path ahead of the displayed instant, including the
// satellite's current position. The globe spans one full orbital period.
// The flat map keeps its shorter preview. Fits may vary during the track.
std::vector<satellite::Site> future_track(double utc,double period_seconds,
    const std::function<std::optional<satellite::Position>(double)>& project,MapView view={});
// Snapshots use geodetic coordinates. Footprints use the supplied angular
// radius on a spherical Earth.
// A five-mile location uses the point marker. Larger radii show a geographic
// circle around the selected site on the same spherical map as the footprints.
BitmapSource satellite_map(std::vector<MapSatellite>,std::optional<satellite::Site>,
                           unsigned radius_miles=5,std::span<const satellite::Site> decoded={},
                           bool expanded=false,std::optional<MapReception> reception={},MapView view={},
                           double utc=std::numeric_limits<double>::quiet_NaN());
std::optional<std::size_t> satellite_hit(std::span<const MapSatellite>,
    unsigned x,unsigned y,unsigned width,unsigned height,bool expanded=false,MapView view={});
std::optional<satellite::Site> satellite_site(unsigned x,unsigned y,unsigned width,unsigned height,
    bool expanded=false,MapView view={},std::span<const MapSatellite> satellites={});
}
