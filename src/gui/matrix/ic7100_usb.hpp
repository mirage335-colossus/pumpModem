#pragma once

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
#include "../local_access.hpp"
#endif

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include "datapump/virtual_radio/device.hpp"

namespace datapump::gui::matrix_ui {

// Linux enumerates three separate USB devices beneath the IC-7100 hub. The
// name "USB Audio CODEC" by itself also matches unrelated audio interfaces.
struct Ic7100Usb {
    std::string port, pcm, serial, generation, error;
    bool operator==(const Ic7100Usb&) const = default;
    explicit operator bool() const {return !pcm.empty()&&!port.empty();}
};

inline constexpr std::string_view virtual_ic7100_port = "virtual:datapump";
inline Ic7100Usb virtual_ic7100_usb() {
    if (!virtual_radio::active()) return {};
    return {std::string(virtual_ic7100_port), std::string(virtual_ic7100_port),
            "virtual", "virtual", {}};
}

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
inline Ic7100Usb ic7100_usb(std::string_view requested,std::string_view previous_serial={},
                            const std::filesystem::path& sys="/sys") {
    if (virtual_radio::active()) return virtual_ic7100_usb();
    if (requested == virtual_ic7100_port) {
        Ic7100Usb result;
        result.error = "Virtual radio is unavailable";
        return result;
    }
    namespace fs=std::filesystem;
    const auto read=[](const fs::path& file) {
        std::string value;
        std::getline(std::ifstream(file),value);
        return value;
    };
    const auto digits=[](std::string_view s) {
        return !s.empty()&&s.find_first_not_of("0123456789")==s.npos;
    };
    const auto fail=[](const char* error) {
        Ic7100Usb result;
        result.error=error;
        return result;
    };
    try {
        Ic7100Usb found;
        fs::path hub;
        std::error_code ec;
        for(const auto& entry:fs::directory_iterator(sys/"class/tty")) {
            const auto name=entry.path().filename().string();
            if(!name.starts_with("ttyUSB")||!digits(std::string_view(name).substr(6)))continue;
            const auto port="/dev/"+name;
            // The requested port identifies the initial device. Once its
            // serial is known, USB may assign that device a different port
            // and reuse the old port for another radio.
            if(previous_serial.empty()&&!requested.empty()&&requested!=port)continue;
            const auto tty=fs::canonical(entry.path(),ec);
            if(ec)continue;
            const auto usb=tty.parent_path().parent_path().parent_path().parent_path();
            auto serial=read(usb/"serial");
            if(!local_access::detail::ic7100_identity(read(usb/"idVendor"),read(usb/"idProduct"),serial))
                continue;
            std::ranges::replace(serial,' ','_');
            // Stick to the same station across hotplug, including when an
            // explicit initial port has since been reassigned.
            if(!previous_serial.empty()&&previous_serial!=serial)continue;
            if(!found.port.empty())return fail("Multiple IC-7100 radios · enter the A port and Apply.");
            found.port=port;
            found.serial=serial;
            found.generation=read(usb/"devnum");
            hub=usb.parent_path();
        }
        if(found.port.empty()&&!previous_serial.empty())
            return fail(requested.empty()?
                "Previous IC-7100 absent · to change radios, enter its A port and Apply radio.":
                "Previous IC-7100 absent · to replace it on this port, clear USB port and Apply radio first.");
        if(found.port.empty())return fail("IC-7100 A port unavailable · check USB or select Manual dials.");
        for(const auto& entry:fs::directory_iterator(sys/"class/sound")) {
            const auto name=entry.path().filename().string();
            if(!name.starts_with("card")||!digits(std::string_view(name).substr(4)))continue;
            const auto card=fs::canonical(entry.path(),ec);
            if(ec)continue;
            const auto usb=card.parent_path().parent_path().parent_path();
            if(usb.parent_path()!=hub||read(usb/"idVendor")!="08bb"||read(usb/"idProduct")!="2901")continue;
            if(!found.pcm.empty())return fail("Ambiguous IC-7100 USB audio · check the radio connection.");
            const auto id=read(card/"id");
            const auto pcm="pcmC"+name.substr(4)+"D0";
            if(id.empty()||id.size()>15||id.find_first_not_of(
                    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=id.npos||
               !fs::exists(card/(pcm+"c")/"dev")||!fs::exists(card/(pcm+"p")/"dev"))
                return fail("IC-7100 USB audio needs both capture and playback.");
            found.pcm="hw:CARD="+id+",DEV=0";
            found.generation+="/"+read(usb/"devnum");
        }
        if(found.pcm.empty())return fail("IC-7100 built-in USB audio missing · check USB or select Manual dials.");
        return found;
    } catch(const fs::filesystem_error&) {
        return fail("Cannot inspect IC-7100 USB devices · check Linux sysfs and reconnect.");
    }
}
#endif
}
