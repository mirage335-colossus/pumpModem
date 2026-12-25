#pragma once

#include "orbit_export.hpp"

namespace datapump::gui::recovery_ui {

// Review only. Neither the live prediction loader nor discovery tracking
// consumes these snapshots. All orbit checks use the simulated clock.
struct SimulationSnapshot {
    double saved_utc=0,simulated_utc=0;
    satellite::Site site{};
    std::vector<DiscoveryOrbit> discoveries;
    std::vector<CheckedOrbit> named;
    std::string filename; // basename supplied by the loader, never used for writing
};

std::filesystem::path save_simulation(const std::filesystem::path& root,const SimulationSnapshot&);
std::vector<SimulationSnapshot> load_simulations(const std::filesystem::path& root);

}
