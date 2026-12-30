#pragma once

#include "datapump/satellite/passes.hpp"
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace datapump::gui {
namespace legacy_ui { class Controller; }
namespace matrix_ui { class Controller; }
namespace tunnel_ui { class Controller; }

// Snapshot of one satellite's current tab selection. Orbit is cheaply
// copyable and immutable, so a vector of targets can safely outlive the UI
// frame and be moved to a prediction worker.
struct PassTarget {
    int norad=0;
    satellite::Orbit orbit;
    satellite::Site site{};
    satellite::Adjustment adjustment{};
    double minimum_elevation_deg=5;
    bool enabled=true;
};

// Earliest future rising crossing among the enabled targets. An ongoing pass
// is skipped so repeated use advances through later passes. A continuously
// visible object has no rising crossing and cannot be selected by this API.
std::optional<double> next_enabled_pass_start(std::span<const PassTarget>,double now_utc,
    double horizon_seconds=satellite::pass_forecast_seconds);

// Snapshot the enabled satellite candidates from the relevant current tab.
// The result owns immutable Orbit copies and is safe to move to a worker.
std::vector<PassTarget> virtual_pass_targets(const legacy_ui::Controller&,
    const matrix_ui::Controller&,const tunnel_ui::Controller&,
    std::string_view modem,bool satellite,
    bool matrix_satellite);

} // namespace datapump::gui
