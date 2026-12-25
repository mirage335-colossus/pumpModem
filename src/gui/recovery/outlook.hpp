#pragma once
#include "run.hpp"

namespace datapump::gui::recovery_ui {
std::string recovery_utc(double utc);
struct SimulationSnapshot;
std::string simulation_outlook(const SimulationSnapshot&);
// A fresh view of the future, computed from the exact station and the
// validated parent correction only. Never project an RF hint on the map.
std::string outlook(const Sky&,std::span<const unsigned> targets,unsigned radius,double utc);
// Relay evidence follows the current receiver between searches, but only
// direct-beacon data and validated adjustments belong in prediction files.
bool session_learning_changed(const satellite::Predictions&,const satellite::Predictions&);
bool prediction_learning_changed(const satellite::Predictions&,const satellite::Predictions&);
}
