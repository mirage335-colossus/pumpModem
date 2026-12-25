#pragma once
#include "initial.hpp"
#include "datapump/legacy/ft4_recovery.hpp"
#include "datapump/satellite/passes.hpp"
#include <string>

namespace datapump::gui::recovery_ui {
struct ColdProgress {
    unsigned passes=0,measurements=0,training=0,checked=0,checks=0,rejected=0;
    double frozen_utc=0,verified_utc=0,training_rms=0,worst_hz=0;
    std::optional<satellite::Pass> next;
};

// A separate station-local estimate. No parent TLE, published Doppler,
// predicted visibility, transmit controls or transmitter identity.
class ColdTrack {
public:
    ColdTrack(unsigned target,satellite::Site station,bool fixed_uplink=false);
    void observe(std::span<const legacy::Ft4Evidence> hits,bool forecast_dial);
    void advance(double now,std::stop_token stop={});
    std::optional<double> aim(double utc) const;
    std::string summary(double now) const;
    const InitialOrbit* best() const {return fits_.empty()?nullptr:&fits_.front();}
    const ColdProgress& progress() const {return progress_;}
private:
    int id_;
    satellite::Site station_;
    double center_,sensitivity_,reference_;
    bool fixed_;
    Arc latest_,validation_;
    std::vector<Arc> arcs_;
    std::vector<InitialOrbit> fits_;
    ColdProgress progress_;
    double last_fit_=0,last_window_=0;
    void freeze(double now,std::stop_token stop);
    void retire();
};

// Compare a compensated remote user and a fixed-frequency user near
// the receiving site. The receiver never gets the channel's choice.
class Acquisition {
public:
    Acquisition(unsigned target,satellite::Site station)
        :compensated_(target,station),fixed_(target,station,true) {}
    void observe(std::span<const legacy::Ft4Evidence> hits,bool forecast_dial);
    void advance(double now,std::stop_token stop) {
        compensated_.advance(now,stop);
        fixed_.advance(now,stop);
    }
    const ColdTrack& preferred() const;
    std::optional<double> aim(double utc) const;
    std::string summary(double now) const;
private:
    ColdTrack compensated_,fixed_;
};
}
