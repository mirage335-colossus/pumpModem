#include "clock_control.hpp"
#include "clock_command.hpp"

#include "datapump/types.hpp"
#include "datapump/fast/session.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <string_view>
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
#include <cerrno>
#include <csignal>
#include <filesystem>
#include <fcntl.h>
#include <spawn.h>
#include <string_view>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>
extern char** environ;
#endif

namespace datapump::gui::fast_ui {
namespace {

#if defined(_WIN32) || (defined(__linux__) && !defined(__EMSCRIPTEN__))
struct ClockReadback {
    long double error_seconds;
    long double bound_seconds;
};

ClockReadback verify_clock(std::int64_t target_us,std::chrono::steady_clock::time_point target_at) {
    const auto before=std::chrono::steady_clock::now();
    const std::chrono::duration<long double> wall=std::chrono::system_clock::now().time_since_epoch();
    const auto after=std::chrono::steady_clock::now();
    const std::chrono::duration<long double> elapsed=before+(after-before)/2-target_at;
    const long double expected=target_us*.000001L+elapsed.count();
    const long double error=wall.count()-expected;
    const long double bound=std::abs(error)+std::chrono::duration<long double>(after-before).count()/2;
    if(bound>fast::ClockCorrection::application_allowance_seconds)
        throw Error("the clock was updated, but its applied value differed from the requested time by more than the 50 ms allowance");
    return {error,bound};
}
#endif

#ifdef _WIN32
class TimePrivilegeError : public Error {
public:
    using Error::Error;
};

class TimePrivilege {
public:
    TimePrivilege() {
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_ADJUST_PRIVILEGES, &token_))
            throw TimePrivilegeError("cannot inspect Windows system-time privilege: " + std::to_string(GetLastError()));
        LUID luid{};
        if (!LookupPrivilegeValueW(nullptr, L"SeSystemtimePrivilege", &luid))
            fail("cannot locate Windows system-time privilege");
        TOKEN_PRIVILEGES requested{};
        requested.PrivilegeCount = 1;
        requested.Privileges[0].Luid = luid;
        requested.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        DWORD previous_size = 0;
        if (!AdjustTokenPrivileges(token_, FALSE, &requested, sizeof(previous_), &previous_, &previous_size))
            fail("cannot enable Windows system-time privilege");
        const DWORD error = GetLastError();
        if (error == ERROR_NOT_ALL_ASSIGNED) fail("Windows system-time privilege is not assigned; run Data Pump as administrator");
        // SetSystemTime can disable the privilege on return even if it
        // started enabled. In that case AdjustTokenPrivileges made no change.
        if (previous_.PrivilegeCount == 0) previous_ = requested;
    }
    ~TimePrivilege() {
        (void)AdjustTokenPrivileges(token_, FALSE, &previous_, 0, nullptr, nullptr);
        CloseHandle(token_);
    }
    TimePrivilege(const TimePrivilege&) = delete;
    TimePrivilege& operator=(const TimePrivilege&) = delete;
private:
    [[noreturn]] void fail(const char* reason) {
        const DWORD code = GetLastError();
        CloseHandle(token_);
        throw TimePrivilegeError(std::string(reason) + " (Windows error " + std::to_string(code) + ")");
    }
    HANDLE token_ = nullptr;
    TOKEN_PRIVILEGES previous_{};
};

void check_stop(std::stop_token stop) {
    if (stop.stop_requested()) throw Error("system clock synchronization was cancelled");
}

ClockReadback set_windows_time(std::int64_t target_us,
    std::chrono::steady_clock::time_point target_at, std::stop_token stop) {
    check_stop(stop);
    constexpr std::int64_t windows_epoch_offset_us = 11'644'473'600LL * 1'000'000LL;
    {
        TimePrivilege privilege;
        check_stop(stop);
        const auto age = std::chrono::steady_clock::now() - target_at;
        if (age < std::chrono::steady_clock::duration::zero() || age > std::chrono::hours(1))
            throw Error("Fast clock time is stale or has an invalid monotonic reference");
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(age).count();
        constexpr auto max_windows_us = std::numeric_limits<std::int64_t>::max() / 10;
        if (target_us < 0 || target_us > max_windows_us - windows_epoch_offset_us - elapsed)
            throw Error("Fast clock time is outside the supported range");
        const auto ticks = static_cast<std::uint64_t>(target_us + windows_epoch_offset_us + elapsed) * 10;
        const FILETIME utc{static_cast<DWORD>(ticks),static_cast<DWORD>(ticks >> 32)};
        SYSTEMTIME value{};
        if (!FileTimeToSystemTime(&utc, &value))
            throw Error("Fast clock time cannot be represented by Windows (error " + std::to_string(GetLastError()) + ")");
        check_stop(stop);
        if (!SetSystemTime(&value))
            throw Error("Windows rejected the system clock update (error " + std::to_string(GetLastError()) + ")");
    }
    return verify_clock(target_us,target_at);
}
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
constexpr auto operation_deadline = std::chrono::seconds(8);
constexpr auto max_clock_request_age = std::chrono::hours(1);

void check_stop(std::stop_token stop) {
    if (stop.stop_requested()) throw Error("system clock synchronization was cancelled");
}

std::int64_t monotonic_microseconds(std::chrono::steady_clock::time_point value) {
    return std::chrono::duration_cast<std::chrono::microseconds>(value.time_since_epoch()).count();
}

bool trusted_root_path(const std::filesystem::path& path) {
    std::error_code ec;
    const auto canonical = std::filesystem::canonical(path, ec);
    if (ec || canonical != path) return false;
    auto component = canonical.root_path();
    for (const auto& part : canonical.relative_path()) {
        component /= part;
        struct stat st{};
        if (::lstat(component.c_str(), &st) != 0 || S_ISLNK(st.st_mode) ||
            (component == canonical && !S_ISREG(st.st_mode)) ||
            (component != canonical && !S_ISDIR(st.st_mode)) || st.st_uid != 0 ||
            (st.st_mode & (S_IWGRP | S_IWOTH)) != 0 ||
            (component == canonical && (st.st_mode & S_IXUSR) == 0)) return false;
    }
    return true;
}

std::string clock_executable() {
    // This procfs link identifies the running inode even if its pathname
    // is renamed or replaced while sudo is starting.
    const auto path="/proc/"+std::to_string(::getpid())+"/exe";
    const int fd=::open(path.c_str(),O_RDONLY|O_CLOEXEC);
    if(fd<0)throw Error("cannot open the running Data Pump executable: "+std::string(std::strerror(errno)));
    struct Descriptor {int fd;~Descriptor(){::close(fd);}} descriptor{fd};
    struct stat info{};
    if(::fstat(fd,&info)!=0||!S_ISREG(info.st_mode)||(info.st_uid!=::geteuid()&&info.st_uid!=0))
        throw Error("the Data Pump executable must be owned by the current user or root");
    constexpr mode_t shared_write=S_IWGRP|S_IWOTH;
    if(info.st_mode&shared_write) {
        if(info.st_uid!=::geteuid()||::fchmod(fd,info.st_mode&07777&~shared_write)!=0)
            throw Error("cannot remove group and other write permissions from the running Data Pump executable");
    }
    return path;
}

std::filesystem::path sudo_path() {
    for (const auto* candidate : {"/usr/bin/sudo", "/bin/sudo"}) {
        if (::access(candidate, X_OK) == 0 && trusted_root_path(candidate)) return candidate;
    }
    throw Error("sudo -n is unavailable for clock synchronization");
}

void run_clock_command(const std::vector<std::string>& arguments, std::stop_token stop) {
    check_stop(stop);
    const auto sudo = sudo_path();
    const auto executable = clock_executable();
    check_stop(stop);
    std::vector<std::string> storage{sudo.string(), "-n", "-u", "root", "--", executable};
    storage.insert(storage.end(), arguments.begin(), arguments.end());
    std::vector<char*> argv;
    argv.reserve(storage.size() + 1);
    for (auto& arg : storage) argv.push_back(arg.data());
    argv.push_back(nullptr);
    pid_t child = -1;
    posix_spawn_file_actions_t files;
    if(::posix_spawn_file_actions_init(&files)!=0)
        throw Error("cannot prepare the sudo clock command");
    struct FileActions {posix_spawn_file_actions_t& value;~FileActions(){::posix_spawn_file_actions_destroy(&value);}} actions{files};
    // An empty search entry in a development binary's loader path can use
    // the working directory. Start the privileged command in the system root.
    if(::posix_spawn_file_actions_addchdir_np(&files,"/")!=0)
        throw Error("cannot set the sudo clock command working directory");
    posix_spawnattr_t attributes;
    if (::posix_spawnattr_init(&attributes) != 0)
        throw Error("cannot initialize the sudo clock command");
    const int group_error = ::posix_spawnattr_setpgroup(&attributes, 0);
    const int flags_error = group_error == 0
        ? ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP) : group_error;
    if (flags_error != 0) {
        ::posix_spawnattr_destroy(&attributes);
        throw Error("cannot isolate the sudo clock command");
    }
    const int spawned = ::posix_spawn(&child, sudo.c_str(), &files, &attributes, argv.data(), environ);
    ::posix_spawnattr_destroy(&attributes);
    if (spawned != 0)
        throw Error("cannot start sudo for clock synchronization: " + std::string(std::strerror(spawned)));

    const auto deadline = std::chrono::steady_clock::now() + operation_deadline;
    int status = 0;
    for (;;) {
        const auto waited = ::waitpid(child, &status, WNOHANG);
        if (waited == child) break;
        if (waited < 0 && errno != EINTR) {
            (void)::kill(-child, SIGKILL);
            while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
            throw Error("cannot wait for the sudo clock command");
        }
        if (stop.stop_requested() || std::chrono::steady_clock::now() >= deadline) {
            (void)::kill(-child, SIGTERM);
            const auto terminate_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
            while (std::chrono::steady_clock::now() < terminate_deadline) {
                const auto stopped = ::waitpid(child, &status, WNOHANG);
                if (stopped == child) break;
                if (stopped < 0 && errno != EINTR) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            if (::waitpid(child, &status, WNOHANG) == 0) {
                (void)::kill(-child, SIGKILL);
                while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
            }
            if (stop.stop_requested()) throw Error("system clock synchronization was cancelled");
            throw Error("sudo -n clock command timed out");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return;
    if (WIFEXITED(status) && WEXITSTATUS(status) == clock_permission_denied)
        throw Error("sudo -n started Data Pump, but the process lacks the system-time privilege");
    throw Error("sudo -n could not run the Data Pump clock command (exit " +
        (WIFEXITED(status) ? std::to_string(WEXITSTATUS(status)) : std::string("signal")) + ")");
}

void set_linux_time(std::int64_t target_us,
    std::chrono::steady_clock::time_point target_at, std::stop_token stop) {
    check_stop(stop);
    const auto age = std::chrono::steady_clock::now() - target_at;
    if (age < std::chrono::steady_clock::duration::zero() || age > max_clock_request_age)
        throw Error("Fast clock time is stale or has an invalid monotonic reference");
    const auto ref_us = monotonic_microseconds(target_at);
    run_clock_command({clock_set_argument, std::to_string(target_us), std::to_string(ref_us)}, stop);
    verify_clock(target_us,target_at);
}
#endif

} // namespace

ClockControl system_clock_control() {
#ifdef _WIN32
    return {
        [](std::stop_token stop) {
            check_stop(stop);
            TimePrivilege privilege;
        },
        set_windows_time
    };
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
    return {
        [](std::stop_token stop) { run_clock_command({clock_check_argument}, stop); },
        set_linux_time
    };
#else
    return {};
#endif
}

#ifdef _WIN32
std::optional<int> handle_clock_command(int argc, char** argv) {
    if (argc < 2) return {};
    const std::string_view command(argv[1]);
    const bool check = command == clock_check_argument;
    if (!check && command != clock_set_argument) return {};
    if (argc != 2) {
        std::fputs("Data Pump Receive time: invalid clock command arguments\n", stderr);
        return 64;
    }
    try {
        if (check) {
            system_clock_control().check({});
            std::puts("Data Pump Windows clock permission check passed.");
            return 0;
        }
        const auto before = std::chrono::steady_clock::now();
        const auto utc = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::system_clock::now().time_since_epoch());
        const auto after = std::chrono::steady_clock::now();
        const auto sample_bound = std::chrono::duration<long double>(after-before).count()/2;
        if (sample_bound >= fast::ClockCorrection::application_allowance_seconds)
            throw Error("the reference clock sample is too uncertain to start the clock set");
        const auto readback = set_windows_time(utc.count(), before+(after-before)/2, {});
        const auto bound = readback.bound_seconds+sample_bound;
        if (bound > fast::ClockCorrection::application_allowance_seconds)
            throw Error("clock readback exceeded the 50 ms allowance");
        std::printf("Data Pump Windows clock readback error %+.3f ms, bound %.3f ms.\n",
            static_cast<double>(readback.error_seconds*1000), static_cast<double>(bound*1000));
        return 0;
    } catch (const TimePrivilegeError& error) {
        std::fprintf(stderr, "Data Pump Receive time: %s\n", error.what());
        return clock_permission_denied;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Data Pump Receive time: %s\n", error.what());
        return 2;
    }
}
#endif

} // namespace datapump::gui::fast_ui
