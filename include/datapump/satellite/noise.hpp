#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/health.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/transponder.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace datapump::satellite {
// Bounded broadband scenarios, not measurements or ITU environment categories.
enum class NoiseEnvironment { quiet, typical, noisy };

struct NoiseBudget {
    double ground_antenna_kelvin=0;
    // Feeder emission and receiver noise, referred to the antenna terminals.
    double ground_receiver_kelvin=0;
    double ground_system_kelvin=0;
    double spacecraft_system_kelvin=0;
};

inline double receiver_noise_kelvin(double noise_figure_db,double feed_loss_db,
                                   double physical_kelvin=290.) {
    const double loss=std::pow(10.,feed_loss_db/10.);
    return (loss-1)*physical_kelvin+loss*290*(std::pow(10.,noise_figure_db/10.)-1);
}

namespace noise_detail {
inline double atmosphere_opacity(double hz) {return hz>=2e9?.008:0.;}
inline double elevation_sine(double degrees) {
    return std::max(.05,std::sin(std::clamp(degrees,0.,90.)*std::numbers::pi/180));
}
inline double atmospheric_loss_db(double hz,double elevation_deg) {
    return 10/std::log(10.)*atmosphere_opacity(hz)/elevation_sine(elevation_deg);
}
inline double interpolate(double hz,const std::array<double,6>& values) {
    constexpr std::array<double,6> frequencies{29e6,100e6,144e6,435e6,1e9,10e9};
    if(hz<=frequencies.front())return values.front();
    for(std::size_t i=1;i<frequencies.size();++i)if(hz<=frequencies[i]) {
        const double t=std::log(hz/frequencies[i-1])/std::log(frequencies[i]/frequencies[i-1]);
        return std::exp(std::log(values[i-1])*(1-t)+std::log(values[i])*t);
    }
    return values.back();
}
inline double sky_kelvin(double hz) {
    // HF P.372 galactic reference and VHF/UHF SM.2212 reference anchors.
    // Log interpolation is a scenario without a sky map or antenna pattern.
    return interpolate(hz,{290*std::pow(10.,(52-23*std::log10(29.))/10.),
                           290*std::pow(10.,.6),290.,36.5,6.,2.73});
}
inline double altitude(const Mode& mode,double km) {
    if(std::isfinite(km)&&km>0)return km;
    switch(mode.norad) {
    case 43700:return 35786;
    case 44909:return 1300;
    case 7530:return 1450;
    case 24278:return 1000;
    case 39444:return 630;
    default:return 600;
    }
}
inline constexpr double inverse_boltzmann=228.59916717321767;
inline double spacecraft_kelvin(const Mode& mode,double altitude_km) {
    // An isotropic LEO antenna sees an altitude-dependent Earth solid angle.
    // GEO uses an Earth-pointing payload beam. The footprint noise is an
    // independent scenario and must not inherit the listener's local setting.
    const double ratio=6371./(6371.+altitude(mode,altitude_km));
    const double earth=mode.norad==43700?1.:(1-std::sqrt(std::max(0.,1-ratio*ratio)))/2;
    const double earth_noise=290+interpolate(mode.uplink_hz,
                                                         {10000.,300.,100.,30.,10.,3.});
    const double antenna=earth*earth_noise+(1-earth)*sky_kelvin(mode.uplink_hz);
    // Unmeasured payload electronics. VHF/UHF/HF use 4 dB NF and 0.5 dB feed.
    // Microwave payload scenario uses 3 dB NF with the same feeder assumption.
    return antenna+receiver_noise_kelvin(mode.uplink_hz>=2e9?3.:4.,.5);
}
// Input noise integrated over the full translated passband in dBW.
inline double passband_noise_dbw(double kelvin,double hz) {
    return 10*std::log10(kelvin*hz)-inverse_boltzmann;
}
}

inline NoiseBudget noise_budget(const Mode& mode,double downlink_elevation_deg,
                               double altitude_km=0,
                               NoiseEnvironment environment=NoiseEnvironment::typical,
                               double noise_delta_db=0) {
    if(!((mode.receive_only()||mode.uplink_hz>0)&&mode.downlink_hz>0&&std::isfinite(downlink_elevation_deg))) {
        const double bad=std::numeric_limits<double>::quiet_NaN();
        return {bad,bad,bad,bad};
    }
    // These additions are deliberately band-bounded assumptions. Extending
    // the P.372 0.3--250 MHz outdoor man-made curve to UHF is unsupported.
    const double terrestrial=noise_detail::interpolate(mode.downlink_hz,
                                                       {3000.,800.,300.,100.,30.,10.});
    const double scale=environment==NoiseEnvironment::quiet?.1:
                       environment==NoiseEnvironment::noisy?10.:1.;
    const double sky=noise_detail::sky_kelvin(mode.downlink_hz);
    // Fixed broad antenna, half Earth/half sky. Gain alone cannot specify
    // noise pickup. Microwave atmospheric emission uses an assumed dry zenith
    // opacity, and does not purport to model rain or a particular converter.
    const double sine=noise_detail::elevation_sine(downlink_elevation_deg);
    const double opacity=noise_detail::atmosphere_opacity(mode.downlink_hz);
    const double transmission=std::exp(-opacity/sine);
    NoiseBudget result;
    result.ground_antenna_kelvin=.5*290+.5*(sky*transmission+275*(1-transmission))+
                                  terrestrial*scale;
    result.ground_receiver_kelvin=receiver_noise_kelvin(4.,1.);
    result.ground_system_kelvin=result.ground_antenna_kelvin+result.ground_receiver_kelvin;
    if(mode.receive_only()) {
        // A receive-only target has no modeled linear uplink receiver.
        result.spacecraft_system_kelvin=std::numeric_limits<double>::quiet_NaN();
        return result;
    }
    result.spacecraft_system_kelvin=noise_detail::spacecraft_kelvin(mode,altitude_km)*
                                    std::pow(10.,noise_delta_db/10.);
    return result;
}

inline double combine_cn0_db_hz(double up,double down) {
    return std::min(up,down)-10*std::log10(1+std::pow(10.,-std::abs(up-down)/10));
}

// Noise-only comparison at nominal altitude, temperature and shared
// output. Freeze this slope before applying variable noise, electrical
// availability or loading. The beam is already included in shared EIRP.
// See _ref/satellite/Astra-6.3/relay-envelope.md for evidence and limits.
inline double relay_gain_db(const Mode& mode,const Transponder& payload,const RelayModel& model) {
    constexpr double invalid=std::numeric_limits<double>::quiet_NaN();
    if(mode.receive_only()||!(mode.uplink_hz>0&&mode.bandwidth_hz>0&&
       std::isfinite(payload.gain_db())))return invalid;
    double relative_db;
    switch(model.gain_basis) {
    case RelayGainBasis::profile:return payload.gain_db()+model.gain_delta_db;
    case RelayGainBasis::idle_minus20:relative_db=-20;break;
    case RelayGainBasis::idle_minus12:relative_db=-12;break;
    case RelayGainBasis::noise_limit:relative_db=0;break;
    default:return invalid;
    }
    const double reference=noise_detail::spacecraft_kelvin(mode,0);
    return 10*std::log10(payload.shared_eirp_watts())+relative_db-
           noise_detail::passband_noise_dbw(reference,mode.bandwidth_hz)+model.gain_delta_db;
}

// Input to the shared two-leg budget. All powers use the reference
// planes specified by the selected transponder profile.
struct RelaySignal {
    double uplink_eirp_dbw;
    Transponder payload;
    double companion_eirp_watts=0; // other explicitly rendered demand, before compression
    double uplink_station_loss_db=0,downlink_station_loss_db=0;
};
struct RelayBudget {
    double cn0_db_hz=-std::numeric_limits<double>::infinity();
    double uplink_cn0_db_hz=cn0_db_hz;
    double downlink_cn0_db_hz=cn0_db_hz;
    double demand_eirp_dbw=cn0_db_hz; // wanted, before common gain reduction
    double carrier_eirp_dbw=cn0_db_hz;
    double available_eirp_watts=0;
    double noise_demand_eirp_watts=0; // before common limiting
    // Optimistic comparison with sufficient gain, no other signals.
    // Never used to choose a rate, schedule a pass or drive a transmitter.
    double solo_ceiling_eirp_watts=0,solo_ceiling_cn0_db_hz=cn0_db_hz;
    double other_eirp_watts=0,noise_eirp_watts=0; // delivered, same beam as wanted
    double uplink_loss_db=0,downlink_loss_db=0;
    // Components of the above totals, never an additional margin debit.
    double uplink_station_loss_db=0,downlink_station_loss_db=0;
    double spacecraft_input_dbm=cn0_db_hz;
    double ground_input_dbm=cn0_db_hz;
    double linear_gain_db=0,compression_db=0;
    double pulling_hz=0,pulling_hz_s=0; // incremental disturbance due to this signal
    NoiseBudget noise;
    // FM repeater estimates separate an uplink squelch/capture gate from
    // the configured fixed downlink output. The EIRP and capture threshold
    // are engineering assumptions, not spacecraft telemetry.
    bool fm_repeater=false;
    double fm_capture_margin_db=-std::numeric_limits<double>::infinity();
    double fm_loss_db=0;
    double fm_downlink_eirp_watts=0;
    double with_rx_improvement(double db) const {
        if(!std::isfinite(cn0_db_hz)||!std::isfinite(db))return -std::numeric_limits<double>::infinity();
        if(fm_repeater) {
            if(!(fm_capture_margin_db>=0&&std::isfinite(downlink_cn0_db_hz)&&std::isfinite(fm_loss_db)))
                return -std::numeric_limits<double>::infinity();
            return downlink_cn0_db_hz+db-fm_loss_db;
        }
        return combine_cn0_db_hz(uplink_cn0_db_hz,downlink_cn0_db_hz+db);
    }
    // Additional loss at the destination alone before the two-leg C/N0
    // reaches the required value. A negative result is a required RX gain.
    // No ground receiver can compensate for an inadequate spacecraft input.
    double downlink_headroom_db(double required_cn0) const {
        if(!std::isfinite(required_cn0)||!std::isfinite(downlink_cn0_db_hz))
            return -std::numeric_limits<double>::infinity();
        if(fm_repeater)return fm_capture_margin_db>=0&&std::isfinite(fm_loss_db)?
            downlink_cn0_db_hz-fm_loss_db-required_cn0:-std::numeric_limits<double>::infinity();
        if(!std::isfinite(uplink_cn0_db_hz)||uplink_cn0_db_hz<=required_cn0)
            return -std::numeric_limits<double>::infinity();
        const double fraction=-std::expm1((required_cn0-uplink_cn0_db_hz)*std::numbers::ln10/10.);
        return downlink_cn0_db_hz-required_cn0+10*std::log10(fraction);
    }
};
inline RelayBudget relay_budget(const Mode& mode,const Position& up,const Position& down,
                                RelaySignal signal,double ground_gain_db=0,
                                NoiseEnvironment environment=NoiseEnvironment::typical,
                                SpacecraftState health={},RelayModel model={}) {
    RelayBudget result;
    if(mode.receive_only()||!health.relay||!(health.available>0))return result;
    const double background=model.background.value_or(health.background);
    if(!(model.gain_delta_db>=-14&&model.gain_delta_db<=13&&
         model.noise_delta_db>=-3&&model.noise_delta_db<=14&&
         model.output_fraction>0&&model.output_fraction<=1&&
         std::isfinite(background)&&background>=0&&signal.companion_eirp_watts>=0&&
         std::isfinite(health.fade_db)))return result;
    result.noise=noise_budget(mode,down.elevation_deg,down.altitude_km,environment,model.noise_delta_db);
    if(!(up.elevation_deg>0&&down.elevation_deg>0&&up.range_km>0&&down.range_km>0&&
         mode.uplink_hz>0&&mode.downlink_hz>0&&
         std::isfinite(up.elevation_deg)&&std::isfinite(down.elevation_deg)&&
         std::isfinite(up.range_km)&&std::isfinite(down.range_km)&&
         std::isfinite(signal.payload.gain_db())&&
         std::isfinite(mode.uplink_hz)&&std::isfinite(mode.downlink_hz)&&
         std::isfinite(signal.uplink_eirp_dbw)&&
         mode.bandwidth_hz>0&&std::isfinite(ground_gain_db)&&
         std::isfinite(signal.payload.receive_dbi)&&
         std::isfinite(signal.uplink_station_loss_db)&&signal.uplink_station_loss_db>=0&&
         std::isfinite(signal.downlink_station_loss_db)&&signal.downlink_station_loss_db>=0))return result;
    result.uplink_station_loss_db=signal.uplink_station_loss_db;
    result.downlink_station_loss_db=signal.downlink_station_loss_db;
    result.uplink_loss_db=path_loss_db(mode.uplink_hz,up.range_km,up.elevation_deg)+
        noise_detail::atmospheric_loss_db(mode.uplink_hz,up.elevation_deg)+result.uplink_station_loss_db;
    result.downlink_loss_db=path_loss_db(mode.downlink_hz,down.range_km,down.elevation_deg)+
        noise_detail::atmospheric_loss_db(mode.downlink_hz,down.elevation_deg)+result.downlink_station_loss_db;
    const double received=signal.uplink_eirp_dbw+signal.payload.receive_dbi-result.uplink_loss_db;
    result.spacecraft_input_dbm=received+30;
    using noise_detail::inverse_boltzmann;
    const double gain=relay_gain_db(mode,signal.payload,model)+health.gain_db;
    const double total=signal.payload.shared_eirp_watts();
    const double available=total*health.available*model.output_fraction;
    // Sum demands in the same beam, in watts. Only translated noise
    // within the entire passband consumes headroom. The link C/N0 below
    // uses spectral density, so that forwarded noise is counted once.
    const double noise_in=noise_detail::passband_noise_dbw(result.noise.spacecraft_system_kelvin,
                                                          mode.bandwidth_hz);
    const double wanted=std::pow(10.,(received+gain)/10);
    const double translated=std::pow(10.,(noise_in+gain)/10);
    const double other=total*background+signal.companion_eirp_watts;
    const double requested=wanted+translated+other;
    if(!(std::isfinite(available)&&available>0&&std::isfinite(requested)&&
         wanted>0&&translated>0))return {};
    // A shared linear limiter also applies in the hardware reference case.
    // Unused capacity stays unused. No independent per-station clipping.
    const double scale=std::min(1.,available/requested);
    const double stress=std::min(1.,wanted/available);
    result.pulling_hz=health.load_response_hz*stress;
    result.pulling_hz_s=health.load_response_hz_s*stress;
    result.linear_gain_db=gain;
    result.available_eirp_watts=available;
    result.other_eirp_watts=other*scale;
    result.noise_demand_eirp_watts=translated;
    result.noise_eirp_watts=translated*scale;
    result.demand_eirp_dbw=received+gain;
    result.compression_db=scale<1?-10*std::log10(scale):0;
    result.carrier_eirp_dbw=result.demand_eirp_dbw-result.compression_db;
    result.downlink_loss_db-=health.fade_db;
    result.ground_input_dbm=result.carrier_eirp_dbw+30-result.downlink_loss_db+ground_gain_db;
    result.uplink_cn0_db_hz=received-10*std::log10(result.noise.spacecraft_system_kelvin)+inverse_boltzmann;
    result.downlink_cn0_db_hz=result.ground_input_dbm-30-
        10*std::log10(result.noise.ground_system_kelvin)+inverse_boltzmann;
    result.cn0_db_hz=combine_cn0_db_hz(result.uplink_cn0_db_hz,result.downlink_cn0_db_hz);
    // Even alone with unlimited gain, a transparent repeater must amplify
    // the uplink noise along with the signal. The optimistic carrier share
    // is C/(C+kTB) at the input. Remove competing demand, not the noise.
    result.solo_ceiling_eirp_watts=available/(1+std::pow(10.,(noise_in-received)/10.));
    const double best_down=10*std::log10(result.solo_ceiling_eirp_watts)-result.downlink_loss_db+
        ground_gain_db-10*std::log10(result.noise.ground_system_kelvin)+inverse_boltzmann;
    result.solo_ceiling_cn0_db_hz=combine_cn0_db_hz(result.uplink_cn0_db_hz,best_down);
    return result;
}
}
