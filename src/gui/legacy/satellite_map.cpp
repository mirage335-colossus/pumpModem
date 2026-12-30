#include "satellite_map.hpp"
#include "../matrix/pointing.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace datapump::gui::legacy_ui {
using namespace satellite;
void SatelliteMap::update(double utc,Site site,double minimum_deg,std::span<const Location> positions,
                          const std::map<int,Orbit>& orbits,const std::map<int,Adjustment>& adjustments,
                          std::optional<std::size_t> selected,bool propagate,bool economy) {
    if(fresh_&&!unknown_&&selected_==selected&&utc==utc_)return;
    // The display-only view can reuse a sampled future arc between refreshes.
    // Keep the interval shorter than the first track segment on a LEO orbit.
    const bool reuse=economy&&fresh_&&!unknown_&&!propagate&&utc>=track_utc_&&utc-track_utc_<20.;
    auto old_indices=std::move(indices_);
    auto old_pins=std::move(pins_);
    auto old_norads=std::move(norads_);
    view_.observer=site;
    utc_=utc;site_=site;minimum_deg_=minimum_deg;selected_=selected;unknown_=false;
    pins_.clear();indices_.clear();norads_.clear();
    for(const auto& item:positions) {
        const Mode* mode=item.index<catalog().size()?&catalog()[item.index]:nullptr;
        const int id=item.norad?item.norad:mode?mode->norad:0;
        if(id<=0)continue;
        const auto label=item.name.empty()?(mode?std::string(mode->name):std::string("Satellite ")+std::to_string(id)):
            std::string(item.name);
        const bool active=selected==item.index;
        // Both AO-7 modes share one physical footprint. Keep the selected
        // one clickable, and allow either mode to be pinned from the list.
        if(selected&&*selected<catalog().size()&&catalog()[*selected].norad==id&&!active)continue;
        if(std::ranges::find(norads_,id)!=norads_.end())continue;
        if(!orbits.contains(id))continue;
        auto position=std::optional<Position>{item.position};
        if(propagate) {
            const auto fit=adjustments.find(id);
            position=adjusted_position(orbits.at(id),utc,site,
                fit!=adjustments.end()&&fit->second.current(utc)?fit->second:Adjustment{});
        }
        if(!position)continue;
        const auto& p=*position;
        matrix_ui::MapSatellite pin{id==7530&&!active?"AO-7":label,
                                   p.latitude_deg,p.longitude_deg,p.altitude_km,
                                   item.compatible||active,active,-1,{}};
        pin.coverage_rad=visibility_radius(p.altitude_km,minimum_deg);
        pins_.push_back(std::move(pin));indices_.push_back(item.index);norads_.push_back(id);
    }
    if(reuse&&indices_==old_indices&&norads_==old_norads&&old_pins.size()==pins_.size()) {
        for(std::size_t i=0;i<pins_.size();++i) {
            pins_[i].track=std::move(old_pins[i].track);
            if(!view_.sky&&!pins_[i].track.empty())
                pins_[i].track.front()={pins_[i].latitude_deg,pins_[i].longitude_deg,pins_[i].altitude_km*1000.};
        }
    } else sample_tracks(orbits,adjustments);
    fresh_=true;++revision_;
}
void SatelliteMap::update_unknown(double utc,Site site,double minimum_deg,
                                  const std::map<int,Orbit>& orbits,
                                  std::optional<std::size_t> selected) {
    if(fresh_&&unknown_&&selected_==selected&&utc==utc_&&site_==site&&minimum_deg_==minimum_deg)
        return;
    utc_=utc;site_=site;minimum_deg_=minimum_deg;selected_=selected;unknown_=true;
    pins_.clear();indices_.clear();norads_.clear();drag_.reset();
    if(std::isfinite(utc)&&utc>=0&&std::isfinite(minimum_deg)&&minimum_deg>=0&&minimum_deg<90&&
       std::isfinite(site.latitude_deg)&&std::abs(site.latitude_deg)<=90&&
       std::isfinite(site.longitude_deg)&&std::abs(site.longitude_deg)<=180&&
       std::isfinite(site.altitude_m)&&site.altitude_m>=-500&&site.altitude_m<=10000) {
        for(const auto& [local_id,orbit]:orbits) {
            if(local_id<=0)continue;
            const auto position=orbit.at(utc,site);
            if(!position)continue;
            const bool active=selected&&*selected==static_cast<std::size_t>(local_id);
            matrix_ui::MapSatellite pin{"Unknown #"+std::to_string(local_id),
                position->latitude_deg,position->longitude_deg,position->altitude_km,
                active,active,-1,{}};
            pin.coverage_rad=visibility_radius(position->altitude_km,minimum_deg);
            pins_.push_back(std::move(pin));
            indices_.push_back(static_cast<std::size_t>(local_id));
            norads_.push_back(local_id);
        }
    }
    sample_tracks(orbits,{});
    fresh_=true;++revision_;
}
void SatelliteMap::sample_tracks(const std::map<int,Orbit>& orbits,const std::map<int,Adjustment>& adjustments) {
    track_utc_=utc_;
    for(std::size_t i=0;i<pins_.size();++i) {
        const auto id=norads_[i];
        const auto found=orbits.find(id);
        if(found==orbits.end())continue;
        const auto& orbit=found->second;
        if(unknown_) {
            pins_[i].track=matrix_ui::future_track(utc_,orbit.period_seconds(),[&](double when) {
                return orbit.at(when,*site_);
            },view_);
            continue;
        }
        const auto fit=adjustments.find(id);
        pins_[i].track=matrix_ui::future_track(utc_,orbit.period_seconds(),[&](double when) {
            return adjusted_position(orbit,when,*site_,
                fit!=adjustments.end()&&fit->second.current(when)?fit->second:Adjustment{});
        },view_);
    }
}
void SatelliteMap::set_view(std::string_view id,Site home,const std::map<int,Orbit>& orbits,
                              const std::map<int,Adjustment>& adjustments) {
    view_.projection(id);
    view_.observer=home;
    if(view_.globe&&!oriented_) {
        view_.latitude_deg=home.latitude_deg;view_.longitude_deg=home.longitude_deg;
        oriented_=true;
    }
    // Resample the displayed arc without changing radio tuning.
    if(fresh_)sample_tracks(orbits,adjustments);
    drag_.reset();++revision_;
}
void SatelliteMap::rotate(std::string_view direction,Site home) {
    if(view_.sky) {
        view_=matrix_ui::Pointing::facing(view_,pins_);
        view_.rotate_sky(direction);
    }
    else if(direction=="home") {view_.latitude_deg=home.latitude_deg;view_.longitude_deg=home.longitude_deg;}
    else if(direction=="east")view_.longitude_deg+=30;
    else if(direction=="west")view_.longitude_deg-=30;
    else if(direction=="north")view_.latitude_deg+=20;
    else if(direction=="south")view_.latitude_deg-=20;
    else if(direction=="opposite"){view_.longitude_deg+=180;view_.latitude_deg=-view_.latitude_deg;}
    view_.latitude_deg=std::clamp(view_.latitude_deg,-90.,90.);
    view_.longitude_deg=std::remainder(view_.longitude_deg,360.);
    drag_.reset();++revision_;
}
void SatelliteMap::set_reception(std::optional<matrix_ui::MapReception> reception) {
    const bool same=(!reception_&&!reception)||(reception_&&reception&&
        reception_->center==reception->center&&reception_->radius_miles==reception->radius_miles);
    if(same)return;
    reception_=std::move(reception);
    invalidate();
    ++revision_;
}
bool SatelliteMap::drag(unsigned x,unsigned y,unsigned w,unsigned h,std::uint64_t revision,bool motion,bool expanded) {
    if(!motion)drag_.reset();
    if(!view_.rotatable()||x>=w||y>=h||w>16384||h>16384)return false;
    if(!motion) {
        const matrix_ui::SatelliteGlobe camera(w,h,view_,pins_);
        // Remember the painted pin on press. A release after another orbit
        // update cannot select a different station under the same pointer.
        drag_=Drag{x,y,w,h,expanded,false,matrix_ui::Pointing::facing(view_,pins_,w,h),view_.sky?matrix_ui::Pointing::drag_step(w,h):90./std::max(1.,camera.surface.radius),
                   fresh(revision)?hit(x,y,w,h,expanded):std::nullopt};
        return false;
    }
    if(!drag_||drag_->w!=w||drag_->h!=h||drag_->expanded!=expanded)return false;
    drag_->moved=true;
    const auto& d=*drag_;
    view_.drag_from(d.start,double(x)-d.x,double(y)-d.y,d.degrees_per_pixel);
    ++revision_;return true;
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
std::optional<std::size_t> SatelliteMap::hit(unsigned x,unsigned y,unsigned w,unsigned h,bool expanded) const {
    const auto hit=matrix_ui::satellite_hit(pins_,x,y,w,h,expanded,view_);
    if(!hit)return {};
    return indices_.at(*hit);
}
std::optional<std::size_t> SatelliteMap::target(unsigned x,unsigned y,unsigned w,unsigned h,bool expanded) {
    const auto candidate=hit(x,y,w,h,expanded);
    if(view_.rotatable()&&drag_) {
        const auto d=*drag_;
        drag_.reset();
        if(d.moved||x!=d.x||y!=d.y||w!=d.w||h!=d.h||d.expanded!=expanded||candidate!=d.target)return {};
    }
    return candidate;
}
std::optional<Site> SatelliteMap::location(unsigned x,unsigned y,unsigned w,unsigned h,bool expanded) const {
    return matrix_ui::satellite_site(x,y,w,h,expanded,view_,pins_);
}
BitmapSource SatelliteMap::bitmap(bool expanded,unsigned radius_miles) const {
    return matrix_ui::satellite_map(pins_,site_,radius_miles,reports_,expanded,reception_,view_,utc_);
}
std::string SatelliteMap::caption() const {
    if(view_.sky)return "Planetarium · Self · true azimuth and elevation · drag to rotate";
    const auto camera=view_.globe?"3D globe · ":std::string{};
    return camera+"Visibility ≥ "+std::to_string(int(minimum_deg_))+"° · "+std::to_string(reports_.size())+" Legacy reports";
}
}
