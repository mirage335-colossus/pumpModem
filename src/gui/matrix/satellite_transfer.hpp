#pragma once
#include "satellite_link.hpp"
#include "datapump/satellite/passes.hpp"

namespace datapump::gui::matrix_ui {
struct SatelliteOpportunity {
    std::size_t index;
    satellite::Pass window;
    double offset;
    satellite::Adjustment correction;
    unsigned radius_miles=0;
};
struct SatelliteTransfer {
    std::size_t index;
    SatelliteLink link;
    matrix::UtcTime opening;
    double start_utc, end_utc;
    unsigned repeats, quiet;
    std::vector<matrix::SimulationPathGain> gains;
    double residual_hz=0;
};
// Planning uses only the forecast. The physical receiver subsequently sees
// an independently perturbed relay path, with no access to the forecast fit.
std::optional<SatelliteTransfer> plan_transfer(const satellite::Orbit&,SatelliteOpportunity,
    satellite::Site station,satellite::Site peer,SatelliteSettings,double utc,
    std::size_t payload_words,unsigned quiet,std::optional<unsigned> repeats={});
void apply_transfer(matrix::Simulation&,const SatelliteTransfer&);
}
