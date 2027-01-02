#pragma once

#include "datapump/satellite/storage.hpp"

#include <chrono>
#include <cmath>
#include <algorithm>

namespace datapump::satellite {

struct ObservedOrbit {
    Orbit orbit;
    double verified;
    double reference_hz=0,bias_hz=0;
    // Elapsed baseline actually checked against this frozen orbit and
    // RF intercept, and the worst qualifying arc RMS on that baseline.
    double tested_span_seconds=0,tested_error_hz=0;
};

inline constexpr double observed_lifetime(int norad) {
    return (norad==44909||norad==7530||norad==24278?7.:2.)*86400.;
}
// Quadratic displacement scenarios, in km/day². These are engineering
// priors, not covariance estimates. See the publication replay and scope
// limits in docs/satellite-tunnel.md. Never infer quiet ISS dynamics from
// yesterday's good fit. For SONATE allow observed low drag to help only
// after the same trajectory has passed independent later checks.
inline constexpr double drift_curvature(int id) {
    switch(id) {
        case 7530: return .013;
        case 44909: return .023;
        case 24278: return .035;
        case 25544: return 1.;
        case 59112: return 1.9;
        default: return 2.;
    }
}

// Keep the dated 50 km maintenance benchmark and the separate short APRS
// probe policy. Neither sets the lifetime of an operator's message.
inline double catalog_span(const Orbit& orbit,bool probe=false) {
    const double budget=probe?99.:49.;
    double days=std::sqrt(budget/drift_curvature(orbit.norad()));
    if(orbit.disagreement_km_day()>0.)
        days=std::min(days,budget/orbit.disagreement_km_day());
    return days*86400.;
}

inline bool observed_evidence_valid(const ObservedOrbit& f) {
    return (f.tested_span_seconds==0. && f.tested_error_hz==0.) ||
        (f.tested_span_seconds>=1800. && f.tested_span_seconds<=f.verified &&
         f.tested_error_hz>=0. && f.tested_error_hz<=30. && f.reference_hz>0.);
}
inline double checked_curvature(int id,const ObservedOrbit& f) {
    const auto scale=id==59112&&f.tested_span_seconds>0.
        ?std::clamp(std::abs(f.orbit.gp().bstar)/.00039,.1,2.):1.;
    return drift_curvature(id)*scale;
}
inline double observed_expiry(int id,const ObservedOrbit& f) {
    if(!observed_evidence_valid(f))return f.verified;
    const double prior=observed_lifetime(id);
    if(f.tested_span_seconds==0.)return f.verified+prior;
    const double curve=checked_curvature(id,f);
    // Stay within both the demonstrated baseline (discount noisier arcs)
    // and a 50 km displacement scenario with 1 km initial uncertainty.
    const double demonstrated=f.tested_span_seconds*std::min(1.,6./std::max(1.,f.tested_error_hz));
    const double horizon=86400.*std::sqrt(49./curve);
    return f.verified+std::max(prior,std::min(horizon,demonstrated));
}
inline bool observed_usable(int id,const ObservedOrbit& f,double utc) {
    return f.verified>0.&&utc>=f.verified&&utc<253402300800.&&utc<observed_expiry(id,f);
}
// A much wider displacement is tolerable for a receive-only starting
// hypothesis. Keep rejections at least as long as the fits they withdraw.
inline double seed_horizon(int id) {
    return 86400.*std::sqrt(400./(id==59112?.19:drift_curvature(id)));
}
// Both session exchange and persisted observations use these exact gates.
bool observed_scope(const Predictions&);
bool observed_reference(int norad,double hz);
// A second spacecraft could explain this measured RF on a shared channel.
bool reference_overlap(const Orbit& rival,Site site,double utc,double hz,double rf,
                       Adjustment phase={},bool contradicted=false);
// Expired checked fits can still initialize an independent new fit or
// center receive acquisition within the wider spacecraft search horizon.
// This does not extend observed_usable() or authorize transmission.
bool observed_seed_current(int norad,double verified,double utc);

// Complete, independently checked local fits are distinct from the catalog,
// relative FT tracks and station phase adjustments. Files are inert without
// the exact parent GP, receiver and station that produced the fit.
class ObservedStore {
public:
    using Clock=std::chrono::steady_clock;
    std::map<int,ObservedOrbit> read(const std::filesystem::path& dir,
        const Predictions& data,double utc,bool force=false,Clock::time_point now=Clock::now());
    // The latest read's context only. seeds() includes still-current fits.
    // A rejection suppresses all fits through its verification time.
    const std::map<int,ObservedOrbit>& seeds() const {return seeds_;}
    const std::map<int,double>& rejected() const {return rejected_;}
    std::filesystem::path save(const std::filesystem::path& dir,const Predictions& data,
        const std::map<int,ObservedOrbit>& checked,double utc);
    void reject(const std::filesystem::path& dir,const Predictions& data,
        int norad,double verified,double utc);
private:
    std::filesystem::path root_;
    using Stamp=std::pair<std::filesystem::file_time_type,std::uintmax_t>;
    std::map<std::filesystem::path,Stamp> files_;
    Clock::time_point poll_{};
    double loaded_=0,revisit_=0;
    std::map<int,Elements> parents_;
    std::optional<Site> site_;
    std::uint64_t receiver_=0;
    unsigned radius_=0;
    std::map<int,ObservedOrbit> seeds_;
    std::map<int,double> rejected_;
};

} // namespace datapump::satellite
