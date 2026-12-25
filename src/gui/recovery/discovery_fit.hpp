#pragma once
#include "discovery_store.hpp"
#include "initial.hpp"
#include "plan.hpp"
#include "datapump/legacy/ft4_recovery.hpp"
#include <map>

namespace datapump::gui::recovery_ui {

// Single-station, anonymous downlink hypothesis. Neither an uplink
// frequency nor an association between decoded callsigns is assumed.
class DiscoveryFit {
public:
    DiscoveryFit(satellite::Site,Window,std::span<const DiscoveryOrbit> saved={});
    void observe(std::span<const legacy::Ft4Evidence>,bool reversed=false);
    void advance(double utc,std::stop_token stop={});
    std::vector<DiscoveryOrbit> predictions() const;
    std::optional<double> receive_hz(double utc);
    std::string summary() const;
private:
    struct Family {
        int id;
        bool ft8,reversed;
        double center;
        std::vector<Arc> arcs;
        std::vector<DiscoveryOrbit> alternatives;
        double frozen=0;
    };
    satellite::Site site_;
    Window window_;
    std::array<Arc,4> samples_; // Separate FT4/FT8 and ascending/descending tone sets.
    std::vector<Family> families_;
    std::vector<int> reserved_ids_;
    unsigned visit_=0;
    void close(Arc samples,bool ft8,bool reversed,double now,std::stop_token stop);
    void fit(Family& family,double now,std::stop_token stop);
};
std::string discovery_forecast(const DiscoveryOrbit&,satellite::Site,double now);
// Read-only comparison after validation. No catalog inputs enter the solver.
std::string discovery_neighbors(const DiscoveryOrbit&,const std::map<int,satellite::Orbit>&);
}
