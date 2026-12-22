#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/transponder.hpp"

#include <algorithm>
#include <cmath>

namespace datapump::satellite {

// CI-V command 25 encodes a rounded, positive dial in five packed BCD
// bytes. Actual coverage is determined by the radio's reply and readback.
inline bool civ_dial_hz(double hz) {
    return std::isfinite(hz)&&hz>=.5&&hz<9999999999.5;
}

// The default scheduling filter concerns the nominal spacecraft RF pair.
// It is never a tuning limit on a Doppler-corrected or converted dial.
inline bool amateur_rf_hz(double hz) {
    return (hz>=430e6&&hz<=450e6)||(hz>=144e6&&hz<=148e6)||
           (hz>=1800000&&hz<=1999999)||(hz>=3500000&&hz<=3999999)||
           (hz>=5255000&&hz<=5405000)||(hz>=7000000&&hz<=7300000)||
           (hz>=10100000&&hz<=10150000)||(hz>=14000000&&hz<=14350000)||
           (hz>=18068000&&hz<=18168000)||(hz>=21000000&&hz<=21450000)||
           (hz>=24890000&&hz<=24990000)||(hz>=28000000&&hz<=29700000)||
           (hz>=50e6&&hz<=54e6);
}

// Relative VFO and calibration ownership groups for the IC-7100. The
// controller must restore a borrowed setting before changing groups.
inline int ic7100_power_group(double hz) {
    const auto f=std::round(hz);
    return f<30e6?0:f<60e6?1:f<100e6?2:f<200e6?3:4;
}

// Nominal SSB full-scale references, extrapolated within the same RF
// control groups as the rig. Crossing an amateur band edge must not
// change the power step. No assertion of actual output on extended dials.
inline double ic7100_power_scale_watts(double hz) {
    if(!civ_dial_hz(hz))return 0;
    const int group=ic7100_power_group(hz);
    return group<3?100.:group==3?50.:35.;
}

// Convert an already planned drive, never the menu selection. In
// particular a calculated 5 W still means 5 W on the exciter.
inline int ic7100_power_percent(double hz,double watts) {
    const double rated=ic7100_power_scale_watts(hz);
    if(!(rated>0&&std::isfinite(watts)&&watts>0))return 0;
    // Compare watts at each small step directly. A divide and floor can
    // spuriously discard a step when given a previously quantized value.
    // A smaller positive value can describe station output at 1%.
    if(watts>=rated)return 100;
    int percent=std::max(1,static_cast<int>(100.*watts/rated));
    if(percent>1&&percent*rated/100.>watts)--percent;
    if(percent<100&&(percent+1)*rated/100.<=watts)++percent;
    return percent;
}

// Nominal demand at the spacecraft, before shared limiting. Invert the
// reference slope only. Neither an observed fade nor a simulated gain,
// battery, background load or output scenario may raise the RF request.
inline constexpr double nominal_output_target=.20;
// Preflight targets for complete Matrix reservations only. These are
// hypotheses about uncompressed demand, never measured payload power.
enum class UplinkTarget { normal, marginal25, marginal30, rescue40 };
// The catalog contains sensitive payloads, intermittent service and
// receive-only references. New entries need an explicit review before
// inheriting higher defaults. This list is not an availability assertion.
inline bool routine_linear_relay(const Mode& mode) {
    return !mode.receive_only()&&!mode.geostationary()&&
           (mode.norad==44909||mode.norad==43803||mode.norad==44881);
}
inline constexpr double demand_target(UplinkTarget target) {
    return target==UplinkTarget::marginal25?.25:
           target==UplinkTarget::marginal30?.30:
           target==UplinkTarget::rescue40?.40:nominal_output_target;
}
inline constexpr double satellite_power_limit_threshold_watts=4.;
inline double target_input_dbm(const Mode& mode) {
    if(mode.receive_only()||!(mode.uplink_hz>0))return std::numeric_limits<double>::quiet_NaN();
    // No measured shared RF rating for QO-100. The illustrative beam
    // budget cannot replace the beacon reference and monitored return.
    if(mode.norad==43700)return -123.45;
    const auto relay=transponder(mode);
    if(!(relay.shared_watts>0))return std::numeric_limits<double>::quiet_NaN();
    return 30.+10*std::log10(nominal_output_target*relay.shared_watts)-relay.conversion_gain_db;
}
inline double target_eirp_dbw(const Mode& mode,double range_km) {
    // No boost to chase fades, low-elevation clutter or weather.
    return target_input_dbm(mode)-30-transponder(mode).receive_dbi+
           free_space_loss_db(mode.uplink_hz,range_km)+3.;
}
inline double nominal_demand_fraction(const Mode& mode,double range_km,double gain_dbi,double emitted_watts) {
    const double target=target_eirp_dbw(mode,range_km);
    if(mode.geostationary()||!std::isfinite(target)||!std::isfinite(gain_dbi)||
       !std::isfinite(emitted_watts)||emitted_watts<0)return std::numeric_limits<double>::quiet_NaN();
    return nominal_output_target*emitted_watts*std::pow(10.,(gain_dbi-target)/10.);
}

// Retain the separate GEO station bound and AO-73's published maximum
// of 5 W into 7 dBi. No generic 10 W ceiling on LEO operation.
inline double peak_eirp_limit(const Mode& mode) {
    if(mode.norad==43700)return 100.;
    if(mode.norad==39444)return 5.*std::pow(10.,.7);
    return std::numeric_limits<double>::infinity();
}
inline double target_drive_watts(const Mode& mode,double range_km,double gain_dbi) {
    return std::min(std::pow(10.,target_eirp_dbw(mode,range_km)/10.),peak_eirp_limit(mode))*
           std::pow(10.,-gain_dbi/10.);
}

// The floor concerns Auto on an omnidirectional station. Positive net
// gain reduces it so a high-gain station does not inherit an omni floor.
inline double auto_floor_watts(const Mode& mode,double gain_dbi) {
    if(mode.receive_only()||mode.geostationary())return 0;
    const bool ao7b=mode.norad==7530&&mode.inverting;
    return (ao7b?.35:1.75)*std::pow(10.,-std::max(0.,gain_dbi)/10.);
}

// mean and peak describe the transmitted envelope in power units relative
// to the radio's nominal full-drive setting. Do not divide by an overlap
// reduction when the waveform may return to full during a fixed RF train.
inline double uplink_watts(const Mode& mode,const Position& up,double requested_watts,
                           double gain_dbi,double tx_dial_hz,double mean=1.,double peak=1.,
                           UplinkTarget demand=UplinkTarget::normal) {
    if(mode.receive_only()||!(mode.uplink_hz>0)||
       !(std::isfinite(up.range_km)&&up.range_km>0&&std::isfinite(requested_watts)&&
         requested_watts>0&&std::isfinite(gain_dbi)&&mean>0&&mean<=peak&&peak<=1.))return 0;
    const double scale=ic7100_power_scale_watts(tx_dial_hz);
    const double target=target_eirp_dbw(mode,up.range_km);
    if(!(scale>0&&std::isfinite(target)))return 0;
    const bool automatic=requested_watts>satellite_power_limit_threshold_watts;
    if(demand!=UplinkTarget::normal&&(!automatic||mean!=1.||!routine_linear_relay(mode)))return 0;
    // An explicit sub-minimum selection declares station output at 1%.
    if(requested_watts<scale/100.)return requested_watts;
    if(mode.geostationary())mean=peak=1.;
    const double limit=std::min(automatic?scale:requested_watts,
        peak_eirp_limit(mode)*std::pow(10.,-gain_dbi/10.)/peak);
    if(!(limit>=scale/100.))return 0;
    const double desired=std::pow(10.,(target-gain_dbi)/10.)/mean*
                         (demand_target(demand)/nominal_output_target);
    // Round a floor up (1.75 W -> 4% on 50 W VHF). Other settings and
    // limits round down. Never round a lower operator limit up to a floor.
    const double minimum=automatic?auto_floor_watts(mode,gain_dbi):0.;
    const double floor=minimum>=scale/100.?std::ceil(minimum*100./scale)*scale/100.:0.;
    const double watts=std::min(limit,std::max(desired,floor));
    if(!(watts>=scale/100.))return 0;
    return ic7100_power_percent(tx_dial_hz,watts)*scale/100.;
}
inline double uplink_watts(const Mode& mode,const Position& up,double requested_watts,double gain_dbi) {
    return uplink_watts(mode,up,requested_watts,gain_dbi,mode.uplink_hz);
}
} // namespace datapump::satellite
