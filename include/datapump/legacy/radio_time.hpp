#pragma once
#include <cstdint>
#include <functional>
#include <string_view>

namespace datapump::legacy {
// Only services carrying a complete UTC reference have an ID. Unconfirmed
// timing, station diagnostics and received characters cannot name a source.
enum class TimeSource : std::uint8_t {
    unknown,wwv,wwvb_am,wwvb_pm,dcf_am,dcf_pm,msf,jjy,mikes,bpc,als,rbu,pcsk
};
constexpr std::string_view time_source_name(TimeSource id) noexcept {
    switch(id) {
    case TimeSource::wwv:return "WWV/WWVH";
    case TimeSource::wwvb_am:return "WWVB AM";
    case TimeSource::wwvb_pm:return "WWVB PM";
    case TimeSource::dcf_am:return "DCF77 AM";
    case TimeSource::dcf_pm:return "DCF77 PM";
    case TimeSource::msf:return "MSF";
    case TimeSource::jjy:return "JJY AM";
    case TimeSource::mikes:return "MIKES";
    case TimeSource::bpc:return "BPC";
    case TimeSource::als:return "ALS162";
    case TimeSource::rbu:return "RBU/RTZ";
    case TimeSource::pcsk:return "PCSK225";
    case TimeSource::unknown:break;
    }
    return {};
}
// Audio carrier set locally, service ID, UTC milliseconds and corresponding
// 8 kHz sample position. No received data owns memory or controls a length.
using TimeCallback=std::function<void(double,TimeSource,std::int64_t,std::uint64_t)>;

// Range of the encoded years, including civil-to-UTC rollovers. PCSK225
// instead sends a 30-bit count of three-second intervals since 2000.
constexpr bool valid_radio_epoch(TimeSource source,std::int64_t utc_ms) noexcept {
    constexpr std::int64_t base=946684800000LL,limit=4102444800000LL,hour=3600000;
    switch(source) {
    case TimeSource::pcsk:return utc_ms>=base&&utc_ms<base+(1LL<<30)*3000;
    case TimeSource::rbu:return utc_ms>=base-14*hour&&utc_ms<limit+12*hour;
    case TimeSource::jjy:return utc_ms>=base-9*hour&&utc_ms<limit-9*hour;
    case TimeSource::bpc:return utc_ms>=base-8*hour&&utc_ms<limit-8*hour;
    case TimeSource::dcf_am:case TimeSource::dcf_pm:case TimeSource::als:
        return utc_ms>=base-2*hour&&utc_ms<limit-hour;
    case TimeSource::msf:return utc_ms>=base-hour&&utc_ms<limit;
    case TimeSource::wwv:case TimeSource::wwvb_am:case TimeSource::wwvb_pm:case TimeSource::mikes:
        return utc_ms>=base&&utc_ms<limit;
    case TimeSource::unknown:break;
    }
    return false;
}
// Apply before timestamp projection, display or publication. Each receiver
// reports UTC at one particular sample boundary, never free-form fractions.
constexpr bool valid_radio_frame(TimeSource source,std::int64_t utc_ms) noexcept {
    if(!valid_radio_epoch(source,utc_ms))return false;
    switch(source) {
    case TimeSource::wwv:return utc_ms%60000==59000;
    case TimeSource::bpc:return utc_ms%20000==0;
    case TimeSource::pcsk:return utc_ms%3000==0;
    default:return utc_ms%60000==0;
    }
}
}
