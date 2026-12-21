#include "datapump/satellite/station_time.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <iterator>
#include <limits>

namespace datapump::satellite {
namespace {
struct Offset {std::uint32_t utc;std::int32_t seconds;std::uint16_t abbreviation;};
struct Zone {const char* name;std::uint32_t begin,end;};
#include "station_time_data.inc"
constexpr double first_utc=0,last_utc=4133980800.;
std::uint32_t zone_at(Site p) {
    const auto lon=p.longitude_deg==180.?-180.:p.longitude_deg;
    const auto lat=std::min(p.latitude_deg,std::nextafter(90.,0.));
    const auto x=std::min(179u,static_cast<unsigned>(std::floor((lon+180.)/2)));
    const auto y=std::min(89u,static_cast<unsigned>(std::floor((lat+90.)/2)));
    double left=2.*x-180,bottom=2.*y-90,width=2.;
    auto node=roots[y*180+x];
    for(unsigned depth=0;node>=512&&depth<8;++depth) {
        width*=.5;
        const unsigned right=lon>=left+width,top=lat>=bottom+width;
        node=branches[4*(node-512)+2*top+right];
        left+=right*width;bottom+=top*width;
    }
    return node<512?node:0;
}
}

StationClock station_clock(Site site,double utc) {
    StationClock result;
    if(!std::isfinite(site.latitude_deg)||!std::isfinite(site.longitude_deg)||
       site.latitude_deg< -90||site.latitude_deg>90||site.longitude_deg< -180||site.longitude_deg>180) {
        result.status=StationClock::invalid_site;return result;
    }
    if(!std::isfinite(utc)||utc<first_utc||utc>=last_utc) {
        result.status=StationClock::outside_dates;return result;
    }
    auto id=zone_at(site);
    if(!id) {
        // Named presets whose rounded point lies in an unresolved map cell.
        // Exact coordinate matching prevents these choices spreading across
        // the border. The Urumqi preset deliberately uses Beijing time.
        struct Preset {double latitude,longitude;std::string_view zone;};
        constexpr Preset presets[]{
            {43.800000,87.583333,"Asia/Shanghai"},
            {41.902222,12.453056,"Europe/Vatican"},
            {25.900000,-97.500000,"America/Chicago"}};
        for(const auto& preset:presets)
            if(std::abs(site.latitude_deg-preset.latitude)<=5e-8&&
               std::abs(site.longitude_deg-preset.longitude)<=5e-8) {
                const auto it=std::find_if(std::begin(zones),std::end(zones),
                    [&](const Zone& z){return z.name==preset.zone;});
                if(it!=std::end(zones))id=static_cast<std::uint32_t>(it-std::begin(zones))+1;
                break;
            }
    }
    if(!id||id>std::size(zones))return result;
    const auto& zone=zones[id-1];
    const auto at=static_cast<std::uint32_t>(std::floor(utc));
    const auto* end=offsets+zone.end;
    auto it=std::upper_bound(offsets+zone.begin,end,at,[](std::uint32_t t,const Offset& o){return t<o.utc;});
    if(it==offsets+zone.begin)return result;
    --it;
    result.zone=zone.name;result.abbreviation=abbreviations[it->abbreviation];
    result.offset_seconds=it->seconds;result.status=StationClock::local;result.resolved=true;
    return result;
}

std::string station_time(Site site,double utc,bool date) {
    // Keep conversion well inside chrono's civil-year representation.
    if(!std::isfinite(utc)||utc< -2208988800.||utc>=4133980800.)return "Time unavailable";
    const auto clock=station_clock(site,utc);
    const auto local=std::chrono::sys_seconds{std::chrono::seconds{
        static_cast<std::int64_t>(std::floor(utc))+clock.offset_seconds}};
    const auto day=std::chrono::floor<std::chrono::days>(local);
    const auto ymd=std::chrono::year_month_day{day};
    const auto hms=std::chrono::hh_mm_ss{local-day};
    char text[128]{};
    const int off=std::abs(clock.offset_seconds);
    if(date)std::snprintf(text,sizeof(text),"%04d-%02u-%02u %02lld:%02lld:%02lld %.*s (UTC%c%02d:%02d)",
        int(ymd.year()),unsigned(ymd.month()),unsigned(ymd.day()),
        static_cast<long long>(hms.hours().count()),static_cast<long long>(hms.minutes().count()),
        static_cast<long long>(hms.seconds().count()),int(clock.abbreviation.size()),clock.abbreviation.data(),
        clock.offset_seconds<0?'-':'+',off/3600,(off/60)%60);
    else std::snprintf(text,sizeof(text),"%02lld:%02lld:%02lld %.*s (UTC%c%02d:%02d)",
        static_cast<long long>(hms.hours().count()),static_cast<long long>(hms.minutes().count()),
        static_cast<long long>(hms.seconds().count()),int(clock.abbreviation.size()),clock.abbreviation.data(),
        clock.offset_seconds<0?'-':'+',off/3600,(off/60)%60);
    std::string result=text;
    if(off%60) {
        char seconds[4]{};
        std::snprintf(seconds,sizeof(seconds),":%02d",off%60);
        result.insert(result.size()-1,seconds);
    }
    if(!clock.resolved)result+=clock.status==StationClock::outside_dates?" [date outside local-time data]":
        clock.status==StationClock::invalid_site?" [invalid station]":" [local zone unresolved]";
    return result;
}
}
