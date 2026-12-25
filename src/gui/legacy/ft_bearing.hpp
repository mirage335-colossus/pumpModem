#pragma once

#include "../scan_station.hpp"
#include "ft_region.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

namespace datapump::gui::legacy_ui {

// A coarse line of sight from an uncertain receiver area to a claimed
// four-character grid. uncertainty_rad is a geometric upper bound estimate,
// not a statistical confidence interval.
struct FtBearing {
    double east=0;
    double north=0;
    double uncertainty_rad=0;
};

inline std::optional<FtBearing> ft_bearing(const ScanStation& station,
        std::uint16_t grid,double travel_km) noexcept {
    constexpr double earth_km=6371.0088;
    constexpr double radians=std::numbers::pi/180.;
    constexpr double maximum_uncertainty=35.*radians;
    if(!std::isfinite(station.site.latitude_deg)||!std::isfinite(station.site.longitude_deg)||
       !std::isfinite(station.site.altitude_m)||station.site.latitude_deg< -90||
       station.site.latitude_deg>90||station.site.longitude_deg< -180||
       station.site.longitude_deg>180||station.radius_miles>500||
       !std::isfinite(travel_km)||travel_km<0||travel_km>800)return {};
    const auto center=FtRegion::center(grid);
    if(!center)return {};
    const double distance=FtRegion::distance_km(station.site,*center);
    if(!std::isfinite(distance)||distance<1e-6||distance>800)return {};

    // Four-character cells span two degrees of longitude and one of latitude.
    const double south=center->latitude_deg-.5,north=south+1.;
    const double west=center->longitude_deg-1.,east=west+2.;
    double cell_radius=0;
    for(const double lat:{south,north})for(const double lon:{west,east}) {
        const auto corner=FtRegion::distance_km(*center,{lat,lon,0});
        if(!std::isfinite(corner))return {};
        cell_radius=std::max(cell_radius,corner);
    }

    const double station_radius=double(station.radius_miles)*1.609344;
    // A possible receiver displacement during the observation interval also
    // widens the bearing cone. The final term bounds rotation of the local
    // east/north frame over the whole uncertain origin region.
    const double origin_radius=(station_radius+travel_km)/earth_km;
    const double lat1=station.site.latitude_deg*radians,lat2=center->latitude_deg*radians;
    if(std::abs(lat1)+origin_radius>=std::numbers::pi/2)return {};
    const double meridian=std::asin(std::clamp(std::sin(origin_radius)/std::cos(lat1),0.,1.));
    const double spread=cell_radius/earth_km+origin_radius;
    if(spread>=distance/earth_km)return {};
    const double angular=std::asin(std::clamp(std::sin(spread)/std::sin(distance/earth_km),0.,1.))+
                         meridian;
    if(!std::isfinite(angular)||angular>maximum_uncertainty)return {};

    double dlon=(center->longitude_deg-station.site.longitude_deg)*radians;
    if(dlon>std::numbers::pi)dlon-=2*std::numbers::pi;
    if(dlon< -std::numbers::pi)dlon+=2*std::numbers::pi;
    const double y=std::sin(dlon)*std::cos(lat2);
    const double x=std::cos(lat1)*std::sin(lat2)-
                   std::sin(lat1)*std::cos(lat2)*std::cos(dlon);
    if(!std::isfinite(x)||!std::isfinite(y)||std::hypot(x,y)<1e-12)return {};
    const double bearing=std::atan2(y,x);
    const double eastward=std::sin(bearing),northward=std::cos(bearing);
    return FtBearing{eastward,northward,angular};
}

} // namespace datapump::gui::legacy_ui
