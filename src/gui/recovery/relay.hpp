#pragma once

#include "datapump/legacy/ft4_recovery.hpp"
#include "datapump/satellite/storage.hpp"
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace datapump::gui::recovery_ui {

// One receiver, site, radius and parent TLE snapshot. Recreate on any
// change. The owner binds the receiver before supplying the snapshot.
class Relay {
public:
    Relay(satellite::Predictions seed,double now);
    // A single uninterrupted 8 kHz real USB visit at a fixed physical dial.
    // Only an independent native re-decode of pcm can supply a slope.
    void observe(unsigned target,std::span<const float> pcm,double start_utc,double dial_hz,
                 std::vector<legacy::Ft4Evidence>& hits,std::stop_token stop);
    void advance(double utc);
    std::string summary(unsigned target,double utc) const;
    std::optional<satellite::Adjustment> correction(unsigned target,double utc) const;
    const satellite::Predictions& data() const {return data_;}
private:
    struct State {
        std::optional<satellite::Orbit> parent;
        satellite::RelayTracking track;
    };
    satellite::Predictions data_;
    std::vector<State> states_;
    void store(unsigned target);
};

}
