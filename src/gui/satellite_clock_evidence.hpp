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
    // Stable terrestrial transmitter identities shared with the time-scan
    // decoder. IDs identify a broadcast service, not a tuned frequency.
    enum BroadcastSource : unsigned {
        wwv_wwvh=1, wwvb=2, dcf77=3, msf=4, jjy=5,
        mikes=6, bpc=7, als162=8, rbu_rtz=9, pcsk225=10
    };
    void observe(const satellite::Detection&,double range_km,double utc);
    void observe_legacy(bool ft4,std::uint32_t caller,double midpoint_utc,
                        double timing_error_samples,double range_km,double utc);
    // `ms` is the signed adjustment to add to the host clock at the
    // observation; `fix_utc` is the decoded full UTC at that instant.
    // Only fixed-size numeric fields cross this boundary.
    void observe_broadcast(unsigned source,unsigned frequency_hz,int ms,
                           double fix_utc,double host_now);
    // A converter's carrier tick is only a fractional-second check. It
    // cannot establish or change the full-second UTC branch by itself.
    void observe_vlf_tick(unsigned converter_id,unsigned frequency_hz,
                          int phase_ms,double host_now);
    // Signed milliseconds to add to the local system clock.
    std::optional<int> proposal(double utc) const;
    // Only the observing station's estimate of physical time. Hardware
    // acknowledgements, slot evidence and scheduled TX keep host timestamps.
    std::optional<int> receive_ms(double host) const;
    double observation_utc(double host) const {return host+.001*receive_ms(host).value_or(0);}
    void reset(double discard_through_utc=0.) {
        *this={};
        discard_through_=discard_through_utc;
    }
    bool has_observations() const;
    bool has_broadcast() const;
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
    struct Point {
        double utc=0;
        int ms=0;
        double newest=0;
        int spread=0;
        bool outside_deadband=false;
    };
    // Independent, short consensus intervals give the clock rate without
    // extrapolating from any one caller's successive transmissions.
    std::array<Point,16> history_{};
    Point anchor_{};
    // Snapshot of the last corroborated phase and slope. Never a vote.
    Point coast_{};
    double coast_rate_=0;
    double discard_through_=0;
    double slope_=0; // milliseconds per second of host time
    bool repeated_rate_=false;
    struct BroadcastSample {double host=0;int ms=0;};
    // Fitted on receipt, not on every GUI tick. A projected observation
    // never advances the timestamp of the last supporting measurement.
    struct BroadcastFit {
        double host=0,ms=0,rate=0;
        double span=0;
    };
    struct BroadcastSeries {
        unsigned frequency_hz=0;
        std::array<BroadcastSample,4> recent{};
        // One point per ten-minute interval preserves a bounded multi-hour
        // rate estimate even while the scanner emits many short visits.
        std::array<BroadcastSample,24> anchors{};
        BroadcastFit fit{};
        double disputed=0;
        bool quarantined=false;
    };
    static void fit_broadcast(BroadcastSeries&,BroadcastSample);
    struct BroadcastStation {
        unsigned source=0;
        std::array<BroadcastSeries,8> frequencies{};
    };
    std::array<BroadcastStation,10> broadcast_{};
    struct VlfTick {unsigned converter=0,frequency_hz=0;double host=0;int phase_ms=0;};
    std::array<VlfTick,32> vlf_ticks_{};
    std::optional<Point> broadcast_consensus(double utc,double age,bool deadband) const;
    std::optional<Point> consensus(double utc,double age,double slope,bool deadband) const;
    void update_coast(double utc,const Sample&);
    void track(double utc,const Sample& latest);
    void track_returning_callers(double utc,const Sample& latest);
};

} // namespace datapump::gui
