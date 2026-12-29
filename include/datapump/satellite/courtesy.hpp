#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/frequency_reference.hpp"
#include "datapump/satellite/recovery.hpp"
#include "datapump/satellite/region.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>

namespace datapump::satellite {

// Legacy Auto uses the first sensitive overlap to select voice drive.
// Avoid Fragile checks AO-7 independently and excludes the whole candidate.
struct CourtesyOverlap {
    std::size_t index;
    bool uncertain;
};

// Occupied RF offsets relative to the selected spacecraft-frame carrier.
// The existing 1600 Hz guard remains a minimum for uncharacterized signals.
struct CourtesySpectrum {
    double low_hz=0,high_hz=0;
};

// Evidence of solar-only operation or depleted battery / undervoltage.
// See _ref/satellite/Astra-6.3/courtesy-operators.md for the distinctions.
inline bool power_sensitive(const Mode& mode) {
    return !mode.receive_only()&&(mode.norad==7530 || mode.norad==39444 || mode.norad==24278);
}

// Check the target itself and every potentially illuminated sensitive
// receiver, even when disabled as a target. A missing operating schedule
// and an absent beacon do not establish that a relay is off.
enum class OverlapPolicy { sensitive, fragile };
inline std::optional<CourtesyOverlap> courtesy_overlap(
    std::size_t target, double offset_hz, const std::map<int,Orbit>& orbits,
    Site site, unsigned radius_miles, double first_utc, double last_utc,
    Adjustment correction={},const std::map<int,Adjustment>* adjustments=nullptr,
    CourtesySpectrum spectrum={},OverlapPolicy policy=OverlapPolicy::sensitive) {
    constexpr double c=299792.458, vmax=12.1, accel=.04, step=10.;
    constexpr double rad=std::numbers::pi/180.;
    constexpr double day=86400.;
    const auto modes=catalog();
    const bool fragile=policy==OverlapPolicy::fragile;
    const auto invalid=fragile?std::optional<CourtesyOverlap>{{target,true}}:std::nullopt;
    if(target>=modes.size() || !std::isfinite(offset_hz) || !std::isfinite(first_utc) ||
       !std::isfinite(last_utc) || last_utc<first_utc) return invalid;
    const auto& selected=modes[target];
    if(fragile?selected.matrix_receive_only():selected.receive_only())return invalid;
    const double rf=selected.uplink_hz+offset_hz;
    if(!std::isfinite(rf)||rf<=0) return invalid;
    if(!std::isfinite(spectrum.low_hz)||!std::isfinite(spectrum.high_hz)||
       spectrum.low_hz>spectrum.high_hz)return invalid;
    const double low=std::min(-1600.,spectrum.low_hz);
    const double high=std::max(1600.,spectrum.high_hz);
    if(rf+low<=0)return invalid;
    const double max_rf=rf+high;
    const auto current=[&](const Orbit& orbit) {
        const double epoch=orbit.epoch_utc();
        return first_utc>=epoch-day&&last_utc<=epoch+7*day;
    };
    const auto tx=orbits.find(selected.norad);
    // Input passband translation is not a guaranteed bound. AO-73's
    // operator reports an uplink shift up to 15 kHz when cold.
    for(std::size_t i=0;i<modes.size();++i) {
        const auto& candidate=modes[i];
        if(fragile?candidate.norad!=7530:!power_sensitive(candidate))continue;
        // Two legs can differ by up to twice the assumed Earth-fixed speed.
        // Exclude distant bands even when elements or time are unavailable.
        const double half_shift=.5*cold_uplink_shift_hz(candidate.norad);
        const double center=candidate.uplink_hz+half_shift;
        const double half=candidate.bandwidth_hz*.5+half_shift;
        const double max_doppler=max_rf*(2*vmax/c)/(1-vmax/c);
        if(rf+high<center-half-max_doppler-500.||
           rf+low>center+half+max_doppler+500.) continue;
        const auto other=orbits.find(candidate.norad);
        if(tx==orbits.end()||other==orbits.end()||tx->second.norad()!=selected.norad||
           other->second.norad()!=candidate.norad)
            return CourtesyOverlap{i,true};
        // An uncertain horizon cannot clear a potentially overlapping AO-7
        // uplink. Historical Auto still uses the predicted horizon.
        const bool stale=!current(tx->second)||!current(other->second);
        if(stale&&fragile)return CourtesyOverlap{i,true};
        const auto intervals=static_cast<int>(std::clamp(std::ceil((last_utc-first_utc)/step),1.,720.));
        const double dt=(last_utc-first_utc)/intervals;
        Adjustment fit{};
        if(adjustments) {
            const auto it=adjustments->find(candidate.norad);
            if(it!=adjustments->end())fit=it->second;
        }
        for(int j=0;j<=intervals;++j) {
            const double t=first_utc+dt*j;
            const auto a=adjusted_position(tx->second,t,site,correction);
            const auto b=candidate.norad==selected.norad?a:
                adjusted_position(other->second,t,site,fit.current(t)?fit:Adjustment{});
            if(!a||!b||a->altitude_km<100||b->altitude_km<100||
               !std::isfinite(a->range_rate_km_s)||!std::isfinite(b->range_rate_km_s))
                return CourtesyOverlap{i,true};
            // The nearest sample is no farther than half an interval.
            // Shrink range before computing the station-area bound so a
            // horizon crossing between samples is retained.
            const double half_dt=dt*.5;
            const double travel=vmax*half_dt;
            Position ap=*a,bp=*b;
            ap.range_km-=travel;bp.range_km-=travel;
            ap.fixed_speed_km_s=bp.fixed_speed_km_s=vmax;
            const auto ab=region_bounds(ap,radius_miles);
            const auto bb=region_bounds(bp,radius_miles);
            if(!std::isfinite(ab.rate_error_km_s)||!std::isfinite(bb.rate_error_km_s))
                return CourtesyOverlap{i,true};
            const double angular=b->range_km>travel?
                std::asin(std::min(1.,travel/b->range_km))/rad:180.;
            if(b->elevation_deg+bb.elevation_error_deg+angular<0) continue;
            // Bound the change in projected speed using a conservative
            // range floor and acceleration. The area bound is instantaneous.
            const double displacement=radius_miles*1.609344*1.002;
            const double ar=std::max(1.,ap.range_km-displacement);
            const double br=std::max(1.,bp.range_km-displacement);
            const double da=ab.rate_error_km_s+half_dt*(accel+vmax*vmax/ar);
            const double db=bb.rate_error_km_s+half_dt*(accel+vmax*vmax/br);
            const double ratio=(1-b->range_rate_km_s/c)/(1-a->range_rate_km_s/c);
            const double incoming_low=(rf+low)*ratio,incoming_high=(rf+high)*ratio;
            const double uncertainty=500.+max_rf*(da+db)/c/(1-vmax/c);
            if(incoming_high>=center-half-uncertainty&&incoming_low<=center+half+uncertainty) {
                const bool only_guard=stale||b->elevation_deg<0||
                    incoming_high<candidate.uplink_hz-candidate.bandwidth_hz*.5||
                    incoming_low>candidate.uplink_hz+candidate.bandwidth_hz*.5;
                return CourtesyOverlap{i,only_guard};
            }
        }
    }
    return {};
}

inline bool fragile_overlap(
    std::size_t target,double offset_hz,const std::map<int,Orbit>& orbits,
    Site site,unsigned radius_miles,double first_utc,double last_utc,
    Adjustment correction={},const std::map<int,Adjustment>* adjustments=nullptr,
    CourtesySpectrum spectrum={}) {
    return courtesy_overlap(target,offset_hz,orbits,site,radius_miles,first_utc,last_utc,
                            correction,adjustments,spectrum,OverlapPolicy::fragile).has_value();
}
} // namespace datapump::satellite
