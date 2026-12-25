#include "discovery_store.hpp"
#include "orbit_export.hpp"
#include "simulation_store.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <numbers>
#include <sstream>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace datapump::gui::recovery_ui {
namespace {
using namespace std::chrono;
constexpr double max_age=28.*86400.;
constexpr std::size_t max_file=4096,max_candidates=32,max_simulation_file=32768,max_simulations=32;
constexpr long long max_evidence_count=1000000;
std::atomic_uint64_t serial{0};
bool valid_site(satellite::Site site) {
    return std::isfinite(site.latitude_deg)&&std::abs(site.latitude_deg)<=90&&
        std::isfinite(site.longitude_deg)&&std::abs(site.longitude_deg)<=180&&
        std::isfinite(site.altitude_m)&&std::abs(site.altitude_m)<=10000;
}
bool valid_leo_elements(const satellite::MeanElements& e,double epoch,double utc,satellite::Site site) {
    if(!valid_site(site)||!std::isfinite(epoch)||epoch<=0||!std::isfinite(utc)||utc<=0||epoch>utc||
       !std::isfinite(e.inclination_deg)||e.inclination_deg<0||e.inclination_deg>180||
       !std::isfinite(e.node_deg)||e.node_deg<0||e.node_deg>=360||
       !std::isfinite(e.eccentricity)||e.eccentricity<0||e.eccentricity>.06||
       !std::isfinite(e.perigee_deg)||e.perigee_deg<0||e.perigee_deg>=360||
       !std::isfinite(e.mean_anomaly_deg)||e.mean_anomaly_deg<0||e.mean_anomaly_deg>=360||
       !std::isfinite(e.revs_per_day)||e.revs_per_day<11.5||e.revs_per_day>16.35)return false;
    constexpr double mu=398600.8,earth=6378.135;
    const double n=e.revs_per_day*2.*std::numbers::pi/86400.;
    const double axis=std::cbrt(mu/(n*n));
    const double perigee=axis*(1.-e.eccentricity)-earth;
    const double apogee=axis*(1.+e.eccentricity)-earth;
    if(perigee<130||perigee>2000||apogee<150||apogee>3000)return false;
    return true;
}
bool valid_leo_orbit(const satellite::Orbit& orbit,double utc,satellite::Site site) {
    if(!valid_leo_elements(orbit.mean_elements(),orbit.epoch_utc(),utc,site))return false;
    const auto p=orbit.at(utc,site);
    return p&&std::isfinite(p->altitude_km)&&p->altitude_km>=80&&p->altitude_km<=3200;
}
}
bool verified_discovery(const DiscoveryOrbit& c,double now) {
    if(c.id<1||c.id>99999||c.orbit.norad()!=c.id||
       !std::isfinite(now)||!std::isfinite(c.verified_utc)||c.verified_utc>now||
       now-c.verified_utc>max_age||c.arcs<discovery_min_arcs||c.checks<discovery_min_slots||
       !std::isfinite(c.reference_hz)||c.reference_hz<1.e7||c.reference_hz>1.e9||
       !std::isfinite(c.rms_hz)||c.rms_hz<0||c.rms_hz>discovery_max_rms_hz||
       !std::isfinite(c.worst_hz)||c.worst_hz<0||c.worst_hz>discovery_max_check_hz||
       !std::isfinite(c.orbit.epoch_utc())||now-c.orbit.epoch_utc()>max_age||c.orbit.epoch_utc()>c.verified_utc)
        return false;
    return valid_leo_orbit(c.orbit,c.verified_utc,c.site);
}
namespace {
std::filesystem::path folder(const std::filesystem::path& root) {return root/"discovery";}
bool filename(std::string_view n) {
    return n.starts_with("unknown-")&&n.ends_with(".orbit")&&n.size()<=64;
}
std::string encode(const DiscoveryOrbit& c) {
    const auto m=c.orbit.mean_elements();
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(17);
    o<<"DATAPUMP-UNKNOWN-ORBIT 1\n"<<c.id<<'\n'
     <<c.site.latitude_deg<<' '<<c.site.longitude_deg<<' '<<c.site.altitude_m<<'\n'
     <<c.orbit.epoch_utc()<<'\n'
     <<m.inclination_deg<<' '<<m.node_deg<<' '<<m.eccentricity<<' '
     <<m.perigee_deg<<' '<<m.mean_anomaly_deg<<' '<<m.revs_per_day<<'\n'
     <<c.reference_hz<<' '<<c.verified_utc<<' '<<c.rms_hz<<' '<<c.worst_hz<<' '
     <<c.arcs<<' '<<c.checks<<' '<<(c.ft8?8:4)<<' '<<int(c.reversed)<<"\nEND\n";
    return o.str();
}
std::optional<DiscoveryOrbit> decode(const std::filesystem::path& path,double now) {
    std::error_code ec;
    const auto status=std::filesystem::symlink_status(path,ec);
    if(ec||std::filesystem::is_symlink(status)||!std::filesystem::is_regular_file(status))return {};
    const auto bytes=std::filesystem::file_size(path,ec);
    if(ec||bytes==0||bytes>max_file)return {};
    std::ifstream in(path,std::ios::binary);if(!in)return {};
    std::string text(static_cast<std::size_t>(bytes),'\0');
    if(!in.read(text.data(),static_cast<std::streamsize>(text.size()))||text.find('\0')!=text.npos)return {};
    std::istringstream s(text);s.imbue(std::locale::classic());
    std::string magic,end;int id=0,mode=0,reversed=0;double lat=0,lon=0,alt=0,epoch=0,
        reference=0,verified=0,rms=0,worst=0;unsigned arcs=0,checks=0;
    satellite::MeanElements m;
    if(!(s>>magic)||magic!="DATAPUMP-UNKNOWN-ORBIT")return {};
    int version=0;if(!(s>>version)||version!=1||!(s>>id>>lat>>lon>>alt>>epoch>>
       m.inclination_deg>>m.node_deg>>m.eccentricity>>m.perigee_deg>>m.mean_anomaly_deg>>m.revs_per_day>>
       reference>>verified>>rms>>worst>>arcs>>checks>>mode>>reversed>>end)||
       (reversed!=0&&reversed!=1)||
       end!="END"||(mode!=4&&mode!=8))return {};
    std::string extra;if(s>>extra)return {};
    std::optional<DiscoveryOrbit> candidate;
    try {candidate.emplace(DiscoveryOrbit{id,
        satellite::Orbit::from_mean_elements(id,epoch,m.inclination_deg,m.node_deg,
            m.eccentricity,m.perigee_deg,m.mean_anomaly_deg,m.revs_per_day),
        satellite::Site{lat,lon,alt},reference,verified,rms,worst,arcs,checks,mode==8,reversed==1});
    } catch(...) {return {};}
    if(!verified_discovery(*candidate,now))return {};
    return candidate;
}
std::string stamp(double now) {
    const auto sec=static_cast<std::int64_t>(std::floor(now));
    const sys_seconds time{seconds{sec}};const auto date=floor<days>(time);
    const year_month_day ymd{date};const hh_mm_ss hms{time-date};
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::setfill('0')<<std::setw(4)<<int(ymd.year())<<'-'
       <<std::setw(2)<<unsigned(ymd.month())<<'-'<<std::setw(2)<<unsigned(ymd.day())<<'-'
       <<std::setw(2)<<hms.hours().count()<<'_'<<std::setw(2)<<hms.minutes().count()<<'_'
       <<std::setw(2)<<hms.seconds().count();return o.str();
}
// Return false only on a name collision. Publish the final name only after
// writing and closing successfully. Never remove a competing writer's file.
bool create_exclusive(const std::filesystem::path& path,std::string_view payload) {
    auto stage=path;
    stage+=".part";
#ifdef _WIN32
    HANDLE file=CreateFileW(stage.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file==INVALID_HANDLE_VALUE) {
        if(GetLastError()==ERROR_FILE_EXISTS)return false;
        throw std::runtime_error("Cannot create temporary orbit file");
    }
    std::size_t done=0;bool ok=true;
    while(done<payload.size()) {
        const DWORD amount=static_cast<DWORD>(std::min<std::size_t>(payload.size()-done,1u<<20));
        DWORD written=0;
        if(!WriteFile(file,payload.data()+done,amount,&written,nullptr)||written!=amount) {ok=false;break;}
        done+=written;
    }
    ok=CloseHandle(file)&&ok;
    if(ok&&MoveFileExW(stage.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH))return true;
    const auto error=GetLastError();
    DeleteFileW(stage.c_str());
    if(ok&&(error==ERROR_FILE_EXISTS||error==ERROR_ALREADY_EXISTS))return false;
#else
    const int fd=::open(stage.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0) {
        if(errno==EEXIST)return false;
        throw std::runtime_error("Cannot create temporary orbit file");
    }
    std::size_t done=0;bool ok=true;
    while(done<payload.size()) {
        const auto written=::write(fd,payload.data()+done,payload.size()-done);
        if(written<0&&errno==EINTR)continue;
        if(written<=0) {ok=false;break;}
        done+=static_cast<std::size_t>(written);
    }
    if(ok&&::fsync(fd)!=0)ok=false;
    if(::close(fd)!=0)ok=false;
    // As for shared prediction snapshots, link cannot replace an existing file.
    const bool published=ok&&::link(stage.c_str(),path.c_str())==0;
    const int error=errno;
    ::unlink(stage.c_str());
    if(published)return true;
    if(ok&&error==EEXIST)return false;
#endif
    throw std::runtime_error("Cannot finish orbit file. Check disk space and folder permissions.");
}
// Keep our staging inode until the complete set is published. A failed
// companion must never remove a pre-existing file or another writer's data.
struct OrbitMember {
    std::filesystem::path stage,target;
    bool staged=false,rollback=false;
    bool publish(std::string_view bytes) {
        staged=create_exclusive(stage,bytes);
        if(!staged)return false;
        std::error_code ec;
        std::filesystem::create_hard_link(stage,target,ec);
        if(ec==std::errc::file_exists)return false;
        if(ec)throw std::runtime_error("Cannot publish paired orbit file");
        rollback=true;
        return true;
    }
    ~OrbitMember() {
        if(!staged)return;
        std::error_code ec;
        if(rollback&&std::filesystem::equivalent(stage,target,ec))
            std::filesystem::remove(target,ec);
        std::filesystem::remove(stage,ec);
    }
};
std::filesystem::path append_record(const std::filesystem::path& dir,const std::string& prefix,
                                    int id,double now,const char* suffix,std::string_view payload,
                                    std::string_view tle_text,std::string_view kvn_text) {
    if(!(now>0&&now<7.e9))throw std::invalid_argument("Invalid save time");
    std::error_code ec;
    if(!std::filesystem::exists(dir,ec)) {
        if(!std::filesystem::create_directories(dir,ec)&&ec)
            throw std::runtime_error("Cannot create orbit directory");
    }
    const auto ds=std::filesystem::symlink_status(dir,ec);
    if(ec||std::filesystem::is_symlink(ds)||!std::filesystem::is_directory(ds))
        throw std::invalid_argument("Orbit directory must be a local non-symlink directory");
    for(unsigned i=0;i<64;++i) {
        const auto sequence=serial.fetch_add(1,std::memory_order_relaxed);
        const auto stem=prefix+stamp(now)+"-"+std::to_string(id)+"-"+std::to_string(sequence);
        const auto path=dir/(stem+suffix);
        const auto stage=".datapump-pair-"+std::to_string(sequence);
        OrbitMember tle{dir/(stage+"-TLE"),dir/(stem+"-TLE.tle")};
        OrbitMember kvn{dir/(stage+"-OMM"),dir/(stem+"-OMM.kvn")};
        if(!tle.publish(tle_text)||!kvn.publish(kvn_text))continue;
        // A private discovery or simulation becomes visible only after both exports.
        if(!payload.empty()&&!create_exclusive(path,payload))continue;
        tle.rollback=kvn.rollback=false;
        return payload.empty()?tle.target:path;
    }
    throw std::runtime_error("Could not allocate unique orbit filename");
}

bool simulation_filename(std::string_view name) {
    constexpr std::string_view prefix="simulation-",suffix=".simorbit";
    if(name.size()<43||name.size()>96||!name.starts_with(prefix)||!name.ends_with(suffix))return false;
    constexpr std::string_view pattern="####-##-##-##_##_##";
    const auto date=name.substr(prefix.size(),19);
    for(std::size_t i=0;i<date.size();++i) {
        if(pattern[i]=='#'?(date[i]<'0'||date[i]>'9'):date[i]!=pattern[i])return false;
    }
    const auto serial_pos=prefix.size()+date.size();
    if(name.substr(serial_pos,3)!="-0-")return false;
    const auto digits=name.substr(serial_pos+3,name.size()-suffix.size()-(serial_pos+3));
    return !digits.empty()&&std::ranges::all_of(digits,[](char c){return c>='0'&&c<='9';});
}
bool valid_named(const CheckedOrbit& fit,const SimulationSnapshot& s) {
    if(!fit.current(s.simulated_utc)||fit.checks>max_evidence_count||
       !std::isfinite(fit.rms_hz)||fit.rms_hz<0||fit.rms_hz>65||
       !std::isfinite(fit.worst_hz)||fit.worst_hz<0||fit.worst_hz>350||
       !valid_leo_orbit(fit.orbit,fit.verified_utc,s.site))return false;
    const auto& mode=satellite::catalog()[fit.target];
    if(mode.norad!=fit.orbit.norad()||mode.geostationary()||mode.receive_only())return false;
    if(fit.peak_utc==0.)return fit.peak_hz==0.;
    return fit.peak_utc>=fit.verified_utc&&fit.peak_utc<=fit.verified_utc+max_age&&
           std::abs(fit.peak_hz-mode.downlink_hz)<1.e6;
}
std::string encode_simulation(const SimulationSnapshot& snapshot) {
    if(!std::isfinite(snapshot.saved_utc)||snapshot.saved_utc<=0||snapshot.saved_utc>=7.e9||
       !std::isfinite(snapshot.simulated_utc)||snapshot.simulated_utc<=0||snapshot.simulated_utc>=7.e9||
       !valid_site(snapshot.site)||snapshot.discoveries.empty()==snapshot.named.empty()||
       snapshot.discoveries.size()>max_candidates||snapshot.named.size()>max_candidates)
        throw std::invalid_argument("Simulation snapshot has no checked fits or invalid time/site");
    std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(17);
    out<<"DATAPUMP-SIMULATION 1\n"<<snapshot.saved_utc<<' '<<snapshot.simulated_utc<<'\n'
       <<snapshot.site.latitude_deg<<' '<<snapshot.site.longitude_deg<<' '<<snapshot.site.altitude_m<<'\n'
       <<snapshot.discoveries.size()<<' '<<snapshot.named.size()<<'\n';
    std::vector<int> discovery_ids;
    for(const auto& c:snapshot.discoveries) {
        if(c.arcs>max_evidence_count||c.checks>max_evidence_count||
           std::ranges::find(discovery_ids,c.id)!=discovery_ids.end()||!verified_discovery(c,snapshot.simulated_utc))
            throw std::invalid_argument("Simulation snapshot contains an unverified unknown orbit");
        discovery_ids.push_back(c.id);
        const auto e=c.orbit.mean_elements();
        out<<"D "<<c.id<<' '<<c.site.latitude_deg<<' '<<c.site.longitude_deg<<' '<<c.site.altitude_m<<' '
           <<c.orbit.epoch_utc()<<' '<<e.inclination_deg<<' '<<e.node_deg<<' '<<e.eccentricity<<' '
           <<e.perigee_deg<<' '<<e.mean_anomaly_deg<<' '<<e.revs_per_day<<' '
           <<c.reference_hz<<' '<<c.verified_utc<<' '<<c.rms_hz<<' '<<c.worst_hz<<' '
           <<c.arcs<<' '<<c.checks<<' '<<(c.ft8?8:4)<<' '<<int(c.reversed)<<'\n';
    }
    std::vector<std::pair<int,double>> target_keys;
    for(const auto& c:snapshot.named) {
        if(!valid_named(c,snapshot))
            throw std::invalid_argument("Simulation snapshot contains an invalid named orbit fit");
        const auto& mode=satellite::catalog()[c.target];
        const auto key=std::pair{mode.norad,mode.downlink_hz};
        if(std::ranges::find(target_keys,key)!=target_keys.end())
            throw std::invalid_argument("Simulation orbit target does not match or duplicates a catalog mode");
        target_keys.push_back(key);
        const auto e=c.orbit.mean_elements();
        out<<"N "<<mode.norad<<' '<<mode.downlink_hz<<' '
           <<c.orbit.epoch_utc()<<' '<<e.inclination_deg<<' '<<e.node_deg<<' '<<e.eccentricity<<' '
           <<e.perigee_deg<<' '<<e.mean_anomaly_deg<<' '<<e.revs_per_day<<' '
           <<c.verified_utc<<' '<<c.rms_hz<<' '<<c.worst_hz<<' '<<c.checks<<' '<<int(c.separate)<<' '
           <<c.peak_utc<<' '<<c.peak_hz<<'\n';
    }
    out<<"END\n";
    return out.str();
}
std::optional<SimulationSnapshot> decode_simulation(const std::filesystem::path& path) {
    std::error_code ec;const auto st=std::filesystem::symlink_status(path,ec);
    if(ec||std::filesystem::is_symlink(st)||!std::filesystem::is_regular_file(st))return {};
    const auto size=std::filesystem::file_size(path,ec);
    if(ec||size==0||size>max_simulation_file)return {};
    std::ifstream in(path,std::ios::binary);if(!in)return {};
    std::string text(static_cast<std::size_t>(size),'\0');in.read(text.data(),static_cast<std::streamsize>(text.size()));
    if(!in)return {};
    std::istringstream s(text);s.imbue(std::locale::classic());
    std::string magic;int version=0;SimulationSnapshot result;long long nd_raw=0,nn_raw=0;
    if(!(s>>magic>>version)||magic!="DATAPUMP-SIMULATION"||version!=1||
       !(s>>result.saved_utc>>result.simulated_utc>>result.site.latitude_deg>>
         result.site.longitude_deg>>result.site.altitude_m>>nd_raw>>nn_raw)||
       !std::isfinite(result.saved_utc)||result.saved_utc<=0||result.saved_utc>=7.e9||
       !std::isfinite(result.simulated_utc)||result.simulated_utc<=0||result.simulated_utc>=7.e9||
       !valid_site(result.site)||nd_raw<0||nn_raw<0||nd_raw>static_cast<long long>(max_candidates)||
       nn_raw>static_cast<long long>(max_candidates)||(nd_raw==0)==(nn_raw==0))return {};
    const auto nd=static_cast<std::size_t>(nd_raw),nn=static_cast<std::size_t>(nn_raw);
    result.filename=path.filename().string();
    std::vector<int> discovery_ids;
    for(std::size_t i=0;i<nd;++i) {
        char kind=0;int id=0,mode=0,reversed=0;double lat=0,lon=0,alt=0,epoch=0,ref=0,verified=0,rms=0,worst=0;
        long long arcs_raw=0,checks_raw=0;satellite::MeanElements e;
        if(!(s>>kind>>id>>lat>>lon>>alt>>epoch>>e.inclination_deg>>e.node_deg>>e.eccentricity>>
             e.perigee_deg>>e.mean_anomaly_deg>>e.revs_per_day>>ref>>verified>>rms>>worst>>arcs_raw>>checks_raw>>mode>>reversed)||
           kind!='D'||id<1||id>99999||(mode!=4&&mode!=8)||(reversed!=0&&reversed!=1)||
           arcs_raw<=0||arcs_raw>max_evidence_count||checks_raw<=0||checks_raw>max_evidence_count||
           std::ranges::find(discovery_ids,id)!=discovery_ids.end()||
           !std::isfinite(verified)||verified>result.simulated_utc||result.simulated_utc-verified>max_age||
           !std::isfinite(ref)||!std::isfinite(rms)||!std::isfinite(worst)||
           !valid_leo_elements(e,epoch,verified,satellite::Site{lat,lon,alt}))return {};
        try {
            const auto arcs=static_cast<unsigned>(arcs_raw),checks=static_cast<unsigned>(checks_raw);
            DiscoveryOrbit c{id,satellite::Orbit::from_mean_elements(id,epoch,e.inclination_deg,e.node_deg,
                e.eccentricity,e.perigee_deg,e.mean_anomaly_deg,e.revs_per_day),
                satellite::Site{lat,lon,alt},ref,verified,rms,worst,arcs,checks,mode==8,reversed==1};
            if(!verified_discovery(c,result.simulated_utc))return {};
            result.discoveries.push_back(std::move(c));
            discovery_ids.push_back(id);
        } catch(...) {return {};}
    }
    std::vector<std::pair<int,double>> target_keys;
    for(std::size_t i=0;i<nn;++i) {
        char kind=0;int norad=0,separate=0;double downlink=0,epoch=0,verified=0,rms=0,worst=0;
        double peak_utc=0,peak_hz=0;
        long long checks_raw=0;satellite::MeanElements e;
        if(!(s>>kind>>norad>>downlink>>epoch>>e.inclination_deg>>e.node_deg>>e.eccentricity>>
             e.perigee_deg>>e.mean_anomaly_deg>>e.revs_per_day>>verified>>rms>>worst>>checks_raw>>separate>>peak_utc>>peak_hz)||
           kind!='N'||norad<1||norad>99999||(separate!=0&&separate!=1)||!std::isfinite(verified)||
           checks_raw<=0||checks_raw>max_evidence_count||!std::isfinite(downlink)||downlink<0||
           verified>result.simulated_utc||result.simulated_utc-verified>max_age||
           !valid_leo_elements(e,epoch,verified,result.site))return {};
        const auto catalog=satellite::catalog();
        const auto key=std::pair{norad,downlink};
        if(std::ranges::find(target_keys,key)!=target_keys.end())return {};
        auto found=catalog.end();
        for(auto it=catalog.begin();it!=catalog.end();++it)if(it->norad==norad&&it->downlink_hz==downlink) {
            if(found!=catalog.end())return {};
            found=it;
        }
        if(found==catalog.end())return {};
        try {
            const auto checks=static_cast<unsigned>(checks_raw);
            auto orbit=satellite::Orbit::from_mean_elements(norad,epoch,e.inclination_deg,e.node_deg,
                e.eccentricity,e.perigee_deg,e.mean_anomaly_deg,e.revs_per_day);
            CheckedOrbit candidate{static_cast<unsigned>(std::distance(catalog.begin(),found)),
                std::move(orbit),verified,rms,worst,checks,separate==1,peak_utc,peak_hz};
            if(!valid_named(candidate,result))return {};
            result.named.push_back(std::move(candidate));
            target_keys.push_back(key);
        } catch(...) {return {};}
    }
    std::string end,extra;if(!(s>>end)||end!="END"||(s>>extra))return {};
    return result;
}
}

std::filesystem::path save_discovery(const std::filesystem::path& root,const DiscoveryOrbit& c,
                                     double now,int temporary_number) {
    const auto choices=export_choices({&c,1},{},false,now);
    if(choices.empty())throw std::invalid_argument("Unknown orbit is not independently verified or is outside supported LEO bounds");
    const auto& fit=choices.front();
    const TleFile pair(fit.orbit,temporary_number?temporary_number:fit.suggested_number,false,fit.label);
    return append_record(folder(root),"unknown-",c.id,now,".orbit",encode(c),pair.text(),pair.precise_text());
}

std::filesystem::path TleFile::save(const std::filesystem::path& root,double now) const {
    return append_record(root/"exports",simulation_?"simulation-":"recovered-",number_,now,"",{},text(),precise_text());
}

std::vector<DiscoveryOrbit> load_discoveries(const std::filesystem::path& root,double now) {
    std::vector<DiscoveryOrbit> result;
    const auto dir=folder(root);std::error_code ec;
    const auto ds=std::filesystem::symlink_status(dir,ec);
    if(ec||std::filesystem::is_symlink(ds)||!std::filesystem::is_directory(ds))return {};
    // Directory iteration and decimal filename suffixes have no chronological
    // ordering. Retain only the newest independently observed records in RAM.
    auto newer=[](const auto& a,const auto& b) {
        if(a.verified_utc!=b.verified_utc)return a.verified_utc>b.verified_utc;
        if(a.checks!=b.checks)return a.checks>b.checks;
        if(a.rms_hz!=b.rms_hz)return a.rms_hz<b.rms_hz;
        return a.id<b.id;
    };
    for(std::filesystem::directory_iterator it(dir,ec),end;!ec&&it!=end;it.increment(ec)) {
        if(!filename(it->path().filename().string()))continue;
        auto c=decode(it->path(),now);
        if(!c)continue;
        const auto old=std::ranges::find(result,c->id,&DiscoveryOrbit::id);
        if(old!=result.end()) {
            if(!newer(*c,*old))continue;
            result.erase(old);
        }
        result.insert(std::ranges::lower_bound(result,*c,newer),std::move(*c));
        if(result.size()>max_candidates)result.pop_back();
    }
    return result;
}

std::filesystem::path save_simulation(const std::filesystem::path& root,const SimulationSnapshot& snapshot) {
    const auto payload=encode_simulation(snapshot);
    const auto choices=export_choices(snapshot.discoveries,snapshot.named,true,snapshot.simulated_utc);
    if(choices.size()!=snapshot.discoveries.size()+snapshot.named.size())
        throw std::invalid_argument("Cannot export all checked simulation orbits");
    std::string tle,kvn;
    for(const auto& c:choices) {
        const TleFile pair(c.orbit,c.suggested_number,true,c.label);
        tle+=pair.text();
        kvn+=pair.precise_text();
    }
    return append_record(root/"simulation","simulation-",0,snapshot.saved_utc,".simorbit",payload,tle,kvn);
}

std::vector<SimulationSnapshot> load_simulations(const std::filesystem::path& root) {
    const auto dir=root/"simulation";std::error_code ec;
    const auto st=std::filesystem::symlink_status(dir,ec);
    if(ec||std::filesystem::is_symlink(st)||!std::filesystem::is_directory(st))return {};
    std::vector<SimulationSnapshot> result;
    for(std::filesystem::directory_iterator i(dir,ec),end;!ec&&i!=end;i.increment(ec)) {
        const auto name=i->path().filename().string();
        if(!simulation_filename(name))continue;
        auto item=decode_simulation(i->path());if(!item)continue;
        const auto newer=[](const auto& a,const auto& b) {
            if(a.saved_utc!=b.saved_utc)return a.saved_utc>b.saved_utc;
            return a.filename>b.filename;
        };
        result.insert(std::ranges::lower_bound(result,*item,newer),std::move(*item));
        if(result.size()>max_simulations)result.pop_back();
    }
    return result;
}
}
