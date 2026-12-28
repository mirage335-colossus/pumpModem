#pragma once

#include "datapump/satellite/recovery.hpp"
#include "datapump/tunnel/simulation.hpp"

#include <array>
#include <cstdint>

namespace datapump::tunnel {

// APRS only. These are transmitter output and RF frequency, not EIRP.
inline constexpr double sonate_output_dbm=26.989700043360187;
inline constexpr double sonate_frequency_hz=145825000.;
enum class SonateStatus { repeated, inactive, horizon, greeting, busy, weak_uplink };
struct SonateScenario {
    // The scenario is conditional on activation. No schedule or TX permission.
    bool active=true;
    std::uint64_t seed=1;
    // The same physical, linearly polarized element serves both directions.
    // Its unknown orientation is drawn once for the pass. Zero models an
    // inertially steady attitude. 5 deg/s models the initial post-launch rate.
    double spin_deg_s=0, spacecraft_loss_db=2, vertical_tecu=5;
    double tx_watts=50, tx_gain_dbi=0, uplink_midpoint_dbm=-113;
    double greeting_seconds=1, busy_fraction=.04, busy_period_seconds=173;
};
struct SonateGeometry {
    double start_utc=0, up_seconds=0, down_seconds=0, delay_seconds=0;
    satellite::Site source{},destination{};
    std::array<satellite::Position,3> up{},down{};
};
// Capture both endpoints and midpoints of the uplink and regenerated reply.
SonateGeometry sonate_geometry(const satellite::Orbit&,const satellite::Adjustment&,
    satellite::Site source,satellite::Site destination,double start_utc,
    double up_seconds=1.95,double down_seconds=1.95,double delay_seconds=.35);

struct SonateExchange {
    SonateStatus status=SonateStatus::inactive;
    // Weakest sampled uplink, midpoint downlink before and after antenna losses.
    double uplink_dbm=0, eirp_dbm=0, cn0_db_hz=0;
    DownlinkConfig channel;
};
// The base config supplies net receive gain, indoor loss, noise, spread and
// receiver settings. Geometry replaces its scalar path loss and generic fade.
// Evaluate only local simulation data. The result cannot key a radio.
SonateExchange sonate_exchange(const SonateGeometry&,const SonateScenario&,const DownlinkConfig&);
} // namespace datapump::tunnel
