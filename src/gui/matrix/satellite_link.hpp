#pragma once

#include "datapump/matrix/link_plan.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/noise.hpp"

namespace datapump::gui::matrix_ui {
struct SatelliteSettings {
    double watts=40,gain_db=0,margin_db=13;
    satellite::NoiseEnvironment noise=satellite::NoiseEnvironment::typical;
    bool automatic_power=false;
    satellite::SpacecraftScenario scenario=satellite::SpacecraftScenario::reference;
    satellite::SpacecraftState health{};
    matrix::AveragePower courtesy=matrix::AveragePower::full;
    satellite::RelayModel relay_model{};
    satellite::OrbitScenario orbit_scenario=satellite::OrbitScenario::standard;
};

struct SatelliteLink {
    matrix::LinkInputs inputs;
    matrix::LinkPlan plan;
    double cn0_db_hz=0;    // Unrounded two-hop C/N0. No path is minus infinity.
    double ten_seconds=0;  // One raw ten-bit word including closure. Zero if no fit.
    double path_loss_db=0; // Equivalent Matrix loss, rounded up to the next dB.
    double effective_watts=0;
    satellite::RelayBudget relay;
    matrix::AveragePower courtesy=matrix::AveragePower::full;
    double mean_watts() const {return effective_watts*matrix::average_fraction(courtesy);}
};

satellite::RelayBudget satellite_budget(const satellite::Mode&,const satellite::Position& up,
                    const satellite::Position& down,SatelliteSettings);
// Common illustrative relay model for the forecast, active plan and simulated
// signal level. Both stations are assumed to have the selected antenna gain.
double satellite_cn0(const satellite::Mode&,const satellite::Position& up,
                     const satellite::Position& down,SatelliteSettings,double rx_improvement_db=0);
SatelliteLink satellite_link(const satellite::Mode&,const satellite::Position& up,
                             const satellite::Position& down,SatelliteSettings,double offset=0);
// Instantaneous angular reach from this uplink to a receiver at zero
// ellipsoid height, with the configured antenna and noise. The caller
// supplies current relay health, courtesy and any pass-held power.
// Return zero when there is no usable Matrix footprint.
double satellite_coverage_rad(const satellite::Mode&,const satellite::Position& up,
                              SatelliteSettings,double offset=0);
// Optional airtime comparison for the same instantaneous link and reserve.
// Does not change Auto or promise that a whole train fits in the pass.
std::optional<double> satellite_15hz_seconds(const SatelliteLink&);

// With an already composed acquisition train pass its full size and zero repeats.
double satellite_airtime(const matrix::Profile&,std::size_t payload_words,unsigned repeats=0,
                         unsigned quiet_slots=matrix::default_quiet_slots,std::uint64_t first_ordinal=0);

namespace detail {
// Forecast-only counterfactual. The caller must not use this quote as a
// physical transfer. Changing this ratio does not command more transmit power.
SatelliteLink sensitivity_quote(SatelliteLink,double rx_improvement_db);
}
}
