#pragma once
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>

namespace datapump::virtual_radio {
// Explicitly named monitors must resolve to a local onboard sound card.
// "default" leaves the choice of the system playback sink to its owner.
inline bool monitor_route_allowed(const std::string& device) {
    if(device=="default")return true;
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    if(!device.starts_with("hw:"))return false;
    std::string selector=device.substr(3);
    std::string pcm="0";
    if(const auto comma=selector.find(',');comma!=std::string::npos) {
        pcm=selector.substr(comma+1);
        selector.resize(comma);
        if(pcm.starts_with("DEV="))pcm.erase(0,4);
        if(pcm.empty()||pcm.find_first_not_of("0123456789")!=std::string::npos)return false;
    }
    std::filesystem::path card;
    if(selector.starts_with("CARD=")) {
        const auto wanted=selector.substr(5);
        if(wanted.empty()||wanted.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)
            return false;
        std::error_code ec;
        unsigned matches=0;
        for(const auto& entry:std::filesystem::directory_iterator("/sys/class/sound",ec)) {
            if(ec) return false;
            const auto name=entry.path().filename().string();
            if(!name.starts_with("card"))continue;
            std::ifstream id(entry.path()/"id");std::string value;
            if(id>>value&&value==wanted){card=entry.path();++matches;}
        }
        if(matches!=1)return false;
    } else if(!selector.empty()&&std::ranges::all_of(selector,[](unsigned char c){return std::isdigit(c);})) {
        card=std::filesystem::path("/sys/class/sound")/("card"+selector);
    } else return false;
    if(card.empty())return false;
    std::error_code ec;
    // ALSA also advertises capture-only PCMs. Check the playback node
    // separately for the selected device on this card.
    const auto number=card.filename().string().substr(4);
    if(!std::filesystem::exists(card.parent_path()/("pcmC"+number+"D"+pcm+"p"),ec)||ec)return false;
    const auto physical=std::filesystem::canonical(card/"device",ec);
    if(ec)return false;
    bool pci=false;
    for(const auto& part:physical) {
        const auto name=part.string();
        if(name.starts_with("usb")||name.starts_with("USB"))return false;
        if(name.starts_with("pci"))pci=true;
    }
    if(!pci)return false;
    std::ifstream klass(card/"device"/"class");std::string class_value;
    if(!(klass>>class_value)||class_value!="0x040300")return false;
    const auto slot_path=card/"device"/"physical_slot";
    if(std::filesystem::exists(slot_path,ec)) {
        if(ec)return false;
        std::ifstream slot(slot_path);std::string slot_value;
        if(!(slot>>slot_value)||!slot_value.empty())return false;
    }
    return true;
#else
    (void)device;return false;
#endif
}
}
