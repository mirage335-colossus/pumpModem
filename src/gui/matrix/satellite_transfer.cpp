#include "satellite_transfer.hpp"
#include "datapump/matrix/message.hpp"
#include "datapump/satellite/simulation.hpp"
#include "datapump/satellite/traffic.hpp"
#include "datapump/satellite/uplink.hpp"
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

namespace {
std::optional<SatelliteTransfer> forecast_transfer(const Orbit& orbit,SatelliteOpportunity op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,double credit,SatelliteSchedule schedule) {
    if(!words||words>matrix::private_train_limit||op.index>=catalog().size()||!std::isfinite(utc)||
       (quiet!=1&&quiet!=2)||(repeats&&*repeats>matrix::max_acquisition_repeats))return {};
    const auto& mode=catalog()[op.index];
    if(orbit.norad()!=mode.norad)return {};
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
        if(credit&&std::isfinite(link.cn0_db_hz))link=detail::sensitivity_quote(std::move(link),credit);
        if(!link.plan.fits)return {};
        const auto& profile=link.plan.profile;
        const unsigned lead=profile.wide_eme_capture&&profile.eme_rolling_waveform()?
            repeats.value_or(link.plan.recommended_lead_in_repeats):0u;
        double duration=satellite_airtime(profile,words,lead,quiet);
        const auto start=opening(std::max(first,pass.continuous?first:peak-duration*.5),profile);
        const double begin=seconds(start);
        duration=satellite_airtime(profile,words,lead,quiet,matrix::utc_transmit_word_address(profile,start,0));
        // The illustrative relay duty belongs to simulation. Live forecasts
        // remain conditional on the actual spacecraft being in this mode.
        // A simulated TO-108 burst must still cover the entire train.
        if(begin+duration>last||(schedule==SatelliteSchedule::simulated&&
            !simulated_relay_covers(mode,begin,duration)))return {};
        double lowest=link.cn0_db_hz;
        for(int i=0;i<=16;++i) {
            const auto sample=legs(orbit,station,peer,begin+duration*i/16.,op.correction);
            if(!sample||std::min(sample->up.elevation_deg,sample->down.elevation_deg)<5.)return {};
            const auto power=satellite_cn0(mode,sample->up,sample->down,settings,credit);
            if(power<lowest) {p=sample;lowest=power;}
        }
        if(lowest+1e-8<link.plan.cn0_db_hz)continue;
        SatelliteTransfer result{op.index,std::move(link),start,begin,begin+duration,lead,quiet,{}};
        result.schedule=schedule;
        return result;
    }
    return {};
}
}

double satellite_pass_watts(const Orbit& orbit,SatelliteOpportunity op,Site station,
                            SatelliteSettings settings,double utc) {
    if(!settings.automatic_power)return settings.watts;
    if(op.index>=catalog().size()||orbit.norad()!=catalog()[op.index].norad||
       !std::isfinite(utc)||!std::isfinite(op.window.start_utc)||
       !std::isfinite(op.window.end_utc))return 0;
    const double first=std::max(utc,op.window.start_utc+.25),last=op.window.end_utc-.25;
    if(!(first<last))return 0;
    const auto& mode=catalog()[op.index];
    double watts=std::min(settings.watts,4.);
    const auto sample=[&](double t) {
        const auto p=adjusted_position(orbit,t,station,op.correction);
        if(p)watts=std::min(watts,satellite::uplink_watts(mode,*p,settings.watts,settings.gain_db));
        else watts=0;
        return p;
    };
    // A LEO visibility window has one range minimum. A continuous GEO
    // window may contain several. Keep work bounded for either case.
    auto previous=sample(first);
    for(int i=1;i<=32&&watts>0;++i) {
        const double a=first+(last-first)*(i-1)/32.,b=first+(last-first)*i/32.;
        const auto current=sample(b);
        if(previous&&current&&previous->range_rate_km_s<0&&current->range_rate_km_s>=0) {
            double left=a,right=b;
            for(int j=0;j<20;++j) {
                const double middle=(left+right)*.5;
                const auto p=sample(middle);
                if(!p)return 0;
                if(p->range_rate_km_s<0)left=middle;
                else right=middle;
            }
            sample((left+right)*.5);
        }
        previous=current;
    }
    return watts>0&&std::isfinite(watts)?watts:0;
}
std::optional<SatelliteTransfer> plan_transfer(const Orbit& orbit,SatelliteOpportunity op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,SatelliteSchedule schedule) {
    if(settings.automatic_power) {
        settings.watts=satellite_pass_watts(orbit,op,station,settings,utc);
        if(!(settings.watts>0))return {};
        settings.automatic_power=false;
    }
    auto result=forecast_transfer(orbit,op,station,peer,settings,utc,words,quiet,repeats,0,schedule);
    if(result&&schedule==SatelliteSchedule::simulated)physical_path(*result,orbit,op,station,peer,settings);
    return result;
}
SatellitePassAssessment assess_transfer(const Orbit& orbit,SatelliteOpportunity op,
    Site station,Site peer,SatelliteSettings settings,double utc,std::size_t words,
    unsigned quiet,std::optional<unsigned> repeats,SatelliteSchedule schedule) {
    SatellitePassAssessment result;
    if(op.index>=catalog().size()||!std::isfinite(utc)||
       !std::isfinite(op.window.start_utc)||!std::isfinite(op.window.end_utc)||
       !std::isfinite(op.window.peak_utc)||orbit.norad()!=catalog()[op.index].norad) {
        result.failure=SatellitePassAssessment::unsupported_or_timing;
        return result;
    }
    const auto& mode=catalog()[op.index];
    if(!std::isfinite(op.offset)||std::abs(op.offset)>=mode.bandwidth_hz*.5) {
        result.failure=SatellitePassAssessment::off_band;
        return result;
    }
    const auto first=std::max(utc,op.window.start_utc+.25),last=op.window.end_utc-.25;
    if(last<=first) {
        result.failure=SatellitePassAssessment::no_path;
        return result;
    }
    const auto p=legs(orbit,station,peer,std::clamp(op.window.peak_utc,first,last),op.correction);
    if(!p||std::min(p->up.elevation_deg,p->down.elevation_deg)<5) {
        result.failure=SatellitePassAssessment::no_path;
        return result;
    }
    if(settings.automatic_power) {
        settings.watts=satellite_pass_watts(orbit,op,station,settings,utc);
        settings.automatic_power=false;
        if(!(settings.watts>0)) {
            result.failure=SatellitePassAssessment::unsupported_or_timing;
            return result;
        }
    }
    result.transfer=plan_transfer(orbit,op,station,peer,settings,utc,words,quiet,repeats,schedule);
    if(result.transfer)return result;
    result.failure=SatellitePassAssessment::unsupported_or_timing;
    // The same window, reserve, UTC calendar, oscillator search, relay
    // schedule and physical closing slots must fit after an improvement.
    // No hypothetical plan is exposed to a transmit path.
    double low=0,high=1;
    while(high<=64&&!forecast_transfer(orbit,op,station,peer,settings,utc,words,quiet,repeats,high,schedule)) {
        low=high;
        high*=2;
    }
    if(high>64)return result;
    while(high-low>.25) {
        const double mid=(low+high)*.5;
        if(forecast_transfer(orbit,op,station,peer,settings,utc,words,quiet,repeats,mid,schedule))high=mid;
        else low=mid;
    }
    result.sensitivity_deficit_db=high;
    return result;
}
void apply_transfer(matrix::Simulation& sim,const SatelliteTransfer& transfer) {
    if(transfer.schedule!=SatelliteSchedule::simulated)
        throw std::invalid_argument("Conditional satellite forecast has no simulated physical path.");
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
