#include "satellite_transfer.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/traffic.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace datapump::gui::matrix_ui {
namespace {
using namespace satellite;
double seconds(matrix::UtcTime t) {return std::chrono::duration<double>(t.time_since_epoch()).count();}
matrix::UtcTime opening(double t,const matrix::Profile& profile) {
    return matrix::utc_data_start_at_or_after(matrix::UtcTime{
        std::chrono::ceil<std::chrono::nanoseconds>(std::chrono::duration<double>(t))},profile);
}
struct Legs {Position up,down;};
std::optional<Legs> legs(const Orbit& orbit,Site station,Site peer,double t,Adjustment a) {
    const auto up=adjusted_position(orbit,t,station,a),down=adjusted_position(orbit,t,peer,a);
    if(!up||!down)return {};
    return Legs{*up,*down};
}
void physical_path(SatelliteTransfer& transfer,const Orbit& orbit,SatelliteOpportunity op,
                   Site station,Site peer,SatelliteSettings settings) {
    const auto& mode=catalog()[op.index];
    const auto physical=simulated_station(station,op.radius_miles);
    const auto duration=transfer.end_utc-transfer.start_utc;
    const int n=static_cast<int>(std::clamp(std::ceil(duration/5.),1.,64.));
    // Apply relative signal levels as amplitude changes in the
    // existing native channel. A missing line of sight is a hard dropout.
    for(int i=0;i<n;++i) {
        const auto a=duration*i/n,b=duration*(i+1)/n;
        const auto t=transfer.start_utc+(a+b)*.5;
        const auto actual=legs(orbit,physical,peer,t,simulated_orbit_error(orbit,t));
        std::optional<double> db;
        if(actual&&simulated_relay_active(mode,t)) {
            const double level=satellite_cn0(mode,actual->up,actual->down,settings);
            if(std::isfinite(level))db=std::clamp(level-transfer.link.cn0_db_hz,-100.,100.);
        }
        transfer.gains.push_back({{a,b-a},db});
    }
    // The simulator currently accepts a single common propagation offset.
    // Use the residual after predicted uplink and downlink corrections at
    // mid DATA, reversing the uplink sense on inverting transponders.
    const double t=(transfer.start_utc+transfer.end_utc)*.5;
    const auto actual=legs(orbit,physical,peer,t,simulated_orbit_error(orbit,t));
    const auto predicted=legs(orbit,station,peer,t,op.correction);
    if(actual&&predicted) {
        const double up=(mode.uplink_hz+op.offset)*(actual->up.range_rate_km_s-predicted->up.range_rate_km_s);
        const double down=(mode.downlink_hz+(mode.inverting?-op.offset:op.offset))*
            (actual->down.range_rate_km_s-predicted->down.range_rate_km_s);
        transfer.residual_hz=-(down+(mode.inverting?-up:up))/299792.458;
    }
}
}

std::optional<SatelliteTransfer> plan_transfer(const Orbit& orbit,SatelliteOpportunity op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats) {
    if(!words||op.index>=catalog().size()||!std::isfinite(utc))return {};
    const auto& mode=catalog()[op.index];
    // A simulated carrier outside this relay cannot produce a contact.
    // Live transmission decisions remain entirely with the operator.
    if(!std::isfinite(op.offset)||std::abs(op.offset)>=mode.bandwidth_hz*.5)return {};
    const auto& pass=op.window;
    const double first=std::max(utc,pass.start_utc+.25),last=pass.end_utc-.25;
    if(last<=first)return {};
    const double peak=std::clamp(pass.peak_utc,first,last);
    // Aim around culmination. Re-evaluate the weakest part of the WHOLE
    // train after each rate change. Conservative bins can only get weaker.
    // The short fixed search deliberately makes no global optimum claim.
    auto p=legs(orbit,station,peer,peak,op.correction);
    if(!p)return {};
    for(int iteration=0;iteration<8;++iteration) {
        auto link=satellite_link(mode,p->up,p->down,settings,op.offset);
        if(!link.plan.fits)return {};
        const auto& profile=link.plan.profile;
        const unsigned lead=profile.wide_eme_capture&&profile.eme_rolling_waveform()?
            repeats.value_or(link.plan.recommended_lead_in_repeats):0u;
        double duration=satellite_airtime(profile,words,lead,quiet);
        const auto start=opening(std::max(first,pass.continuous?first:peak-duration*.5),profile);
        const double begin=seconds(start);
        duration=satellite_airtime(profile,words,lead,quiet,matrix::utc_transmit_word_address(profile,start,0));
        // Test continuous service analytically. Sampling TO-108 once every
        // seven seconds could make its two-second bursts look continuous.
        if(begin+duration>last||!simulated_relay_covers(mode,begin,duration))return {};
        double lowest=link.cn0_db_hz;
        for(int i=0;i<=16;++i) {
            const auto sample=legs(orbit,station,peer,begin+duration*i/16.,op.correction);
            if(!sample||std::min(sample->up.elevation_deg,sample->down.elevation_deg)<5.)return {};
            const auto power=satellite_cn0(mode,sample->up,sample->down,settings);
            if(power<lowest) {p=sample;lowest=power;}
        }
        if(lowest+1e-8<link.plan.cn0_db_hz)continue;
        SatelliteTransfer result{op.index,std::move(link),start,begin,begin+duration,lead,quiet,{}};
        physical_path(result,orbit,op,station,peer,settings);
        return result;
    }
    return {};
}
void apply_transfer(matrix::Simulation& sim,const SatelliteTransfer& transfer) {
    const auto& profile=transfer.link.plan.profile;
    sim.scheduled_data_utc=transfer.opening;
    sim.block_en0_db=transfer.link.cn0_db_hz+10*std::log10(profile.data_energy_samples()/profile.iq_rate_hz());
    sim.path_gains_from_data=true;
    sim.path_gains=transfer.gains;
    if(std::abs(transfer.residual_hz)>31.25)
        throw std::invalid_argument("Satellite Doppler residual exceeds the Matrix simulation range. Check station, radius and predictions.");
    sim.common_doppler_hz=transfer.residual_hz;
}
}
