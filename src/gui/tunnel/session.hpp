#pragma once
#include "../matrix/ic7100_hardware.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/stream.hpp"
#include <array>
#include <functional>
#include <map>
#include <atomic>

namespace datapump::gui::tunnel_ui {
enum class SweepPolicy { pass_budget, automatic, page, twice, three_times };
struct Settings {
    tunnel::Keys keys;
    tunnel::Site site;
    std::string channel="0",target="auto",callsign;
    unsigned divider=0,power_percent=100; // zero selects by pass
    double volume=1;
    bool live=false,approved=false,echo=false,save_predictions=false;
    tunnel::DownlinkConfig downlink;
    unsigned pass_percent=0;
    SweepPolicy sweep_policy=SweepPolicy::automatic;
    unsigned simulation_seconds=600;
    unsigned blocked_percent=0; // expected loss at each end of the pass
};
// The profile and sweep count depend only on the approved local source,
// operator choices and the available pass. No feedback from the decoder.
struct Train {
    std::size_t stripes=0;
    unsigned sweeps=0; // zero uses the selected percentage
    double exchange=0;
    bool page=false;
    std::size_t minimum_stripes=0;
    double seconds(std::size_t count) const {return exchange*stripes*count;}
};
Train train_for(const Settings&,unsigned divider,std::size_t bytes,bool file);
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
    std::function<void(tunnel::Mission)> prediction;
};
// Locally sealed data only. No received event can create or extend a send.
// The same ciphertext/stripe cursor survives a pass end until a new approval.
struct Outgoing {
    std::vector<tunnel::Record> records;
    unsigned divider=0;
    std::size_t repetitions=1,next=0;
    bool page=false;
    std::size_t page_exchanges=0;
    std::size_t total() const;
    Bytes payload() const;
    bool pending() const {return next<total();}
};
struct Memory {
    Outgoing tx;
    tunnel::Mission mission;
    // Only the serial DSP worker touches these receivers. The UI can retire
    // their contents during a capture without a concurrent reset.
    std::map<std::string,std::unique_ptr<tunnel::Receiver>> listeners;
    std::atomic_bool clear_rx=false;
    tunnel::Receiver& listen_to(const Settings&,const tunnel::Relay&,unsigned divider,bool page=false);
    // One owner feeds each decoder the same capture. Never select the
    // sender's geometry from local visibility, message size or key type.
    using Listeners=std::array<tunnel::Receiver*,4>;
    Listeners listen_live(const Settings&,const tunnel::Relay&);
};
struct Window {
    double open=0,close=0;
    std::size_t repetitions=0,page_exchanges=0;
};
Window window(const satellite::Pass&,double now,unsigned percent,double train_seconds);
Window complete_window(std::span<const satellite::Pass>,double now,unsigned percent,const Train&);
Window partial_window(const satellite::Pass&,double now,unsigned percent,
                      double exchange,std::size_t remaining);
// Only an idle receiver may lend brief pass shoulders to another
// reference on this spacecraft. Never interrupt a scheduled exchange.
bool observation_edge(const satellite::Pass&,double utc,bool armed,double last_activity);
bool exchange_fits(const Window&,double utc,double duration);
const tunnel::Relay* choose(const tunnel::Mission&,const Settings&,double utc);
tunnel::DownlinkConfig budget(const Settings&,const tunnel::Relay&);
struct Schedule {
    unsigned divider=0;
    Train train;
    Window window;
    bool single_pass=false;
    std::size_t exchanges() const;
    double exchange_start(std::size_t index) const {return window.open+index*train.exchange;}
};
// Input passes are chronological. The simulation substitutes its local
// reference window, using exactly the same rate and page selection.
Schedule schedule(const Settings&,const tunnel::Relay&,std::span<const satellite::Pass>,
                  double ready,std::size_t bytes,bool file,const Outgoing* resume=nullptr,bool noise=false);
bool blocked_in_simulation(const Settings&,const Schedule&,std::size_t index);
std::string time_label(double utc);
void run(Job,Memory&,matrix_ui::SatelliteHardware,const Events&,std::stop_token);
}
