#include "clock_command.hpp"

#if defined(__linux__) && !defined(__EMSCRIPTEN__)
#include <cerrno>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <limits>
#include <linux/capability.h>
#include <string_view>
#include <sys/syscall.h>
#include <unistd.h>

namespace datapump::gui::fast_ui {
namespace {

constexpr int invalid_clock_arguments = 64;
constexpr int clock_system_error = 2;

bool parse_i64(std::string_view input, std::int64_t& output) {
    const auto end = input.data() + input.size();
    const auto result = std::from_chars(input.data(), end, output);
    return result.ec == std::errc{} && result.ptr == end;
}

bool has_clock_capability() {
    __user_cap_header_struct header{};
    header.version = _LINUX_CAPABILITY_VERSION_3;
    __user_cap_data_struct data[2]{};
    if (::syscall(SYS_capget, &header, data) != 0) return false;
    return (data[CAP_SYS_TIME / 32].effective & (1U << (CAP_SYS_TIME % 32))) != 0;
}

int clock_error(const char* message, int code) {
    const auto error = errno;
    std::fprintf(stderr, "Data Pump Receive time: %s", message);
    if (code == clock_system_error) std::fprintf(stderr, " (errno %d)", error);
    std::fputc('\n', stderr);
    return code;
}

int apply_clock_time(std::int64_t target_us, std::int64_t reference_us) {
    timespec mono{};
    if (::clock_gettime(CLOCK_MONOTONIC, &mono) != 0)
        return clock_error("cannot read monotonic clock", clock_system_error);
    const auto now_us = static_cast<std::int64_t>(mono.tv_sec) * 1'000'000LL + mono.tv_nsec / 1000;
    if (now_us < reference_us || now_us - reference_us > 3'600'000'000LL)
        return clock_error("monotonic reference is invalid or more than one hour old", invalid_clock_arguments);
    const auto elapsed = now_us - reference_us;
    if (target_us > std::numeric_limits<std::int64_t>::max() - elapsed)
        return clock_error("UTC time overflow", invalid_clock_arguments);
    const auto corrected_us = target_us + elapsed;
    if (static_cast<std::uint64_t>(corrected_us / 1'000'000LL) >
        static_cast<std::uint64_t>(std::numeric_limits<std::time_t>::max()))
        return clock_error("UTC time is out of range", invalid_clock_arguments);
    const timespec corrected{static_cast<std::time_t>(corrected_us / 1'000'000LL),
        static_cast<long>((corrected_us % 1'000'000LL) * 1000LL)};
    if (::clock_settime(CLOCK_REALTIME, &corrected) != 0)
        return clock_error("clock_settime failed", clock_system_error);
    return 0;
}

} // namespace

std::optional<int> handle_clock_command(int argc, char** argv) {
    if (argc < 2) return {};
    const std::string_view command(argv[1]);
    const bool check = command == clock_check_argument;
    if (!check && command != clock_set_argument) return {};
    if (argc != (check ? 2 : 4))
        return clock_error("invalid clock command arguments", invalid_clock_arguments);
    std::int64_t target_us = 0, reference_us = 0;
    if (!check && (!parse_i64(argv[2], target_us) || !parse_i64(argv[3], reference_us) ||
        target_us <= 0 || reference_us < 0))
        return clock_error("invalid numeric time argument", invalid_clock_arguments);
    if (::geteuid() != 0 || !has_clock_capability())
        return clock_error("root with CAP_SYS_TIME is required", clock_permission_denied);
    if (!check) return apply_clock_time(target_us, reference_us);
    timespec now{};
    if (::clock_gettime(CLOCK_REALTIME, &now) != 0)
        return clock_error("cannot read realtime clock", clock_system_error);
    return 0;
}

} // namespace datapump::gui::fast_ui
#endif
