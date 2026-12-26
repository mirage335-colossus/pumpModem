#pragma once
#include "../matrix/ic7100_hardware.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/stream.hpp"
#include <functional>
#include <map>
#include <atomic>

namespace datapump::gui::tunnel_ui {
enum class SweepPolicy { pass_budget, automatic, twice, three_times };
struct Settings {
    tunnel::Keys keys;
    tunnel::Site site;
    std::string channel="0",target="auto",callsign;
    unsigned divider=5,power_percent=100;
    double volume=1;
    bool live=false,approved=false,echo=false,save_predictions=false;
    tunnel::DownlinkConfig downlink;
    unsigned pass_percent=0;
    SweepPolicy sweep_policy=SweepPolicy::pass_budget;
    // Resolve after Auto picks the relay and its actual divider. Nothing
    // from reception can add repetitions to a locally approved transmission.
    unsigned fixed_sweeps(unsigned resolved_divider) const noexcept {
        switch(sweep_policy) {
        case SweepPolicy::automatic:return resolved_divider==100?3:2;
        case SweepPolicy::twice:return 2;
        case SweepPolicy::three_times:return 3;
        case SweepPolicy::pass_budget:return 0;
        }
        return 0;
    }
};
enum class Action { monitor, send, noise };
struct Job {
    Settings settings;
    Action action=Action::monitor;
    Bytes data;
    bool file=false;
};
struct Events {
    std::function<void(std::string)> status;
    std::function<void(std::span<const float>,bool)> samples;
    std::function<void(tunnel::Message)> received;
};
// Locally sealed data only. No received event can create or extend a send.
// The same ciphertext/stripe cursor survives a pass end until a new approval.
struct Outgoing {
    std::vector<tunnel::Record> records;
    unsigned divider=0;
    std::size_t repetitions=1,next=0;
    std::size_t total() const;
    Bytes payload() const;
    bool pending() const {return next<total();}
};
struct Memory {
    Outgoing tx;
    // Only the serial DSP worker touches these receivers. The UI can retire
    // their contents during a capture without a concurrent reset.
    std::map<std::string,std::unique_ptr<tunnel::Receiver>> listeners;
    std::atomic_bool clear_rx=false;
    tunnel::Receiver& listen_to(const Settings&,const tunnel::Relay&,unsigned divider);
};
struct Window {
    double open=0,close=0;
    std::size_t repetitions=0;
};
Window window(const satellite::Pass&,double now,unsigned percent,double train_seconds);
Window partial_window(const satellite::Pass&,double now,unsigned percent,
                      double exchange,std::size_t remaining);
bool exchange_fits(const Window&,double utc,double duration);
const tunnel::Relay* choose(const tunnel::Mission&,const Settings&,double utc);
tunnel::DownlinkConfig budget(const Settings&,const tunnel::Relay&);
unsigned rate(const Settings&,const tunnel::Relay&);
std::string time_label(double utc);
void run(Job,Memory&,matrix_ui::SatelliteHardware,const Events&,std::stop_token);
}
