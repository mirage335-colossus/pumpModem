#include "legacy/gnss_file.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace fs=std::filesystem;
using datapump::gui::legacy_ui::write_gnss_file;

namespace {
void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

class IsolatedProfile {
public:
    IsolatedProfile() {
#ifdef _WIN32
        auto base=fs::temp_directory_path();
        path_=base/("datapump-gnss-file-test-"+
                   std::to_string(GetCurrentProcessId())+"-"+
                   std::to_string(GetTickCount64()));
        require(fs::create_directory(path_),"Could not isolate the test profile");
        std::wstring old(32768,L'\0');
        const auto length=GetEnvironmentVariableW(L"USERPROFILE",old.data(),static_cast<DWORD>(old.size()));
        if(length&&length<old.size())previous_=old.substr(0,length);
        if(!SetEnvironmentVariableW(L"USERPROFILE",path_.c_str()))
            throw std::runtime_error("Could not set isolated USERPROFILE");
#else
        std::string pattern=(fs::temp_directory_path()/"datapump-gnss-file-test-XXXXXX").string();
        std::vector<char> buffer(pattern.begin(),pattern.end());
        buffer.push_back('\0');
        char* made=::mkdtemp(buffer.data());
        if(!made)throw std::runtime_error("Could not create isolated HOME");
        path_=made;
        const char* old=std::getenv("HOME");
        if(old)previous_=old;
        if(::setenv("HOME",path_.c_str(),1)!=0)
            throw std::runtime_error("Could not set isolated HOME");
#endif
    }
    ~IsolatedProfile() {
#ifdef _WIN32
        SetEnvironmentVariableW(L"USERPROFILE",previous_?previous_->c_str():nullptr);
#else
        if(previous_)::setenv("HOME",previous_->c_str(),1);
        else ::unsetenv("HOME");
#endif
        std::error_code ignored;
        fs::remove_all(path_,ignored);
    }
    const fs::path& path() const noexcept {return path_;}
private:
    fs::path path_;
    std::optional<fs::path::string_type> previous_;
};

std::string contents(const fs::path& path) {
    std::ifstream input(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
}

void valid_replacement_and_validation() {
    IsolatedProfile profile;
    const auto destination=profile.path()/"GNSS-community";
    constexpr std::string_view first="GNSS-community v1\nlat=30.5\nlon=-97.8\n";
    constexpr std::string_view second="GNSS-community v1\nlat=41.0\nlon=-73.0\n";
    require(write_gnss_file(first),"First snapshot write failed");
    require(fs::is_regular_file(destination),"Snapshot was not created as a regular file");
    require(contents(destination)==first,"First snapshot contents differ");
#ifndef _WIN32
    const auto mode=fs::status(destination).permissions();
    require((mode&(fs::perms::group_all|fs::perms::others_all))==fs::perms::none,
            "Snapshot is accessible to group or other users");
#endif
    require(write_gnss_file(second),"Atomic replacement failed");
    require(contents(destination)==second,"Replacement snapshot contents differ");
    constexpr std::string_view multiline="GNSS-community v1\nlat=30.5\nlon=-97.8\n";
    require(write_gnss_file(multiline),"Printable multiline snapshot was rejected");
    require(contents(destination)==multiline,"Multiline snapshot contents differ");

    require(!write_gnss_file(""),"Empty record was accepted");
    require(!write_gnss_file("missing newline"),"Unterminated record was accepted");
    require(!write_gnss_file("control\tbyte\n"),"Control byte was accepted");
    require(!write_gnss_file("non-ascii \xc3\xa9\n"),"Non-ASCII record was accepted");
    std::string maximum(1024,'a');
    maximum.back()='\n';
    require(write_gnss_file(maximum),"Maximum-length record was rejected");
    std::string oversized(1025,'a');
    oversized.back()='\n';
    require(!write_gnss_file(oversized),"Oversized record was accepted");
    require(contents(destination)==maximum,"Rejected record changed the previous snapshot");
}

void refuses_non_regular_target() {
    IsolatedProfile profile;
    const auto destination=profile.path()/"GNSS-community";
    fs::create_directory(destination);
    require(!write_gnss_file("safe record\n"),"Directory target was replaced");
    require(fs::is_directory(destination),"Rejected directory target was changed");
#ifndef _WIN32
    fs::remove(destination);
    const auto victim=profile.path()/"victim";
    {
        std::ofstream output(victim,std::ios::binary);
        output<<"leave me\n";
    }
    fs::create_symlink(victim,destination);
    require(!write_gnss_file("safe record\n"),"Symlink target was accepted");
    require(fs::is_symlink(destination),"Rejected symlink was replaced");
    require(contents(victim)=="leave me\n","Symlink referent was modified");
#endif
}
}

int main() {
    try {
        valid_replacement_and_validation();
        refuses_non_regular_target();
        std::cout<<"legacy GNSS file checks passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"legacy GNSS file check failed: "<<error.what()<<'\n';
        return 1;
    }
}
