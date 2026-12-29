#pragma once
#include "../matrix/ic7100_hardware.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/stream.hpp"
#include "datapump/satellite/uplink.hpp"
#include <array>
#include <functional>
#include <map>
#include <optional>
#include "time_scan.hpp"
#include "probe.hpp"
#include <atomic>
#include <mutex>

namespace datapump::gui::tunnel_ui {
enum class SweepPolicy { pass_budget, automatic, page, twice, three_times };
struct Settings {
    tunnel::Keys keys;
    std::shared_ptr<satellite::ObservationExchange> simulation_imports;
    tunnel::Site site;
    // Optional second ground site. Scheduling uses common visibility when set.
    std::optional<tunnel::Site> destination;
    unsigned radius_miles=5;
    std::string channel="0",target="auto",callsign;
    unsigned divider=0;
    satellite::TxPower tx_power{}; // Tunnel Auto is a flat 50 W station limit.
    double volume=1;
    bool live=false,approved=false,echo=false,save_predictions=false;
    // A manually tuned receiver owns audio only. RF shift is a display
    // value and never authorizes tuning, probing or orbit observations.
    bool manual=false;
    std::string input_device="default",input_channels="left";
    std::uint64_t shift_hz=0;
    bool probes=false,prior_quiet=false,wide_if=false,if_inverted=false;
    tunnel::DownlinkConfig downlink;
    unsigned pass_percent=0;
    SweepPolicy sweep_policy=SweepPolicy::automatic;
    // Zero selects orbit-predicted geometry; nonzero is an explicit fixture pass.
    unsigned simulation_seconds=0;
    // Optional severe attitude stress for the predicted SONATE-2 simulation.
    // It is never applied to live radio operation.
    bool simulation_sonate_tumble=false, simulation_clear_horizon=false;
    unsigned blocked_percent=0; // expected loss at each end of the pass
};
// The planning byte count denotes the corresponding page class only for
// eligible unsigned text. Never replace the original message used to seal it.
std::size_t planning_bytes(const Settings&,std::span<const std::uint8_t>,bool file);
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
    std::function<void(TimeFix,unsigned)> time_fix;
    std::function<void(std::string_view,double,std::string_view)> tuning;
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
// The UI owns UTC consensus and system-clock writes. The serial DSP
// worker lends only an idle interval and publishes numeric fixes. A reset
// token also fences a decoder completing a pre-Clear capture.
struct ClockLink {
    // Serialize sampling the host time and RX offset with starting or
    // completing an asynchronous clock step. Never hold this across audio.
    std::mutex handoff;
    std::atomic_bool enabled=false,idle=false,applying=false;
    std::atomic_int receive_ms=0;
    std::atomic_uint generation=0;
};
// Compare successive *corrected* UTC origins. While the OS clock is
// being set the host and offset may belong to different sides of the step.
struct CaptureClock {
    using Time=std::chrono::steady_clock::time_point;
    struct Change {bool paused=false,host_step=false,reset=false,rebase=false;};
    CaptureClock(Time mono,double host,int offset,unsigned token)
        :last_mono(mono),last_host(host),previous_ms(offset),applied_ms(offset),generation(token){}
    Change advance(tunnel::Mission&,Time mono,double host,int desired_ms,
                   unsigned token,bool applying,bool new_segment);
    Time last_mono;
    double last_host;
    int previous_ms,applied_ms;
    unsigned generation;
    bool interrupted=false;
    struct Gap { Time start; int previous_ms; };
    std::optional<Gap> gap;
};
struct Memory {
    ClockLink clock;
    MaintenanceProbe probes;
    // Session-only, per spacecraft, shared by its alternate frequencies.
    std::map<int,ProbeWatch> watch;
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
// For stale RF acquisition only, never a TX or scheduling correction.
double survey_offset(double into_pass,bool stale,bool protected_rx,double held_hz=0.,double reach_hz=4000.);
bool exchange_fits(const Window&,double utc,double duration);
const tunnel::Relay* choose(const tunnel::Mission&,const Settings&,double utc,
                            std::size_t bytes=0,bool file=false,bool noise=false);
double masked_seconds(const satellite::Pass& visible,std::span<const satellite::Pass> baseline);
// Predicted visibility independent of divider eligibility, for preview and suite accounting.
std::vector<satellite::Pass> pass_geometry(const Settings&,const tunnel::Mission&,
    const tunnel::Relay&,double ready,double horizon_seconds=86400,double minimum_elevation_deg=10);
tunnel::DownlinkConfig budget(const Settings&,const tunnel::Relay&);
struct Schedule {
    unsigned divider=0;
    Train train;
    Window window;
    bool single_pass=false;
    bool extra_repair=false, limited_repair=false;
    // Geometry retained for preview reporting and deterministic simulation.
    double predicted_overlap_seconds=0;
    // Time excluded by the low-elevation mask before additional packet losses.
    double edge_obstructed_seconds=0;
    double predicted_pass_start_utc=0, predicted_peak_deg=0;
    bool predicted_geometry=false;
    std::size_t exchanges() const;
    double exchange_start(std::size_t index) const {return window.open+index*train.exchange;}
};
// Input passes are chronological. The simulation substitutes its local
// reference window, using exactly the same rate and page selection.
Schedule schedule(const Settings&,const tunnel::Relay&,std::span<const satellite::Pass>,
                  double ready,std::size_t bytes,bool file,const Outgoing* resume=nullptr,bool noise=false,
                  const tunnel::Mission* predictions=nullptr);
bool blocked_in_simulation(const Settings&,const Schedule&,std::size_t index);
std::string time_label(double utc);
void run(Job,Memory&,matrix_ui::SatelliteHardware,const Events&,std::stop_token);
}
