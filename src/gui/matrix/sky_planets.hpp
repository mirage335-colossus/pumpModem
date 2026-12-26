#pragma once

#include "pointing.hpp"
#include "sky_stars.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

namespace datapump::gui::matrix_ui {

struct SkyPlanet {
    std::string_view name;
    Pointing::Look look;
    double magnitude;
};

// Geometric bearings for the visual sky only. Retain below-horizon directions
// so clipping and twilight visibility can be decided by the renderer.
inline std::array<SkyPlanet,5> sky_planets(satellite::Site observer,double utc) {
    std::array<SkyPlanet,5> planets{{
        {"Mercury",{},0.},{"Venus",{},0.},{"Mars",{},0.},{"Jupiter",{},0.},{"Saturn",{},0.}
    }};
    if(!sky_coordinates_valid(observer,utc))return planets;
    constexpr double rad=std::numbers::pi/180.;
    const double t=(utc-946728000.)/(36525.*86400.);
    // JPL Approximate Positions, tables 2a and 2b. AU and degrees at J2000,
    // rates per Julian century. Use the same fit throughout 1900–2100.
    // See _ref/satellite/Astra-6.3/planetarium-planets.md.
    struct Elements {double a,e,i,longitude,peri,node;};
    struct Orbit {Elements epoch,rate;double b=0.,c=0.,s=0.;};
    static constexpr Orbit earth_moon{
        {1.00000018,.01673163,-.00054346,100.46691572,102.93005885,-5.11260389},
        {-.00000003,-.00003661,-.01337178,35999.37306329,.31795260,-.24123856}};
    static constexpr Orbit orbits[]{
        {{.38709843,.20563661,7.00559432,252.25166724,77.45771895,48.33961819},
         {0.,.00002123,-.00590158,149472.67486623,.15940013,-.12214182}},
        {{.72332102,.00676399,3.39777545,181.97970850,131.76755713,76.67261496},
         {-.00000026,-.00005107,.00043494,58517.81560260,.05679648,-.27274174}},
        {{1.52371243,.09336511,1.85181869,-4.56813164,-23.91744784,49.71320984},
         {.00000097,.00009149,-.00724757,19140.29934243,.45223625,-.26852431}},
        {{5.20248019,.04853590,1.29861416,34.33479152,14.27495244,100.29282654},
         {-.00002864,.00018026,-.00322699,3034.90371757,.18199196,.13024619},
         -.00012452,.06064060,-.35635438},
        {{9.54149883,.05550825,2.49424102,50.07571329,92.86136063,113.63998702},
         {-.00003065,-.00032044,.00451969,1222.11494724,.54179478,-.25015002},
         .00025899,-.13434469,.87320147}
    };
    const double argument=38.35125*t*rad; // common Jupiter/Saturn term
    struct Vector {double x,y,z;};
    const auto heliocentric=[&](const Orbit& orbit) {
        const auto& p=orbit.epoch;
        const auto& d=orbit.rate;
        const double a=p.a+d.a*t,e=p.e+d.e*t,i=(p.i+d.i*t)*rad;
        const double node=(p.node+d.node*t)*rad,peri=p.peri+d.peri*t;
        const double correction=orbit.b*t*t+orbit.c*std::cos(argument)+orbit.s*std::sin(argument);
        const double mean=std::remainder(p.longitude+d.longitude*t-peri+correction,360.)*rad;
        double anomaly=mean+e*std::sin(mean);
        for(int n=0;n<4;++n)
            anomaly+=(mean-anomaly+e*std::sin(anomaly))/(1.-e*std::cos(anomaly));
        const double x=a*(std::cos(anomaly)-e),y=a*std::sqrt(1.-e*e)*std::sin(anomaly);
        const double w=peri*rad-node;
        const double u=x*std::cos(w)-y*std::sin(w),v=x*std::sin(w)+y*std::cos(w);
        return Vector{u*std::cos(node)-v*std::cos(i)*std::sin(node),
                      u*std::sin(node)+v*std::cos(i)*std::cos(node),v*std::sin(i)};
    };
    const auto earth=heliocentric(earth_moon);
    constexpr double eps=23.43928*rad;
    const auto horizontal=j2000_horizon(observer,utc);
    for(std::size_t k=0;k<planets.size();++k) {
        const auto p=heliocentric(orbits[k]);
        const double x=p.x-earth.x,y=p.y-earth.y,z=p.z-earth.z;
        const double eq_y=y*std::cos(eps)-z*std::sin(eps),eq_z=y*std::sin(eps)+z*std::cos(eps);
        planets[k].look=horizontal(x,eq_y,eq_z);

        // Approximate visual magnitudes, including phase and Saturn's rings.
        const double delta=std::hypot(x,y,z),product=delta*std::hypot(p.x,p.y,p.z);
        const double phase=std::acos(std::clamp((x*p.x+y*p.y+z*p.z)/product,-1.,1.))/rad;
        const double cube=phase*phase*phase;
        double mag=5.*std::log10(product);
        switch(k) {
        case 0:mag+=-.36+.027*phase+2.2e-13*cube*cube;break;
        case 1:mag+=-4.34+.013*phase+4.2e-7*cube;break;
        case 2:mag+=-1.51+.016*phase;break;
        case 3:mag+=-9.25+.014*phase;break;
        case 4:{
            constexpr double tilt=28.06*rad,node=169.51*rad;
            const double opening=std::abs(z*std::cos(tilt)-
                (y*std::cos(node)-x*std::sin(node))*std::sin(tilt))/delta;
            mag+=-9.+.044*phase-2.6*opening+1.2*opening*opening;
            break;
        }
        }
        planets[k].magnitude=mag;
    }
    return planets;
}
}
