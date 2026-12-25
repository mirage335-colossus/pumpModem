#include "gnss.hpp"
#include "gnss_file.hpp"
#include "datapump/satellite/region.hpp"

#include <charconv>

namespace datapump::gui::legacy_ui {
namespace {
using namespace std::chrono;
using Time=CommunityGnss::Time;
constexpr auto lifetime=minutes(15);
auto ms(auto duration) {return duration_cast<milliseconds>(duration).count();}

std::string decimal(double value,int places) {
    char text[48];
    const auto result=std::to_chars(text,text+sizeof text,value,std::chars_format::fixed,places);
    return {text,result.ptr};
}
bool fresh(Time oldest,Time newest,Time now) {
    return oldest<=newest&&newest<=now&&now-oldest<lifetime;
}
}
CommunityGnss::CommunityGnss():CommunityGnss(write_gnss_file) {}
CommunityGnss::CommunityGnss(Writer writer):writer_(writer) {}

CommunityGnss::Snapshot CommunityGnss::measure(const FtSurvey& survey,Time now,legacy::TimeCorrection pair) {
    Snapshot result;
    const auto timing=survey.time.consensus(now,pair);
    if(pair.wall_us>0&&timing.usable_phase())result.phase=timing;
    // HF grids are remote sender locations. Relay grids are never local
    // even if the radio happens to be listening on VHF.
    bool land_conflict=false,sky_conflict=false;
    const auto local=survey.region.estimate(now,&land_conflict);
    const auto footprint=survey.footprints.estimate(now,&sky_conflict);
    if(local&&local->local)
        result.area=Area{local->site,local->radius_miles,local->senders,local->oldest,local->newest,
                         false,local->catalog_supported};
    if(footprint) {
        // An ambiguous or conflicting catalog-only alternative cannot
        // veto an independent solution using the ordinary population.
        const bool same=result.area&&result.area->catalog_supported==footprint->catalog_supported;
        if(same&&FtRegion::distance_km(result.area->site,footprint->site)>
                 (result.area->radius_miles+footprint->radius_miles)*1.609344) {
            result.conflict=true;
            result.area.reset();
        } else if(!result.area||(same?footprint->radius_miles<result.area->radius_miles:
                                      !footprint->catalog_supported))
            result.area=Area{footprint->site,footprint->radius_miles,footprint->senders,
                             footprint->oldest,footprint->newest,true,footprint->catalog_supported};
    }
    if(!result.area&&(land_conflict||sky_conflict))result.conflict=true;
    result.motion=survey.motion.estimate(now);
    return result;
}
std::optional<ScanStation> CommunityGnss::Snapshot::station(Time now) const {
    if(!area||conflict||!fresh(area->oldest,area->newest,now))return {};
    const auto& steps=satellite::region_miles;
    const auto it=std::lower_bound(steps.begin(),steps.end(),area->radius_miles);
    if(it==steps.end())return {};
    return ScanStation{area->site,*it,now};
}
std::string CommunityGnss::Snapshot::record(Time now,std::int64_t wall_ms) const {
    // Unix milliseconds are host-derived. A received slot identifies
    // neither a date nor the number of complete periods missed.
    std::string out="{\"version\":1,\"host_unix_ms\":"+std::to_string(wall_ms)+",\"position\":";
    const auto ages=[&](Time oldest,Time newest) {
        return ",\"last_observed_unix_ms\":"+std::to_string(wall_ms-ms(now-newest))+
               ",\"review_by_unix_ms\":"+std::to_string(wall_ms+ms(lifetime-(now-oldest)))+"}";
    };
    if(area&&!conflict&&fresh(area->oldest,area->newest,now)) {
        out+="{\"source\":\"";
        out+=area->satellite?"ft4_visibility":"local_vhf_uhf";
        out+="\",\"latitude_deg\":"+decimal(area->site.latitude_deg,2)+
             ",\"longitude_deg\":"+decimal(area->site.longitude_deg,2)+
             ",\"radius_miles\":"+std::to_string(area->radius_miles)+
             ",\"senders\":"+std::to_string(area->senders)+ages(area->oldest,area->newest);
    } else out+="null";
    out+=",\"ft_slot_time\":";
    if(phase&&fresh(phase->oldest,phase->newest,now)) {
        out+="{\"host_plus_offset_unix_ms\":"+std::to_string(wall_ms+std::llround(phase->value))+
             ",\"offset_ms\":"+decimal(phase->value,1)+
             ",\"spread_ms\":"+decimal(phase->error,1)+
             ",\"senders\":"+std::to_string(phase->count)+ages(phase->oldest,phase->newest);
    } else out+="null";
    out+=",\"motion\":";
    if(motion&&now>=motion->measured&&now<motion->expires) {
        const auto& v=*motion;
        out+="{\"reference\":\"parked\",\"east_m_s\":"+decimal(v.east_m_s,2)+
             ",\"north_m_s\":"+decimal(v.north_m_s,2)+",\"speed_m_s\":"+decimal(v.speed_m_s,2)+
             ",\"course_deg_true\":"+decimal(v.course_deg_true,1)+
             ",\"uncertainty_m_s\":"+decimal(v.uncertainty_m_s,2)+
             ",\"parked_drift_m_s\":"+decimal(v.parked_drift_m_s,2)+
             ",\"drift_gate_m_s\":"+decimal(v.drift_gate_m_s,2)+
             ",\"parked_span_s\":"+decimal(v.parked_span_s,1)+",\"senders\":"+std::to_string(v.senders)+
             ",\"last_observed_unix_ms\":"+std::to_string(wall_ms-ms(now-v.measured))+
             ",\"review_by_unix_ms\":"+std::to_string(wall_ms+ms(v.expires-now))+"}";
    } else out+="null";
    return out+"}\n";
}
void CommunityGnss::update(const FtSurvey& survey,Time now,legacy::TimeCorrection pair,bool enabled) {
    current_=measure(survey,now,pair);
    disputes_=survey.disputes(now);
    host_ms_=pair.wall_us/1000;
    enabled_=enabled;
    if(!enabled) {
        retry_={};written_.reset();return;
    }
    // Never truncate a previous session's file just because the checkbox
    // was clicked. Withdraw our own stale evidence once, while still enabled.
    if((!written_&&!current_.phase&&!current_.area&&!current_.motion)||(written_&&*written_==current_)) {
        retry_={};return;
    }
    if(pair.wall_us<=0||now<retry_)return;
    if(writer_(current_.record(now,host_ms_))) {
        written_=current_;retry_={};
    } else retry_=now+seconds(10);
}
std::string CommunityGnss::status(Time now,bool scanning) const {
    const auto age=[&](Time t){return std::to_string(duration_cast<seconds>(now-t).count())+" s ago";};
    std::string out;
    if(const auto& a=current_.area) {
        out=decimal(a->site.latitude_deg,2)+"°, "+decimal(a->site.longitude_deg,2)+
            "° · ~"+std::to_string(a->radius_miles)+" mi radius\n"+
            (a->satellite?"FT4 visibility":"Local VHF/UHF")+" · "+std::to_string(a->senders)+
            " callers · "+age(a->newest);
        if(a->radius_miles>satellite::region_miles.back())out+="\nToo broad for maps (>500 mi).";
        else if(scanning)out+="\nStop scanning to use this position.";
    } else {
        out=current_.conflict?"Conflicting regions · position withheld":"No receiver position yet";
        out+="\nNeed local VHF/UHF grids or an FT4 pass.";
    }
    if(const auto& t=current_.phase) {
        const auto estimate=sys_time<milliseconds>{milliseconds{host_ms_+std::llround(t->value)}};
        const auto date=year_month_day(floor<days>(estimate));
        const auto hms=hh_mm_ss{floor<seconds>(estimate)-floor<days>(estimate)};
        const auto two=[](auto v){return (v<10?"0":"")+std::to_string(v);};
        out+="\nFT slot "+std::string(t->value>=0?"+":"")+decimal(t->value,1)+" ms · "+
             std::to_string(t->count)+" callers · "+age(t->newest)+
             "\n~"+std::to_string(int(date.year()))+"-"+two(unsigned(date.month()))+"-"+two(unsigned(date.day()))+
             " "+two(hms.hours().count())+":"+two(hms.minutes().count())+":"+two(hms.seconds().count())+
             " UTC (host cycle)";
    } else out+="\nTime needs 3 agreeing callers in 2 slots.";
    if(const auto& v=current_.motion)
        out+="\n~"+decimal(v->speed_m_s,1)+" ±"+decimal(v->uncertainty_m_s,1)+
             " m/s · "+decimal(v->course_deg_true,1)+"° true · "+age(v->measured);
    std::string matched;
    if(current_.area&&current_.area->catalog_supported)matched+=" position";
    if(current_.phase&&current_.phase->catalog_supported)matched+=" time";
    if(current_.motion&&current_.motion->catalog_supported)matched+=" motion";
    if(!matched.empty())out+="\nCatalog comparison used ·"+matched+" (unauthenticated)";
    if(disputes_)out+="\nTiming collisions excluded · "+std::to_string(disputes_);
    if(enabled_)out+=retry_!=Time{}?"\nWrite failed · retrying":
        written_?"\nGNSS-community updated":"\nWaiting for a result to write.";
    return out;
}
}
