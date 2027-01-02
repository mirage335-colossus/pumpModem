#pragma once

#include "datapump/virtual_radio/frame.hpp"
#include "datapump/satellite/orbit.hpp"

#include <memory>
#include <optional>

namespace datapump::satellite {
struct Mode;
struct SpacecraftState;
}

namespace datapump::virtual_radio {

// Public practice stress, not an estimate of physical orbit accuracy. A
// planner may use the magnitude, never the simulated sign or trajectory.
inline constexpr double sonate_drift_km_day2=6.;
inline constexpr double packet_min_amplitude=.35;
inline constexpr float packet_clip_amplitude=.999f;

// One host session owns the virtual translators, even across time jumps.
// Seed zero is the explicit nominal-frequency reference for native checks.
struct RelayTranslation {
    std::uint64_t seed=0;
    static RelayTranslation random();
    void apply(const satellite::Mode&,satellite::SpacecraftState&) const;
};

// Signed RF offsets from the VFO. The IF is centred on the VFO while
// USB/LSB occupy only one side. Used by both geometry and audio filtering.
struct RadioBand {
    double low_hz=0, high_hz=0;
    bool operator==(const RadioBand&) const = default;
};
RadioBand radio_band(Mode mode,std::uint32_t bandwidth_hz);

// The same site obstruction model applies to packet and analog links.
double installed_site_loss_db(satellite::Site,const satellite::Position&);

// An analog path from one ground station through a catalogued spacecraft.
// gain includes transmit power once. The relative reference is 1,000 km
// per leg. For ordinary Legacy SSB listening, the relay C/N0 at nominal
// drive also bounds the received amplitude. delay_s is positive.
// phase_rad carries the signed antenna projection only. The scene applies
// delay and carrier translation, so propagation phase is deliberately absent.
struct SatelliteLink {
    double carrier_hz = 0;
    double delay_s = 0;
    double gain = 0;
    double phase_rad = 0;
    bool inverted = false;
    // Set only when a linear transponder cuts into the RX aperture.
    std::optional<RadioBand> clipped_band;
};

// Two-station path evaluator with cached immutable orbit propagators.
// Missing/unrecognized service, invalid geometry, a blocked leg, or an
// unavailable relay returns nullopt. No received payload is decoded here.
class SatellitePaths {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    explicit SatellitePaths(RelayTranslation translation=RelayTranslation::random());
    ~SatellitePaths();
    SatellitePaths(SatellitePaths&&) noexcept;
    SatellitePaths& operator=(SatellitePaths&&) noexcept;
    SatellitePaths(const SatellitePaths&) = delete;
    SatellitePaths& operator=(const SatellitePaths&) = delete;
    std::optional<SatelliteLink> path(const Radio& tx, const Radio& rx, double utc);
    // Updated local orbit records for the regenerative Tunnel relay models.
    // These identifiers do not advertise an analog transponder.
    std::optional<satellite::Orbit> regenerative_orbit(std::uint32_t norad);
    // Add independent, scheduled FT4 downlink audio only on uncovered RF.
    // Use the receiving station's id to preserve its filter and oscillator.
    bool listen(const Radio& receiver, double utc, Samples& output, std::uint32_t id=0);
};

} // namespace datapump::virtual_radio
