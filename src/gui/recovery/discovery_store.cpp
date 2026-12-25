#include "discovery_store.hpp"
#include "orbit_export.hpp"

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
constexpr std::size_t max_file=4096,max_candidates=32;
std::atomic_uint64_t serial{0};
}
bool verified_discovery(const DiscoveryOrbit& c,double now) {
    if(c.id<1||c.id>99999||c.orbit.norad()!=c.id||
       !std::isfinite(now)||!std::isfinite(c.verified_utc)||c.verified_utc>now||
       now-c.verified_utc>max_age||c.arcs<discovery_min_arcs||c.checks<discovery_min_slots||
       !std::isfinite(c.reference_hz)||c.reference_hz<1.e7||c.reference_hz>1.e9||
       !std::isfinite(c.rms_hz)||c.rms_hz<0||c.rms_hz>discovery_max_rms_hz||
       !std::isfinite(c.worst_hz)||c.worst_hz<0||c.worst_hz>discovery_max_check_hz||
       !std::isfinite(c.site.latitude_deg)||std::abs(c.site.latitude_deg)>90||
       !std::isfinite(c.site.longitude_deg)||std::abs(c.site.longitude_deg)>180||
       !std::isfinite(c.site.altitude_m)||std::abs(c.site.altitude_m)>10000||
       !std::isfinite(c.orbit.epoch_utc())||now-c.orbit.epoch_utc()>max_age||c.orbit.epoch_utc()>c.verified_utc)
        return false;
    const auto e=c.orbit.mean_elements();
    if(!std::isfinite(e.inclination_deg)||e.inclination_deg<0||e.inclination_deg>180||
       !std::isfinite(e.node_deg)||e.node_deg<0||e.node_deg>=360||
       !std::isfinite(e.eccentricity)||e.eccentricity<0||e.eccentricity>.06||
       !std::isfinite(e.perigee_deg)||e.perigee_deg<0||e.perigee_deg>=360||
       !std::isfinite(e.mean_anomaly_deg)||e.mean_anomaly_deg<0||e.mean_anomaly_deg>=360||
       !std::isfinite(e.revs_per_day)||e.revs_per_day<11.5||e.revs_per_day>16.35)return false;
    // Restrict this version of the recovered-prediction store to plausible
    // LEO states supported by the current blind fit and map/pass code.
    constexpr double mu=398600.8,earth=6378.135;
    const double n=e.revs_per_day*2.*std::numbers::pi/86400.;
    const double axis=std::cbrt(mu/(n*n));
    const double perigee=axis*(1.-e.eccentricity)-earth;
    const double apogee=axis*(1.+e.eccentricity)-earth;
    if(perigee<130||perigee>2000||apogee<150||apogee>3000)return false;
    auto p=c.orbit.at(c.verified_utc,c.site);
    return p&&std::isfinite(p->altitude_km)&&p->altitude_km>=80&&p->altitude_km<=3200;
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
std::filesystem::path append_record(const std::filesystem::path& dir,const std::string& prefix,
                                    int id,double now,const char* suffix,std::string_view payload) {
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
        auto path=dir/(prefix+stamp(now)+"-"+std::to_string(id)+"-"+
                       std::to_string(sequence)+suffix);
        if(create_exclusive(path,payload))return path;
    }
    throw std::runtime_error("Could not allocate unique orbit filename");
}
}

std::filesystem::path save_discovery(const std::filesystem::path& root,const DiscoveryOrbit& c,double now) {
    if(!verified_discovery(c,now))throw std::invalid_argument("Unknown orbit is not independently verified or is outside supported LEO bounds");
    return append_record(folder(root),"unknown-",c.id,now,".orbit",encode(c));
}

std::filesystem::path TleFile::save(const std::filesystem::path& root,double now) const {
    return append_record(root/"exports",simulation_?"simulation-":"recovered-",number_,now,".tle",text_);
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
}
