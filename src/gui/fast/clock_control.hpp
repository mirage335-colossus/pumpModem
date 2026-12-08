#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <stop_token>

namespace datapump::gui::fast_ui {

struct ClockControl {
    // Performs a read-only check that this installation can request a clock
    // change. Neither operation adjusts the clock unless set() is called.
    std::function<void(std::stop_token)> check;
    std::function<void(std::int64_t target_utc_microseconds,
        std::chrono::steady_clock::time_point target_at,
        std::stop_token)> set;
};

ClockControl system_clock_control();

} // namespace datapump::gui::fast_ui
