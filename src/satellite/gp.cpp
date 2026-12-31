#include "datapump/satellite/gp.hpp"

#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/orbital_files.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>

namespace datapump::satellite {
namespace {
constexpr std::size_t max_line = 512;
constexpr std::size_t max_fraction = 12;
using namespace std::chrono;

[[noreturn]] void bad() { throw std::invalid_argument("Invalid or unsupported GP KVN data"); }

std::string_view trim(std::string_view s) {
    const auto first=s.find_first_not_of(" \t\r");
    if(first==s.npos)return {};
    return s.substr(first,s.find_last_not_of(" \t\r")-first+1);
}

double number(std::string_view s) {
    if(s.empty()||s.size()>64)bad();
    double out=0;
    if(s.front()=='+') {
        s.remove_prefix(1);
        if(s.starts_with('-'))bad();
    }
    if(s.empty())bad();
    const auto parsed=std::from_chars(s.data(),s.data()+s.size(),out,std::chars_format::general);
    if(parsed.ec!=std::errc{}||parsed.ptr!=s.data()+s.size()||!std::isfinite(out))bad();
    return out;
}

int integer(std::string_view s,int low,int high) {
    if(s.empty()||s.size()>10||s.find_first_not_of("0123456789")!=s.npos)bad();
    int out=0;
    const auto parsed=std::from_chars(s.data(),s.data()+s.size(),out);
    if(parsed.ec!=std::errc{}||parsed.ptr!=s.data()+s.size()||out<low||out>high)bad();
    return out;
}

double parse_epoch(std::string_view s) {
    // AMSAT emits UTC without a suffix. Explicit Z is accepted as equivalent.
    if(s.ends_with('Z'))s.remove_suffix(1);
    if(s.size()<19||s[4]!='-'||s[7]!='-'||s[10]!='T'||s[13]!=':'||s[16]!=':')bad();
    auto two=[&](std::size_t p){return integer(s.substr(p,2),0,99);};
    auto four=[&](std::size_t p){return integer(s.substr(p,4),1900,2200);};
    const int y=four(0),m=two(5),d=two(8),h=two(11),min=two(14),sec=two(17);
    if(h>23||min>59||sec>59)bad();
    year_month_day date{year{y},month{static_cast<unsigned>(m)},day{static_cast<unsigned>(d)}};
    if(!date.ok())bad();
    double fraction=0;
    if(s.size()>19) {
        if(s[19]!='.'||s.size()<21||s.size()>20+max_fraction)bad();
        const auto digits=s.substr(20);
        double weight=.1;
        for(char c:digits) {
            if(c<'0'||c>'9')bad();
            fraction+=(c-'0')*weight;
            weight*=.1;
        }
    }
    return static_cast<double>(sys_days{date}.time_since_epoch().count())*86400. +
        h*3600. + min*60. + sec + fraction;
}

std::string epoch_text(double value) {
    if(!std::isfinite(value)||value<static_cast<double>(sys_days{year{1900}/January/1}.time_since_epoch().count())*86400.||
       value>=static_cast<double>(sys_days{year{2201}/January/1}.time_since_epoch().count())*86400.)bad();
    const auto whole=static_cast<std::int64_t>(std::floor(value));
    auto date=floor<days>(sys_seconds{seconds{whole}});
    auto ymd=year_month_day{date};
    auto frac=value-whole;
    auto nanos=std::llround(frac*1e9);
    std::int64_t rounded=whole;
    if(nanos>=1000000000){++rounded;nanos=0;date=floor<days>(sys_seconds{seconds{rounded}});ymd=year_month_day{date};}
    hh_mm_ss clock{sys_seconds{seconds{rounded}}-date};
    auto pad=[](unsigned n,unsigned w) {std::string s=std::to_string(n);return std::string(w-s.size(),'0')+s;};
    std::string out=pad(static_cast<unsigned>(int(ymd.year())),4)+"-"+
        pad(static_cast<unsigned>(ymd.month()),2)+"-"+pad(static_cast<unsigned>(ymd.day()),2)+"T"+
        pad(static_cast<unsigned>(clock.hours().count()),2)+":"+
        pad(static_cast<unsigned>(clock.minutes().count()),2)+":"+
        pad(static_cast<unsigned>(clock.seconds().count()),2)+"."+pad(static_cast<unsigned>(nanos),9);
    while(out.back()=='0')out.pop_back();
    if(out.back()=='.')out.pop_back();
    return out;
}

std::string numeric(double v) {
    if(!std::isfinite(v))bad();
    std::array<char,64> b{};
    const auto r=std::to_chars(b.data(),b.data()+b.size(),v,std::chars_format::general);
    if(r.ec!=std::errc{})bad();
    return std::string(b.data(),r.ptr);
}

bool safe_metadata(std::string_view s) {
    if(s.size()>128)return false;
    return std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=0x20&&c<=0x7e;});
}

void validate(const GeneralPerturbations& e) {
    if(e.norad<=0||e.norad>339999||!std::isfinite(e.epoch_utc)||
       !std::isfinite(e.inclination_deg)||!std::isfinite(e.node_deg)||
       !std::isfinite(e.eccentricity)||!std::isfinite(e.perigee_deg)||
       !std::isfinite(e.mean_anomaly_deg)||!std::isfinite(e.revs_per_day)||
       !std::isfinite(e.bstar)||!std::isfinite(e.half_ndot)||!std::isfinite(e.sixth_nddot))bad();
    // Let the single production SGP4 validator define all physical bounds.
    (void)Orbit(e);
}

GeneralPerturbations finish(const std::map<std::string,std::string,std::less<>>& fields, GpCounters& counters) {
    auto get=[&](std::string_view key)->std::string_view {
        const auto it=fields.find(key);if(it==fields.end())bad();return it->second;
    };
    auto optional=[&](std::string_view key,std::string_view fallback)->std::string_view {
        const auto it=fields.find(key);return it==fields.end()?fallback:std::string_view(it->second);
    };
    if(get("CCSDS_OMM_VERS")!="2.0")bad();
    for(auto [key,want]:{std::pair<std::string_view,std::string_view>{"CENTER_NAME","EARTH"},
                         {"REF_FRAME","TEME"},{"TIME_SYSTEM","UTC"},
                         {"MEAN_ELEMENT_THEORY","SGP4"}}) {
        const auto it=fields.find(key);
        // CelesTrak names the ordinary type-0 GP theory SGP/SGP4 in KVN.
        // Keep the exact spelling and the ephemeris type check below.
        if(it!=fields.end()&&it->second!=want&&
           !(key=="MEAN_ELEMENT_THEORY"&&it->second=="SGP/SGP4"))bad();
    }
    if(integer(optional("EPHEMERIS_TYPE","0"),0,0)!=0||
       optional("CLASSIFICATION_TYPE","U")!="U")bad();
    GeneralPerturbations e;
    e.norad=integer(get("NORAD_CAT_ID"),1,339999);
    e.epoch_utc=parse_epoch(get("EPOCH"));
    e.revs_per_day=number(get("MEAN_MOTION"));
    e.eccentricity=number(get("ECCENTRICITY"));
    e.inclination_deg=number(get("INCLINATION"));
    e.node_deg=number(get("RA_OF_ASC_NODE"));
    e.perigee_deg=number(get("ARG_OF_PERICENTER"));
    e.mean_anomaly_deg=number(get("MEAN_ANOMALY"));
    e.bstar=number(get("BSTAR"));
    // The supported AMSAT GP KVN values follow the source GP convention and
    // are retained exactly in the same representation used with its TLEs.
    e.half_ndot=number(get("MEAN_MOTION_DOT"));
    e.sixth_nddot=number(get("MEAN_MOTION_DDOT"));
    // Validate the integer fields which are not used by propagation too.
    counters.element_set=integer(optional("ELEMENT_SET_NO","1"),0,99999);
    counters.revolution=integer(optional("REV_AT_EPOCH","0"),0,999999999);
    validate(e);
    return e;
}
} // namespace

std::map<int,Elements> parse_gp_kvn(std::string_view text,
                                    std::map<int,GpCounters>* counters) {
    if(text.empty()||text.size()>max_orbit_bytes||text.find('\0')!=text.npos)bad();
    std::map<int,Elements> out;
    std::map<int,GpCounters> parsed_counters;
    std::map<std::string,std::string,std::less<>> fields;
    std::size_t records=0;
    auto finish_record=[&] {
        if(fields.empty())return;
        if(++records>max_orbit_records)bad();
        // AMSAT also lists spacecraft awaiting their first catalog elements.
        // Only the complete empty template means "no publication". Never
        // turn a missing field on an otherwise populated orbit into zero.
        if(fields.contains("AMSAT_NAME")&&fields.at("CCSDS_OMM_VERS")=="2.0"&&
           fields.contains("NORAD_CAT_ID")&&fields.at("NORAD_CAT_ID")=="None") {
            for(const auto* key:{"EPOCH","MEAN_MOTION","ECCENTRICITY","INCLINATION",
                    "RA_OF_ASC_NODE","ARG_OF_PERICENTER","MEAN_ANOMALY","REV_AT_EPOCH",
                    "BSTAR","EPHEMERIS_TYPE","CLASSIFICATION_TYPE","ELEMENT_SET_NO",
                    "MEAN_MOTION_DDOT","MEAN_MOTION_DOT"})
                if(!fields.contains(key)||fields.at(key)!="None")bad();
            fields.clear();
            return;
        }
        GpCounters gp_counters;
        const auto gp=finish(fields,gp_counters);
        if(out.contains(gp.norad))bad();
        const auto tle=Orbit(gp).tle(gp.norad);
        const auto rounded=Orbit(tle.line1,tle.line2).gp();
        const bool has_more_precision=gp!=rounded;
        auto paired=Elements{tle.line1,tle.line2};
        if(has_more_precision)paired.precise=gp;
        out.emplace(gp.norad,std::move(paired));
        if(counters)parsed_counters.emplace(gp.norad,gp_counters);
        fields.clear();
    };
    std::size_t line_no=0;
    while(!text.empty()) {
        const auto n=text.find('\n');
        auto line=text.substr(0,n);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        if(line.size()>max_line)bad();
        line=trim(line);
        if(!line.empty()) {
            const auto eq=line.find('=');
            if(eq==line.npos||line.find('=',eq+1)!=line.npos)bad();
            auto key=trim(line.substr(0,eq));auto val=trim(line.substr(eq+1));
            if(key=="CCSDS_OMM_VERS")finish_record();
            else if(fields.empty())bad();
            if(key.empty()||key.size()>64||val.size()>256)bad();
            const bool metadata=key=="CREATION_DATE"||key=="ORIGINATOR"||key=="AMSAT_NAME"||
                                key=="OBJECT_NAME"||key=="OBJECT_ID";
            const bool recognized=metadata||key=="CCSDS_OMM_VERS"||key=="CENTER_NAME"||
                key=="REF_FRAME"||key=="TIME_SYSTEM"||key=="MEAN_ELEMENT_THEORY"||
                key=="EPHEMERIS_TYPE"||key=="CLASSIFICATION_TYPE"||key=="NORAD_CAT_ID"||
                key=="EPOCH"||key=="MEAN_MOTION"||key=="ECCENTRICITY"||key=="INCLINATION"||
                key=="RA_OF_ASC_NODE"||key=="ARG_OF_PERICENTER"||key=="MEAN_ANOMALY"||
                key=="BSTAR"||key=="MEAN_MOTION_DOT"||key=="MEAN_MOTION_DDOT"||
                key=="ELEMENT_SET_NO"||key=="REV_AT_EPOCH";
            if(!recognized||!safe_metadata(val)||!fields.emplace(std::string(key),std::string(val)).second)bad();
        }
        ++line_no;
        if(line_no>max_orbit_records*32)bad();
        if(n==text.npos)break;
        text.remove_prefix(n+1);
    }
    if(fields.contains("CCSDS_OMM_VERS"))finish_record();
    else if(!fields.empty())bad();
    if(out.empty())bad();
    if(counters)*counters=std::move(parsed_counters);
    return out;
}

std::string gp_kvn(const GeneralPerturbations& e,GpCounters counters) {
    validate(e);
    if(counters.element_set<0||counters.element_set>99999||
       counters.revolution<0||counters.revolution>999999999)bad();
    std::string out;
    out.reserve(640);
    auto put=[&](std::string_view key,std::string value){out+=key;out+=" = ";out+=value;out+='\n';};
    put("CCSDS_OMM_VERS","2.0");
    put("CENTER_NAME","EARTH");
    put("REF_FRAME","TEME");
    put("TIME_SYSTEM","UTC");
    put("MEAN_ELEMENT_THEORY","SGP4");
    put("EPOCH",epoch_text(e.epoch_utc));
    put("MEAN_MOTION",numeric(e.revs_per_day));
    put("ECCENTRICITY",numeric(e.eccentricity));
    put("INCLINATION",numeric(e.inclination_deg));
    put("RA_OF_ASC_NODE",numeric(e.node_deg));
    put("ARG_OF_PERICENTER",numeric(e.perigee_deg));
    put("MEAN_ANOMALY",numeric(e.mean_anomaly_deg));
    put("NORAD_CAT_ID",std::to_string(e.norad));
    put("BSTAR",numeric(e.bstar));
    put("MEAN_MOTION_DOT",numeric(e.half_ndot));
    put("MEAN_MOTION_DDOT",numeric(e.sixth_nddot));
    put("EPHEMERIS_TYPE","0");
    put("CLASSIFICATION_TYPE","U");
    put("ELEMENT_SET_NO",std::to_string(counters.element_set));
    put("REV_AT_EPOCH",std::to_string(counters.revolution));
    out+='\n';
    return out;
}
} // namespace datapump::satellite
