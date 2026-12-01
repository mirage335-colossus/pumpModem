#pragma once

#include <cstdint>
#include <optional>

namespace datapump::fast::fsk::active {

struct MarkerWindow {
    std::uint64_t first_start{},last_start{};
};

enum class TerminalOutcome {
    unscored, continuing_or_ambiguous, missing_terminal, scored_absent, complete
};

struct TerminalObservation {
    TerminalOutcome outcome{TerminalOutcome::unscored};
    long double minimum_margin{};
    std::uint64_t credited_ticks{};
    std::optional<std::uint64_t> completion_tick;
};

}
