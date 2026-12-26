#pragma once
#include "../bitmap.hpp"
#include "datapump/satellite/orbit.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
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
    bool sky=false;
    int compass=-1;
    double azimuth_deg=0;
    satellite::Site observer{std::numeric_limits<double>::quiet_NaN(),0,0};
    double terrain_scale=10;
    static constexpr double horizon_pitch=42.;
    double pitch_deg=horizon_pitch;
    bool follow_sky=true;
    bool rotating=false;
    bool finish_rotation() {
        const bool changed=rotating;
        rotating=false;
        return changed;
    }
    static constexpr std::array<std::string_view,8> bearings{"N","NE","E","SE","S","SW","W","NW"};
    void projection(std::string_view id) {
        rotating=false;
        globe=id=="globe";sky=id=="sky";compass=-1;
        for(int i=0;i<8;++i)if(id==bearings[i])compass=i;
    }
    bool rotatable() const {return sky||globe;}
    void rotate_sky(std::string_view id) {
        follow_sky=id=="follow";
        if(id=="home"||follow_sky) {azimuth_deg=0;pitch_deg=horizon_pitch;}
        else if(id=="up")pitch_deg=std::min(90.,pitch_deg+15.);
        else if(id=="down")pitch_deg=std::max(0.,pitch_deg-15.);
        else if(id=="zenith")pitch_deg=90.;
        else if(id=="opposite")azimuth_deg+=180;
        else if(id=="east")azimuth_deg+=15;
        else if(id=="west")azimuth_deg-=15;
        azimuth_deg=std::remainder(azimuth_deg,360.);
    }
    void drag_from(const MapView& start,double dx,double dy,double step) {
        rotating=globe;
        if(sky) {
            follow_sky=false;
            azimuth_deg=std::remainder(start.azimuth_deg-dx*step,360.);
            pitch_deg=std::clamp(start.pitch_deg+dy*step,0.,90.);
        } else {
            longitude_deg=std::remainder(start.longitude_deg-dx*step,360.);
            latitude_deg=std::clamp(start.latitude_deg+dy*step,-90.,90.);
        }
    }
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
// Geographic tracks start at the displayed instant. The globe spans one
// full orbital period. The sky includes the approach to the current pass.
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
