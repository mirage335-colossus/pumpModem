#pragma once

#include "satellite_globe.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <span>

namespace datapump::gui::matrix_ui {

// Shared local-sky and regional-map geometry for operator antenna pointing.
// The regional view is an azimuthal-equidistant projection around the
// selected satellite's subpoint. The first-person sky uses a stereographic
// camera looking along the operator's chosen azimuth and elevation.
struct Pointing {
    struct Look { double azimuth_deg=0,elevation_deg=-90; };

    double cx=0,cy=0,radius=0;   // pixel-space centre and regional radius
    double bearing_deg=0;        // regional up or sky forward
    double scale=0;              // regional pixels per geodesic radian
    satellite::Site observer{};
    bool sky_view=false;
    double pitch_deg=0,focal=1;
    static double focal_length(unsigned w,unsigned h) {return std::max({1.,.49*h,.29*w});}
    static double drag_step(unsigned w,unsigned h) {return 180./std::numbers::pi/focal_length(w,h);}

    Pointing(unsigned w,unsigned h,MapView view,std::span<const MapSatellite> sats)
        : observer(view.observer),sky_view(view.sky) {
        cx=(double(w)-1)*.5;
        cy=(double(h)-1)*.5;
        // Leave a small margin for the compass labels and horizon ticks.
        radius=std::max(0.,std::min(double(w),double(h))*.5-24.);
        bearing_deg=view.sky?view.azimuth_deg:double(std::clamp(view.compass,0,7))*45.;
        if(!std::isfinite(bearing_deg))bearing_deg=0;
        bearing_deg=std::remainder(bearing_deg,360.);
        if(sky_view) {
            focal=focal_length(w,h);
            pitch_deg=std::isfinite(view.pitch_deg)?std::clamp(view.pitch_deg,0.,90.):MapView::horizon_pitch;
            // Reserve only the compass strip, even on a large display.
            const double home=2.*std::atan(std::max(0.,.5*h-19.)/(2.*focal))/deg;
            if(view.follow_sky||pitch_deg==MapView::horizon_pitch)pitch_deg=home;
            // Frame the selected pass or, without a selection, the highest
            // visible satellite. Manual panning releases this follow mode.
            if(view.follow_sky) {
                const double half_angle=2.*std::atan(.25*h/focal)/deg;
                double best=-1.;
                for(const auto& s:sats) {
                    if(!SatelliteGlobe::altitude_valid(s.altitude_km))continue;
                    const auto a=look({s.latitude_deg,s.longitude_deg,s.altitude_km*1000.});
                    if(a.elevation_deg<0||(!s.active&&a.elevation_deg<=best))continue;
                    best=a.elevation_deg;
                    bearing_deg=a.azimuth_deg;
                    // Put the horizon low in the frame. Tilt further only
                    // as needed to retain a near-overhead pass.
                    if(s.active)break;
                }
                pitch_deg=std::max(pitch_deg,best-std::min(25.,.68*half_angle));
            }
            // Use an off-axis crop of a level stereographic view. Tilting
            // around the screen centre bows the horizon up at both edges,
            // wasting much of a wide pane on ground. For higher sights
            // blend back to a centred projection at zenith. The ray through
            // (cx,cy) always has the elevation shown on the readout.
            const double tilt=90.*std::max(0.,pitch_deg-home)/(90.-home);
            origin_y=cy+2.*focal*std::tan(.5*(pitch_deg-tilt)*deg);
            tilt_sin=std::sin(tilt*deg);tilt_cos=std::cos(tilt*deg);
            return;
        }

        const MapSatellite* focus=nullptr;
        double best_el=-90.;
        for(const auto& s:sats) {
            if(!valid(s.latitude_deg,s.longitude_deg)||!std::isfinite(s.altitude_km)||s.altitude_km<0)continue;
            if(s.active) { focus=&s;break; }
            const auto el=look({s.latitude_deg,s.longitude_deg,s.altitude_km*1000.}).elevation_deg;
            if(!focus||el>best_el) {best_el=el;focus=&s;}
        }
        // Without a satellite, use the observer's position and a useful
        // local survey scale. A physical footprint doubles the displayed
        // area (linear radius grows by sqrt(2)) when one is available.
        double footprint_rad=5.*deg;
        if(focus) {
            center_lat=focus->latitude_deg;
            center_lon=focus->longitude_deg;
            if(std::isfinite(focus->coverage_rad)&&focus->coverage_rad>0)
                footprint_rad=std::clamp(focus->coverage_rad,1.*deg,89.*deg);
        } else if(valid(observer.latitude_deg,observer.longitude_deg)) {
            center_lat=observer.latitude_deg;
            center_lon=observer.longitude_deg;
        }
        if(radius>0)scale=radius/(std::sqrt(2.)*footprint_rad);
    }

    // Geodetic WGS-84 conversion. Coordinates and altitude follow Site's
    // contract, so local azimuth remains accurate at high latitude and height.
    Look look(const satellite::Site& target) const {
        if(!valid(observer.latitude_deg,observer.longitude_deg)||
           !valid(target.latitude_deg,target.longitude_deg)||
           !std::isfinite(observer.altitude_m)||!std::isfinite(target.altitude_m))
            return {};
        constexpr double a=6378137.0;
        constexpr double f=1./298.257223563;
        constexpr double e2=f*(2.-f);
        auto ecef=[&](const satellite::Site& s) {
            const double lat=s.latitude_deg*deg,lon=s.longitude_deg*deg;
            const double sl=std::sin(lat),cl=std::cos(lat);
            const double n=a/std::sqrt(1.-e2*sl*sl);
            return std::array<double,3>{(n+s.altitude_m)*cl*std::cos(lon),
                (n+s.altitude_m)*cl*std::sin(lon),(n*(1.-e2)+s.altitude_m)*sl};
        };
        const auto from=ecef(observer),to=ecef(target);
        const double dx=to[0]-from[0],dy=to[1]-from[1],dz=to[2]-from[2];
        const double lat=observer.latitude_deg*deg,lon=observer.longitude_deg*deg;
        const double east=-std::sin(lon)*dx+std::cos(lon)*dy;
        const double north=-std::sin(lat)*std::cos(lon)*dx-
            std::sin(lat)*std::sin(lon)*dy+std::cos(lat)*dz;
        const double up=std::cos(lat)*std::cos(lon)*dx+
            std::cos(lat)*std::sin(lon)*dy+std::sin(lat)*dz;
        double az=std::atan2(east,north)/deg;
        if(az<0)az+=360.;
        return {az,std::atan2(up,std::hypot(east,north))/deg};
    }

    // Project geodetic ground coordinates in the regional, satellite-centred
    // map. The antipode is well-defined but is outside the intended zoom.
    MapPoint3 project(double latitude,double longitude) const {
        if(!valid(latitude,longitude)||!std::isfinite(scale))return {cx,cy,0};
        const double lat1=center_lat*deg,lat2=latitude*deg;
        const double dlon=std::remainder((longitude-center_lon)*deg,2.*pi);
        const double cosine=std::clamp(std::sin(lat1)*std::sin(lat2)+
            std::cos(lat1)*std::cos(lat2)*std::cos(dlon),-1.,1.);
        const double east=std::sin(dlon)*std::cos(lat2);
        const double north=std::cos(lat1)*std::sin(lat2)-std::sin(lat1)*std::cos(lat2)*std::cos(dlon);
        const double distance=std::atan2(std::hypot(east,north),cosine);
        if(distance<1e-12)return {cx,cy,0};
        const double bearing=std::atan2(east,north);
        const double angle=bearing-bearing_deg*deg;
        const double r=distance*scale;
        return {cx+r*std::sin(angle),cy-r*std::cos(angle),0};
    }

    std::optional<satellite::Site> location(double x,double y) const {
        if(sky_view||!(scale>0)||!std::isfinite(x)||!std::isfinite(y))return {};
        const double east=(x-cx)/scale,north=(cy-y)/scale;
        const double r=std::hypot(east,north);
        if(r>std::numbers::pi)return {};
        const double bearing=std::atan2(east,north)+bearing_deg*deg;
        const double lat1=center_lat*deg,lon1=center_lon*deg;
        const double lat2=std::asin(std::clamp(std::sin(lat1)*std::cos(r)+
            std::cos(lat1)*std::sin(r)*std::cos(bearing),-1.,1.));
        const double lon2=lon1+std::atan2(std::sin(bearing)*std::sin(r),
            std::cos(lat1)*std::cos(r)-std::sin(lat1)*std::sin(r)*std::cos(bearing));
        return satellite::Site{lat2/deg,std::remainder(lon2/deg,360.),0};
    }

    // East is screen-right when facing north. A positive screen y is down.
    // The third component here is forward, along the optical axis.
    MapPoint3 ray(Look a) const {
        const double az=(a.azimuth_deg-bearing_deg)*deg,el=a.elevation_deg*deg;
        const double along=std::cos(az)*std::cos(el);
        return {std::sin(az)*std::cos(el),tilt_sin*along-tilt_cos*std::sin(el),
                tilt_cos*along+tilt_sin*std::sin(el)};
    }
    MapPoint3 sky(Look a) const {
        const auto p=ray(a);
        // Do not connect segments across the singularity behind the viewer.
        // Even the furthest off-axis corner has z > -0.3.
        if(p.z<-.6)return {cx,cy,-180};
        const double k=2.*focal/(1.+p.z);
        return {cx+k*p.x,origin_y+k*p.y,a.elevation_deg};
    }
    double sky_height(double x,double y) const {
        // Sine of elevation from the same inverse projection, used for
        // exact clipping of the ground and shading the horizon.
        const double u=(x-cx)/(2.*focal),v=(origin_y-y)/(2.*focal);
        const double r2=u*u+v*v;
        return ((1.-r2)*tilt_sin+2.*v*tilt_cos)/(1.+r2);
    }
    static MapView facing(MapView view,std::span<const MapSatellite> sats,unsigned w=600,unsigned h=400) {
        if(view.sky&&view.follow_sky) {
            const Pointing camera(w,h,view,sats);
            view.azimuth_deg=camera.bearing_deg;view.pitch_deg=camera.pitch_deg;
            view.follow_sky=false;
        }
        return view;
    }

private:
    static constexpr double deg=std::numbers::pi/180.;
    static constexpr double pi=std::numbers::pi;
    double center_lat=0,center_lon=0;
    double origin_y=0,tilt_sin=0,tilt_cos=1;

    static bool valid(double lat,double lon) {
        return std::isfinite(lat)&&std::isfinite(lon)&&lat>=-90&&lat<=90&&lon>=-180&&lon<=180;
    }
};

} // namespace datapump::gui::matrix_ui
