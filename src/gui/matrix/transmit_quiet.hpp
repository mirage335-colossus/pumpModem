#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

namespace datapump::gui::matrix_ui {

// Local post-playback silence. A scheduled virtual send advances on its
// station clock. An independently qualified end of that same pass can
// shorten the wait. It cannot turn a partially played waveform into success.
class TransmitQuiet {
public:
    using Clock=std::chrono::steady_clock;
    void start(Clock::time_point now,Clock::duration duration,double utc,
               bool virtual_time=false,std::optional<double> pass_end={}) {
        wall_end_=now+duration;
        station_end_=virtual_time?std::optional{utc+std::chrono::duration<double>(duration).count()}:std::nullopt;
        pass_end_=pass_end;
    }
    void clear() {*this={};}
    double remaining(Clock::time_point now,double utc,bool same_station=true) const {
        if(station_end_&&(!same_station||!std::isfinite(utc)))return 0.;
        double seconds=station_end_?*station_end_-utc:
            std::chrono::duration<double>(wall_end_-now).count();
        if(pass_end_&&std::isfinite(utc))seconds=std::min(seconds,*pass_end_-utc);
        return std::max(0.,seconds);
    }
private:
    Clock::time_point wall_end_{};
    std::optional<double> station_end_,pass_end_;
};
}
