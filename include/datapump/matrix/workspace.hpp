#pragma once

#include "datapump/matrix/modem.hpp"
#include "datapump/matrix/receiver.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace datapump::matrix {

inline constexpr unsigned default_workspace_percent = 75;

// A zero percentage means the default. Integer arithmetic avoids overflow in
// the percentage calculation while preserving the largest representable byte
// count.
constexpr std::uint64_t workspace_fraction(std::uint64_t available, unsigned percent = 0) {
    const auto selected = percent ? percent : default_workspace_percent;
    const auto bounded = selected > 100 ? 100 : selected;
    return (available / 100) * bounded + ((available % 100) * bounded) / 100;
}

// Native builds use OS/cgroup headroom. Browser builds use bounded WebAssembly
// module headroom because the browser does not expose a reliable physical-RAM
// availability API.
std::uint64_t workspace_available_bytes();
std::size_t workspace_budget_bytes(unsigned percent = 0);

struct WorkspaceCarrier {
    std::size_t paths = 0;
    std::size_t centers = 0;
    std::size_t rows = 0;
};

struct WorkspaceUse {
    unsigned workers = 0;
    unsigned renderer_adapters = 0;
    unsigned scoring_adapters = 0;
    // Additional, already-sized source, staging and observation storage.
    std::uint64_t simulation_source_bytes = 0;
    // Set to zero when the caller intentionally omits worker stack charging.
    std::size_t worker_stack_bytes = 0;
};

// Conservative peak live-memory estimate for a receiver and its associated
// simulation/render work. Supplied carrier geometry avoids recomputing it.
std::uint64_t estimate_workspace_bytes(const Profile&, const Search&, WorkspaceUse,
                                       std::optional<WorkspaceCarrier> = {});

// Select the lower-scratch carrier correction when the grouped route exceeds
// the budget. The selected Search must also be used by the receiver.
std::uint64_t fit_workspace_bytes(const Profile&, Search&, WorkspaceUse, std::uint64_t budget,
                                  std::optional<WorkspaceCarrier> = {});

// Throws datapump::Error when required bytes exceed the selected budget.
void require_workspace_bytes(std::size_t budget, std::uint64_t required);

// Enforce an explicitly configured Search workspace before an operation
// allocates DSP or simulation buffers. Bare Receiver instances without an
// explicit budget retain their current behavior.
void check_operation_workspace(const Profile&, Search&,
                               std::uint64_t simulation_source_bytes = 0,
                               bool can_render_on_device = false);

} // namespace datapump::matrix
