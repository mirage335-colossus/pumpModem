#pragma once
#include "run.hpp"
#include "datapump/satellite/observed.hpp"

namespace datapump::satellite {class ObservationExchange;}
namespace datapump::gui::recovery_ui {
std::string recovery_utc(double utc);
struct SimulationSnapshot;
std::string simulation_outlook(const SimulationSnapshot&);
// Keep the live display independent of the parent and measurements being
// fitted by the running worker. Never project an RF hint or re-save an overlay.
struct CatalogView {
    Sky sky;
    std::map<int,double> expires;
    bool refresh(const std::filesystem::path&,const satellite::Predictions& session,
        const satellite::Predictions& baseline,std::uint64_t receiver,double utc,
        satellite::ObservationExchange*,bool reset);
private:
    satellite::Predictions data_,baseline_;
    satellite::PredictionWatcher watcher_;
    satellite::ObservedStore observed_;
};
std::string outlook(const Sky&,std::span<const unsigned> targets,unsigned radius,double utc,
                    const std::map<int,double>& expires={});
// Relay evidence follows the current receiver between searches, but only
// direct-beacon data and validated adjustments belong in prediction files.
bool session_learning_changed(const satellite::Predictions&,const satellite::Predictions&);
bool prediction_learning_changed(const satellite::Predictions&,const satellite::Predictions&);
}
