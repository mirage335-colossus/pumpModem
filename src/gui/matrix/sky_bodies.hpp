#pragma once

#include "pointing.hpp"
#include "datapump/satellite/illumination.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

namespace datapump::gui::matrix_ui {

struct SkyBodies {
    Pointing::Look sun,moon;  // geometric local bearings, including below the horizon
    double illuminated;      // fraction of the lunar disk, independent of Earth's shadow
};

// Visual reference only. The short Astronomical Almanac series gives
// ecliptic coordinates of date. See _ref/satellite/Astra-6.3/planetarium-bodies.md.
inline std::optional<SkyBodies> sky_bodies(satellite::Site observer,double utc) {
    const auto sun=satellite::solar_direction(utc);
    if(!sun||!(std::abs(observer.latitude_deg)<=90&&std::abs(observer.longitude_deg)<=180&&
               std::abs(observer.altitude_m)<=1e7))return {};
    constexpr double rad=std::numbers::pi/180.;
    const double t=(utc-946728000.)/(36525.*86400.);
    const auto angle=[t](double origin,double rate) {
        return std::remainder(origin+rate*t,360.)*rad;
    };
    const double m=angle(134.9,477198.85),v=angle(259.2,-413335.38);
    const double d=angle(235.7,890534.23),h=angle(269.9,954397.70);
    const double lambda=angle(218.32,481267.883)+rad*(
        6.29*std::sin(m)-1.27*std::sin(v)+.66*std::sin(d)+.21*std::sin(h)-
        .19*std::sin(angle(357.5,35999.05))-.11*std::sin(angle(186.6,966404.05)));
    const double beta=rad*(5.13*std::sin(angle(93.3,483202.03))+.28*std::sin(angle(228.2,960400.87))-
        .28*std::sin(angle(318.3,6003.18))-.17*std::sin(angle(217.6,-407332.20)));
    const double parallax=rad*(.9508+.0518*std::cos(m)+.0095*std::cos(v)+.0078*std::cos(d)+.0028*std::cos(h));
    constexpr double a=6378.137,f=1./298.257223563,e2=f*(2.-f);
    const double range=a/std::sin(parallax);
    const double eps=(23.43929-.013004*t)*rad;
    const double x=range*std::cos(beta)*std::cos(lambda),y=range*std::cos(beta)*std::sin(lambda);
    const double z=range*std::sin(beta);
    const double eq_y=y*std::cos(eps)-z*std::sin(eps),eq_z=y*std::sin(eps)+z*std::cos(eps);
    const double gmst=satellite::Orbit::sidereal_rad(utc);
    const double mx=x*std::cos(gmst)+eq_y*std::sin(gmst),my=eq_y*std::cos(gmst)-x*std::sin(gmst);

    // Subtract the WGS-84 observer in Earth-fixed kilometres. Lunar
    // parallax at the horizon approaches a degree, even for a sea-level site.
    const double lat=observer.latitude_deg*rad,lon=observer.longitude_deg*rad;
    const double sl=std::sin(lat),cl=std::cos(lat),so=std::sin(lon),co=std::cos(lon);
    const double n=a/std::sqrt(1.-e2*sl*sl),alt=observer.altitude_m/1000.;
    const double ox=(n+alt)*cl*co,oy=(n+alt)*cl*so,oz=(n*(1.-e2)+alt)*sl;
    const auto look=[&](double dx,double dy,double dz) {
        const double east=dy*co-dx*so,meridian=dx*co+dy*so;
        const double north=dz*cl-meridian*sl,up=dz*sl+meridian*cl;
        const double az=std::atan2(east,north)/rad;
        return Pointing::Look{az<0?az+360.:az,std::atan2(up,std::hypot(east,north))/rad};
    };
    constexpr double au=149597870.7;
    const double sx=au*sun->x,sy=au*sun->y,sz=au*sun->z;
    // At the Moon, the angle between the observer and Sun determines phase.
    const double cosine=((sx-mx)*(ox-mx)+(sy-my)*(oy-my)+(sz-eq_z)*(oz-eq_z))/
        (std::hypot(sx-mx,sy-my,sz-eq_z)*std::hypot(ox-mx,oy-my,oz-eq_z));
    return SkyBodies{look(sx-ox,sy-oy,sz-oz),look(mx-ox,my-oy,eq_z-oz),std::clamp((1.+cosine)*.5,0.,1.)};
}
}
