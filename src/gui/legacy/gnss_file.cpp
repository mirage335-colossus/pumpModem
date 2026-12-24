#include "gnss_file.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace datapump::gui::legacy_ui {
namespace {

bool valid_record(std::string_view record) noexcept {
    if(record.empty()||record.size()>1024||record.back()!='\n')return false;
    for(unsigned char byte:record)
        if(byte!='\n'&&(byte<0x20||byte>0x7e))return false;
    return true;
}

#ifdef _WIN32
bool local_profile(std::wstring_view profile) {
    // Accept only an ordinary absolute drive path on a local fixed disk.
    // USERPROFILE can be redirected to a UNC share or device namespace.
    if(profile.size()<3||!((profile[0]>=L'A'&&profile[0]<=L'Z')||
                          (profile[0]>=L'a'&&profile[0]<=L'z'))||
       profile[1]!=L':'||(profile[2]!=L'\\'&&profile[2]!=L'/'))return false;
    wchar_t root[4]{profile[0],L':',L'\\',L'\0'};
    if(GetDriveTypeW(root)!=DRIVE_FIXED)return false;
    const std::wstring path(profile);
    const DWORD attributes=GetFileAttributesW(path.c_str());
    return attributes!=INVALID_FILE_ATTRIBUTES&&
           (attributes&FILE_ATTRIBUTE_DIRECTORY)!=0&&
           (attributes&FILE_ATTRIBUTE_REPARSE_POINT)==0;
}

std::atomic<std::uint64_t> sequence{0};

bool replace_windows(std::wstring_view profile,std::string_view record) noexcept {
    try {
        if(!local_profile(profile))return false;
        std::wstring destination(profile);
        while(destination.size()>3&&destination.back()==L'\\')destination.pop_back();
        destination+=L"\\GNSS-community";
        WIN32_FIND_DATAW found{};
        HANDLE existing=FindFirstFileW(destination.c_str(),&found);
        if(existing!=INVALID_HANDLE_VALUE) {
            FindClose(existing);
            if((found.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)||
               (found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||
               (found.dwFileAttributes&FILE_ATTRIBUTE_DEVICE))return false;
        } else {
            const DWORD error=GetLastError();
            if(error!=ERROR_FILE_NOT_FOUND&&error!=ERROR_PATH_NOT_FOUND)return false;
        }

        const auto nonce=sequence.fetch_add(1,std::memory_order_relaxed);
        std::wstring temporary(destination);
        temporary+=L".tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(nonce);
        HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                                FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        bool ok=true;
        std::size_t offset=0;
        while(offset<record.size()) {
            const DWORD chunk=static_cast<DWORD>(std::min<std::size_t>(
                record.size()-offset,static_cast<std::size_t>(1U<<20)));
            DWORD written=0;
            if(!WriteFile(file,record.data()+offset,chunk,&written,nullptr)||written!=chunk) {
                ok=false;break;
            }
            offset+=written;
        }
        if(ok&&!FlushFileBuffers(file))ok=false;
        if(!CloseHandle(file))ok=false;
        if(ok) {
            WIN32_FIND_DATAW current{};
            HANDLE found_now=FindFirstFileW(destination.c_str(),&current);
            if(found_now!=INVALID_HANDLE_VALUE) {
                FindClose(found_now);
                if((current.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)||
                   (current.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||
                   (current.dwFileAttributes&FILE_ATTRIBUTE_DEVICE))ok=false;
            } else {
                const DWORD error=GetLastError();
                if(error!=ERROR_FILE_NOT_FOUND&&error!=ERROR_PATH_NOT_FOUND)ok=false;
            }
        }
        if(ok&&MoveFileExW(temporary.c_str(),destination.c_str(),
                           MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
        DeleteFileW(temporary.c_str());
        return false;
    } catch(...) {return false;}
}
#else
std::atomic<std::uint64_t> sequence{0};

bool write_all(int fd,std::string_view record) noexcept {
    std::size_t offset=0;
    while(offset<record.size()) {
        const auto n=::write(fd,record.data()+offset,record.size()-offset);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return false;
        offset+=static_cast<std::size_t>(n);
    }
    return true;
}

bool replace_posix(const char* home,std::string_view record) noexcept {
    if(!home||home[0]!='/')return false;
    const int dir=::open(home,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(dir<0)return false;
    struct stat directory{};
    bool ok=::fstat(dir,&directory)==0&&S_ISDIR(directory.st_mode)&&directory.st_uid==::geteuid();
    struct stat target{};
    if(ok) {
        if(::fstatat(dir,"GNSS-community",&target,AT_SYMLINK_NOFOLLOW)==0)
            ok=S_ISREG(target.st_mode)&&target.st_uid==::geteuid();
        else if(errno!=ENOENT)ok=false;
    }
    if(!ok) {::close(dir);return false;}

    char temporary[96]{};
    int fd=-1;
    for(unsigned attempt=0;attempt<32&&fd<0;++attempt) {
        const auto nonce=sequence.fetch_add(1,std::memory_order_relaxed);
        const auto pid=static_cast<unsigned long>(::getpid());
        const auto count=std::snprintf(temporary,sizeof temporary,".GNSS-community.tmp-%lu-%llu",
            pid,static_cast<unsigned long long>(nonce));
        if(count<=0||static_cast<std::size_t>(count)>=sizeof temporary)break;
        fd=::openat(dir,temporary,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
        if(fd<0&&errno!=EEXIST)break;
    }
    if(fd<0) {::close(dir);return false;}
    ok=write_all(fd,record)&&::fsync(fd)==0;
    if(::close(fd)!=0)ok=false;
    if(ok) {
        // Recheck before replacing. renameat replaces a symlink itself and
        // never follows it, so a concurrent substitution cannot redirect I/O.
        if(::fstatat(dir,"GNSS-community",&target,AT_SYMLINK_NOFOLLOW)==0)
            ok=S_ISREG(target.st_mode)&&target.st_uid==::geteuid();
        else ok=errno==ENOENT;
    }
    if(ok)ok=::renameat(dir,temporary,dir,"GNSS-community")==0;
    if(ok)ok=::fsync(dir)==0;
    if(!ok)::unlinkat(dir,temporary,0);
    ::close(dir);
    return ok;
}
#endif
}

bool write_gnss_file(std::string_view record) noexcept {
    if(!valid_record(record))return false;
    try {
#ifdef _WIN32
        std::wstring profile(32768,L'\0');
        const DWORD length=GetEnvironmentVariableW(L"USERPROFILE",profile.data(),
                                                   static_cast<DWORD>(profile.size()));
        if(length==0||length>=profile.size())return false;
        profile.resize(length);
        return replace_windows(profile,record);
#else
        return replace_posix(std::getenv("HOME"),record);
#endif
    } catch(...) {return false;}
}

} // namespace datapump::gui::legacy_ui
