#pragma once

#include "datapump/virtual_radio/frame.hpp"

#include <memory>
#include <optional>

namespace datapump::virtual_radio {

// An analog path from one ground station through a catalogued spacecraft.
// gain is a linear field-amplitude ratio relative to the model's 1,000 km
// per-leg reference, including transmit power once. delay_s is positive.
// phase_rad carries the signed antenna projection only. The scene applies
// delay and carrier translation, so propagation phase is deliberately absent.
struct SatelliteLink {
    double carrier_hz = 0;
    double delay_s = 0;
    double gain = 0;
    double phase_rad = 0;
    bool inverted = false;
};

// Two-station path evaluator with cached immutable orbit propagators.
// Missing/unrecognized service, invalid geometry, a blocked leg, or an
// unavailable relay returns nullopt. No received payload is decoded here.
class SatellitePaths {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    SatellitePaths();
    ~SatellitePaths();
    SatellitePaths(SatellitePaths&&) noexcept;
    SatellitePaths& operator=(SatellitePaths&&) noexcept;
    SatellitePaths(const SatellitePaths&) = delete;
    SatellitePaths& operator=(const SatellitePaths&) = delete;
    std::optional<SatelliteLink> path(const Radio& tx, const Radio& rx, double utc);
    // Add independent, scheduled FT4 downlink audio only on uncovered RF.
    // Use the receiving station's id to preserve its filter and oscillator.
    bool listen(const Radio& receiver, double utc, Samples& output, std::uint32_t id=0);
};

} // namespace datapump::virtual_radio
