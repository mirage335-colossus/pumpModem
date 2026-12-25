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
    void reset() {senders_={};}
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
};

} // namespace datapump::gui
