#include "satellite_panel.hpp"
#include "datapump/satellite/illumination.hpp"
#include "datapump/satellite/station_time.hpp"

#include <algorithm>
#include <cmath>

namespace datapump::gui::legacy_ui {
using namespace satellite;
namespace {
constexpr double day=SatelliteTimeline::ahead;
constexpr double forecast_refresh=600.;

std::string interval(int ticks) {
    return std::to_string(ticks/60)+":"+(ticks%60<10?"0":"")+std::to_string(ticks%60);
}
std::string local_start(Site site,double utc) {
    // Keep MM-DD and the zone at rise (a forecast can span a DST change).
    const auto stamp=station_time(site,utc);
    if(stamp.size()<21)return "Unavailable";
    return stamp.substr(5,11)+" "+stamp.substr(20,stamp.find(' ',20)-20);
}
ui::Record columns(std::string id,std::string satellite,std::string start,std::string peak,
                   std::string span,std::string until,ui::TextTone tone,bool header=false) {
    return {std::move(id),{
        {std::move(satellite),4,0,81,24,12,tone,header},
        {std::move(start),86,0,122,24,12,tone,header},
        {std::move(peak),210,0,40,24,12,tone,header},
        {std::move(span),251,0,44,24,12,tone,header},
        {std::move(until),297,0,-1,24,12,tone,header}},!header};
}
}

void SatellitePanel::update_passes() {
    if(tab_!=ui::Command::legacy_sat_passes)return;
    // Calculate once per physical orbit. Keep enough extra time to serve
    // a rolling 24-hour window between refreshes, including an ongoing pass.
    // Reloading the site/elements or dropping a receiver fit clears this cache.
    const double now=map_now_;
    if(!forecast_||now<forecast_->from||now>=forecast_->from+forecast_refresh||map_minimum_!=forecast_->minimum) {
        Forecast next{now,map_minimum_,{}};
        for(const auto& [id,orbit]:orbits_) {
            const auto fit=predictions_.adjustments.find(id);
            const auto correction=fit==predictions_.adjustments.end()?Adjustment{}:fit->second;
            for(const auto& p:predict_passes(orbit,site_,now,day+forecast_refresh,correction,map_minimum_)) {
                const auto key="pass-"+std::to_string(id)+"-"+
                    (p.continuous?"continuous":std::to_string(std::llround(p.start_utc)));
                next.windows.push_back({id,p,key});
            }
        }
        std::ranges::sort(next.windows,{},[](const Window& w){return w.pass.start_utc;});
        forecast_=std::move(next);
    }

    const auto& target=f(F::legacy_sat_target).selected;
    const bool automatic=target=="auto";
    const auto& modes=catalog();
    const auto eligible=[&](const SatelliteMap::Location& item) {
        return item.compatible&&(automatic||target==std::to_string(item.index));
    };
    auto& list=f(F::legacy_sat_passes);
    auto& rows=list.records;
    rows.clear();
    const auto note=[&](std::string id,std::string message,ui::TextTone tone) {
        rows.push_back({std::move(id),{{std::move(message),4,0,-2,24,12,tone}},false});
    };
    if(std::ranges::any_of(map_positions_,[&](const auto& item) {
        return eligible(item)&&std::abs(now-orbits_.at(modes[item.index].norad).epoch_utc())>7*day;
    }))note("old-elements","TLE over 7 days from epoch · check predictions",ui::TextTone::caution);
    rows.push_back(columns("head","Satellite","Start · local","Peak","mm:ss","In h:m",ui::TextTone::normal,true));
    const auto headings=rows.size();
    for(const auto& w:forecast_->windows) {
        const auto& pass=w.pass;
        if(pass.end_utc<=now||pass.start_utc>now+day)continue;
        const auto it=std::ranges::find_if(map_positions_,[&](const auto& item) {
            return modes[item.index].norad==w.norad&&eligible(item);
        });
        if(it==map_positions_.end())continue;
        const bool underway=pass.start_utc<=now;
        auto name=std::string(modes[it->index].name);
        auto tone=underway?ui::TextTone::positive:ui::TextTone::normal;
        if(w.norad==7530) {
            // Both modes share one pass. Darkness at culmination does not
            // imply that the entire pass is in eclipse.
            if(automatic)name="AO-7";
            const auto fit=predictions_.adjustments.find(w.norad);
            const auto p=adjusted_position(orbits_.at(w.norad),pass.peak_utc,site_,
                fit!=predictions_.adjustments.end()&&fit->second.current(pass.peak_utc)?fit->second:Adjustment{});
            if(p&&sunlight_fraction(*p,pass.peak_utc)==0) {
                name+=" dark";tone=ui::TextTone::caution;
            }
        }
        rows.push_back(columns(w.id,name,pass.continuous?"Continuous":local_start(site_,pass.start_utc),
            std::to_string(std::lround(pass.peak_elevation_deg))+"°",
            pass.continuous?"24h+":interval(std::lround(pass.end_utc-pass.start_utc)),
            underway?"Now":interval(std::ceil((pass.start_utc-now)/60.)),tone));
    }
    if(rows.size()==headings) {
        if(std::ranges::none_of(map_positions_,eligible))
            note("no-orbit","No compatible orbit · check local predictions",ui::TextTone::caution);
        else note("no-pass","No pass above "+std::to_string(int(map_minimum_))+"° in the next 24 h",ui::TextTone::muted);
    }
    if(std::ranges::find(rows,list.selected,&ui::Record::id)==rows.end())list.selected.clear();
}

bool SatellitePanel::preview_pass(std::string_view id) {
    auto& list=f(F::legacy_sat_passes);
    if(!list.visible||!forecast_||!map_.fresh(map_.revision()))return false;
    const auto row=std::ranges::find(list.records,id,&ui::Record::id);
    if(row==list.records.end()||!row->enabled)return false;
    const auto w=std::ranges::find(forecast_->windows,id,&Window::id);
    if(w==forecast_->windows.end())return false;
    // Peak may already be behind us or just beyond the right edge. The
    // nearest visible instant is preferable to advancing receiver time.
    const double dt=w->pass.continuous?0.:std::clamp(w->pass.peak_utc-map_now_,0.,day);
    seek_map(static_cast<int>(std::lround(dt)),false);
    list.selected=w->id;
    return true;
}
}
