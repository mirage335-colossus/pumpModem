#pragma once

#include "pointing.hpp"
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <span>
#include <string_view>
#include <utility>

namespace datapump::gui::matrix_ui {

struct SkyStar {
    Pointing::Look look;
    double magnitude;
};
struct SkyFigure {
    std::string_view name;
    std::span<const SkyStar> stars;
    std::span<const std::pair<unsigned,unsigned>> lines;
};

inline bool sky_coordinates_valid(satellite::Site observer,double utc) {
    return utc>=-2208988800.&&utc<4133980800.&&std::abs(observer.latitude_deg)<=90.&&
           std::abs(observer.longitude_deg)<=180.&&std::abs(observer.altitude_m)<=1e7;
}

// Shared by stars and planets. Input vectors are equatorial J2000, with
// the x axis toward the equinox and the z axis toward the north pole.
inline auto j2000_horizon(satellite::Site observer,double utc) {
    constexpr double rad=std::numbers::pi/180.;
    const double latitude=observer.latitude_deg*rad;
    const double sl=std::sin(latitude),cl=std::cos(latitude);
    const double local=satellite::Orbit::sidereal_rad(utc)+observer.longitude_deg*rad;

    // IAU 1976 precession from J2000.0 to the mean equator and equinox of
    // the displayed date. Rotate the vectors directly, including at Polaris.
    const double t=(utc-946728000.)/(36525.*86400.);
    const double k=t*rad/3600.;
    const double zeta=k*(2306.2181+t*(.30188+.017998*t));
    const double z=k*(2306.2181+t*(1.09468+.018203*t));
    const double theta=k*(2004.3109-t*(.42665+.041833*t));
    const double sz=std::sin(zeta),cz=std::cos(zeta);
    const double st=std::sin(theta),ct=std::cos(theta);
    const double sh=std::sin(local-z),ch=std::cos(local-z);
    return [=](double x,double y,double v) {
        const double a=cz*x-sz*y,b=sz*x+cz*y;
        const double u=ct*a-st*v,pole=st*a+ct*v;
        const double east=ch*b-sh*u,meridian=ch*u+sh*b;
        const double north=cl*pole-sl*meridian,up=sl*pole+cl*meridian;
        const double az=std::atan2(east,north)/rad;
        return Pointing::Look{az<0.?az+360.:az,std::atan2(up,std::hypot(east,north))/rad};
    };
}

// Geometric directions only. A line can cross the horizon or the camera
// boundary, so leave clipping to the renderer. Spans live through emit().
template<class F>
void sky_figures(satellite::Site observer,double utc,F emit) {
    if(!sky_coordinates_valid(observer,utc))return;
    constexpr double rad=std::numbers::pi/180.;
    const auto horizontal=j2000_horizon(observer,utc);
    struct Reference {double ra,dec,mag;};
    using Line=std::pair<unsigned,unsigned>;
    const auto figure=[&]<std::size_t N>(std::string_view name,const Reference (&catalog)[N],
                                        std::initializer_list<Line> lines={}) {
        std::array<SkyStar,N> stars;
        for(std::size_t i=0;i<N;++i) {
            const auto [ra,dec,mag]=catalog[i];
            const double a=ra*rad,d=dec*rad;
            const double x=std::cos(d)*std::cos(a),y=std::cos(d)*std::sin(a),v=std::sin(d);
            stars[i]={horizontal(x,y,v),mag};
        }
        emit(SkyFigure{name,stars,{lines.begin(),lines.size()}});
    };

    // J2000 right ascension and declination in degrees, approximate visual
    // magnitude. IAU Working Group on Star Names, rounded for this display.
    // Sources and star order in _ref/satellite/Astra-6.3/planetarium-stars.md.
    figure("Orion",{
        {88.793,7.407,.45},{81.283,6.350,1.64},
        {83.002,-.299,2.25},{84.053,-1.202,1.69},{85.190,-1.943,1.74},
        {86.939,-9.670,2.07},{78.634,-8.202,.18}
    },{{0,1},{1,2},{2,3},{3,4},{4,0},{4,5},{5,6},{6,2}});
    figure("Big Dipper",{
        {165.932,61.751,1.81},{165.460,56.382,2.34},{178.458,53.695,2.41},
        {183.857,57.033,3.32},{193.507,55.960,1.76},{200.981,54.925,2.23},
        {206.885,49.313,1.85}
    },{{0,1},{1,2},{2,3},{3,0},{3,4},{4,5},{5,6}});
    figure("Cassiopeia",{
        {2.295,59.150,2.28},{10.127,56.537,2.24},{14.177,60.717,2.39},
        {21.454,60.235,2.66},{28.599,63.670,3.35}
    },{{0,1},{1,2},{2,3},{3,4}});
    figure("Southern Cross",{
        {186.650,-63.099,1.33},{187.791,-57.113,1.59},
        {183.786,-58.749,2.75},{191.930,-59.689,1.25}
    },{{0,1},{2,3}});
    figure("Summer Triangle",{
        {279.235,38.784,.03},{310.358,45.280,1.25},{297.696,8.868,.76}
    },{{0,1},{1,2},{2,0}});
    figure("Scorpius",{
        {240.083,-22.622,2.29},{247.352,-26.432,1.06},{248.971,-28.216,2.82},
        {252.541,-34.293,2.29},{252.968,-38.047,3.00},{253.642,-42.361,3.62},
        {264.330,-42.998,1.86},{263.402,-37.104,2.08},{262.691,-37.296,2.70}
    },{{0,1},{1,2},{2,3},{3,4},{4,5},{5,6},{6,7},{7,8}});
    figure("",{
        {37.955,89.264,2.13},{101.287,-16.716,-1.45},{95.988,-52.696,-.62},
        {213.915,19.182,-.05},{219.902,-60.834,-.01},{79.172,45.998,.08},
        {114.825,5.225,.40},{24.429,-57.237,.45},{210.956,-60.373,.61},
        {68.980,16.509,.87},{201.298,-11.161,.98},{116.329,28.026,1.16},
        {344.413,-29.622,1.17},{152.093,11.967,1.36},{113.649,31.888,1.98}
    });
}
}
