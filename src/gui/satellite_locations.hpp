#pragma once

#include "ui_contract.hpp"
#include "datapump/satellite/places.hpp"
#include "datapump/satellite/region.hpp"
#include <algorithm>
#include <set>
#include <sstream>

namespace datapump::gui {
inline void initialize_site_radius(ui::FieldState& radius) {
    radius.options={{"0","Exact site"}};
    for(const auto miles:satellite::region_miles)
        radius.options.push_back({std::to_string(miles),std::to_string(miles)+" mi"});
    radius.selected="5";
}

// Fold the Latin spellings in the preset table without depending on the
// host locale. Keep original UTF-8 in both the display labels and IDs.
inline std::string place_key(std::string_view text) {
    constexpr std::string_view letters[]={
        "aÀÁÂÃÄÅĂàáâãäåă","cÇç","eÈÉÊËèéêë","gĠġ","iÌÍÎÏİìíîïı","lŁł",
        "nÑŃñń","oÒÓÔÕÖØòóôõöø","sȘș","uÙÚÛÜùúûü"};
    std::string key;
    while(!text.empty()) {
        std::size_t n=1;
        while(n<text.size()&&(text[n]&0xc0)==0x80)++n;
        const auto ch=text.substr(0,n);
        text.remove_prefix(n);
        if(n==1) {
            const char v=ch.front();
            if(v>='A'&&v<='Z')key+=static_cast<char>(v+'a'-'A');
            else if((v>='a'&&v<='z')||(v>='0'&&v<='9'))key+=v;
            else if(v!='\''&&v!='.')key+=' ';
        } else if(ch!="’") {
            auto match=std::ranges::find_if(letters,[&](auto group){return group.find(ch)!=group.npos;});
            if(match!=std::end(letters))key+=match->front();
            else key+=ch;
        }
    }
    return key;
}

inline void initialize_place_areas(ui::FieldState& area) {
    using satellite::satellite_places;
    area.options={{"quick","Quick picks"}};
    area.selected="quick";
    std::set<std::string> areas;
    for(const auto& city:satellite_places)areas.emplace(city.area);
    for(const auto& name:areas)area.options.push_back({name,name});
}

struct PlaceChoices {
    ui::FieldState &area,&country,&region,&filter,&matches,&self,&other;
};

inline void update_place_choices(PlaceChoices fields,bool area_changed,bool country_changed,
                                 const std::string& mapped) {
    using satellite::satellite_places;
    // The two pickers share a geographic filter, not a location. Retain a
    // selected endpoint outside the browsed region while choosing the other.
    const auto& area=fields.area.selected;
    auto& country=fields.country;
    if(area_changed) {
        std::set<std::string> countries;
        for(const auto& city:satellite_places)if(city.area==area)countries.emplace(city.country);
        country.options.clear();
        for(const auto& name:countries)country.options.push_back({name,name});
        country.enabled=!countries.empty();
        if(countries.empty())country.options.push_back({"quick","Mixed locations"});
        country.selected=country.options.front().id;
    }
    auto& region=fields.region;
    if(area_changed||country_changed) {
        std::set<std::string> regions;
        for(const auto& city:satellite_places)if(city.country==country.selected)regions.emplace(city.region);
        region.options={{"all","All regions"}};
        for(const auto& name:regions)region.options.push_back({name,name});
        region.selected="all";
        region.enabled=!regions.empty();
    }
    constexpr std::string_view quick[]={"Austin TX","Cedar Park TX","New York NY","Purcellville VA",
        "Amsterdam","London","Nairobi","São Paulo","Sydney","Tokyo"};
    std::istringstream query(place_key(fields.filter.text));
    std::vector<std::string> terms;
    for(std::string term;query>>term;)terms.push_back(std::move(term));
    std::vector<ui::Option> cities;
    for(const auto& city:satellite_places) {
        if(area=="quick") {
            if(terms.empty()&&std::ranges::find(quick,city.name)==std::end(quick))continue;
        } else if(city.country!=country.selected||(region.selected!="all"&&city.region!=region.selected))continue;
        if(!terms.empty()) {
            const auto key=place_key(city.name)+" "+place_key(city.region)+" "+place_key(city.country);
            if(std::ranges::any_of(terms,[&](const auto& term){return key.find(term)==key.npos;}))continue;
        }
        const std::string name(city.name);
        cities.push_back({name,!terms.empty()&&area=="quick"?name+" · "+std::string(city.country):name});
    }
    std::ranges::sort(cities,{},&ui::Option::label);
    auto& matches=fields.matches.text;
    matches=std::to_string(cities.size())+(cities.size()==1?" match":" matches");
    if(area=="quick")matches+=terms.empty()?" · quick picks":" · worldwide";
    for(bool self:{true,false}) {
        auto& picker=self?fields.self:fields.other;
        picker.options=self?std::vector<ui::Option>{{"custom","Map / coordinates"}}:
                                             std::vector<ui::Option>{{"nearby","Default · no RX target"}};
        if(!self&&picker.selected=="map"&&!mapped.empty())
            picker.options.push_back({"map",mapped});
        else if(picker.selected!=picker.options.front().id&&
           std::ranges::find(cities,picker.selected,&ui::Option::id)==cities.end())
            picker.options.push_back({picker.selected,picker.selected+" (current)"});
        picker.options.insert(picker.options.end(),cities.begin(),cities.end());
    }
}
} // namespace datapump::gui
