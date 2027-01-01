#pragma once

#include "session.hpp"

namespace datapump::gui::tunnel_ui {

std::string prediction_label(const tunnel::Forecast&,double now,const std::optional<ApprovedPass>&);

// Keep uncertainty about the prediction separate from the absolute
// excursion a fixed IF dial must capture at the same sample time.
struct Coverage {
    double uplink_hz=0, downlink_hz=0, receiver_hz=0;
    double fixed_if_hz=0;
    double elevation_floor_deg=90.;
    double phase_s=0; // Half-width of the published packet orbit's timing arc.
    bool available=false;
    bool fits() const;
};

double receive_radius(const Settings&,unsigned divider,bool scheduled);
Coverage coverage(const Settings&,const tunnel::Mission&,const tunnel::Relay&,
                  unsigned divider,bool scheduled,double begin,double end);
// A model expiry can split a single rise-to-set interval. Only the minimum
// duration and descriptive geometry use its extent. Each piece retains its
// own tracking model, edge guards and usable windows.
struct LocalPass {
    std::span<const satellite::Pass> pieces;
    satellite::Pass extent;
};
LocalPass take_local_pass(std::span<const satellite::Pass>& remaining);
// Test a complete, already selected opportunity. This API cannot adjust the
// opening, duration, profile, or original pass seen by the next candidate.
bool receiver_covers(const Settings&,const tunnel::Mission*,const tunnel::Relay&,
                     const LocalPass& local,const Schedule&);
bool simulated_receiver_covers(const Settings&,const tunnel::Mission&,const tunnel::Relay&,
                               double begin,double end);
// Predicted training windows and live offers use the same RF model. Only
// explicit nonorbital fixtures lack a time-dependent propagation path.
inline bool screen_broadcast(const Settings& s,const tunnel::Mission* mission) {
    return mission&&(s.live||!s.simulation_seconds);
}
struct ExchangeMargins {
    double up,down,reply_loss_db;
    bool usable() const {return up>=0&&down>=0;}
};
// Overlapping candidate windows share the public SONATE calendar. Propagate
// each exchange just once per profile and pass fragment.
std::vector<ExchangeMargins> exchange_margins(const Settings&,const tunnel::Mission&,
    const tunnel::Relay&,const Schedule&,bool other);
BroadcastBudget field_budget(const Schedule&,std::span<const ExchangeMargins>);
BroadcastBudget broadcast_budget(const Settings&,const tunnel::Mission&,const tunnel::Relay&,
    const Schedule&,std::size_t planned_bytes,bool other=false,const Outgoing* resume=nullptr);
std::string broadcast_budget_label(const Schedule&);
bool receiver_accepts(const Settings&,const tunnel::Mission*,const tunnel::Relay&,const LocalPass&,
                      Schedule& frozen,Schedule& declined,std::size_t planned_bytes,const Outgoing*);
// Only local constraints can split or trim a planning window.
std::vector<satellite::Pass> usable_windows(const Settings&,const tunnel::Mission&,
                  const tunnel::Relay&,unsigned divider,bool scheduled,
                  std::span<const satellite::Pass>);
inline std::vector<satellite::Pass> broadcast_windows(const Settings& settings,
        const tunnel::Mission* mission,const tunnel::Relay& relay,unsigned divider,
        bool scheduled,const LocalPass& local) {
    if(settings.live&&mission)return usable_windows(settings,*mission,relay,divider,scheduled,local.pieces);
    return {local.pieces.begin(),local.pieces.end()};
}
}
