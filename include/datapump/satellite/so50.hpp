#pragma once

#include "datapump/satellite/orbit.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>

namespace datapump::satellite {

// AMSAT's SO-50 description gives PA power, receiver sensitivity and
// antenna mounting. Attitude, efficiency and present output are unknown.
inline constexpr double so50_transmitter_watts=.250;
inline constexpr double so50_sensitivity_dbm=-124.;

// Signed field transfer between a ground vertical and a spacecraft whip.
// Both antennas are approximated by short dipoles. The station's declared
// net gain is broadside. Include the spacecraft's 1.5 directivity and an
// assumed 1 dB loss separately from its conducted transmitter power.
class So50Attitude {
    static constexpr double rad=std::numbers::pi/180.;
    struct V {
        double x,y,z;
        V operator+(V b) const {return {x+b.x,y+b.y,z+b.z};}
        V operator*(double k) const {return {x*k,y*k,z*k};}
        double dot(V b) const {return x*b.x+y*b.y+z*b.z;}
        V cross(V b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    };
    V spin,rx,tx;
    static V spherical(double z,double phi) {
        const double r=std::sqrt(std::max(0.,1.-z*z));
        return {r*std::cos(phi),r*std::sin(phi),z};
    }
    V rotate(V arm,double angle) const {
        const double c=std::cos(angle);
        return arm*c+spin.cross(arm)*std::sin(angle)+spin*(spin.dot(arm)*(1.-c));
    }
    static double field(Site site,const Position& p,V whip,double vertical_tecu,bool uplink) {
        const double lat=site.latitude_deg*rad,lon=site.longitude_deg*rad;
        const double az=p.azimuth_deg*rad,el=p.elevation_deg*rad;
        const V up=spherical(std::sin(lat),lon),east{-std::sin(lon),std::cos(lon),0};
        const V horizontal=up.cross(east)*std::cos(az)+east*std::sin(az);
        const V ray=horizontal*std::cos(el)+up*std::sin(el);
        // Transverse projection includes BOTH terminal patterns and
        // polarization mismatch. A null can reverse phase.
        double projection=up.dot(whip)-up.dot(ray)*ray.dot(whip);
        if(vertical_tecu>0.) {
            // ITU-R P.531-16 (4). Approximate the below-spacecraft
            // electron column by a 350 km shell and the magnetic field
            // there by an aligned dipole. No live ionosphere is implied.
            constexpr double ratio=6371./6721.;
            const double tangent=ratio*std::cos(el);
            const double incidence=std::sqrt(1.-tangent*tangent);
            const V pierce=up*ratio+ray*(incidence-ratio*std::sin(el));
            const V magnetic=(V{0.,0.,1.}+pierce*(-3.*pierce.z))*(30.e-6*ratio*ratio*ratio);
            const double ghz=uplink?.145850:.436795;
            const double angle=2.36e-14*magnetic.dot(ray)*(vertical_tecu*1.e16/incidence)/(ghz*ghz);
            // Both rays use the outward unit vector. For reception project
            // onto the rotated spacecraft field instead of rotating TX up.
            projection=projection*std::cos(angle)+
                ray.cross(up).dot(whip)*std::sin(uplink?angle:-angle);
        }
        return projection*std::sqrt(1.5*std::pow(10.,-.1));
    }
public:
    explicit So50Attitude(std::uint64_t seed) {
        std::mt19937_64 rng(seed);
        const auto angle=[&] {return (rng()>>11)*0x1p-53*2.*std::numbers::pi;};
        const auto direction=[&] {
            const double z=2.*((rng()>>11)*0x1p-53)-1.;
            return spherical(z,angle());
        };
        spin=direction();
        rx=direction();
        const double roll=angle();
        const V east=spherical(0.,std::atan2(rx.y,rx.x)+std::numbers::pi/2.);
        // One rigid body. The bottom whip points 45 degrees inward from
        // the opposite vertical. Its azimuth about that axis is unknown.
        tx=(rx*(-1.)+east*std::cos(roll)+rx.cross(east)*std::sin(roll))*(1./std::numbers::sqrt2);
    }
    struct Fields {double uplink,downlink;};
    Fields fields(Site station,const Position& up,Site peer,const Position& down,double turns,
                  double vertical_tecu=0.) const {
        const double angle=turns*2.*std::numbers::pi;
        return {field(station,up,rotate(rx,angle),vertical_tecu,true),
                field(peer,down,rotate(tx,angle),vertical_tecu,false)};
    }
};
} // namespace datapump::satellite
