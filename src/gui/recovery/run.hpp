#pragma once
#include "../bitmap.hpp"
#include "plan.hpp"
#include "radio.hpp"
#include "simulation.hpp"
#include "tracker.hpp"
#include "cold_track.hpp"
#include "orbit_export.hpp"
#include "discovery_fit.hpp"
#include "datapump/satellite/storage.hpp"

namespace datapump::gui::recovery_ui {
struct Sky {
    satellite::Site site;
    std::map<int,satellite::Orbit> orbits;
    std::map<int,satellite::Adjustment> adjustments;
    std::optional<satellite::Position> at(unsigned target,double utc) const;
};

// Receive estimates only. The worker owns this bounded in-memory bank.
// Neither the probe interval nor arming survives a stop.
struct DiscoverySession {
    satellite::Site site{};
    Window window{};
    std::uint64_t tag=0;
    double last=0;
    std::optional<DiscoveryFit> fit;
    bool matches(satellite::Site here,Window w,std::uint64_t device,double utc) const {
        return fit&&device&&tag==device&&site==here&&window.low_hz==w.low_hz&&window.high_hz==w.high_hz&&
               utc>=last&&utc-last<=arc_history_seconds;
    }
};
struct Maintenance;
struct Settings {
    Sky sky;
    std::vector<unsigned> targets;
    Bands bands=Bands::amateur;
    Scenario scenario=Scenario::intermittent;
    Antenna antenna=Antenna::omni;
    double speed=25,watts=50,duty=1,lo_hz=0;
    satellite::TxPower power{50};
    bool live=false,maintain=false;
    Maintenance* maintenance=nullptr;
    satellite::Predictions seed;
    std::string cq; // Empty means receive only. Immutable during a run.
    double discovery_center_hz=0,discovery_width_hz=10000;
    std::optional<ProbeWindow> discovery_tx; // explicit arming, never inferred from a CQ
    std::vector<DiscoveryOrbit> saved_discoveries;
    DiscoverySession* discovery_session=nullptr;
};

// Owned by the controller. Only its one recovery worker accesses a
// session. Never serialized or shared with a modem or probe planner.
struct Maintenance {
    std::map<int,Acquisition> tracks;
    satellite::Site site{};
    unsigned radius=0;
    std::uint64_t receiver=0;
    double utc=0;
    bool live=false;
    Scenario scenario{};
    Antenna antenna{};
    double watts=0;
    satellite::TxPower power{};
    bool matches(const Settings&,std::uint64_t receiver_tag,double now) const;
    void remember(const Settings&,std::uint64_t receiver_tag,double now,std::map<int,Acquisition>&);
    void resume(const Settings&,std::uint64_t receiver_tag,double now,std::map<int,Acquisition>&) const;
};

struct SweepRow {
    unsigned target;
    Window window;
    Coverage coverage;
    std::vector<unsigned char> tiles;
    std::optional<Forecast> forecast;
    double dial=0;
    unsigned visits=0,decodes=0,partials=0;
};
struct Report {
    explicit Report(const Settings&);
    std::vector<SweepRow> rows;
    std::string status,events,progress;
    // Set if any part of this run consumed the virtual radio input. Such
    // results remain visible for practice but cannot enter saved learning.
    bool virtual_source=false;
    std::shared_ptr<const satellite::Predictions> learned;
    std::map<int,satellite::Orbit> recovered; // Local RX candidates only, never shared elements.
    std::vector<CheckedOrbit> checked_orbits; // Blind fits with independent later reception only.
    double simulated_utc=0;
    std::vector<DiscoveryOrbit> discoveries;
    unsigned probes_sent=0;
    std::map<unsigned,ColdProgress> cold;
    std::string survey() const;
};
BitmapSource plot(std::vector<SweepRow>);
double wall_utc(const matrix_ui::SatelliteHardware&);
void run(const Settings&,const matrix_ui::SatelliteHardware&,Budget& station,
         std::stop_token,const std::function<void(const Report&)>& publish);
}
