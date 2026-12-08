#pragma once

#if defined(_WIN32) || (defined(__linux__) && !defined(__EMSCRIPTEN__))
#include <optional>

namespace datapump::gui::fast_ui {

inline constexpr char clock_check_argument[] = "--receive-time-clock-check";
inline constexpr char clock_set_argument[] = "--receive-time-clock-set";
inline constexpr int clock_permission_denied = 77;

// Returns an exit status for the internal clock commands before GUI startup.
std::optional<int> handle_clock_command(int argc, char** argv);

} // namespace datapump::gui::fast_ui
#endif
