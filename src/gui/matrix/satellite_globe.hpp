#pragma once
#include "satellite_map.hpp"
#include "../legacy/world_map.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::gui::matrix_ui {
// Orthographic camera. Positive depth is toward the observer. Screen y
// increases southward. All radii, positions and depths here are in pixels.
struct MapPoint3 {double x,y,z=0;};
struct SatelliteGlobe {
    static constexpr double earth_km=6371.,rad=std::numbers::pi/180.;
    static constexpr std::size_t max_satellites=64,max_track=256;
    legacy_ui::EarthDisk orbit{},surface{};
    bool split=false,side_by_side=false;
    unsigned exaggeration=1;
    double sl=0,cl=1;

    static bool altitude_valid(double km) {
        return km>=0&&km<=1e6;
    }
    SatelliteGlobe(unsigned w,unsigned h,MapView view,std::span<const MapSatellite> satellites) {
        if(!view.globe||!w||!h||w>16384||h>16384)return;
        if(!(std::abs(view.latitude_deg)<=90&&std::abs(view.longitude_deg)<=180))return;
        sl=std::sin(view.latitude_deg*rad);cl=std::cos(view.latitude_deg*rad);
        exaggeration=view.exaggeration;
        if(exaggeration!=10&&exaggeration!=1000&&exaggeration!=10000)exaggeration=1;
        // Stable framing between updates. Include the upcoming arc so an
        // eccentric orbit does not clip at apogee. Never cap a drawn height.
        double top=0;
        for(const auto& s:satellites.first(std::min(satellites.size(),max_satellites))) {
            if(!altitude_valid(s.altitude_km)||!(std::abs(s.latitude_deg)<=90&&std::abs(s.longitude_deg)<=180))continue;
            top=std::max(top,s.altitude_km);
            for(std::size_t j=0;j<std::min(s.track.size(),max_track);++j) {
                const auto& sample=s.track[j];
                if(altitude_valid(sample.altitude_m/1000.))top=std::max(top,sample.altitude_m/1000.);
            }
        }
        const double ceiling=top<=1700?1700:top<=36000?36000:std::ceil(top/1000)*1000;
        const double factor=1+exaggeration*ceiling/earth_km;
        // When fitting the orbital heights would shrink Earth too far, add
        // a synchronized geographic view with its own surface-picking scale.
        split=top>0&&factor>2;
        side_by_side=w>=h;
        const double width=split&&side_by_side?w*.5:w;
        const double height=split&&!side_by_side?h*.5:h;
        const double room=std::min(width,height)*.5;
        const double radius=std::max(room*.5,room-14);
        orbit={(width-1)*.5,(height-1)*.5,radius/(top>0?factor:1),
               view.latitude_deg,view.longitude_deg};
        surface=orbit;
        if(split) {
            surface.x+=side_by_side?width:0;
            surface.y+=side_by_side?0:height;
            surface.radius=radius;
        }
    }
    MapPoint3 project(const legacy_ui::EarthDisk& d,double lat,double lon,double altitude_km=0) const {
        const double a=lat*rad,b=(lon-d.longitude_deg)*rad;
        const double north=std::sin(a),east=std::cos(a)*std::sin(b),forward=std::cos(a)*std::cos(b);
        const double r=d.radius*(1+exaggeration*altitude_km/earth_km);
        return {d.x+r*east,d.y-r*(cl*north-sl*forward),r*(sl*north+cl*forward)};
    }
    bool visible(MapPoint3 p) const {
        return p.z>=0||std::hypot(p.x-orbit.x,p.y-orbit.y)>=orbit.radius;
    }
    std::optional<satellite::Site> location(double x,double y) const {
        if(surface.radius<=0)return {};
        const double east=(x-surface.x)/surface.radius,north=(surface.y-y)/surface.radius;
        const double depth2=1-east*east-north*north;
        if(depth2<0)return {};
        const double depth=std::sqrt(depth2);
        const double lat=std::asin(std::clamp(north*cl+depth*sl,-1.,1.))/rad;
        const double lon=surface.longitude_deg+std::atan2(east,depth*cl-north*sl)/rad;
        return satellite::Site{lat,std::remainder(lon,360.),0};
    }
};
}
