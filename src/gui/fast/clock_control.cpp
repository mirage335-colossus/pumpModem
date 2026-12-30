#include "clock_control.hpp"
#include "clock_command.hpp"
#include "../local_access.hpp"

#include "datapump/types.hpp"
#include "datapump/fast/session.hpp"
#include "datapump/virtual_radio/device.hpp"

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
    if (virtual_radio::active()) throw Error("virtual time cannot change the system clock");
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
constexpr auto max_clock_request_age = std::chrono::hours(1);

void check_stop(std::stop_token stop) {
    if (virtual_radio::active()) throw Error("virtual time cannot change the system clock");
    if (stop.stop_requested()) throw Error("system clock synchronization was cancelled");
}

std::int64_t monotonic_microseconds(std::chrono::steady_clock::time_point value) {
    return std::chrono::duration_cast<std::chrono::microseconds>(value.time_since_epoch()).count();
}

void set_linux_time(std::int64_t target_us,
    std::chrono::steady_clock::time_point target_at, std::stop_token stop) {
    check_stop(stop);
    const auto age = std::chrono::steady_clock::now() - target_at;
    if (age < std::chrono::steady_clock::duration::zero() || age > max_clock_request_age)
        throw Error("Fast clock time is stale or has an invalid monotonic reference");
    const auto ref_us = monotonic_microseconds(target_at);
    local_access::clock(false,target_us,ref_us,stop);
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
        [](std::stop_token stop) { local_access::clock(true,0,0,stop); },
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
