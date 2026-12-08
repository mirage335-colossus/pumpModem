#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <limits>
#include <string_view>
#include <sys/syscall.h>
#include <unistd.h>
#include <linux/capability.h>

namespace {
bool parse_i64(const char* input, std::int64_t& output) {
    if (!input || !*input) return false;
    const char* end = input;
    while (*end) ++end;
    const auto result = std::from_chars(input, end, output, 10);
    return result.ec == std::errc{} && result.ptr == end;
}

bool has_clock_capability() {
    __user_cap_header_struct header{};
    header.version = _LINUX_CAPABILITY_VERSION_3;
    header.pid = 0;
    __user_cap_data_struct data[2]{};
    if (::syscall(SYS_capget, &header, data) != 0) return false;
    constexpr unsigned cap = 25; // CAP_SYS_TIME
    return (data[cap / 32].effective & (1U << (cap % 32))) != 0;
}

int fail(const char* message, int code = 1) {
    std::fprintf(stderr, "datapump-clock: %s", message);
    if (code == 2) std::fprintf(stderr, " (errno %d)", errno);
    std::fputc('\n', stderr);
    return code;
}
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--check") {
        if (::geteuid() != 0 || !has_clock_capability())
            return fail("root with CAP_SYS_TIME is required", 77);
        timespec now{};
        if (::clock_gettime(CLOCK_REALTIME, &now) != 0)
            return fail("cannot read realtime clock", 2);
        return 0;
    }
    if (argc != 4 || std::string_view(argv[1]) != "--set")
        return fail("usage: datapump-clock --check | --set <utc-us> <monotonic-reference-us>", 64);
    if (::geteuid() != 0 || !has_clock_capability())
        return fail("root with CAP_SYS_TIME is required", 77);

    std::int64_t target_us = 0;
    std::int64_t reference_us = 0;
    if (!parse_i64(argv[2], target_us) || !parse_i64(argv[3], reference_us) ||
        target_us <= 0 || reference_us < 0)
        return fail("invalid numeric time argument", 64);
    if (static_cast<std::uint64_t>(target_us / 1'000'000LL) >
        static_cast<std::uint64_t>(std::numeric_limits<time_t>::max()))
        return fail("UTC time is out of range", 64);
    timespec mono{};
    if (::clock_gettime(CLOCK_MONOTONIC, &mono) != 0)
        return fail("cannot read monotonic clock", 2);
    const auto now_us = static_cast<std::int64_t>(mono.tv_sec) * 1'000'000LL + mono.tv_nsec / 1000;
    if (now_us < reference_us || now_us - reference_us > 3'600'000'000LL)
        return fail("monotonic reference is invalid or more than one hour old", 64);
    const auto elapsed = now_us - reference_us;
    if (target_us > std::numeric_limits<std::int64_t>::max() - elapsed)
        return fail("UTC time overflow", 64);
    const auto corrected_us = target_us + elapsed;
    if (static_cast<std::uint64_t>(corrected_us / 1'000'000LL) >
        static_cast<std::uint64_t>(std::numeric_limits<time_t>::max()))
        return fail("UTC time is out of range", 64);
    timespec corrected{};
    corrected.tv_sec = static_cast<time_t>(corrected_us / 1'000'000LL);
    corrected.tv_nsec = static_cast<long>((corrected_us % 1'000'000LL) * 1000LL);
    if (::clock_settime(CLOCK_REALTIME, &corrected) != 0)
        return fail("clock_settime failed", 2);
    return 0;
}
