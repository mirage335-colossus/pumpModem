#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"

#include <cstddef>
#include <memory>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace datapump::satellite {

// Empirical phase correction to a *particular* input orbit and observer.
// This is not a new set of SGP4 mean elements.
struct Adjustment {
    double shift_seconds = 0;
    double rate = 0;
    double reference_utc = 0;
    static constexpr double lifetime = 7 * 86400.;
    bool current(double utc) const {
        // Live applicability begins at validation. The fitter explicitly
        // evaluates older training samples with adjusted_position().
        return utc >= reference_utc && utc < reference_utc + lifetime;
    }
    bool operator==(const Adjustment&) const = default;
};

// Evaluate a phase correction in the Earth-fixed frame at the actual UTC.
std::optional<Position> adjusted_position(const Orbit&, double utc, Site,
                                         Adjustment = {});

// Center RF of an overlapping 2400 Hz receive window. Tune a USB dial to
// center minus 1500 Hz (300–2700 Hz USB audio). Windows include the beacon and the relay passband.
double scan_center_hz(const Mode&, double utc);
// Separate sweep of a known beacon and its Doppler envelope, with a 500 Hz
// guard and known displacement range. Returns zero when no beacon is specified.
double scan_beacon_hz(const Mode&, double utc);
// Follow visits both reported carriers in separate 30-second windows.
// The nearest nominal carrier assigns a delayed hit to its own window.
double follow_beacon_hz(const Mode&,double utc);
double nearest_beacon_hz(const Mode&,double rf_hz);

class Recovery {
public:
    Recovery();
    ~Recovery();
    Recovery(Recovery&&) noexcept;
    Recovery& operator=(Recovery&&) noexcept;
    Recovery(const Recovery&) = delete;
    Recovery& operator=(const Recovery&) = delete;
    void reset();

    // Restore previously recorded measurements without starting a fit.
    // Samples may be supplied in any order. A complete restored holdout
    // is treated as already used. A partial group can still be completed.
    void seed(const Orbit&, Site, double beacon_hz, double utc,
              double received_rf_hz);
    // Snapshots retain partial passes. Orbit fitting uses the same complete
    // passes as the phase estimator, without selecting on fit residuals.
    enum class History { all, complete };
    std::vector<std::pair<double, double>> samples(History = History::all) const;
    // Pass groups with enough time coverage and samples for validation.
    std::size_t ready_passes() const;
    // Unverified phase from the last arc. Only to point a passive search
    // at a repeated opportunity. Never a forecast or a validated update.
    std::optional<double> search_phase(const Orbit&,double since) const;
    // Local phase and rate sensitivity of a validated correction, after
    // removing a constant RF intercept. Requires retained direct-beacon
    // measurements through the validation pass. No covariance is inferred.
    struct Spread {
        double seconds, rate;
    };
    std::optional<Spread> spread(const Orbit&,Adjustment,unsigned radius_miles) const;
    // Unknown station displacement can masquerade as a rate change.
    // Validate against a second later pass when planning for an area.
    static constexpr unsigned required_passes(unsigned radius_miles) {
        return radius_miles ? 5 : 4;
    }

    // Collect a live measurement and, when a new fit is due, return an
    // independent job owning its inputs. It may outlive this Recovery and
    // be executed on a worker. Empty means no fit is due. Supply the
    // current correction for this orbit and site to compare it on a later
    // pass. A job may retain it unchanged, return a replacement, or return
    // no correction if neither forecast survives validation.
    using Fit = std::function<std::optional<Adjustment>()>;
    Fit prepare(const Orbit&, Site, double beacon_hz, double utc, double received_rf_hz,
                std::optional<Adjustment> incumbent = {}, unsigned radius_miles = 0);

    // Accept only measurements of a known, stable, direct beacon. RF is
    // calibrated absolute frequency, not an audio frequency. The returned
    // correction requires separated training passes and a later holdout.
    std::optional<Adjustment> observe(const Orbit&, Site, double beacon_hz,
                                      double utc, double received_rf_hz);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
