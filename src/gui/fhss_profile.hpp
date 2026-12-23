#pragma once
#include <cctype>
#include "datapump/matrix/modem.hpp"
#include "datapump/satellite/catalog.hpp"
#include "../illustrative_fhss.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <stdexcept>
#include "../frequency_parse.hpp"
#include <vector>
#include <span>
#include <charconv>
#include <limits>

namespace datapump::gui::fhss {
inline constexpr std::size_t matrix_list_limit=datapump::matrix::max_fhss_list_size;
inline constexpr std::size_t matrix_list_byte_limit=16384;
inline constexpr std::size_t matrix_command_byte_limit=24576;
inline std::optional<double> parse_offset(std::string_view text,bool upper) {
    while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.front())))text.remove_prefix(1);
    while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.back())))text.remove_suffix(1);
    if(upper&&(text=="Auto"||text=="auto"))return {};
    const auto hz=frequency_input::parse(text);
    if(!hz)throw std::invalid_argument(upper?"FHSS Upper requires Auto or a finite offset from RF Shift.":
                                          "FHSS Lower requires a finite offset from RF Shift.");
    return hz;
}
inline matrix::FhssRange parse_range(std::string_view lower,std::string_view upper) {
    const matrix::FhssRange range{*parse_offset(lower,false),parse_offset(upper,true),true};
    if(range.upper_hz&&*range.upper_hz<=range.lower_hz)
        throw std::invalid_argument("FHSS Upper must exceed FHSS Lower.");
    return range;
}

// Keep satellite hopping disabled until at least 20,000 distinct LEO
// spacecraft with transparent linear passbands wider than 20 kHz have
// been verified. Multiple modes and packet repeaters cannot count.
inline constexpr bool satellite_available() {return false;}

// Geometry only. This never enables a scheduler or sends a radio command.
// Use the signed audio IF for the uplink sideband. The first and last
// feasible dial positions leave half a guarded waveform at each edge.
inline std::vector<double> satellite_dials(const satellite::Mode& mode,const matrix::Fhss& hops,
                                           double shift_hz,double audio_hz,double bandwidth_hz) {
    if(!hops.enabled()||mode.receive_only()||!(mode.uplink_hz>0.))return {};
    const double guard=1.25*bandwidth_hz;
    const double radius=(mode.bandwidth_hz-guard)/2.;
    if(!(guard>0.)||!std::isfinite(guard)||!(radius>0.)||!std::isfinite(radius)||
       !std::isfinite(shift_hz)||!std::isfinite(audio_hz))return {};
    const double center=mode.uplink_hz-audio_hz;
    const double first=std::max(shift_hz+hops.range.lower_hz,center-radius);
    const double last=hops.range.upper_hz?std::min(shift_hz+*hops.range.upper_hz,center+radius):center+radius;
    const double span=last-first;
    if(!(span>0.)||first<0.||last>matrix::max_rf_shift_hz)return {};
    std::vector<double> dials;
    if(hops.mode==matrix::FhssMode::list) {
        dials=hops.shifts_hz;
    } else {
        if(mode.uplink_hz>=matrix::fhss_boundary_hz) {
            try {
                dials=illustrative_fhss::shifts(hops.mode==matrix::FhssMode::fcc,
                                                mode.uplink_hz,audio_hz,bandwidth_hz);
            } catch(const Error&) {
                // No matching microwave profile. Use the generic spacing.
            }
        }
        if(dials.empty()||dials.back()-dials.front()>span) {
            // Use the same guard and channel ceiling as the sub-800 MHz
            // profile. Widen the intervals uniformly to fill the span.
            if(span<guard)return {};
            const auto count=static_cast<unsigned>(std::min(200.,1.+std::floor(span/guard)));
            dials.resize(count);
            for(unsigned i=0;i<count;++i)dials[i]=i;
        }
    }
    illustrative_fhss::fit(dials,first,last);
    return dials;
}
// Pure argument/editor parsing. File access is confined to the controller.
inline std::vector<double> parse_matrix_list(std::string_view text) {
    constexpr auto count_limit=matrix_list_limit,byte_limit=matrix_list_byte_limit;
    if(text.size()>byte_limit)throw std::invalid_argument("FHSS list exceeds "+std::to_string(byte_limit)+" bytes");
    std::string uncommented(text);
    for(std::size_t at=0;(at=uncommented.find('#',at))!=std::string::npos;) {
        const auto end=uncommented.find('\n',at);
        uncommented.erase(at,end==std::string::npos?end:end-at);
    }
    text=uncommented;
    std::vector<double> result;
    while(!text.empty()) {
        const auto end=text.find_first_of(",;\n");
        auto item=text.substr(0,end);
        if(end==std::string_view::npos)text={};else text.remove_prefix(end+1);
        if(const auto comment=item.find('#');comment!=std::string_view::npos)item=item.substr(0,comment);
        while(!item.empty()&&std::isspace(static_cast<unsigned char>(item.front())))item.remove_prefix(1);
        while(!item.empty()&&std::isspace(static_cast<unsigned char>(item.back())))item.remove_suffix(1);
        if(item.empty())continue;
        const auto hz=frequency_input::parse(item);
        if(!hz||*hz<0)throw std::invalid_argument("FHSS list requires nonnegative finite Shift frequencies in Hz, kHz, MHz, GHz or THz");
        if(std::find(result.begin(),result.end(),*hz)!=result.end())throw std::invalid_argument("FHSS list contains a duplicate frequency");
        if(result.size()==count_limit)
            throw std::invalid_argument("FHSS list permits at most "+std::to_string(count_limit)+" frequencies");
        result.push_back(*hz);
    }
    if(result.size()<2)throw std::invalid_argument("FHSS list requires 2–"+std::to_string(count_limit)+" distinct frequencies");
    return result;
}
inline std::string list_text(std::span<const double> list,char separator=',') {
    std::string result;
    for(const auto hz:list) {
        char buffer[32];const auto number=std::to_chars(buffer,buffer+sizeof(buffer),hz,
            std::chars_format::general,std::numeric_limits<double>::max_digits10);
        if(number.ec!=std::errc{})throw std::invalid_argument("FHSS frequency formatting failed");
        if(!result.empty())result+=separator;
        result.append(buffer,number.ptr);
    }
    return result;
}
enum class Preference { off, fcc, eu, list };
inline Preference parse(std::string_view id) {
    if(id=="off")return Preference::off;
    // The original illustration had no jurisdiction. Migrate to FCC once;
    // the preference is subsequently independent of the resolved RF band.
    if(id=="fake-fcc"||id=="fake-0.4s-200")return Preference::fcc;
    if(id=="fake-fcc-short")throw std::invalid_argument("The draft FHSS profile fake-fcc-short was retired. Select fake-fcc for the original ramps.");
    if(id=="fake-eu")return Preference::eu;
    if(id=="fake-list")return Preference::list;
    throw std::invalid_argument("FHSS must be off, fake-fcc, fake-eu or fake-list.");
}
inline std::string_view id(Preference p) {
    return p==Preference::fcc?"fake-fcc":p==Preference::eu?"fake-eu":p==Preference::list?"fake-list":"off";
}
}
