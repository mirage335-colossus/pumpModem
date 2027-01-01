#include "datapump/tunnel/sonate.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "../channel_random_process.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace datapump::tunnel {
namespace {
constexpr double rad=std::numbers::pi/180.;
constexpr double tau=2*std::numbers::pi;
using channel_model::detail::random_process_mix;
double uniform(std::uint64_t seed,std::uint64_t index) {
    return (random_process_mix(seed^random_process_mix(index))>>11)*0x1p-53;
}
void bound(double value,double lo,double hi) {
    if(!(value>=lo&&value<=hi))throw std::invalid_argument("Invalid SONATE-2 link scenario");
}
void check(const SonateGeometry& g) {
    for(const auto& site:{g.source,g.destination}) {
        bound(site.latitude_deg,-90,90);
        bound(site.longitude_deg,-180,180);
        bound(site.altitude_m,-1000,100000);
    }
    bound(g.start_utc,0,1e11);
    bound(g.up_seconds,.001,120.);
    bound(g.down_seconds,.001,120.);
    bound(g.delay_seconds,0,10.);
}

struct Vec {
    double x,y,z;
    Vec operator+(Vec b) const {return {x+b.x,y+b.y,z+b.z};}
    Vec operator*(double k) const {return {k*x,k*y,k*z};}
    double dot(Vec b) const {return x*b.x+y*b.y+z*b.z;}
    Vec cross(Vec b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
};
Vec direction(std::uint64_t seed,unsigned i) {
    const double z=2*uniform(seed,i)-1,az=tau*uniform(seed,i+1);
    const double r=std::sqrt(1-z*z);
    return {r*std::cos(az),r*std::sin(az),z};
}
// The VHF pattern and mounting axis are unpublished. Treat the same
// element as a short dipole in both directions. Draw a single body pose
// and spin axis, never a new antenna orientation per exchange.
struct Attitude {
    Vec arm,spin;
    double speed;
    Vec at(double utc) const {
        const auto angle=rad*std::remainder(speed*utc,360.);
        const auto c=std::cos(angle);
        const auto v=arm*c+spin.cross(arm)*std::sin(angle)+spin*(spin.dot(arm)*(1-c));
        const auto earth=-satellite::Orbit::sidereal_rad(utc);
        return {v.x*std::cos(earth)-v.y*std::sin(earth),
                v.x*std::sin(earth)+v.y*std::cos(earth),v.z};
    }
};
struct Link {
    double loss,field,pattern;
};
Link link(satellite::Site site,const satellite::Position& look,Vec arm,
          const SonateScenario& s,double gain_dbi,bool uplink) {
    bound(look.elevation_deg,-90,90);
    bound(look.range_km,1.,50000.);
    bound(look.azimuth_deg,-360,360);
    const auto lat=rad*site.latitude_deg,lon=rad*site.longitude_deg;
    const Vec up{std::cos(lat)*std::cos(lon),std::cos(lat)*std::sin(lon),std::sin(lat)};
    const Vec east{-std::sin(lon),std::cos(lon),0};
    const auto az=rad*look.azimuth_deg,el=rad*look.elevation_deg;
    const auto horizontal=up.cross(east)*std::cos(az)+east*std::sin(az);
    const auto ray=horizontal*std::cos(el)+up*std::sin(el);
    // ITU-R P.531-16 eq. 4, single 350 km layer and aligned dipole
    // approximation as in the SO-50 study. Both sight lines point OUT.
    constexpr double ratio=6371./6721.,ghz=sonate_frequency_hz/1.e9;
    const auto incidence=std::sqrt(1-std::pow(ratio*std::cos(el),2));
    const auto pierce=up*ratio+ray*(incidence-ratio*std::sin(el));
    const auto magnetic=(Vec{0,0,1}+pierce*(-3.*pierce.z))*(30.e-6*ratio*ratio*ratio);
    const auto rotation=(uplink?1.:-1.)*2.36e-14*magnetic.dot(ray)*(s.vertical_tecu*1.e16/incidence)/(ghz*ghz);
    // A tracked antenna has unit transverse field in the elevation plane,
    // including at zenith. Keep the spacecraft pattern and signed rotation.
    const bool vertical=s.net_vertical_reference||satellite::uses_vertical_antenna(gain_dbi);
    const Vec ground=vertical?up:up*std::cos(el)+horizontal*(-std::sin(el));
    const auto axial=ray.dot(arm);
    const auto projection=vertical?up.dot(arm)-std::sin(el)*axial:ground.dot(arm);
    const auto field=projection*std::cos(rotation)+ray.cross(ground).dot(arm)*std::sin(rotation);
    // Retain the shared low-angle path allowance. The signed dot product
    // accounts for both antenna patterns and polarization, exactly once.
    const double installation=vertical&&!s.net_vertical_reference?satellite::installation_allowance_db:0.;
    const double loss=satellite::path_loss_db(sonate_frequency_hz,look.range_km,look.elevation_deg)
                      -satellite::polarization_allowance_db+installation;
    return {loss,field,std::max(0.,1.-axial*axial)};
}
double field_db(double field) {return 20.*std::log10(std::max(1.e-5,std::abs(field)));}

// Check the whole ingress, turnaround and downlink for overlap. Draw a
// short competing occupancy in each time block, with independent offsets
// to avoid inventing a clock-synchronous traffic pattern.
bool occupied(double start,double end,const SonateScenario& s) {
    if(s.busy_fraction==0)return false;
    const double period=s.busy_period_seconds,length=period*s.busy_fraction;
    const auto first=static_cast<std::uint64_t>(start/period);
    const auto last=static_cast<std::uint64_t>(end/period);
    for(auto i=first;i<=last;++i) {
        const auto begin=period*i+(period-length)*uniform(s.seed,100+i);
        if(start<begin+length&&end>begin)return true;
    }
    return false;
}

void validate(const SonateScenario& s) {
    bound(s.spin_deg_s,-30,30);
    bound(s.spacecraft_loss_db,0,60);
    bound(s.vertical_tecu,0,200);
    bound(s.tx_watts,1e-6,1500);
    bound(s.tx_gain_dbi,-100,100);
    bound(s.tx_obstruction_db,0,100);
    bound(s.uplink_midpoint_dbm,-160,-50);
    bound(s.greeting_seconds,0,120);
    bound(s.busy_fraction,0,1);
    bound(s.busy_period_seconds,1,86400);
}

struct Uplink {
    bool visible=true;
    double minimum_dbm=0;
};
Uplink uplink(const SonateGeometry& g,const SonateScenario& s) {
    const Attitude attitude{direction(s.seed,1),direction(s.seed,3),s.spin_deg_s};
    const double peak_gain_db=10*std::log10(1.5)-s.spacecraft_loss_db;
    const double up_power=30+10*std::log10(s.tx_watts)+s.tx_gain_dbi+peak_gain_db-s.tx_obstruction_db;
    Uplink result;
    double previous=0;
    for(unsigned i=0;i<3;++i) {
        const auto& position=g.up[i];
        result.visible&=position.elevation_deg>=0;
        const auto path=link(g.source,position,
            attitude.at(g.start_utc+.5*i*g.up_seconds),s,s.tx_gain_dbi,true);
        const auto power=up_power-path.loss+field_db(previous*path.field<0?0.:path.field);
        result.minimum_dbm=i?std::min(result.minimum_dbm,power):power;
        previous=path.field;
    }
    return result;
}

SonateStatus capture_status(const SonateGeometry& g,const SonateScenario& s,
                            const Uplink& up) {
    if(!s.active)return SonateStatus::inactive;
    if(!up.visible)return SonateStatus::horizon;
    const double reply=g.start_utc+g.up_seconds+g.delay_seconds;
    const double end=reply+g.down_seconds;
    const auto phase=std::fmod(g.start_utc+120*uniform(s.seed,5),120.);
    if(s.greeting_seconds>0&&(phase<s.greeting_seconds||phase+(end-g.start_utc)>120))
        return SonateStatus::greeting;
    if(occupied(g.start_utc,end,s))return SonateStatus::busy;
    const auto probability=1./(1.+std::exp((s.uplink_midpoint_dbm-up.minimum_dbm)/1.5));
    if(uniform(s.seed,std::bit_cast<std::uint64_t>(g.start_utc))>=probability)
        return SonateStatus::weak_uplink;
    return SonateStatus::repeated;
}
} // namespace

SonateGeometry sonate_geometry(const satellite::Orbit& orbit,const satellite::Adjustment& adjustment,
    satellite::Site source,satellite::Site destination,double start_utc,double up_seconds,
    double down_seconds,double delay_seconds) {
    SonateGeometry g{start_utc,up_seconds,down_seconds,delay_seconds,source,destination};
    check(g);
    if(orbit.norad()!=59112)throw std::invalid_argument("Expected a SONATE-2 orbit");
    for(unsigned i=0;i<3;++i) {
        const auto up=satellite::adjusted_position(orbit,start_utc+.5*i*up_seconds,source,adjustment);
        const auto down=satellite::adjusted_position(orbit,start_utc+up_seconds+delay_seconds+
                                                    .5*i*down_seconds,destination,adjustment);
        if(!up||!down)throw std::invalid_argument("SONATE-2 geometry unavailable");
        g.up[i]=*up;g.down[i]=*down;
    }
    return g;
}

SonateStatus sonate_capture(const SonateGeometry& g,const SonateScenario& s,double& uplink_dbm) {
    check(g);
    validate(s);
    const auto measured=uplink(g,s);
    uplink_dbm=measured.minimum_dbm;
    return capture_status(g,s,measured);
}

double sonate_downlink_field(satellite::Site destination,const satellite::Position& look,
                             double utc,const SonateScenario& s,double rx_gain_dbi) {
    bound(destination.latitude_deg,-90,90);
    bound(destination.longitude_deg,-180,180);
    bound(destination.altitude_m,-1000,100000);
    bound(utc,0,1e11);
    bound(rx_gain_dbi,-100,100);
    validate(s);
    const Attitude attitude{direction(s.seed,1),direction(s.seed,3),s.spin_deg_s};
    const auto path=link(destination,look,attitude.at(utc),s,rx_gain_dbi,false);
    const double peak_gain_db=10*std::log10(1.5)-s.spacecraft_loss_db;
    return path.field*std::pow(10.,(peak_gain_db-path.loss)/20.);
}

SonateExchange sonate_exchange(const SonateGeometry& g,const SonateScenario& s,const DownlinkConfig& base) {
    check(g);
    validate(s);
    const Attitude attitude{direction(s.seed,1),direction(s.seed,3),s.spin_deg_s};
    const double peak_gain_db=10*std::log10(1.5)-s.spacecraft_loss_db;
    const double reply=g.start_utc+g.up_seconds+g.delay_seconds;
    SonateExchange x;
    auto& channel=x.channel;
    channel=base;
    channel.relay_power_dbm=sonate_output_dbm;
    channel.scenario_time_seconds=g.start_utc+g.up_seconds;
    channel.reply_delay_seconds=g.delay_seconds;
    channel.reply_field_seconds=g.down_seconds;
    channel.fade_period_seconds=channel.outage_period_seconds=channel.outage_fraction=0;
    channel.fade_min_power=1;
    channel.seed=random_process_mix(base.seed^random_process_mix(s.seed));
    const auto up=uplink(g,s);
    bool visible=up.visible;
    std::array<Link,3> down;
    for(unsigned i=0;i<3;++i) {
        down[i]=link(g.destination,g.down[i],attitude.at(reply+.5*i*g.down_seconds),s,
                     base.antenna_gain_db,false);
        visible&=g.down[i].elevation_deg>=0;
    }
    x.uplink_dbm=up.minimum_dbm;
    channel.loss_db=down[1].loss;
    for(unsigned i=0;i<3;++i)
        channel.reply_field[i]=down[i].field*std::pow(10.,(peak_gain_db+channel.loss_db-down[i].loss)/20.);
    x.eirp_dbm=sonate_output_dbm+peak_gain_db+field_db(std::sqrt(down[1].pattern));
    x.cn0_db_hz=link_budget(channel).cn0_db_hz+field_db(channel.reply_field[1]);
    if(!s.active)x.status=SonateStatus::inactive;
    else if(!visible)x.status=SonateStatus::horizon;
    else x.status=capture_status(g,s,up);
    return x;
}
} // namespace datapump::tunnel
