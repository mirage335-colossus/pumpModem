#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"
#include "datapump/satellite/noise.hpp"
#include "datapump/satellite/health.hpp"
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace datapump::satellite {

// Nominal USB filter in the satellite receiver simulation and tuning guide.
inline constexpr double usb_low_hz=300.,usb_high_hz=2700.;

// Four-character grid containing the station, or empty for an invalid site.
std::string maidenhead4(Site);
// Spacecraft-frame RF center of the diagnostic receive window.
double listening_center_hz(const Mode&);
// Index of the active caller, constant for a complete scheduled transmission.
unsigned traffic_peer(const Mode&,double utc,bool historical_digital=false);
// Some active LEO intervals also have an independently moving second caller.
bool concurrent_caller(const Mode&,double utc);
// Illustrative competing-user demand, excluding the wanted carrier.
// Independent of spacecraft availability and the receiver's observations.
double traffic_demand(const Mode&,double utc);

struct Caller {
    Site site;
    unsigned id; // Stable synthetic identity. Zero selects the fixed example for this peer.
};

// The generator can look up the same station at any point in a two-minute
// traffic cycle. Both the relayed waveform and the uplink geometry use it.
class CallerPopulation {
public:
    explicit CallerPopulation(Site listener);
    Caller caller(const Mode&,double utc,unsigned peer) const;
private:
    std::array<Site,3> fallback_;
    std::array<std::vector<Caller>,3> nearby_,distant_;
};

// QO-100's beacon has a separate, fixed transmitting station. Standalone
// audio fixtures default to a static reference uplink.
struct BeaconUplink {
    double range_km=38000,elevation_deg=30,rate_km_s=0,accel_km_s2=0;
};

// Synthetic receive traffic only. Mixed assigns a repeatable level to each
// eligible caller. Strong exercises the upper case with the same schedule.
// Four watts fixes distant LEO FT4 EIRP before either path loss or relay gain.
enum class Ft4Callers { reference, mixed, strong, field, four_watts };
// The remote station's uplink frequency policy, independent of its power.
enum class FtUplink { mixed, compensated, fixed, stepped };
enum class TrafficSignal { analog, ft4, ft8 };

// All dials are true RF in Hz. Rates are positive for recession. The geometry
// and dial describe the start of the block and may vary linearly within it.
struct TrafficFrame {
    const Mode& mode;
    double utc;
    double dial_hz;
    double downlink_rate_km_s;
    double downlink_accel_km_s2;
    double range_km;
    double elevation_deg;
    bool sender_visible;
    double uplink_rate_km_s;
    double uplink_accel_km_s2;
    double dial_rate_hz_s=0;
    // Enable the historically reported FO-29 digital experiment explicitly.
    bool historical_digital=false;
    // The encoded CQ contains this sender's four-character Maidenhead grid.
    Site sender{42.5,-71.,0};
    unsigned peer=0;
    double gain_db=0; // Receive antenna gain toward the satellite in dBi.
    double uplink_range_km=0; // Zero uses the reference uplink.
    bool auxiliary=false; // Additional relayed signal, no second noise or beacon.
    unsigned caller_id=0; // Synthetic identity, independent of the RF profile.
    NoiseEnvironment noise=NoiseEnvironment::typical;
    double altitude_km=0; // Zero uses the mode's stated reference altitude.
    double uplink_elevation_deg=90;
    // Physical scenario at the start of this block. RF drift is independent
    // of orbit Doppler and is deliberately unknown to the receiver.
    SpacecraftState health{};
    BeaconUplink beacon_up{};
    Ft4Callers ft4_callers=Ft4Callers::mixed;
    RelayModel relay_model{};
    double companion_eirp_watts=0; // pre-limiter demand of a simultaneous FT4 caller
    FtUplink ft_uplink=FtUplink::mixed;
    // Physical sender range rate at the start of the current 30 s UTC step.
    // When absent, use the frame's locally linear rate to estimate that value.
    std::optional<double> uplink_step_rate_km_s{};
};

// For a simultaneously rendered pair in the same UTC slot. Replace the
// automatic proxy for the second caller with its actual linear demand.
void share_ft4_load(TrafficFrame&,TrafficFrame&);

// Conditional wanted-carrier scenario using the same two-leg thermal model
// as Matrix planning. Digital callers include bounded uplink power control.
RelayBudget traffic_budget(const TrafficFrame&,TrafficSignal=TrafficSignal::ft4);

// Offline synthetic 8 kHz USB receiver audio. The UTC sample grid determines
// the scene regardless of wall-clock speed. Render contiguous blocks of up to
// 1000 samples. A discontinuity resets phase history. No truth is passed to a
// decoder. The model is a scenario, with no measured absolute power guarantee.
struct BurstCoverage {
    bool complete=false,in_band=false;
    bool ft8=false;
    // Isolated signal to white noise, before USB filtering and other
    // callers, averaged over the whole frame in the 2500 Hz convention.
    double snr_db=0;
};
class Traffic {
public:
    Traffic();
    ~Traffic();
    Traffic(const Traffic&)=delete;
    Traffic& operator=(const Traffic&)=delete;
    void reset();
    // At most one FT frame can finish per 125 ms block. These flags are
    // instrumentation for the scene display, separate from receiver input.
    BurstCoverage render(const TrafficFrame&,std::span<float> audio);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
