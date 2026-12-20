#pragma once

#include "datapump/satellite/catalog.hpp"
#include <memory>
#include <span>

namespace datapump::satellite {

// Spacecraft-frame RF center of the diagnostic receive window.
double listening_center_hz(const Mode&);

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
};

// Offline synthetic 8 kHz USB receiver audio. The UTC sample grid determines
// the scene regardless of wall-clock speed. Render contiguous blocks of up to
// 1000 samples. A discontinuity resets phase history. No truth is passed to a
// decoder. The model is a scenario, with no measured absolute power guarantee.
class Traffic {
public:
    Traffic();
    ~Traffic();
    Traffic(const Traffic&)=delete;
    Traffic& operator=(const Traffic&)=delete;
    void reset();
    void render(const TrafficFrame&,std::span<float> audio);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
