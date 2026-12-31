#pragma once

#include "session.hpp"

namespace datapump::gui::tunnel_ui {

std::string prediction_label(const tunnel::Forecast&,double now,const std::optional<ApprovedPass>&);

// Frequency coverage is one-sided about the predicted carrier. A measured
// IF carrier and a decoded field are distinct results.
struct Coverage {
    double uplink_hz=0, downlink_hz=0, receiver_hz=0;
    double elevation_floor_deg=90.;
    double phase_s=0; // Half-width of the published packet orbit's timing arc.
    bool available=false;
    bool fits() const;
};

double receive_radius(const Settings&,unsigned divider,bool scheduled);
Coverage coverage(const Settings&,const tunnel::Mission&,const tunnel::Relay&,
                  unsigned divider,bool scheduled,double begin,double end);
std::vector<satellite::Pass> usable_windows(const Settings&,const tunnel::Mission&,
                  const tunnel::Relay&,unsigned divider,bool scheduled,
                  std::span<const satellite::Pass>);
}
