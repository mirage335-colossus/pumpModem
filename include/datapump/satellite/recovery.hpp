#pragma once

#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/orbit.hpp"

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
};

// Evaluate a phase correction in the Earth-fixed frame at the actual UTC.
std::optional<Position> adjusted_position(const Orbit&, double utc, Site,
                                         Adjustment = {});

// Center RF of an overlapping 2400 Hz receive window. Tune a USB dial to
// center minus 1500 Hz (300–2700 Hz USB audio). Windows include the beacon and the relay passband.
double scan_center_hz(const Mode&, double utc);
// Separate sweep of a known beacon and its Doppler envelope, with a 500 Hz
// guard. Returns zero when no beacon is specified.
double scan_beacon_hz(const Mode&, double utc);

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
    // Samples may be supplied in any order. A subsequent live observation
    // can trigger the same validation as an uninterrupted session.
    void seed(const Orbit&, Site, double beacon_hz, double utc,
              double received_rf_hz);
    // Chronologically sorted retained {UTC, absolute RF Hz}, at most 96.
    std::vector<std::pair<double, double>> samples() const;

    // Collect a live measurement and, when a new fit is due, return an
    // independent job owning its inputs. It may outlive this Recovery and
    // be executed on a worker. Empty means no fit is due.
    using Fit = std::function<std::optional<Adjustment>()>;
    Fit prepare(const Orbit&, Site, double beacon_hz, double utc, double received_rf_hz);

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
