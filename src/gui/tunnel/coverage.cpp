#include "coverage.hpp"
#include "datapump/satellite/orbit_error.hpp"
#include "datapump/satellite/pass_group.hpp"
#include "datapump/satellite/path_loss.hpp"
#include "datapump/satellite/region.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/tunnel/sonate.hpp"
#include "datapump/tunnel/sonate_projection.hpp"
#include "datapump/tunnel/symbols.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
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

double edge_guard(const tunnel::PredictionEnvelope& model,unsigned miles) {
    return 1.+(model.displacement_km()+1.609344*miles)/7.5;
}

enum class Check { local_window, fixed_broadcast };
void sample(Coverage& out,const Settings& s,const tunnel::Relay& relay,
            const satellite::Orbit& orbit,satellite::Adjustment phase,
            double utc,const tunnel::PredictionEnvelope& model,bool scheduled,unsigned divider,
            Check check) {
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
                if(!tx&&scheduled&&!fm&&s.wide_if) {
                    const double motion=std::abs(center->range_rate_km_s)*hz/light;
                    out.fixed_if_hz=std::max(out.fixed_if_hz,motion+error);
                }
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
            if(check==Check::local_window&&!out.fits())return false;
            const double half=.5*std::min(4.,model.phase_s-start);
            for(double sign:{-1.,1.}) {
                const auto p=satellite::adjusted_position(orbit,utc,site,{sign*(start+half),0.,utc});
                if(!p||p->altitude_km<260.||p->altitude_km>560.||
                   !cover(*p,model.residual_km+8.*half,model.residual_km_s+.012*half))return false;
            }
        }
        return true;
    };
    // Self must be able to listen between uplinks, whether or not another
    // station is specified. Only the frozen broadcast also tests Other.
    if(!leg(s.site,s.radius_miles,true,true)||
       (check==Check::fixed_broadcast&&s.destination&&
        (*s.destination!=s.site||s.destination_radius_miles>s.radius_miles)&&
        !leg(*s.destination,s.destination_radius_miles,false,true)))
        out.available=false;
}

bool visible(const tunnel::Mission& mission,const tunnel::Relay& relay,satellite::Site receiver,
             unsigned miles,double begin,double end,double minimum) {
    if(!(std::isfinite(begin)&&end>begin&&end-begin<=satellite::pass_forecast_seconds))return false;
    const auto orbit=mission.tracking_orbit(relay.norad,begin);
    if(!orbit)return false;
    const auto phase=mission.correction(relay.norad,begin).value_or(satellite::Adjustment{});
    for(double at=begin;;at=std::min(end,at+step)) {
        const auto center=satellite::adjusted_position(*orbit,at,receiver,phase);
        const auto bound=center?satellite::reception_bound(*center,receiver,miles):std::nullopt;
        if(!bound||bound->elevation_deg<minimum)return false;
        if(at>=end)return true;
    }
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
           downlink_hz<=receiver_hz&&fixed_if_hz<=tunnel::sonate::if_half_band_hz;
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
        sample(out,s,relay,*orbit,phase,at,*model,scheduled,divider,Check::fixed_broadcast);
        if(!out.available||at>=end)break;
    }
    return out;
}

LocalPass take_local_pass(std::span<const satellite::Pass>& remaining) {
    const auto pieces=remaining.first(satellite::pass_group_size(remaining));
    remaining=remaining.subspan(pieces.size());
    if(pieces.empty())return {};
    auto extent=pieces.front();
    for(const auto& piece:pieces.subspan(1)) {
        extent.end_utc=std::max(extent.end_utc,piece.end_utc);
        if(piece.peak_elevation_deg>extent.peak_elevation_deg) {
            extent.peak_elevation_deg=piece.peak_elevation_deg;
            extent.peak_utc=piece.peak_utc;
        }
    }
    return {pieces,extent};
}

bool simulated_receiver_covers(const Settings& s,const tunnel::Mission& mission,
        const tunnel::Relay& relay,double begin,double end) {
    if(!s.destination||s.simulation_seconds)return true;
    // The same local pass already supplies the mask for a colocated point.
    if(*s.destination==s.site&&!s.destination_radius_miles)return true;
    return visible(mission,relay,*s.destination,s.destination_radius_miles,
                   begin,end,s.simulation_clear_horizon?5.:10.);
}

bool receiver_covers(const Settings& s,const tunnel::Mission* mission,const tunnel::Relay& relay,
                     const LocalPass& local,const Schedule& plan) {
    if(!s.destination||(!s.live&&s.simulation_seconds))return true;
    if(!mission)return false;
    const double begin=plan.window.open,end=plan.end();
    if(!s.live)return simulated_receiver_covers(s,*mission,relay,begin,end);
    // Self has already spent its own edge guard. The remote guard may
    // extend beyond Self's horizon but must remain on the same trajectory.
    if(*s.destination!=s.site||s.destination_radius_miles>s.radius_miles) {
        const auto piece=std::ranges::find_if(local.pieces,[&](const auto& pass) {
            return begin>=pass.start_utc&&end<=pass.end_utc;
        });
        if(piece==local.pieces.end())return false;
        const auto model=mission->prediction_envelope(relay.norad,piece->start_utc,
                                                     std::nextafter(piece->end_utc,piece->start_utc));
        if(!model)return false;
        const auto guard=edge_guard(*model,s.destination_radius_miles);
        if((piece!=local.pieces.begin()&&begin-guard<piece->start_utc)||
           (piece+1!=local.pieces.end()&&end+guard>piece->end_utc))return false;
        if(!mission->prediction_envelope(relay.norad,begin-guard,end+guard)||
           !visible(*mission,relay,*s.destination,0,begin-guard,end+guard,5.))return false;
    }
    return coverage(s,*mission,relay,plan.divider,plan.sonate_required!=0,begin,end).fits();
}

std::vector<ExchangeMargins> exchange_margins(const Settings& s,const tunnel::Mission& mission,
        const tunnel::Relay& relay,const Schedule& plan,bool other) {
    using namespace tunnel;
    const auto first=plan.window.open,period=plan.train.exchange;
    if(!(period>0&&std::isfinite(first)&&plan.end()>first)||(other&&!s.destination))return {};
    const double count=std::floor((plan.end()-first+1.e-6)/period);
    if(!(count>0&&count<=maximum_projected_exchanges))return {};
    const auto orbit=mission.tracking_orbit(relay.norad,first);
    if(!orbit)return {};
    const auto phase=mission.correction(relay.norad,first).value_or(satellite::Adjustment{});
    const bool scheduled=plan.sonate_required!=0;
    auto channel=budget(s,relay);
    // The physical SONATE simulator replaces its disabled scalar control
    // with an orbital channel. A stale control must not select its calendar.
    if(!s.live&&!s.simulation_seconds&&relay.id=="sonate-2")channel.loss_db=0;
    const double down_cap=channel.loss_db+(scheduled?
        link_budget(channel).planning_cn0_db_hz-sonate::planning_threshold(plan.sonate_profile):
        planning_margin_db(channel,plan.divider));
    const double watts=s.planned_radio_watts(relay.uplink_hz);
    if(!(watts>0&&std::isfinite(watts)))return {};
    // Shared spacecraft packet sensitivity scenario. The receiver's
    // configured indoor loss and noise apply only to the regenerated reply.
    const double up_cap=30+10*std::log10(watts)+channel.antenna_gain_db-
        SonateScenario{}.uplink_midpoint_dbm;
    const auto receiver=other?*s.destination:s.site;
    const auto radius=other?s.destination_radius_miles:s.radius_miles;
    const auto loss=[&](double start,double duration,satellite::Site site,unsigned miles,double hz) {
        double worst=0;
        for(double fraction:{0.,.5,1.}) {
            const auto center=satellite::adjusted_position(*orbit,start+fraction*duration,site,phase);
            const auto bound=center?satellite::reception_bound(*center,site,miles):std::nullopt;
            if(!bound||bound->elevation_deg<0)return std::numeric_limits<double>::infinity();
            const double installed=s.vertical_antenna()?
                satellite::installed_loss_db(satellite::upper_elevation_deg(*center,miles)):0.;
            worst=std::max(worst,satellite::path_loss_db(hz,bound->range_km,bound->elevation_deg)+installed);
        }
        return worst;
    };
    // Conservative packet durations as in practice_screen(). Ordinary
    // exchanges reserve one second of setup and .85 seconds of drain.
    const double up=scheduled?1.30:(period-1.85-.35)*.5;
    const double down=scheduled?1.13:up;
    const double delay=scheduled?.36:.35;
    if(!(up>0&&up+delay+down<=period))return {};
    std::vector<ExchangeMargins> result(static_cast<std::size_t>(count));
    for(std::size_t i=0;i<result.size();++i) {
        const double at=plan.exchange_start(i)+(scheduled?0.:1.);
        if(scheduled&&!sonate::field_plan(sonate::slot_at(at),plan.sonate_profile).active)continue;
        const double reply=std::max(channel.loss_db,loss(at+up+delay,down,receiver,radius,relay.downlink_hz));
        result[i]={up_cap-loss(at,up,s.site,s.radius_miles,relay.uplink_hz),down_cap-reply,reply};
    }
    return result;
}

namespace {
BroadcastBudget initial_budget() {
    constexpr double none=std::numeric_limits<double>::infinity();
    return {none,none};
}
void include_margin(BroadcastBudget& result,ExchangeMargins margin) {
    result.uplink_margin_db=std::min(result.uplink_margin_db,margin.up);
    result.downlink_margin_db=std::min(result.downlink_margin_db,margin.down);
}
bool page_fits(const tunnel::RecordErasureProjection& projection,std::size_t bytes) {
    using namespace tunnel;
    if(bytes&&bytes<=2)return projection.nano_page_feasible;
    if(bytes&&bytes<tiny_page_source_bytes)return projection.micro_page_feasible;
    if(bytes<=tiny_page_source_bytes)return projection.tiny_page_feasible;
    if(bytes<=short_page_source_bytes)return projection.compact_page_feasible;
    return projection.feasible;
}
}

BroadcastBudget field_budget(const Schedule& plan,std::span<const ExchangeMargins> margins) {
    using namespace tunnel;
    if(margins.size()!=plan.exchanges())return {};
    auto result=initial_budget();
    std::bitset<sonate::coordinates> available;
    for(std::size_t i=0;i<margins.size();++i) {
        const auto field=sonate::field_plan(sonate::slot_at(plan.exchange_start(i)),plan.sonate_profile);
        if(!field.active)continue;
        include_margin(result,margins[i]);
        if(margins[i].usable())
            for(unsigned p=0;p<field.count;++p)available.set(field.positions[p]);
    }
    // A deliberately partial approval promises progress only. Never infer
    // receipt of earlier transmissions from the sender's attempted bitmap.
    result.required=plan.partial?1:plan.sonate_required;
    result.viable=static_cast<unsigned>(available.count());
    return result;
}

BroadcastBudget broadcast_budget(const Settings& s,const tunnel::Mission& mission,
        const tunnel::Relay& relay,const Schedule& plan,std::size_t bytes,bool other,const Outgoing* resume) {
    using namespace tunnel;
    const auto margins=exchange_margins(s,mission,relay,plan,other);
    if(margins.empty())return {};
    if(plan.sonate_required)return field_budget(plan,margins);
    auto result=initial_budget();
    for(const auto& m:margins)include_margin(result,m);
    const auto stripes=stripes_per_record(plan.divider,plan.train.page);
    // A partial, resumed or diagnostic train has no independently
    // projectable whole record. Do not assume earlier erasures were fixed.
    if(resume||margins.size()!=plan.exchanges()||plan.train.stripes<stripes) {
        result.exchanges=true;
        result.required=static_cast<unsigned>(margins.size());
        for(const auto& m:margins)result.viable+=m.usable();
        return result;
    }
    const auto records=plan.train.stripes/stripes;
    if(!records||margins.size()%records)return {};
    const auto per=margins.size()/records;
    std::vector<std::uint8_t> received(margins.size());
    for(std::size_t i=0;i<margins.size();++i) {
        const auto at=record_step(i,records,per);
        received[at.record*per+at.cycle]=margins[i].usable();
    }
    result.required=static_cast<unsigned>(records);
    for(std::size_t i=0;i<records;++i) {
        const auto projection=project_record_erasures(plan.divider,
            std::span(received).subspan(i*per,per),plan.train.page);
        result.viable+=plan.train.page?page_fits(projection,bytes):projection.feasible;
    }
    return result;
}

std::string broadcast_budget_label(const Schedule& plan) {
    if(!plan.rf)return {};
    const auto& rf=*plan.rf;
    if(!rf.required)return "RF geometry unavailable";
    std::ostringstream label;
    label<<std::fixed<<std::setprecision(1)<<std::showpos<<"RF min ↑ "<<rf.uplink_margin_db
         <<" ↓ "<<rf.downlink_margin_db<<std::noshowpos<<" dB · "<<rf.viable<<"/"<<rf.required
         <<(plan.sonate_required?" positions":rf.exchanges?" exchanges":" records");
    return label.str();
}

bool receiver_accepts(const Settings& s,const tunnel::Mission* mission,const tunnel::Relay& relay,
        const LocalPass& local,Schedule& frozen,Schedule& declined,std::size_t bytes,const Outgoing* resume) {
    if(!s.destination||(!s.live&&s.simulation_seconds))return true;
    if(!receiver_covers(s,mission,relay,local,frozen)) {
        if(!declined.receiver_excluded)declined.rf.reset();
    } else {
        frozen.rf=broadcast_budget(s,*mission,relay,frozen,bytes,true,resume);
        if(frozen.rf->fits())return true;
        declined.rf=frozen.rf;
    }
    declined.receiver_excluded=true;
    return false;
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
        const auto orbit=mission.tracking_orbit(relay.norad,pass.start_utc);
        if(!orbit)continue;
        const auto phase=mission.correction(relay.norad,pass.start_utc).value_or(satellite::Adjustment{});
        const auto guard=edge_guard(*model,s.radius_miles);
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
            sample(point,s,relay,*orbit,phase,at,*model,scheduled,divider,Check::local_window);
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
