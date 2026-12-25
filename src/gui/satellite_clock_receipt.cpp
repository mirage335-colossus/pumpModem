#include "satellite_clock_receipt.hpp"
#include "datapump/satellite/storage.hpp"

#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string_view>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace datapump::gui {
namespace {
namespace fs=std::filesystem;
using Millis=std::int64_t;
constexpr Millis end_ms=253402300800000LL,day_ms=86400000;
constexpr std::string_view suffix="-clock.txt";
constexpr bool valid_change(int ms) {return ms!=0&&ms>=-4320&&ms<=4320;}

std::string name(Millis utc_ms) {
    using namespace std::chrono;
    const sys_time<milliseconds> t{milliseconds{utc_ms}};
    const auto start=floor<days>(t);
    const year_month_day date{start};
    const hh_mm_ss time{t-start};
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s<<std::setfill('0')<<std::setw(4)<<int(date.year())<<'-'<<std::setw(2)<<unsigned(date.month())
     <<'-'<<std::setw(2)<<unsigned(date.day())<<'-'<<std::setw(2)<<time.hours().count()
     <<'_'<<std::setw(2)<<time.minutes().count()<<'_'<<std::setw(2)<<time.seconds().count()
     <<'_'<<std::setw(3)<<time.subseconds().count()<<suffix;
    return s.str();
}
std::string record(Millis utc_ms,int delta_ms) {
    return std::to_string(utc_ms)+(delta_ms>0?" +":" ")+std::to_string(delta_ms)+"\n";
}

bool directory(const fs::path& root) {
    if(!root.is_absolute()||!satellite::local_path(root))
        throw std::invalid_argument("Expected a local clock receipt directory");
    const auto state=fs::symlink_status(root);
    if(!fs::exists(state))return false;
    if(!fs::is_directory(state))throw std::runtime_error("Invalid clock receipt directory");
#ifdef _WIN32
    if(GetFileAttributesW(root.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)
        throw std::runtime_error("Invalid clock receipt directory");
#endif
    return true;
}

// Neither a partially written receipt nor an unparseable time may silently
// bypass the 24-hour limit. Select by canonical UTC filename, never mtime.
std::optional<Millis> latest(const fs::path& root) {
    std::string newest;
    for(const auto& entry:fs::directory_iterator(root)) {
        const auto file=entry.path().filename().string();
        if(file.size()!=23+suffix.size()||!file.ends_with(suffix))continue;
        if(file>newest)newest=file;
    }
    if(newest.empty())return {};
    const auto path=root/newest;
    if(!fs::is_regular_file(fs::symlink_status(path)))
        throw std::runtime_error("Expected a regular clock receipt");
    std::array<char,32> bytes{};
    std::ifstream in(path,std::ios::binary);
    in.read(bytes.data(),bytes.size());
    const auto end=bytes.data()+in.gcount();
    Millis ms{};
    int change{};
    const auto [sep,error]=std::from_chars(bytes.data(),end,ms);
    if(in.eof()&&!in.bad()&&error==std::errc{}&&ms>=0&&ms<end_ms&&end-sep>=4&&
       *sep==' '&&(sep[1]=='+'||sep[1]=='-')) {
        const auto parsed=std::from_chars(sep+(sep[1]=='+'?2:1),end,change);
        if(parsed.ec==std::errc{}&&valid_change(change)&&name(ms)==newest&&
           record(ms,change)==std::string_view(bytes.data(),in.gcount()))return ms;
    }
    throw std::runtime_error("Invalid latest satellite clock receipt");
}

// The OS releases ownership on exit. No persistent lock or sentinel file.
class ExclusiveUpdate {
#ifdef _WIN32
    HANDLE mutex_=nullptr;
#elif !defined(__EMSCRIPTEN__)
    int directory_=-1;
#endif
public:
    explicit ExclusiveUpdate(const fs::path& root) {
#ifdef _WIN32
        (void)root;
        mutex_=CreateMutexW(nullptr,FALSE,L"Local\\DataPumpSatelliteClock");
        if(mutex_) {
            const auto state=WaitForSingleObject(mutex_,0);
            if(state==WAIT_OBJECT_0||state==WAIT_ABANDONED)return;
            CloseHandle(mutex_);
        }
#elif !defined(__EMSCRIPTEN__)
        directory_=::open(root.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(directory_>=0) {
            if(::flock(directory_,LOCK_EX|LOCK_NB)==0)return;
            ::close(directory_);
        }
#else
        (void)root;
#endif
        throw std::runtime_error("Exclusive satellite clock update unavailable");
    }
    ExclusiveUpdate(const ExclusiveUpdate&)=delete;
    ExclusiveUpdate& operator=(const ExclusiveUpdate&)=delete;
    ~ExclusiveUpdate() {
#ifdef _WIN32
        ReleaseMutex(mutex_);CloseHandle(mutex_);
#elif !defined(__EMSCRIPTEN__)
        ::close(directory_);
#endif
    }
};

struct Staging {
    fs::path dir,file,probe;
    ~Staging() {
        std::error_code ec;
        if(!probe.empty())fs::remove(probe,ec);
        if(!file.empty())fs::remove(file,ec);
        if(!dir.empty())fs::remove(dir,ec);
    }
};
}

std::optional<double> SatelliteClockReceipt::last(const fs::path& root) {
    if(directory(root))if(auto ms=latest(root))return *ms/1000.;
    return {};
}

bool SatelliteClockReceipt::apply(const fs::path& root,double utc,int delta_ms,
                                  const std::function<void()>& adjust) {
    if(!adjust||!valid_change(delta_ms)||(delta_ms> -1000&&delta_ms<1000)||!(utc>=0&&utc<end_ms/1000.))
        throw std::invalid_argument("Invalid satellite clock adjustment");
    const Millis before=std::llround(utc*1000.),corrected=before+delta_ms;
    if(corrected<0||corrected>=end_ms)throw std::invalid_argument("Invalid corrected UTC");
    const bool created=!directory(root)&&fs::create_directories(root);
    try {
        if(!directory(root))throw std::runtime_error("Clock receipt directory unavailable");
        ExclusiveUpdate guard(root);
        if(const auto previous=latest(root);previous&&before-*previous<day_ms)
            throw std::runtime_error("Satellite clock already adjusted in the last 24 hours");
        const auto destination=root/name(corrected);
        Staging stage;
        const auto temp=root/(".staging-"+name(corrected));
        if(!fs::create_directory(temp))throw std::runtime_error("Clock receipt staging unavailable");
        stage.dir=temp;
#ifndef _WIN32
        fs::permissions(stage.dir,fs::perms::owner_all,fs::perm_options::replace);
#endif
        stage.file=stage.dir/"receipt";
        std::ofstream out(stage.file,std::ios::binary);
        out<<record(corrected,delta_ms);
        out.close();
        if(!out)throw std::runtime_error("Cannot write satellite clock receipt");
        // Probe no-replace publication before changing the host clock.
        stage.probe=stage.dir/"probe";
        fs::create_hard_link(stage.file,stage.probe);
        fs::remove(stage.probe);
        adjust();
        std::error_code ec;
        fs::create_hard_link(stage.file,destination,ec);
        return !ec;
    } catch(...) {
        if(created) {
            std::error_code ec;
            fs::remove(root,ec); // Only succeeds for an empty directory.
        }
        throw;
    }
}

} // namespace datapump::gui
