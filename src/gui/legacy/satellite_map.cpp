#include "satellite_map.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace datapump::gui::legacy_ui {
using namespace satellite;
double visibility_radius(double h,double minimum_deg) {
    if(!(std::isfinite(h)&&h>0&&minimum_deg>=0&&minimum_deg<90))return 0;
    constexpr double radius=6371.;
    const double angle=minimum_deg*std::numbers::pi/180.;
    // The angle at Earth's center between the subpoint and a receiver
    // at the specified elevation, on the same sphere drawn by the map.
    return std::max(0.,std::acos(radius*std::cos(angle)/(radius+h))-angle);
}

void SatelliteMap::update(double utc,Site site,double minimum_deg,std::span<const Location> positions,
                          const std::map<int,Orbit>& orbits,const std::map<int,Adjustment>& adjustments,
                          std::optional<std::size_t> selected) {
    // Radio updates run more frequently than a visible change on a world map.
    if(fresh_&&selected_==selected&&utc>=utc_&&utc-utc_<1.)return;
    utc_=utc;site_=site;minimum_deg_=minimum_deg;selected_=selected;
    pins_.clear();indices_.clear();
    for(const auto& item:positions) {
        const auto& m=catalog()[item.index];
        const auto id=m.norad;
        const bool active=selected==item.index;
        // Both AO-7 modes share one physical footprint. Keep the selected
        // one clickable, and allow either mode to be pinned from the list.
        if(selected&&catalog()[*selected].norad==id&&!active)continue;
        if(std::ranges::any_of(indices_,[id](auto i){return catalog()[i].norad==id;}))continue;
        const auto it=orbits.find(id);
        if(it==orbits.end())continue;
        const auto& orbit=it->second;
        const auto fit=adjustments.find(id);
        const auto& p=item.position;
        matrix_ui::MapSatellite pin{id==7530&&!active?"AO-7":std::string(m.name),
                                   p.latitude_deg,p.longitude_deg,p.altitude_km,
                                   item.compatible||active,active,-1,{}};
        pin.coverage_rad=visibility_radius(p.altitude_km,minimum_deg);
        pin.track=matrix_ui::future_track(utc,orbit.period_seconds(),[&](double when) {
            return adjusted_position(orbit,when,site,
                fit!=adjustments.end()&&fit->second.current(when)?fit->second:Adjustment{});
        });
        pins_.push_back(std::move(pin));indices_.push_back(item.index);
    }
    fresh_=true;++revision_;
}
bool SatelliteMap::reports(std::span<const MapPoint> points,std::uint64_t revision) {
    if(report_revision_==revision)return false;
    // Stations publishes visible reports only, newest first. Copy no
    // received text, and never mark a relay confirmed from a grid alone.
    report_revision_=revision;
    reports_.clear();
    for(const auto& p:points.first(std::min<std::size_t>(points.size(),256)))
        reports_.push_back({p.latitude,p.longitude,0});
    ++revision_;return true;
}
std::optional<std::size_t> SatelliteMap::target(unsigned x,unsigned y,unsigned w,unsigned h) const {
    const auto hit=matrix_ui::satellite_hit(pins_,x,y,w,h);
    if(!hit)return {};
    return indices_.at(*hit);
}
BitmapSource SatelliteMap::bitmap() const {
    return matrix_ui::satellite_map(pins_,site_,5,reports_);
}
std::string SatelliteMap::caption() const {
    return "Visibility ≥ "+std::to_string(int(minimum_deg_))+"° · "+std::to_string(reports_.size())+" Legacy reports";
}
}
