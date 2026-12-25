#include "outlook.hpp"
#include "discovery_fit.hpp"
#include "simulation_store.hpp"
#include "datapump/satellite/passes.hpp"
#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace datapump::gui::recovery_ui {
std::string recovery_utc(double utc) {
    using namespace std::chrono;
    const sys_seconds t{seconds{std::llround(utc)}};
    const auto d=floor<days>(t);
    const year_month_day ymd(d);
    const hh_mm_ss clock(t-d);
    std::ostringstream text;
    text<<std::setfill('0')<<int(ymd.year())<<'-'<<std::setw(2)<<unsigned(ymd.month())<<'-'<<std::setw(2)
        <<unsigned(ymd.day())<<"  "<<std::setw(2)<<clock.hours().count()<<':'<<std::setw(2)
        <<clock.minutes().count()<<':'<<std::setw(2)<<clock.seconds().count();
    return text.str();
}
bool prediction_learning_changed(const satellite::Predictions& a,const satellite::Predictions& b) {
    return a.observations!=b.observations||a.adjustments!=b.adjustments;
}
bool session_learning_changed(const satellite::Predictions& a,const satellite::Predictions& b) {
    return a.receiver_tag!=b.receiver_tag||a.relay_observations!=b.relay_observations||
           prediction_learning_changed(a,b);
}

std::string simulation_outlook(const SimulationSnapshot& snapshot) {
    const double now=snapshot.simulated_utc;
    std::ostringstream text;
    text<<"Saved simulation · review only · "<<snapshot.filename
        <<"\nSimulated UTC "<<recovery_utc(now)<<" · station "<<std::fixed<<std::setprecision(5)
        <<snapshot.site.latitude_deg<<", "<<snapshot.site.longitude_deg<<" · "<<std::setprecision(1)
        <<snapshot.site.altitude_m<<" m\nTLE export follows this view. The map and searches use the current setup.\n";
    for(const auto& fit:snapshot.discoveries)text<<discovery_forecast(fit,snapshot.site,now);
    for(const auto& fit:snapshot.named) {
        const auto& mode=satellite::catalog()[fit.target];
        text<<"\n"<<mode.name<<(fit.separate?" · independent mode fit":"")
            <<" · nominal downlink "<<std::llround(mode.downlink_hz)<<" Hz"
            <<"\n  Checked "<<recovery_utc(fit.verified_utc)<<" UTC · "<<fit.checks
            <<" distinct slots · fit RMS "<<fit.rms_hz<<" Hz · worst error "<<fit.worst_hz
            <<" Hz\n  Epoch "<<recovery_utc(fit.orbit.epoch_utc())<<" UTC · "
            <<fit.orbit.period_seconds()/60.<<" min period\n";
        const auto until=fit.verified_utc+28.*86400.;
        const auto duration=std::min(86400.,until-now);
        if(duration<=0.) {text<<"  Check expired.\n";continue;}
        const auto passes=satellite::predict_passes(fit.orbit,snapshot.site,now,duration,{},3.);
        if(fit.peak_hz>0&&fit.peak_utc>=now)
            text<<"  Fitted RX at peak "<<recovery_utc(fit.peak_utc)<<" UTC · "<<std::llround(fit.peak_hz)<<" Hz\n";
        if(passes.empty())text<<"  No pass above 3° in the forecast interval.\n";
        for(const auto& pass:passes) {
            text<<"  Geometric RX "<<recovery_utc(pass.start_utc)<<" to "<<recovery_utc(pass.end_utc)
                <<" UTC · peak "<<pass.peak_elevation_deg<<"°\n";
        }
    }
    return text.str();
}

std::string outlook(const Sky& sky,std::span<const unsigned> targets,unsigned radius,double utc) {
    std::ostringstream text;
    text<<"Station "<<std::fixed<<std::setprecision(4)<<sky.site.latitude_deg<<", "<<sky.site.longitude_deg
        <<" · "<<radius<<" mi   |   Forecast from "<<recovery_utc(utc)<<" UTC · 5° horizon\n";
    if(targets.empty())return text.str()+"Select a relay to see the next opportunities.";
    for(auto id:targets) {
        const auto& m=satellite::catalog()[id];
        const auto parent=sky.orbits.find(m.norad);
        text<<"\n"<<m.name<<" · ";
        if(parent==sky.orbits.end()) {
            text<<"No usable orbit. Search for recurring RF activity.\n";
            continue;
        }
        const auto& orbit=parent->second;
        auto found=sky.adjustments.find(m.norad);
        const bool adjusted=found!=sky.adjustments.end()&&found->second.current(utc);
        auto a=adjusted?found->second:satellite::Adjustment{};
        const auto age=(utc-orbit.epoch_utc())/86400.;
        text<<std::setprecision(1)<<"TLE age "<<age<<" d";
        if(adjusted)text<<" · beacon phase "<<a.shift_seconds<<" s at validation · expires "
                        <<recovery_utc(a.reference_utc+a.lifetime)<<" UTC";
        else text<<" · published prediction only";
        if(std::abs(age)>14&&!m.geostationary())text<<" · stale";
        text<<'\n';
        const auto length=adjusted?std::min(86400.,a.reference_utc+a.lifetime-utc):86400.;
        auto passes=satellite::predict_passes(orbit,sky.site,utc,length,a,5.);
        if(passes.empty()) {text<<"  No rise in forecast interval. Blind search stays active.\n";continue;}
        for(const auto& p:std::span(passes).first(std::min<std::size_t>(passes.size(),2))) {
            if(p.continuous) {text<<"  Visible throughout forecast interval\n";break;}
            text<<"  "<<recovery_utc(p.start_utc)<<"  →  "<<recovery_utc(p.end_utc)<<" UTC   peak "<<p.peak_elevation_deg<<"°";
            const auto uncertainty=satellite::pass_uncertainty(orbit,sky.site,utc,p,5.,radius,a);
            if(uncertainty.start_seconds)text<<"   rise ±"<<*uncertainty.start_seconds<<" s est.";
            if(uncertainty.rate_km_s) {
                text<<"   RX ±"<<std::round(*uncertainty.rate_km_s*m.downlink_hz/299792.458)<<" Hz est.";
                if(uncertainty.orbit_rate_km_s&&uncertainty.site_rate_km_s)
                    text<<" (orbit ±"<<std::round(*uncertainty.orbit_rate_km_s*m.downlink_hz/299792.458)
                        <<" + site ±"<<std::round(*uncertainty.site_rate_km_s*m.downlink_hz/299792.458)<<" Hz)";
                if(uncertainty.historical)text<<" · historical sensitivity";
            }
            text<<'\n';
        }
    }
    text<<"\nEstimates assume the parent orbit still describes the satellite. A disrupted orbit can lie outside these bounds.";
    return text.str();
}
}
