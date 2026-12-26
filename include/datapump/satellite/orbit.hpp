#pragma once

#include "datapump/satellite/catalog.hpp"

#include <memory>
#include <limits>
#include <optional>
#include <string_view>

namespace datapump::satellite {

// Physical-path simulations only. Never adjust the prediction with this.
enum class OrbitScenario { standard, exact, early, late };

// Geodetic WGS-84, east-positive longitude, ellipsoid height.
struct Site {
    double latitude_deg = 0;
    double longitude_deg = 0;
    double altitude_m = 0;
    bool operator==(const Site&) const = default;
};

struct Position {
    double latitude_deg, longitude_deg, altitude_km; // satellite subpoint
    double azimuth_deg, elevation_deg;              // observer, north through east
    double range_km, range_rate_km_s;               // positive when receding
    // Earth-fixed speed used to bound the change in projected velocity
    // across stationary observing sites. Negative means unavailable.
    double fixed_speed_km_s=-1;
    // Same velocity projected on the observing site's geodetic vertical.
    double fixed_up_km_s=std::numeric_limits<double>::quiet_NaN();
};

// Full precision mean elements used to initialize the local SGP4 model.
// These are not a TLE and do not carry a NORAD identity or drag estimate.
struct MeanElements {
    double inclination_deg=0,node_deg=0,eccentricity=0,perigee_deg=0,
           mean_anomaly_deg=0,revs_per_day=0;
};

// Immutable initialized elements. Each evaluation uses its own mutable SGP4
// state, allowing copies and concurrent calls in any time order.
class Orbit {
public:
    // Throws std::invalid_argument for malformed, unsupported, or invalid TLEs.
    Orbit(std::string_view line1, std::string_view line2);
    // Initializes SGP4 directly from a validated mean-elements record. If the
    // companion TLE is present it is checked as the rounded representation.
    explicit Orbit(const Elements&);
    explicit Orbit(const GeneralPerturbations&);
    // Initialize SGP4 directly from full-precision mean elements. This does
    // not create or serialize a TLE. Rates and BSTAR are zero. Angles are
    // degrees, epoch is Unix UTC seconds, and motion is revolutions/day.
    // Temporary recovered IDs remain five-digit. Use from_observed_elements
    // when an observed fit must retain a real Alpha-5 NORAD identity.
    static Orbit from_mean_elements(int norad, double epoch_utc,
                                    double inclination_deg, double node_deg,
                                    double eccentricity, double perigee_deg,
                                    double mean_anomaly_deg, double revs_per_day);
    // A local Doppler fit, never a catalog publication. Only nonnegative
    // fitted drag within the narrow range is supported. A fixed, positive
    // published BSTAR can also be retained unchanged for a low orbiter.
    static constexpr double max_observed_bstar=2.e-4;
    static Orbit from_observed_elements(int norad, double epoch_utc,
                                        MeanElements elements, double bstar, const Orbit* fixed_drag = nullptr);
    // A separately checked local adjustment near a high-drag publication.
    // Only the original catalog orbit may anchor the interval.
    static Orbit from_published_drag(const Orbit& publication, double epoch_utc,
                                     MeanElements elements, double bstar);
    // Short-lived local curvature hypothesis, ineligible for TLE export.
    static constexpr double max_receive_bstar=.01;
    static Orbit receive_curve(int norad,double epoch_utc,MeanElements elements,double bstar);
    bool receive_only() const;
    // Greenwich mean sidereal angle in radians, normalized to [-pi, pi].
    // Uses UTC as an UT1 approximation and zero polar motion.
    static double sidereal_rad(double unix_utc);
    // Copies of one initialized SGP4 object may share a computed solar history.
    bool same_propagator(const Orbit& other) const {return impl_==other.impl_;}
    int norad() const;
    double epoch_utc() const;       // Unix seconds, UTC
    double period_seconds() const;  // recovered mean period
    MeanElements mean_elements() const;
    // Propagated singly averaged LEO state for seeding a local fit. It
    // carries no independent observations and cannot renew a prediction.
    std::optional<MeanElements> mean_elements_at(double unix_utc) const;
    // Mean elements as supplied/parsed, including the TLE derivative
    // conventions used by the SGP4 initializer.
    GeneralPerturbations gp() const;
    // Catalog publications can carry evidence about forecast disagreement.
    // Blind fits can reuse a number, but do not inherit that object's history.
    bool published() const;
    // Receiver-side diagnostic only. Do not change the SGP4 state, exported
    // elements, parent identity or the raw prediction on a later reload.
    Orbit with_disagreement(double km_per_day) const {
        Orbit copy=*this;
        copy.disagreement_=km_per_day;
        return copy;
    }
    double disagreement_km_day() const {return disagreement_;}
    // Standard fixed-column, 69-character TLE records (without line endings).
    // Catalog-derived orbits preserve their validated source records and may
    // only be exported under that same catalog number. Directly recovered
    // mean elements are rounded to TLE precision and use `number`. Alpha-5
    // observed elements can only be exported under their original identity.
    // Throws std::invalid_argument when the requested number or fields cannot
    // be represented. Numeric GP and observed Alpha-5 inputs allow Alpha-5.
    Elements tle(int number) const;
    // TLE field 1.9, half the first derivative in revolutions/day².
    // Available to sensitivity experiments. SGP4 does not integrate it.
    double tle_half_ndot() const;
    std::optional<Position> at(double unix_utc, Site site) const;
private:
    struct Impl;
    explicit Orbit(std::shared_ptr<const Impl> impl);
    std::shared_ptr<const Impl> impl_;
    double disagreement_=0;
};

} // namespace datapump::satellite
