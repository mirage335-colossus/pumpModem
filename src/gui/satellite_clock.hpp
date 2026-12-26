#pragma once

#include "satellite_clock_evidence.hpp"
#include "fast/clock_control.hpp"
#include <chrono>
#include <filesystem>
#include <future>
#include <optional>
#include <stop_token>
#include <string>

namespace datapump::gui {

// The clock and all observations are shared by the two live satellite
// panels. Only a small numeric phase correction can reach the OS adapter.
class SatelliteClock {
public:
    using Time=std::chrono::steady_clock::time_point;
    SatelliteClockEvidence evidence;
    bool discontinuity(Time now,double utc) const;
    const std::string& status() const {return status_;}
    bool applying() const { return worker_.valid(); }
    bool can_clear() const {return proposed_.has_value()||worker_.valid()||evidence.has_observations();}
    void reject(double utc);
    void cancel();
    ~SatelliteClock();
    void tick(Time now,double utc,bool visible,bool safe,bool writes,
              const std::filesystem::path& root,const fast_ui::ClockControl& control);
private:
    std::string status_="Waiting for FT4/FT8 agreement";
    std::optional<Time> last_tick_,success_;
    std::optional<double> last_utc_,receipt_;
    std::optional<int> proposed_,last_proposal_;
    Time retry_{};
    double notice_seconds_=0;
    bool checked_=false;
    std::stop_source cancel_;
    std::future<bool> worker_;
    int applying_=0;
    void clear_notice();
};

} // namespace datapump::gui
