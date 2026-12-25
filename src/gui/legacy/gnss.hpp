#pragma once

#include "ft_calibration.hpp"
#include "../scan_station.hpp"

namespace datapump::gui::legacy_ui {

// The only interface between untrusted observations and the file writer.
// No locator text, callsigns, payloads, file names or device identifiers.
class CommunityGnss {
public:
    using Time=std::chrono::steady_clock::time_point;
    struct Area {
        satellite::Site site;
        unsigned radius_miles,senders;
        Time oldest,newest;
        bool satellite;
        bool catalog_supported=false;
        bool operator==(const Area&) const =default;
    };
    struct Snapshot {
        std::optional<Area> area;
        std::optional<FtSurvey::Result> phase;
        bool conflict=false;
        std::optional<FtMotion::Result> motion;
        bool operator==(const Snapshot&) const =default;
        std::optional<ScanStation> station(Time now) const;
        std::string record(Time now,std::int64_t wall_ms) const;
    };
    static Snapshot measure(const FtSurvey&,Time,legacy::TimeCorrection);
    using Writer=bool(*)(std::string_view) noexcept;
    void update(const FtSurvey&,Time,legacy::TimeCorrection,bool enabled);
    // A locally supplied writer allows exercising opt-in/expiry without
    // touching a real user profile or passing a path through the GUI.
    explicit CommunityGnss(Writer writer);
    CommunityGnss();
    const Snapshot& snapshot() const {return current_;}
    std::string status(Time now,bool scanning) const;
private:
    Writer writer_;
    Snapshot current_;
    std::optional<Snapshot> written_;
    Time retry_{};
    std::int64_t host_ms_=0;
    unsigned disputes_=0;
    bool enabled_=false;
};

}
