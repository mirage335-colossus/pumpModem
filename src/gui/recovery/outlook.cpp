#include "outlook.hpp"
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
bool learning_changed(const satellite::Predictions& a,const satellite::Predictions& b) {
    return a.observations!=b.observations||a.relay_observations!=b.relay_observations||
           a.adjustments!=b.adjustments;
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
            if(uncertainty.rate_km_s)text<<"   RX ±"<<std::round(*uncertainty.rate_km_s*m.downlink_hz/299792.458)<<" Hz est.";
            text<<'\n';
        }
    }
    text<<"\nEstimates assume the parent orbit still describes the satellite. A disrupted orbit can lie outside these bounds.";
    return text.str();
}
}
