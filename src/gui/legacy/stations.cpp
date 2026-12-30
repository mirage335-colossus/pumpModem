#include "stations.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/received_text.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace datapump::gui::legacy_ui {
namespace {
using F=ui::Field;
constexpr std::array sources{F::legacy_map_ft,F::legacy_map_psk,F::legacy_map_olivia,
    F::legacy_map_morse,F::legacy_map_contestia};
std::string utc_now() {
    using namespace std::chrono;
    const auto now=floor<seconds>(virtual_radio::now());
    const hh_mm_ss time(now-floor<days>(now));
    char out[16]{};
    std::snprintf(out,sizeof out,"%02d:%02d:%02d",int(time.hours().count()),
        int(time.minutes().count()),int(time.seconds().count()));
    return out;
}
std::string position(const Qth& qth) {
    char out[56]{};
    std::snprintf(out,sizeof out,"%.5f %c  %.5f %c",std::abs(qth.latitude),
        qth.latitude<0?'S':'N',std::abs(qth.longitude),qth.longitude<0?'W':'E');
    return out;
}
}
F Stations::source(legacy::Mode mode) {
    if(legacy::is_ft(mode))return F::legacy_map_ft;
    if(mode==legacy::Mode::morse)return F::legacy_map_morse;
    if(legacy::is_olivia(mode))return F::legacy_map_olivia;
    if(legacy::is_contestia(mode))return F::legacy_map_contestia;
    return F::legacy_map_psk;
}
Stations::Stations(Fields& fields):fields_(fields) {
    for(const auto id:sources)field(id).checked=true;
    publish();
}
void Stations::receive(legacy::Config config,std::string_view text,std::string_view key,std::string_view filename) {
    if(!field(source(config.mode)).checked||!std::isfinite(config.carrier_hz))return;
    // Normally one line. A verified signed message can contain several.
    while(!text.empty()) {
        const auto end=text.find_first_of("\r\n");
        auto qth=parse_qth(config.mode,text.substr(0,end));
        if(qth) {
            // The tuned and spectral receivers can both report a transmission.
            // Do not let an unverified repeat change a verified observation.
            const auto same=[&](const Report& other) {
                return other.config.mode==config.mode&&std::abs(other.config.carrier_hz-config.carrier_hz)<8&&
                    other.qth.latitude==qth->latitude&&other.qth.longitude==qth->longitude&&
                    other.qth.callsign==qth->callsign&&other.qth.locator==qth->locator&&
                    (key.empty()||other.key.empty()||other.key==key);
            };
            const auto existing=std::ranges::find_if(reports_,same);
            std::string id;
            if(existing==reports_.end()||existing->key.empty()||!key.empty()) {
                if(existing!=reports_.end()) {id=existing->id;reports_.erase(existing);}
                else id=std::to_string(++next_id_);
                reports_.push_front({std::move(*qth),config,std::move(id),utc_now(),std::string(key),received_row_text(filename)});
                if(reports_.size()>256)reports_.pop_back();
                dirty_=true;
            }
        }
        if(end==std::string_view::npos)break;
        text.remove_prefix(end+1);
    }
}
bool Stations::visible(const Report& report) const {
    return field(source(report.config.mode)).checked&&(!blocked_||!report.key.empty());
}
void Stations::clear() {reports_.clear();selected_.clear();dirty_=true;}
bool Stations::toggle(F id,bool value) {
    if(std::ranges::find(sources,id)==sources.end())return false;
    field(id).checked=value;dirty_=true;return true;
}
void Stations::block_unsigned(bool value) {blocked_=value;dirty_=true;}
bool Stations::select(std::string_view id) {
    if(std::ranges::none_of(reports_,[&](const auto& r){return r.id==id&&visible(r);}))return false;
    selected_=id;dirty_=true;return true;
}
bool Stations::click(unsigned x,unsigned y,unsigned width,unsigned height,std::uint64_t revision) {
    if(revision!=revision_||dirty_||!width||!height||x>=width||y>=height||width>16384||height>16384)return false;
    const auto index=map_hit(points_,x,y,width,height);
    const auto& list=field(F::legacy_map_list);
    return index&&*index<list.records.size()&&select(list.records[*index].id);
}
std::string Stations::caption() const {
    if(blocked_&&points_.empty())return "Block Unsigned is on. FT, Contestia and Morse reports are hidden.";
    if(points_.empty())return "Listening for FT grid squares and QTH reports";
    return std::to_string(points_.size())+(points_.size()==1?" report":" reports")+
        "  ·  Signed in blue with white outline  ·  Unsigned in orange";
}
bool Stations::publish() {
    if(!dirty_)return false;
    dirty_=false;++revision_;
    auto& list=field(F::legacy_map_list);list.records.clear();list.selected.clear();points_.clear();
    auto& detail=field(F::legacy_map_detail);
    detail.text=blocked_?"Block Unsigned is on. Only authenticated reports are visible.":
        "Select a marker or a report.\nListening for FT grids, QTH FN42 or QTH 42.5N 71.2W.";
    const Report* selected=nullptr;
    for(const auto& r:reports_)if(visible(r)) {
        if(!selected||r.id==selected_)selected=&r;
        const auto name=r.qth.callsign.empty()?"QTH":r.qth.callsign;
        const auto location=r.qth.locator.empty()?position(r.qth):r.qth.locator;
        const auto mode=std::string(legacy::mode_name(r.config.mode));
        const std::string label=r.utc.substr(0,5)+" UTC   "+name+"   "+mode+"   "+location+(r.key.empty()?"":"   Signed");
        ui::Record row;row.id=r.id;row.activatable=false;
        row.cells.push_back({label,6,0,-12,28,13,ui::TextTone::normal});
        list.records.push_back(std::move(row));
        points_.push_back({r.qth.latitude,r.qth.longitude,!r.key.empty(),false});
    }
    if(selected) {
        const auto& r=*selected;
        list.selected=r.id;
        for(std::size_t i=0;i<points_.size();++i)points_[i].selected=list.records[i].id==r.id;
        detail.text=(r.qth.callsign.empty()?"Reported QTH":r.qth.callsign)+"   "+r.utc+" UTC\n"+
            std::string(legacy::mode_name(r.config.mode))+(r.config.historical_search?" deep":"")+"   "+
            std::to_string(std::lround(r.config.carrier_hz))+" Hz\n"+
            (r.qth.locator.empty()?"":r.qth.locator+" center   ")+position(r.qth)+"\n"+
            (r.key.empty()?"Unsigned":"Signed by "+r.filename);
    } else selected_.clear();
    return true;
}
}
