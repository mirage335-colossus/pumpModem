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
bool observed_current(int norad,double verified,double utc);

// Complete, independently checked local fits are distinct from the catalog,
// relative FT tracks and station phase adjustments. Files are inert without
// the exact parent GP, receiver and station that produced the fit.
class ObservedStore {
public:
    using Clock=std::chrono::steady_clock;
    std::map<int,ObservedOrbit> read(const std::filesystem::path& dir,
        const Predictions& data,double utc,bool force=false,Clock::time_point now=Clock::now());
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
    std::map<int,ObservedOrbit> accepted_;
};

} // namespace datapump::satellite
