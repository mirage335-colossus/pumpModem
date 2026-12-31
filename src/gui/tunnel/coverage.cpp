#include "coverage.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <numbers>
#include <sstream>

namespace datapump::gui::tunnel_ui {
double receive_radius(const Settings& s,unsigned divider,bool scheduled) {
    if(!scheduled)return tunnel::sideband_reception(divider)?450.:tunnel::packet_capture_hz;
    if(s.sonate_fm)return tunnel::packet_capture_hz;
    // A swept USB-D dial cannot cover several frequencies in one field.
    return s.wide_if&&s.if_capacity?4000.:200.;
}

namespace {
constexpr double light=299792.458;
constexpr double step=2.; // seconds between geometry samples

void sample(Coverage& out,const Settings& s,const tunnel::Relay& relay,
            const satellite::Orbit& orbit,satellite::Adjustment phase,
            double utc,const tunnel::PredictionEnvelope& model,bool scheduled,unsigned divider,
            bool eligibility_only=false) {
    const auto destination=s.destination.value_or(s.site);
    const auto rx_miles=s.destination?s.destination_radius_miles:s.radius_miles;
    const bool shared=destination==s.site&&rx_miles==s.radius_miles;
    const bool fm=scheduled?s.sonate_fm:!tunnel::sideband_reception(divider);
    const auto leg=[&](satellite::Site site,unsigned miles,bool up,bool down) {
        const auto center=satellite::adjusted_position(orbit,utc,site,phase);
        if(!center||!std::isfinite(site.altitude_m)||std::abs(site.altitude_m)>10000.)return false;
        const double radius=miles*1.609344*1.007;
        const auto cover=[&](const satellite::Position& p,double uncertainty,double dv) {
            const double d=uncertainty+radius;
            if(!(p.range_km>d))return false;
            const double angle=std::asin(d/p.range_km)+radius/6334.;
            const double floor=p.elevation_deg-angle*180./std::numbers::pi;
            if(!std::isfinite(floor))return false;
            out.elevation_floor_deg=std::min(out.elevation_floor_deg,floor);
            // A nonzero empirical phase rate leaves fixed speed unknown.
            const double sight=p.fixed_speed_km_s>=0.?satellite::sight_rate_error_km_s(p,d):
                satellite::region_bounds(p,d/1.609344).rate_error_km_s;
            const double velocity=std::abs(p.range_rate_km_s-center->range_rate_km_s)+sight+dv;
            const double speed=p.fixed_speed_km_s>=0.?p.fixed_speed_km_s:12.;
            const auto update=[&](double& required,double hz,bool tx) {
                // FM packet dials are held for up to 1.25 s on either
                // side of TX midpoint. RX rounds to 100 Hz and polls at 4 Hz.
                const double slope=(speed*speed/(p.range_km-d)+.012)*hz/light;
                const double hold=tx?1.+1.25*slope:fm?50.+.25*slope:2.;
                const double error=velocity*hz/light+hz*s.shift_ppm*1.e-6+hold;
                if(!(error>=0&&std::isfinite(error)))return false;
                required=std::max(error,required);
                return true;
            };
            return (!up||update(out.uplink_hz,relay.uplink_hz,true))&&
                   (!down||update(out.downlink_hz,relay.downlink_hz,false));
        };
        if(!cover(*center,model.sphere_km,2*std::numbers::pi*model.sphere_km/orbit.period_seconds()))
            return false;
        if(model.phase_s==0)return true;
        // Enclose the whole arc, including interior shifts. Each cell
        // extends at most 2 s on either side of its center. Use 8 km/s
        // for orbital motion and 12 m/s² for Earth-fixed velocity change
        // in this near-circular altitude regime. The transverse and
        // velocity residuals remain even at a vanishing cell width.
        for(double start=0.;start<model.phase_s;start+=4.) {
            // Once a scheduling point is excluded no other shift can
            // rescue it. Full coverage reports still need the extrema.
            if(eligibility_only&&!out.fits())return false;
            const double half=.5*std::min(4.,model.phase_s-start);
            for(double sign:{-1.,1.}) {
                const auto p=satellite::adjusted_position(orbit,utc,site,{sign*(start+half),0.,utc});
                if(!p||p->altitude_km<260.||p->altitude_km>560.||
                   !cover(*p,model.residual_km+8.*half,model.residual_km_s+.012*half))return false;
            }
        }
        return true;
    };
    if(!leg(s.site,s.radius_miles,true,shared)||(!shared&&!leg(destination,rx_miles,false,true)))
        out.available=false;
}
}

std::string prediction_label(const tunnel::Forecast& forecast,double now,const std::optional<ApprovedPass>& pass) {
    // Use the approved key time without evicting the map's full-day forecast.
    const auto open=pass?pass->plan.window.open:now;
    const auto age=forecast.element_age_days+(open-now)/86400.;
    std::ostringstream label;
    label<<std::fixed<<std::setprecision(1);
    if(age<0)label<<"orbit epoch "<<-age<<" d ahead";
    else label<<"orbit "<<age<<" d old";
    if(forecast.observed&&open<forecast.valid_until_utc)label<<" · checked orbital fit";
    else if(pass?pass->correction.has_value():forecast.corrected)label<<" · checked phase correction";
    else {
        label<<" · no validated fit · drift can miss uplink";
        if(forecast.receive_hint)label<<" · RX-only hint";
    }
    return label.str();
}

bool Coverage::fits() const {
    return available&&elevation_floor_deg>=5.&&uplink_hz<=tunnel::packet_capture_hz&&
           downlink_hz<=receiver_hz;
}

Coverage coverage(const Settings& s,const tunnel::Mission& mission,const tunnel::Relay& relay,
                  unsigned divider,bool scheduled,double begin,double end) {
    Coverage out;
    out.receiver_hz=receive_radius(s,divider,scheduled);
    const auto model=mission.prediction_envelope(relay.norad,begin,end);
    if(!model||end-begin>satellite::pass_forecast_seconds||!(s.shift_ppm>=0.))return out;
    const auto orbit=mission.tracking_orbit(relay.norad,begin);
    if(!orbit)return out;
    const auto phase=mission.correction(relay.norad,begin).value_or(satellite::Adjustment{});
    out.phase_s=model->phase_s;
    out.available=true;
    for(double at=begin;;at=std::min(end,at+step)) {
        sample(out,s,relay,*orbit,phase,at,*model,scheduled,divider);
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
        const auto until=std::nextafter(pass.end_utc,pass.start_utc);
        const auto model=mission.prediction_envelope(relay.norad,pass.start_utc,until);
        if(!model)continue;
        const auto miles=std::max(s.radius_miles,s.destination?s.destination_radius_miles:0u);
        const auto orbit=mission.tracking_orbit(relay.norad,pass.start_utc);
        if(!orbit)continue;
        const auto phase=mission.correction(relay.norad,pass.start_utc).value_or(satellite::Adjustment{});
        const auto guard=1.+(model->displacement_km()+1.609344*miles)/7.5;
        const auto first=pass.start_utc+guard,last=pass.end_utc-guard;
        if(!(last>first))continue;
        // Cut on internal holes too. A fast overhead pass can exceed the
        // Doppler allowance only near culmination.
        std::optional<double> open;
        double previous=first;
        for(double at=first;;at=std::min(last,at+step)) {
            Coverage point;
            point.receiver_hz=receive_radius(s,divider,scheduled);
            point.available=true;
            sample(point,s,relay,*orbit,phase,at,*model,scheduled,divider,true);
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
