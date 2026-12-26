#include "satellite_panel.hpp"
#include "../satellite_ft_activity.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/station_time.hpp"
#include "datapump/tunnel/mission.hpp"

#include <algorithm>
#include <cmath>

namespace datapump::gui::legacy_ui {
using namespace satellite;
namespace {
constexpr double day=SatelliteTimeline::ahead;
constexpr double forecast_refresh=600.;

std::string interval(int seconds) {
    // Keep units on the values when the heading has scrolled out of view.
    if(seconds<60)return std::to_string(seconds)+"s";
    const bool hours=seconds>=3600;
    const int ticks=hours?(seconds+59)/60:seconds;
    return std::to_string(ticks/60)+(hours?"h":"m")+(ticks%60<10?"0":"")+
           std::to_string(ticks%60)+(hours?"m":"s");
}
std::string local_start(Site site,double utc) {
    // Keep MM-DD and the zone at rise (a forecast can span a DST change).
    const auto stamp=station_time(site,utc);
    if(stamp.size()<21)return "Unavailable";
    const auto zone=stamp.substr(20,stamp.find(' ',20)-20);
    return stamp.substr(5,zone.size()>3?11:14)+" "+zone;
}
enum class PassLayout { legacy, below_map, beside_map };
constexpr int uncertainty_column=570;

ui::Record columns(std::string id,std::string satellite,std::string start,std::string peak,
                   std::string span,std::string until,ui::TextTone tone,bool header,PassLayout layout,
                   FtActivity ft) {
    const auto rating_tone=header?ui::TextTone::normal:ui::TextTone::data;
    // The narrowest viewer is 420 px including the scrollbar. Keep the
    // rating beside the name, and put the measured rate on line two.
    if(layout==PassLayout::below_map)return {std::move(id),{
        {std::move(satellite),8,10,100,22,13,tone,header},
        {std::move(start),250,10,150,22,13,tone,header},
        {std::move(peak),404,10,40,22,13,tone,header},
        {std::move(span),448,10,56,22,13,tone,header},
        {std::move(until),508,10,56,22,13,tone,header},
        {std::string(ft.rating),110,10,78,22,13,rating_tone,true},
        {std::string(ft.contacts_per_run),190,10,56,22,13,tone,header}},!header};
    const int height=header?40:20;
    ui::Record row{std::move(id),{
        {std::move(satellite),4,0,81,height,12,tone,header},
        {std::move(start),147,0,130,height,12,tone,header},
        {std::move(peak),278,0,31,height,12,tone,header},
        {std::move(span),310,0,45,height,12,tone,header},
        {std::move(until),356,0,44,height,12,tone,header},
        {std::string(ft.rating),86,0,60,height,12,rating_tone,true}},!header};
    if(!header&&!ft.contacts_per_run.empty()) {
        const bool side=layout==PassLayout::beside_map;
        row.cells.push_back({std::string(ft.contacts_per_run)+"/run",side?4:409,side?19:0,54,20,12});
    }
    return row;
}

}

std::optional<Recovery::Spread> SatellitePanel::measured_spread(const Predictions& data,const Orbit& orbit,double now,
                                               Adjustment fit) {
    if(fit==Adjustment{}||!fit.current(now)||!data.site)return {};
    const auto history=data.observations.find(orbit.norad());
    if(history==data.observations.end())return {};
    // AO-7's two modes have different oscillators. Never join their RF
    // arcs to get an extra vote for the same physical pass.
    for(const auto& mode:catalog())if(mode.norad==orbit.norad()&&direct_carrier(mode)) {
        Recovery evidence;
        for(const auto& s:history->second)
            if(s.beacon_hz==mode.beacon_hz&&s.utc<=now)
                evidence.seed(orbit,*data.site,s.beacon_hz,s.utc,s.received_rf_hz);
        if(auto support=evidence.spread(orbit,fit,data.radius_miles))return support;
    }
    return {};
}

namespace {
double reference_rf(const Mode& mode,bool beacon) {
    return beacon&&mode.selected_beacon_hz()?mode.selected_beacon_hz():mode.downlink_hz;
}

void annotate(ui::Record& row,double rf,PassUncertainty estimate,bool now,bool observed,
              PassLayout layout=PassLayout::legacy,bool show_rate=false) {
    const bool wide=layout==PassLayout::below_map;
    const bool side=layout==PassLayout::beside_map;
    std::string text="Start ";
    if(estimate.start_seconds) {
        const auto ticks=std::max(1L,std::lround(std::ceil(*estimate.start_seconds*10)));
        text+="±"+std::to_string(ticks/10)+"."+std::to_string(ticks%10)+"s";
    } else text+="—";
    text+=" · Doppler ";
    if(estimate.rate_km_s) {
        const double hz=*estimate.rate_km_s*rf/299792.458;
        text+="±"+std::to_string(std::max(1L,std::lround(std::ceil(hz))))+" Hz";
        text+=now?" now":" peak";
        // The sidebar has room for the combined uncertainty and source.
        // Leave the component breakdown to the wider lists.
        if(!side&&estimate.orbit_rate_km_s&&estimate.site_rate_km_s) {
            const auto component=[&](double rate) {
                return std::max(0L,std::lround(std::ceil(std::abs(rate)*rf/299792.458)));
            };
            text+=" · orbit "+std::to_string(component(*estimate.orbit_rate_km_s))+" site "+
                  std::to_string(component(*estimate.site_rate_km_s));
        }
    } else text+="—";
    if(estimate.rate_km_s||estimate.start_seconds) {
        if(side)text+=estimate.historical?"  hist. ":"  est. ";
        else text+=estimate.historical?" · hist. ":" · est. ";
        switch(estimate.source) {
        case PassUncertainty::elements:text+=observed?"Local fit":"TLE";break;
        case PassUncertainty::corrected:text+="Fit (age)";break;
        case PassUncertainty::measured:text+="Fit";break;
        case PassUncertainty::mixed:text+="Fit/TLE";break;
        }
    }
    row.cells.push_back({std::move(text),wide?uncertainty_column:side&&show_rate?60:5,wide?10:19,-2,20,12,ui::TextTone::muted});
}
}

std::optional<std::size_t> SatellitePanel::forecast_mode(int norad) const {
    const auto& target=f(F::legacy_sat_target).selected;
    // The map includes preview-only spacecraft. Only an explicit filter
    // should restrict the forecast to the current radio operation and pin.
    for(const auto& item:map_positions_) {
        if(item.norad!=norad)continue;
        if(!screensaver_&&catalog()[item.index].geostationary()!=(f(F::legacy_sat_orbit).selected=="geo"))continue;
        if(!match_radio()||(item.compatible&&(target=="auto"||target==std::to_string(item.index))))
            return item.index;
    }
    return {};
}

void SatellitePanel::annotate_satellites() {
    auto& rows=f(F::legacy_sat_list).records;
    const bool beacon=f(F::legacy_sat_operation).selected=="beacon";
    for(std::size_t i=0;i<rows.size();++i) {
        const auto& mode=catalog()[i];
        const int id=mode.norad;
        const bool observed=orbits_.contains(id)&&!orbits_.at(id).published();
        const auto window=std::ranges::find_if(forecast_->windows,[&](const auto& w) {
            return w.norad==id&&w.pass.end_utc>map_now_&&w.pass.start_utc<=map_now_+day;
        });
        if(window!=forecast_->windows.end()) {
            annotate(rows[i],reference_rf(mode,beacon),window->uncertainty,window->pass.continuous,observed);
            continue;
        }
        PassUncertainty fallback;
        if(const auto orbit=orbits_.find(id);orbit!=orbits_.end()) {
            auto model=orbit->second;
            auto correction=tracking_fit(id,map_now_);
            if(f(F::legacy_sat_operation).selected=="maintain")
                std::tie(model,correction)=survey_.reception(predictions_,orbit->second,map_now_);
            const auto spread=forecast_->spreads.find(id);
            fallback=pass_uncertainty(model,site_,map_now_,{},map_minimum_,predictions_.radius_miles,
                correction,
                spread==forecast_->spreads.end()?std::nullopt:std::optional{spread->second});
        }
        annotate(rows[i],reference_rf(mode,beacon),fallback,true,observed);
    }
}

void SatellitePanel::update_passes() {
    // Calculate once per physical orbit. Keep enough extra time to serve
    // a rolling 24-hour window between refreshes, including an ongoing pass.
    // Reloading the site/elements or dropping a receiver fit clears this cache.
    const double now=map_now_;
    if(!forecast_||now<forecast_->from||now>=forecast_->refresh||map_minimum_!=forecast_->minimum) {
        Forecast next{now,map_minimum_,now+forecast_refresh,{},{}};
        for(const auto& [id,orbit]:orbits_) {
            auto correction=tracking_fit(id,map_now_);
            auto forecast_orbit=orbit;
            if(f(F::legacy_sat_operation).selected=="maintain")
                std::tie(forecast_orbit,correction)=survey_.reception(predictions_,orbit,now);
            if(correction.current(now))next.refresh=std::min(next.refresh,correction.reference_utc+Adjustment::lifetime);
            const auto spread=measured_spread(predictions_,forecast_orbit,now,correction);
            if(spread)next.spreads.emplace(id,*spread);
            const auto first=next.windows.size();
            for(const auto& p:predict_passes(forecast_orbit,site_,now,day+forecast_refresh,correction,map_minimum_)) {
                // The planner splits at fit expiry to keep one model per
                // transmission. Two touching, visible pieces are one pass
                // in the list. Keep the higher of the two independent peaks.
                if(!next.windows.empty()&&next.windows.back().norad==id&&
                   p.start_utc==correction.reference_utc+Adjustment::lifetime) {
                    auto& prior=next.windows.back().pass;
                    if(prior.end_utc==std::nextafter(p.start_utc,now)) {
                        prior.end_utc=p.end_utc;
                        if(p.peak_elevation_deg>prior.peak_elevation_deg) {
                            prior.peak_utc=p.peak_utc;
                            prior.peak_elevation_deg=p.peak_elevation_deg;
                        }
                        continue;
                    }
                }
                const auto key="pass-"+std::to_string(id)+"-"+
                    (p.continuous?"continuous":std::to_string(std::llround(p.start_utc)));
                next.windows.push_back({id,p,key,{}});
            }
            for(auto i=first;i<next.windows.size();++i) {
                auto& w=next.windows[i];
                w.uncertainty=pass_uncertainty(forecast_orbit,site_,now,w.pass,map_minimum_,
                                               predictions_.radius_miles,correction,spread);
            }
        }
        std::ranges::sort(next.windows,{},[](const Window& w){return w.pass.start_utc;});
        forecast_=std::move(next);
    }
    if(tab_!=ui::Command::legacy_sat_passes&&!pass_focus_)return;

    const bool grouped=group_pass_modes();
    const auto& modes=catalog();
    auto& list=f(F::legacy_sat_passes);
    auto& rows=list.records;
    rows.clear();
    const auto note=[&](std::string id,std::string message,ui::TextTone tone) {
        rows.push_back({std::move(id),{{std::move(message),4,0,-2,24,12,tone}},false});
    };
    bool available=false,stale=false;
    for(const auto& [id,orbit]:orbits_)if(forecast_mode(id)) {
        available=true;
        if(orbit.published()&&std::abs(now-orbit.epoch_utc())>7*day)stale=true;
    }
    if(stale)note("old-elements","TLE over 7 days from epoch · check predictions",ui::TextTone::caution);
    const auto layout=!screensaver_?PassLayout::legacy:
        f(F::legacy_sat_projection).selected=="flat"?PassLayout::below_map:PassLayout::beside_map;
    const bool wide=layout==PassLayout::below_map;
    rows.push_back(columns("head","Satellite","Start · next 24 h","Peak","Length","Wait",
        ui::TextTone::normal,true,layout,{wide?"FT rating":"Rating","FT/run"}));
    if(wide)rows.back().cells.push_back({"Estimated uncertainty",uncertainty_column,10,-2,22,13,ui::TextTone::normal,true});
    const auto headings=rows.size();
    for(const auto& w:forecast_->windows) {
        const auto& pass=w.pass;
        if(pass.end_utc<=now||pass.start_utc>now+day)continue;
        const auto index=forecast_mode(w.norad);
        if(!index)continue;
        const bool underway=pass.start_utc<=now;
        const auto location=std::ranges::find(map_positions_,*index,&SatelliteMap::Location::index);
        const bool tunnel_only=*index>=modes.size();
        auto name=location!=map_positions_.end()&&!location->name.empty()?std::string(location->name):
            tunnel_only?"Tunnel relay "+std::to_string(w.norad):std::string(modes[*index].name);
        auto tone=underway?ui::TextTone::positive:ui::TextTone::normal;
        if(w.norad==7530&&!tunnel_only) {
            // Both modes share one pass. Darkness at culmination does not
            // imply that the entire pass is in eclipse.
            if(grouped)name="AO-7";
            auto model=orbits_.at(w.norad);
            auto correction=tracking_fit(w.norad,pass.peak_utc);
            if(f(F::legacy_sat_operation).selected=="maintain")
                std::tie(model,correction)=survey_.reception(predictions_,model,pass.peak_utc);
            const auto p=adjusted_position(model,pass.peak_utc,site_,correction);
            if(p&&sunlight_fraction(*p,pass.peak_utc)==0) {
                name+=" dark";tone=ui::TextTone::caution;
            }
        }
        if(list.selected==w.id)pass_focus_=index;
        const auto ft=public_ft_activity(w.norad);
        rows.push_back(columns(w.id,name,pass.continuous?"Continuous":local_start(site_,pass.start_utc),
            std::to_string(std::lround(pass.peak_elevation_deg))+"°",
            pass.continuous?"24h+":interval(std::lround(pass.end_utc-pass.start_utc)),
            underway?"Now":interval(std::ceil(pass.start_utc-now)),tone,false,layout,ft));
        const bool beacon=f(F::legacy_sat_operation).selected=="beacon";
        double rf=tunnel_only?0.:reference_rf(modes[*index],beacon);
        if(tunnel_only) {
            const auto relay=std::ranges::find(tunnel::relays(),w.norad,&tunnel::Relay::norad);
            if(relay!=tunnel::relays().end())rf=relay->downlink_hz;
        }
        // Grouped passes collapse AO-7 A and B. Quote the larger RX
        // uncertainties instead of implicitly assuming the 10 m mode.
        if(grouped&&w.norad==7530)for(const auto& location:map_positions_)
            if(location.index<modes.size()&&(!match_radio()||location.compatible)&&modes[location.index].norad==w.norad)
                rf=std::max(rf,reference_rf(modes[location.index],beacon));
        annotate(rows.back(),rf,w.uncertainty,pass.continuous,!orbits_.at(w.norad).published(),
                 layout,!ft.contacts_per_run.empty());
    }
    if(rows.size()==headings) {
        if(!available)
            note("no-orbit","No compatible orbit · check local predictions",ui::TextTone::caution);
        else note("no-pass","No pass above "+std::to_string(int(map_minimum_))+"° in the next 24 h",ui::TextTone::muted);
    }
    if(pass_focus_&&std::ranges::find(rows,list.selected,&ui::Record::id)==rows.end()) {
        list.selected.clear();
        pass_focus_.reset();
        map_time_.follow();
    }
}

bool SatellitePanel::preview_pass(std::string_view id) {
    auto& list=f(F::legacy_sat_passes);
    if(!list.visible||!forecast_||!map_.fresh(map_.revision()))return false;
    const auto row=std::ranges::find(list.records,id,&ui::Record::id);
    if(row==list.records.end()||!row->enabled)return false;
    const auto w=std::ranges::find(forecast_->windows,id,&Window::id);
    if(w==forecast_->windows.end())return false;
    const auto index=forecast_mode(w->norad);
    if(!index)return false;
    // Peak may already be behind us or just beyond the right edge. The
    // nearest visible instant is preferable to advancing receiver time.
    const double dt=w->pass.continuous?0.:std::clamp(w->pass.peak_utc-map_now_,0.,day);
    map_time_.seek(static_cast<int>(std::lround(dt)),false);
    f(F::legacy_sat_history).scroll=map_time_.scroll();
    pass_focus_=index;
    list.selected=w->id;
    render_map();
    return true;
}
}
