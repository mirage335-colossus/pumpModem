#pragma once

#include "datapump/satellite/detector.hpp"
#include <array>
#include <cstdint>
#include <optional>

namespace datapump::gui {

// Live satellite slot phase only. The host supplies the date and whole
// slot number. No received message, locator or absolute time is retained.
class SatelliteClockEvidence {
public:
    void observe(const satellite::Detection&,double range_km,double utc);
    void observe_legacy(bool ft4,std::uint32_t caller,double midpoint_utc,
                        double timing_error_samples,double range_km,double utc);
    // Signed milliseconds to add to the local system clock.
    std::optional<int> proposal(double utc) const;
    // Only the observing station's estimate of physical time. Hardware
    // acknowledgements, slot evidence and scheduled TX keep host timestamps.
    double observation_utc(double host) const {
        return host+.001*proposal(host).value_or(0);
    }
    void reset(double discard_through_utc=0.) {
        *this={};
        discard_through_=discard_through_utc;
    }
    bool has_observations() const;
    // A completed step is a phase reference, never a new caller vote.
    void adjusted(double utc,int step_ms=0);
private:
    void record(bool ft4,std::uint32_t caller,double midpoint_utc,double range_km,double utc);
    struct Sample {
        double utc=0;
        std::int64_t slot=0;
        int ms=0;
    };
    struct Sender {
        std::uint32_t caller=0;
        std::array<Sample,5> samples{};
        double latest=0,disputed_until=0;
    };
    std::array<Sender,32> senders_{};
    struct Point {double utc=0;int ms=0;};
    // Independent, short consensus intervals give the clock rate without
    // extrapolating from any one caller's successive transmissions.
    std::array<Point,16> history_{};
    Point anchor_{};
    double discard_through_=0;
    double slope_=0; // milliseconds per second of host time
    bool repeated_rate_=false;
    std::optional<Point> consensus(double utc,double age,double slope,bool deadband) const;
    void track(double utc,const Sample& latest);
    void track_returning_callers(double utc,const Sample& latest);
};

} // namespace datapump::gui
