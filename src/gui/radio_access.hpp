#pragma once

#include "local_access.hpp"

#include <chrono>
#include <cerrno>
#include <filesystem>
#include <string>
#include <vector>

namespace datapump::gui::local_access::detail {

struct RadioIdentity {
    std::filesystem::path hub;
    std::string serial, generation;
    bool operator==(const RadioIdentity&) const = default;

    bool paired_with(const RadioIdentity& b) const {
        return !hub.empty() && hub == b.hub && serial.ends_with('A') && b.serial.ends_with('B') &&
               serial.substr(0, serial.size()-1) == b.serial.substr(0, b.serial.size()-1);
    }
};

inline constexpr auto prompt_timeout = std::chrono::seconds(120);
struct CommandResult {
    int status;
    std::string error; // Transport, timeout or cancellation. Never retry these.
};

// The broker supplies only pinned descriptors. No command, pathname or UID
// is accepted from the GUI. Never install a passwordless polkit policy.
template<class Trusted, class Invoke, class Unchanged, class Accessible>
std::string grant_radio(unsigned uid, int pid, int port, int companion, bool& declined,
                        Trusted trusted, Invoke invoke, Unchanged unchanged, Accessible accessible) {
    constexpr auto changed = "IC-7100 device changed during permission setup";
    constexpr auto denied = "IC-7100 access was not authorized. Restart Data Pump to retry or check desktop authentication";
    if(!unchanged())return changed;
    if(accessible())return {};
    if(declined)return denied;
    if(!trusted("/usr/bin/setfacl"))return "Install the acl package for automatic IC-7100 access";
    const auto pin=[pid](int fd) {
        return "/proc/"+std::to_string(pid)+"/fd/"+std::to_string(fd);
    };
    const auto command=[&](std::vector<std::string> args,auto timeout) {
        args.insert(args.end(),{"/usr/bin/setfacl","-m","u:"+std::to_string(uid)+":rw","--",pin(port)});
        if(companion>=0)args.push_back(pin(companion));
        return invoke(args,timeout);
    };
    if(trusted("/usr/bin/sudo")) {
        const auto result=command({"/usr/bin/sudo","-n","-u","root","--"},std::chrono::seconds(8));
        if(!result.error.empty())return result.error;
        if(!unchanged())return changed;
        if(accessible())return {};
        if(!result.status)return "IC-7100 access is still denied after setfacl. Check device policy";
    }
    if(!trusted("/usr/bin/pkexec"))
        return "IC-7100 access denied. Install pkexec and a desktop authentication agent or grant serial access";
    const auto result=command({"/usr/bin/pkexec","--disable-internal-agent"},prompt_timeout);
    if(result.status==-ETIMEDOUT) {
        declined=true;
        return "IC-7100 authorization timed out. Restart Data Pump to retry";
    }
    if(!result.error.empty())return result.error;
    if(!unchanged())return changed;
    if(accessible())return {};
    // The monitor retries on a timer. Dismissing the system dialog must not
    // start another prompt on the next retry, even if USB numbering changes.
    declined=true;
    if(result.status==126)return "IC-7100 authorization dismissed. Restart Data Pump to retry";
    if(result.status==127)return denied;
    return "Could not grant IC-7100 access. Check device ACL support and restart Data Pump to retry";
}
}
