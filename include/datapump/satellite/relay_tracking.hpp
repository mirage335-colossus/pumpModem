#pragma once

#include "datapump/satellite/detector.hpp"
#include "datapump/satellite/recovery.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace datapump::satellite {

// A decoded burst's measured downlink slope, including the virtual dial rate.
// The optional RF is the received burst frequency, never a transmitter
// frequency. The reported grid is unverified.
struct RelayObservation {
    double utc = 0, rf_drift_hz_s = 0, uncertainty_hz_s = 0;
    std::uint32_t caller = 0;
    Detection::Kind kind = Detection::ft4;
    std::optional<Site> qth{};
    std::optional<double> rf_hz{};
    bool operator==(const RelayObservation&) const = default;
};

// A local Listen-only aid. One instance per station, parent orbit and mode.
// No absolute FT transmitter frequency, position correction or TX solution.
class RelayTracking {
public:
    static constexpr unsigned required_passes=5;
    static constexpr double lifetime=86400.;
    static constexpr double maintenance_lifetime=7*86400.;
    enum Result { collecting, accepted, retained, rejected };
    // One count per caller, protocol and pass. RF evidence is diagnostic only
    // and never supplies independent votes to the phase fit.
    struct MotionSummary {
        unsigned downlink=0, fixed_uplink=0, ambiguous=0, inconsistent=0, pending=0;
    };
    // The virtual dial rate is measured over the same centered interval
    // as the decoded burst. Include every applied correction exactly once.
    static double half_interval(Detection::Kind kind) {return kind==Detection::ft8?5.:2.;}
    // Opt-in, receive-only maintenance search. The wider phase aperture and
    // rolling held-out renewal are intentionally absent from ordinary listen.
    // Set before seeding or observing; changing it clears collected evidence.
    void maintenance(bool enabled);
    void observe(const Orbit&, Site, const Mode&, unsigned radius_miles,
                 const Detection&, double virtual_dial_rate_hz_s,
                 std::optional<double> rf_hz={});
    // Close a whole pass after a long gap, even when no more signals arrive.
    void advance(double utc);
    std::optional<Adjustment> correction(double utc) const;
    std::size_t passes() const {return closed_.size();}
    std::size_t samples() const;
    // The caller must bind these observations to this exact TLE, site, radius
    // and mode when saving. Replay reconstructs all geometry and validation.
    std::vector<RelayObservation> observations() const;
    void seed(const Orbit&, Site, const Mode&, unsigned radius_miles,
              std::span<const RelayObservation>, double now);
    Result result() const {return result_;}
    bool maintenance() const {return maintenance_;}
    MotionSummary motion_summary() const;
private:
    struct Burst {
        double utc;
        std::uint32_t caller;
        double measured;
        // Predicted downlink slope for phase offsets on a 3 s grid. Ordinary
        // listening fills nine bins. Maintenance fills all 81 bins (-120..120).
        std::vector<double> predictions,downlink;
        std::vector<std::array<double,5>> fixed_uplink,fixed_slope;
        // A large maintenance search can straddle the horizon. Check
        // visibility for each hypothesis, not at the most distant one.
        std::array<bool,81> visible{};
        bool covers(double shift) const;
        double phase_limit=12;
        bool slope_valid=false, eligible=false;
        RelayObservation observation;
        double expected(double shift) const;
    };
    using Pass=std::vector<Burst>;
    std::vector<Pass> closed_;
    Pass open_;
    double last_=0,gap_=0;
    std::optional<Adjustment> fit_;
    Result result_=collecting;
    bool maintenance_=false;
    std::vector<std::pair<double,MotionSummary>> motion_history_;
    MotionSummary open_motion_{};
    MotionSummary classify(Pass&) const;
    void evaluate();
};
}
