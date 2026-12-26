#pragma once

#include "datapump/satellite/storage.hpp"

#include <chrono>

namespace datapump::satellite {

struct ObservedOrbit {
    Orbit orbit;
    double verified;
    double reference_hz=0,bias_hz=0;
};

inline constexpr double observed_lifetime(int norad) {
    return (norad==44909||norad==7530||norad==24278?7.:2.)*86400.;
}
// Both session exchange and persisted observations use these exact gates.
bool observed_scope(const Predictions&);
bool observed_reference(int norad,double hz);
bool observed_current(int norad,double verified,double utc);
// Expired checked fits can still initialize an independent new fit or
// center receive acquisition for at most 14 days since verification.
// This does not extend observed_current() or authorize transmission.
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
