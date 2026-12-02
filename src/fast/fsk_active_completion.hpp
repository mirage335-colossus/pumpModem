#pragma once

#include <cstdint>
#include <optional>

namespace datapump::fast::fsk::active {

struct MarkerWindow {
    std::uint64_t first_start{},last_start{};
};

enum class TerminalOutcome { unscored, missing_terminal, complete };

struct TerminalObservation {
    TerminalOutcome outcome{TerminalOutcome::unscored};
    long double minimum_margin{};
    std::optional<std::uint64_t> completion_tick;
};

}
