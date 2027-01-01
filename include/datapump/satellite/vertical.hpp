#pragma once

#include "datapump/satellite/orbit.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>

namespace datapump::satellite {

// Signed field transfer between a ground antenna and a spacecraft whip.
// A vertical has a short dipole pattern. A tracked directional antenna
// keeps its declared on-axis gain. Include 1.5 directivity and spacecraft loss
// separately from conducted PA power. Both arms rotate on one rigid body.
class VerticalAttitude {
    static constexpr double rad=std::numbers::pi/180.;
    struct V {
        double x,y,z;
        V operator+(V b) const {return {x+b.x,y+b.y,z+b.z};}
        V operator*(double k) const {return {x*k,y*k,z*k};}
        double dot(V b) const {return x*b.x+y*b.y+z*b.z;}
        V cross(V b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    };
    V spin,rx,tx;
    double rx_ghz,tx_ghz,field_scale;
    static V spherical(double z,double phi) {
        const double r=std::sqrt(std::max(0.,1.-z*z));
        return {r*std::cos(phi),r*std::sin(phi),z};
    }
    V rotate(V arm,double angle) const {
        const double c=std::cos(angle);
        return arm*c+spin.cross(arm)*std::sin(angle)+spin*(spin.dot(arm)*(1.-c));
    }
    double field(Site site,const Position& p,V whip,double vertical_tecu,bool uplink,bool vertical) const {
        const double lat=site.latitude_deg*rad,lon=site.longitude_deg*rad;
        const double az=p.azimuth_deg*rad,el=p.elevation_deg*rad;
        const V up=spherical(std::sin(lat),lon),east{-std::sin(lon),std::cos(lon),0};
        const V horizontal=up.cross(east)*std::cos(az)+east*std::sin(az);
        const V ray=horizontal*std::cos(el)+up*std::sin(el);
        // A tracking antenna stays polarized in the elevation plane.
        // Construct its transverse unit vector directly, even at zenith.
        // A fixed vertical additionally loses cos(el) in amplitude.
        const V ground=vertical?up:up*std::cos(el)+horizontal*(-std::sin(el));
        double projection=ground.dot(whip)-ground.dot(ray)*ray.dot(whip);
        if(vertical_tecu>0.) {
            // ITU-R P.531-16 (4). Approximate the below-spacecraft
            // electron column by a 350 km shell and the magnetic field
            // there by an aligned dipole. No live ionosphere is implied.
            constexpr double ratio=6371./6721.;
            const double tangent=ratio*std::cos(el);
            const double incidence=std::sqrt(1.-tangent*tangent);
            const V pierce=up*ratio+ray*(incidence-ratio*std::sin(el));
            const V magnetic=(V{0.,0.,1.}+pierce*(-3.*pierce.z))*(30.e-6*ratio*ratio*ratio);
            const double ghz=uplink?rx_ghz:tx_ghz;
            const double angle=2.36e-14*magnetic.dot(ray)*(vertical_tecu*1.e16/incidence)/(ghz*ghz);
            // Both rays use the outward unit vector. For reception project
            // onto the rotated spacecraft field instead of rotating TX up.
            projection=projection*std::cos(angle)+
                ray.cross(ground).dot(whip)*std::sin(uplink?angle:-angle);
        }
        return projection*field_scale;
    }
public:
    VerticalAttitude(std::uint64_t seed,double uplink_hz,double downlink_hz,
                     double separation_deg,double loss_db)
        : rx_ghz(uplink_hz/1.e9),tx_ghz(downlink_hz/1.e9),
          field_scale(std::sqrt(1.5*std::pow(10.,-.1*loss_db))) {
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
        const auto separation=separation_deg*rad;
        tx=rx*std::cos(separation)+(east*std::cos(roll)+rx.cross(east)*std::sin(roll))*std::sin(separation);
    }
    struct Fields {double uplink,downlink;};
    Fields fields(Site station,const Position& up,Site peer,const Position& down,double turns,
                  double vertical_tecu=0.,bool tx_vertical=true,bool rx_vertical=true) const {
        const double angle=turns*2.*std::numbers::pi;
        return {field(station,up,rotate(rx,angle),vertical_tecu,true,tx_vertical),
                field(peer,down,rotate(tx,angle),vertical_tecu,false,rx_vertical)};
    }
};
} // namespace datapump::satellite
