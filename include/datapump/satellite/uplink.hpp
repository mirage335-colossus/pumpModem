#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/transponder.hpp"

#include <algorithm>
#include <array>
#include <limits>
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

// A positive setting is a fixed station PEP. Only Auto has a multiplier.
// Elevation is at the transmitter, and band means the physical uplink.
struct TxPower {
    double watts=0;
    double scale=1;
    bool automatic() const { return watts==0; }
    bool operator==(const TxPower&) const = default;
};
enum class PowerRamp { matrix, legacy, flat50 };
inline constexpr double geo_default_watts=.1;
inline constexpr double power_ramp_deg=5.;
inline constexpr std::array<double,4> power_boundaries_deg{10,15,30,60};
inline constexpr std::array<double,5> uhf_power_watts{35,25,20,25,35};
inline constexpr std::array<double,5> vhf_power_watts{50,35,30,35,50};

inline double power_watts(TxPower selection,double uplink_hz,double elevation_deg,PowerRamp ramp) {
    if(!(std::isfinite(uplink_hz)&&uplink_hz>0))return 0;
    if(!selection.automatic())
        return std::isfinite(selection.watts)&&selection.watts>0?selection.watts:0;
    if(!(selection.scale>0&&selection.scale<=4))return 0;
    if(ramp==PowerRamp::flat50)return 50.*selection.scale;
    if(!(elevation_deg>=-5&&elevation_deg<=90))return 0;
    const auto& watts=uplink_hz>=300e6?uhf_power_watts:vhf_power_watts;
    for(std::size_t i=0;i<power_boundaries_deg.size();++i) {
        // Matrix spends the transition in the higher-power region. Legacy
        // spends it in the lower. The same curve applies in either direction.
        const bool before=(ramp==PowerRamp::matrix)==(watts[i]>watts[i+1]);
        const double lo=power_boundaries_deg[i]-(before?power_ramp_deg:0.);
        if(elevation_deg<=lo)return watts[i]*selection.scale;
        if(elevation_deg<lo+power_ramp_deg)
            return std::lerp(watts[i],watts[i+1],(elevation_deg-lo)/power_ramp_deg)*selection.scale;
    }
    return watts.back()*selection.scale;
}

// Apply hardware limits only at the radio boundary. Below one percent
// the station declaration requires external attenuation or calibration.
inline double ic7100_drive_watts(double tx_dial_hz,double requested_watts) {
    const int percent=ic7100_power_percent(tx_dial_hz,requested_watts);
    if(!percent)return 0;
    return std::min(requested_watts,percent*ic7100_power_scale_watts(tx_dial_hz)/100.);
}

// Auto specifies a nominal target. Choose the first whole RF POWER step
// that can reach it, capped at the exciter's rating. A fixed selection
// remains a ceiling. Keep this distinction at the planning boundary so
// repeated conversion by the rig cannot lower an already planned step.
inline double ic7100_planned_watts(double dial_hz,double requested,TxPower selection) {
    if(!selection.automatic())return ic7100_drive_watts(dial_hz,requested);
    const int base=ic7100_power_percent(dial_hz,requested);
    if(!base||!(selection.scale>0&&selection.scale<=4))return 0.;
    const double rated=ic7100_power_scale_watts(dial_hz);
    const int step=base+int(base<100&&base*rated/100.<requested);
    return step*rated/100.;
}

// Reference demand for link diagnostics and simulated traffic only.
inline constexpr double nominal_output_target=.20;
// The catalog contains sensitive payloads, intermittent service and
// receive-only references. New entries need an explicit review before
// inheriting higher defaults. This list is not an availability assertion.
inline bool routine_linear_relay(const Mode& mode) {
    return !mode.receive_only()&&!mode.geostationary()&&
           (mode.norad==44909||mode.norad==43803||mode.norad==44881);
}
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

} // namespace datapump::satellite
