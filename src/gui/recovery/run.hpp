#pragma once
#include "../bitmap.hpp"
#include "plan.hpp"
#include "radio.hpp"
#include "simulation.hpp"
#include "tracker.hpp"
#include "cold_track.hpp"
#include "datapump/satellite/storage.hpp"

namespace datapump::gui::recovery_ui {
struct Sky {
    satellite::Site site;
    std::map<int,satellite::Orbit> orbits;
    std::map<int,satellite::Adjustment> adjustments;
    std::optional<satellite::Position> at(unsigned target,double utc) const;
};

struct Settings {
    Sky sky;
    std::vector<unsigned> targets;
    Bands bands=Bands::amateur;
    Scenario scenario=Scenario::intermittent;
    Antenna antenna=Antenna::omni;
    double speed=25,watts=50,duty=1,lo_hz=0;
    bool live=false;
    satellite::Predictions seed;
    std::string cq; // Empty means receive only. Immutable during a run.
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
    std::shared_ptr<const satellite::Predictions> learned;
    std::map<int,satellite::Orbit> recovered; // Local RX candidates only, never shared elements.
    double simulated_utc=0;
    std::map<unsigned,ColdProgress> cold;
    std::string survey() const;
};
BitmapSource plot(std::vector<SweepRow>);
double wall_utc(const matrix_ui::SatelliteHardware&);
void run(const Settings&,const matrix_ui::SatelliteHardware&,Budget& station,
         std::stop_token,const std::function<void(const Report&)>& publish);
}
