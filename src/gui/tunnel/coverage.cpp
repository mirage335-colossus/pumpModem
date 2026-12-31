#include "coverage.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::gui::tunnel_ui {
namespace {
constexpr double light=299792.458;
constexpr double step=2.; // seconds between geometry samples

double receive_radius(const Settings& s,unsigned divider,bool scheduled) {
    if(!scheduled)return tunnel::sideband_reception(divider)?450.:tunnel::packet_capture_hz;
    if(s.sonate_fm)return tunnel::packet_capture_hz;
    // A swept USB-D dial cannot cover several frequencies in one field.
    return s.wide_if&&s.if_capacity?4000.:200.;
}

void sample(Coverage& out,const Settings& s,const tunnel::Relay& relay,
            const satellite::Orbit& orbit,satellite::Adjustment phase,
            double utc,double km,bool scheduled,unsigned divider) {
    const auto leg=[&](satellite::Site site,unsigned miles,bool up) {
        const auto p=satellite::adjusted_position(orbit,utc,site,phase);
        if(!p||!std::isfinite(site.altitude_m)||std::abs(site.altitude_m)>10000.)return false;
        // Combine sight-line rotation from both displacements at declared
        // site height. Only the spacecraft gets the additional n*d velocity.
        const double radius=miles*1.609344*1.007;
        const double d=km+radius;
        if(!(p->range_km>d))return false;
        const double angle=std::asin(d/p->range_km)+radius/6334.;
        const double floor=p->elevation_deg-angle*180./std::numbers::pi;
        if(!std::isfinite(floor))return false;
        out.elevation_floor_deg=std::min(out.elevation_floor_deg,floor);
        // A nonzero phase-rate correction uses a finite difference and
        // intentionally leaves fixed_speed unknown. Use the shared
        // escape-speed bound in that case, never the raw orbit velocity.
        const double sight=p->fixed_speed_km_s>=0.?satellite::sight_rate_error_km_s(*p,d):
            satellite::region_bounds(*p,d/1.609344).rate_error_km_s;
        const double velocity=sight+2*std::numbers::pi*km/orbit.period_seconds();
        const double hz=up?relay.uplink_hz:relay.downlink_hz;
        // FM packet dials are held, TX for up to 2.5 s about the
        // midpoint. Allow a 100 Hz FM step and a quarter-second RX poll.
        // Sideband capture follows the predicted residual in DSP.
        const double speed=p->fixed_speed_km_s>=0.?p->fixed_speed_km_s:12.;
        const double slope=(speed*speed/(p->range_km-d)+.012)*hz/light;
        const bool fm=scheduled?s.sonate_fm:!tunnel::sideband_reception(divider);
        const double hold=up?1.+1.25*slope:fm?50.+.25*slope:2.;
        const double error=velocity*hz/light+hz*s.shift_ppm*1.e-6+hold;
        if(!(error>=0&&std::isfinite(error)))return false;
        auto& required=up?out.uplink_hz:out.downlink_hz;
        required=std::max(error,required);
        return true;
    };
    if(!leg(s.site,s.radius_miles,true)||
       !leg(s.destination.value_or(s.site),s.destination?s.destination_radius_miles:s.radius_miles,false))
        out.available=false;
}
}

bool Coverage::fits() const {
    return available&&elevation_floor_deg>=5.&&uplink_hz<=tunnel::packet_capture_hz&&
           downlink_hz<=receiver_hz;
}

Coverage coverage(const Settings& s,const tunnel::Mission& mission,const tunnel::Relay& relay,
                  unsigned divider,bool scheduled,double begin,double end) {
    Coverage out;
    out.receiver_hz=receive_radius(s,divider,scheduled);
    const auto km=mission.displacement_km(relay.norad,begin,end);
    if(!km||end-begin>satellite::pass_forecast_seconds||!(s.shift_ppm>=0.))return out;
    const auto orbit=mission.tracking_orbit(relay.norad,begin);
    if(!orbit)return out;
    const auto phase=mission.correction(relay.norad,begin).value_or(satellite::Adjustment{});
    out.available=true;
    for(double at=begin;;at=std::min(end,at+step)) {
        sample(out,s,relay,*orbit,phase,at,*km,scheduled,divider);
        if(!out.available||at>=end)break;
    }
    return out;
}

std::vector<satellite::Pass> usable_windows(const Settings& s,const tunnel::Mission& mission,
        const tunnel::Relay& relay,unsigned divider,bool scheduled,std::span<const satellite::Pass> passes) {
    std::vector<satellite::Pass> windows;
    for(const auto& pass:passes) {
        if(!(pass.start_utc>=0&&pass.end_utc>pass.start_utc&&
             pass.end_utc-pass.start_utc<=satellite::pass_forecast_seconds&&s.shift_ppm>=0.))continue;
        // The forecast clips a model handoff at its exclusive expiry.
        // The final instant belongs to the next prediction. The edge
        // reserve keeps even the last complete exchange inside this one.
        const auto km=mission.displacement_km(relay.norad,pass.start_utc,
                                              std::nextafter(pass.end_utc,pass.start_utc));
        if(!km)continue;
        const auto miles=std::max(s.radius_miles,s.destination?s.destination_radius_miles:0u);
        const auto guard=1.+(*km+1.609344*miles)/7.5;
        const auto first=pass.start_utc+guard,last=pass.end_utc-guard;
        if(!(last>first))continue;
        const auto orbit=mission.tracking_orbit(relay.norad,first);
        if(!orbit)continue;
        const auto phase=mission.correction(relay.norad,first).value_or(satellite::Adjustment{});
        // Cut on internal holes too. A fast overhead pass can exceed the
        // Doppler allowance only near culmination.
        std::optional<double> open;
        double previous=first;
        for(double at=first;;at=std::min(last,at+step)) {
            Coverage point;
            point.receiver_hz=receive_radius(s,divider,scheduled);
            point.available=true;
            sample(point,s,relay,*orbit,phase,at,*km,scheduled,divider);
            if(point.fits()) {
                if(!open)open=at;
                previous=at;
            }
            if(!point.fits()||at>=last) {
                if(open&&previous>*open) {
                    auto part=pass;
                    part.start_utc=*open;
                    part.end_utc=previous;
                    part.peak_utc=std::clamp(pass.peak_utc,*open,previous);
                    windows.push_back(part);
                }
                open.reset();
            }
            if(at>=last)break;
        }
    }
    return windows;
}
}
