#pragma once

#include "datapump/satellite/beacon_track.hpp"
#include "datapump/satellite/storage.hpp"

namespace datapump::gui::recovery_ui {

// One live, receiver-bound station snapshot. The calling worker must discard
// the whole object on a clock, site, receiver or parent-elements change.
// Only screened primary CW carrier tracks reach the orbit phase estimator.
class Beacon {
public:
    Beacon(satellite::Predictions seed,double now);
    // The argument is the expected START of a 15 s USB capture.
    std::optional<double> dial(unsigned target,double utc) const;
    // Do not supply synthetic captures, or tiles containing FT activity.
    void observe(unsigned target,std::span<const float> pcm,double start_utc,double dial_hz);
    const satellite::Predictions& data() const {return predictions_;}
    std::string summary(unsigned target,double utc) const;
private:
    struct Arc {
        satellite::Orbit orbit;
        satellite::Recovery recovery;
        satellite::BeaconTrack track,blind;
        satellite::Adjustment parent{};
        double end=0;
    };
    satellite::Adjustment correction(int norad,double utc) const;
    satellite::Predictions predictions_;
    std::map<unsigned,Arc> arcs_;
};
}
