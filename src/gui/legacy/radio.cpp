#include "radio.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

namespace datapump::gui::legacy_ui {
namespace {
using F=ui::Field;
std::string mhz(double hz) {
    char text[48];
    std::snprintf(text,sizeof text,"%.6f",hz*1e-6);
    return std::string(text)+" MHz";
}
std::string dial_label(std::uint64_t hz) {
    auto fraction=std::to_string(1000000+hz%1000000).substr(1);
    while(!fraction.empty()&&fraction.back()=='0')fraction.pop_back();
    return std::to_string(hz/1000000)+(fraction.empty()?"":"."+fraction)+" MHz";
}
std::string station_name(const legacy::Frequency& entry) {
    // The dial is shown separately. Station labels often include the RF
    // carrier, which can differ from the dial by the USB audio offset.
    std::string name(entry.label);
    for(const std::string_view unit:{" MHz"," kHz"}) {
        const auto at=name.find(unit);
        if(at==std::string::npos)continue;
        auto first=at;
        while(first>0&&((name[first-1]>='0'&&name[first-1]<='9')||name[first-1]=='.'))--first;
        if(first==at)continue;
        if(first>0&&name[first-1]==' ')--first;
        name.erase(first,at+unit.size()-first);
        if(!name.empty()&&name.front()==' ')name.erase(0,1);
        break;
    }
    if(name=="activity")name=std::string(entry.group)+" activity";
    return name;
}
std::optional<std::uint64_t> value(std::string_view s) {
    std::uint64_t hz=0;
    const auto result=std::from_chars(s.data(),s.data()+s.size(),hz);
    if(s.empty()||result.ec!=std::errc{}||result.ptr!=s.data()+s.size()||hz>100000000000ULL)return {};
    return hz;
}
bool in_range(std::uint64_t hz) {
    return (hz>=30000&&hz<200000000)||(hz>=400000000&&hz<=470000000);
}
bool scan_supported(const legacy::Frequency& entry) {
    // QO-100 needs a configured converter chain and attended full-duplex
    // monitoring. Keep it outside unattended frequency scans.
    if(entry.satellite_norad==43700)return false;
    // WSPR has a receive-only decoder. Time and LowFER reference rows
    // describe different receivers and cannot join this modem scan.
    if(entry.group=="WSPR")return true;
    return entry.profile&&(entry.group=="FT4"||entry.group=="FT8"||entry.group=="PSK31"||
                           entry.group=="Olivia"||entry.group=="Contestia");
}
bool in_group(const legacy::Frequency& entry,std::string_view group) {
    if(group=="All")return scan_supported(entry);
    if(group=="FT4 satellite"||group=="FT8 satellite")
        return entry.satellite_norad>0&&entry.group==(group=="FT4 satellite"?"FT4":"FT8");
    return entry.group==group;
}
}
RadioPanel::RadioPanel(Fields& fields):fields_(fields) {
    auto& group=field(F::legacy_frequency_group);
    for(auto id:{"PSK31","Olivia","Contestia","WSPR","FT8","FT4","FT4 satellite","FT8 satellite","Time","LowFER","All"})group.options.push_back({id,id});
    group.selected="PSK31";
    auto& side=field(F::legacy_sideband);
    for(auto id:{"USB","LSB","AM","FM"})side.options.push_back({id,id});
    side.selected="USB";
    auto& time=field(F::legacy_time_preset);
    time.options={{"auto","Current dial"}};
    time.selected="auto";
    std::size_t time_index=0;
    for(const auto& entry:legacy::frequencies()) {
        ++time_index;
        if(entry.group=="Time") {
            std::string label(entry.label);
            if(!entry.label.ends_with(entry.radio_mode))label+=" · "+std::string(entry.radio_mode);
            time.options.push_back({std::to_string(time_index),std::move(label)});
        }
    }
    auto& shift=field(F::legacy_shift_oscillator);
    shift.options={{"0","Off · audio only"},{"custom","Custom dial"}};
    shift.selected="0";field(F::legacy_dial).text="0";
    // A dial can serve several modes or stations. Keep one selectable
    // numeric value while retaining the names that explain the frequency.
    std::map<std::uint64_t,std::vector<std::string>> dials{
        {30000000,{"HF"}},{50000000,{"VHF"}},
        {144000000,{"VHF"}},{430000000,{"UHF"}}};
    for(const auto& entry:legacy::frequencies())if(in_range(entry.dial_hz)) {
        auto& names=dials[entry.dial_hz];
        auto name=station_name(entry);
        if(std::ranges::find(names,name)==names.end())names.push_back(std::move(name));
    }
    for(const auto& [hz,names]:dials) {
        std::string label;
        for(const auto& name:names) {
            if(!label.empty())label+=" / ";
            label+=name;
        }
        shift.options.push_back({std::to_string(hz),dial_label(hz)+" · "+label});
    }
    list();describe(1500);
}
void RadioPanel::list() {
    auto& items=field(F::legacy_frequencies);
    items.records.clear();items.selected.clear();
    const auto& group=field(F::legacy_frequency_group).selected;
    std::size_t index=0;
    for(const auto& entry:legacy::frequencies()) {
        ++index;
        if(!in_group(entry,group))continue;
        ui::Record row;row.id=std::to_string(index);row.activatable=false;
        if(&entry==station_)items.selected=row.id;
        // Keep the dial, audio and scan state visible in the narrow preset
        // pane. The selected preset's full RF calculation is in the detail box.
        row.cells.push_back({std::string(entry.label),6,0,258,28,13});
        row.cells.push_back({dial_label(entry.dial_hz)+" "+std::string(entry.radio_mode),268,0,156,28,13});
        const auto audio=entry.audio_hz>0?std::to_string(entry.audio_hz)+" Hz":"";
        row.cells.push_back({audio,426,0,74,28,13});
        const bool queued=std::ranges::find(scan_entries_,index-1)!=scan_entries_.end();
        const auto state=scan_active_==index-1?"Listening":queued?"In scan":
                         entry.satellite_norad==43700?"Setup required":!scan_supported(entry)?"Reference":"";
        row.cells.push_back({state,504,0,-4,28,13,
                             queued?ui::TextTone::positive:ui::TextTone::normal});
        items.records.push_back(std::move(row));
    }
}
void RadioPanel::scan_list() {
    auto& list=field(F::legacy_scan_list);
    list.records.clear();list.selected.clear();
    const auto entries=legacy::frequencies();
    for(const auto index:scan_entries_) {
        if(index>=entries.size())continue;
        const auto& entry=entries[index];
        ui::Record row;row.id=std::to_string(index+1);
        // Give the name the whole first line. The second line keeps the
        // dial and listening indicator visible in the narrow scan pane.
        row.cells.push_back({std::string(entry.label),6,0,-4,20,13});
        row.cells.push_back({dial_label(entry.dial_hz)+" "+std::string(entry.radio_mode),6,20,160,20,12});
        row.cells.push_back({scan_active_==index?"Listening":"Queued",174,20,-4,20,12,
                             scan_active_==index?ui::TextTone::positive:ui::TextTone::muted});
        if(scan_selected_==index)list.selected=row.id;
        list.records.push_back(std::move(row));
    }
}
void RadioPanel::scan_highlight(std::size_t index) {
    const auto found=std::ranges::find(scan_entries_,index);
    const auto active=found==scan_entries_.end()?std::optional<std::size_t>{}:std::optional{index};
    if(active==scan_active_)return;
    scan_active_=active;list();scan_list();
}
double RadioPanel::scan_dwell(const legacy::Frequency& entry) {
    // From acknowledged tuning and continuous capture. Two periods allow a
    // complete frame even if capture starts just after a slot boundary.
    if(entry.profile==legacy::Mode::ft4)return 15.;
    if(entry.profile==legacy::Mode::ft8)return 30.;
    if(entry.group=="WSPR")return 240.;
    return 45.;
}
bool RadioPanel::scan_action(ui::Command command) {
    using C=ui::Command;
    const auto entries=legacy::frequencies();
    auto add=[&](std::size_t index) {
        if(index>=entries.size()||!scan_supported(entries[index])||
           std::ranges::find(scan_entries_,index)!=scan_entries_.end())return false;
        scan_entries_.push_back(index);return true;
    };
    auto erase=[&](std::size_t index) {
        const auto at=std::ranges::find(scan_entries_,index);
        if(at==scan_entries_.end())return false;
        scan_entries_.erase(at);
        if(scan_active_==index)scan_active_.reset();
        if(scan_selected_==index)scan_selected_.reset();
        return true;
    };
    bool changed=false;
    if(command==C::legacy_scan_add) {
        const auto id=value(field(F::legacy_frequencies).selected);
        if(!id||!*id||*id>entries.size()||!scan_supported(entries[*id-1]))return false;
        const auto index=static_cast<std::size_t>(*id-1);
        if(std::ranges::find(scan_entries_,index)!=scan_entries_.end())changed=erase(index);
        else {changed=add(index);if(changed)scan_selected_=index;}
    } else if(command==C::legacy_scan_group) {
        const auto& group=field(F::legacy_frequency_group).selected;
        for(std::size_t i=0;i<entries.size();++i)
            if(in_group(entries[i],group))changed=add(i)||changed;
        if(changed&&!scan_selected_&&!scan_entries_.empty())scan_selected_=scan_entries_.front();
    } else if(command==C::legacy_scan_remove) {
        if(scan_selected_)changed=erase(*scan_selected_);
    } else if(command==C::legacy_scan_clear) {
        changed=!scan_entries_.empty();scan_entries_.clear();scan_selected_.reset();scan_active_.reset();
    } else return false;
    if(changed) {list();scan_list();}
    return changed;
}
void RadioPanel::edit(std::string dial) {
    station_=nullptr;field(F::legacy_frequencies).selected.clear();
    field(F::legacy_time_preset).selected="auto";
    field(F::legacy_dial).text=std::move(dial);
    auto& shift=field(F::legacy_shift_oscillator);
    const auto& id=field(F::legacy_dial).text;
    shift.selected=std::ranges::any_of(shift.options,[&](auto& o){return o.id==id;})?id:"custom";
}
void RadioPanel::load(const legacy::Frequency& item,std::string id) {
    edit(std::to_string(item.dial_hz));
    field(F::legacy_sideband).selected=item.radio_mode;
    station_=&item;
    if(item.group=="Time")field(F::legacy_time_preset).selected=std::move(id);
    list();
}
bool RadioPanel::select(F id,const std::string& selection) {
    if(id==F::legacy_time_preset) {
        auto& time=field(id);
        if(std::ranges::none_of(time.options,[&](const auto& option){return option.enabled&&option.id==selection;}))
            return false;
        if(selection=="auto") {
            if(time.selected=="auto")return false;
            time.selected="auto";station_=nullptr;field(F::legacy_frequencies).selected.clear();
            return true;
        }
        const auto index=value(selection);
        if(!index||!*index||*index>legacy::frequencies().size())return false;
        const auto& entry=legacy::frequencies()[*index-1];
        if(entry.group!="Time")return false;
        load(entry,selection);return true;
    }
    if(id==F::legacy_scan_list) {
        const auto index=value(selection);
        if(!index||!*index||*index>legacy::frequencies().size())return false;
        const auto i=static_cast<std::size_t>(*index-1);
        if(std::ranges::find(scan_entries_,i)==scan_entries_.end()||scan_selected_==i)return false;
        scan_selected_=i;scan_list();return true;
    }
    if(id==F::legacy_frequencies) {
        const auto& list=field(id).records;
        if(std::ranges::none_of(list,[&](auto& row){return row.id==selection;}))return false;
        const auto index=value(selection);
        if(!index||!*index||*index>legacy::frequencies().size())return false;
        load(legacy::frequencies()[*index-1],selection);return true;
    }
    if(id!=F::legacy_sideband&&id!=F::legacy_frequency_group&&id!=F::legacy_shift_oscillator)return false;
    auto& control=field(id);
    if(std::ranges::none_of(control.options,[&](auto& o){return o.enabled&&o.id==selection;}))return false;
    control.selected=selection;
    if(id==F::legacy_frequency_group)list();
    else if(id==F::legacy_shift_oscillator&&selection!="custom")edit(selection);
    else {
        station_=nullptr;field(F::legacy_frequencies).selected.clear();
        field(F::legacy_time_preset).selected="auto";
    }
    return true;
}
std::string RadioPanel::frequency(double carrier) const {
    const auto dial=value(field(F::legacy_dial).text);
    if(!dial||!*dial)return {};
    const auto& mode=field(F::legacy_sideband).selected;
    const double hz=double(*dial)+(mode=="USB"?carrier:mode=="LSB"?-carrier:0.);
    if(hz<=0)return {};
    return "RF "+mhz(hz);
}
legacy::TimePreset RadioPanel::time_preset() const {
    if(station_&&station_->time_preset!=legacy::TimePreset::automatic)return station_->time_preset;
    const auto dial=value(field(F::legacy_dial).text);
    if(dial&&*dial>=24996000&&*dial<=25004000)return legacy::TimePreset::ambiguous_dcf;
    return legacy::TimePreset::automatic;
}
void RadioPanel::describe(double carrier) {
    const auto dial=value(field(F::legacy_dial).text);
    auto& out=field(F::legacy_rf_detail).text;
    if(!dial) {out="Enter the dial frequency in whole Hz, for example 30000000.";return;}
    if(!*dial) {out="Audio only. Choose a station or set the external dial frequency in Hz.\nUSB adds the audio offset. LSB subtracts it. The physical radio is tuned manually.";return;}
    const auto& mode=field(F::legacy_sideband).selected;
    const bool reference=station_&&!station_->profile;
    const double offset=reference?station_->audio_hz:carrier;
    const auto rf=frequency(offset);
    out=mode+" dial "+mhz(*dial)+"   ·   "+std::to_string(std::lround(offset))+" Hz audio   ·   "+
        (rf.empty()?"Invalid RF frequency":rf);
    if(!in_range(*dial))out+="\nOutside nominal IC-7100 receive coverage. A separate receiver or converter is required.";
    if(station_)out+="\n"+std::string(station_->note);
    if(time_preset()==legacy::TimePreset::ambiguous_dcf)
        out+="\nFor a DCF-like UTC code at 25 MHz select a MIKES row. Manual tuning disables that time code.";
    if(reference)out+="\nReceive reference only. The chat mode and transmit carrier are unchanged.";
    else out+="\nCheck regional band plans and listen before transmitting.";
}
}
