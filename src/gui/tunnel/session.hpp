#pragma once
#include "radio.hpp"
#include "datapump/tunnel/mission.hpp"
#include "datapump/tunnel/simulation.hpp"
#include "datapump/tunnel/stream.hpp"
#include "datapump/tunnel/sonate_receiver.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/satellite/station_loss.hpp"
#include "datapump/satellite/uplink.hpp"
#include <array>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include "time_scan.hpp"
#include "probe.hpp"
#include <atomic>
#include <mutex>

namespace datapump::gui::tunnel_ui {
enum class SweepPolicy { pass_budget, automatic, page, twice, three_times };
// Reference is for direct scalar experiments. Every GUI selection resolves
// both the station gain and its propagation model together.
enum class Antenna { reference, automatic, vertical, directional };
// Two erroneous coordinates consume four positions of page redundancy.
inline constexpr unsigned practice_repair_reserve=4;
using RelaySelection=std::set<std::string,std::less<>>;
struct Settings {
    tunnel::Keys keys;
    std::shared_ptr<satellite::ObservationExchange> simulation_imports;
    tunnel::Site site;
    // Check Other against a frozen local broadcast. Never optimize its timing for Other.
    std::optional<tunnel::Site> destination;
    unsigned radius_miles=5;
    unsigned destination_radius_miles=0;
    double shift_ppm=.5;
    bool if_capacity=false;
    std::string channel="0",target="auto",callsign;
    // Filters scheduled sends only. A specific target is an explicit override.
    RelaySelection auto_relays{"sonate-2"};
    bool schedules(std::string_view id) const {
        return target=="auto"?auto_relays.contains(id):target==id;
    }
    unsigned divider=0;
    satellite::TxPower tx_power{}; // Tunnel Auto is a flat 50 W station limit.
    double volume=1;
    double planned_radio_watts(double dial_hz) const {
        return satellite::ic7100_planned_watts(dial_hz,
            satellite::power_watts(tx_power,dial_hz,0.,satellite::PowerRamp::flat50),tx_power);
    }
    void prepare_fm(RadioTuning& dial,bool scheduled=false) const {
        // The scheduled field profile also supports its original fixed
        // RF settings. A volume boost never compounds a codec increase.
        dial.scheduled_fm=scheduled;
        dial.allow_drive=matrix_ui::ic7100_satellite_drive_allowed(scheduled||tx_power.automatic(),volume);
    }
    bool live=false,approved=false,echo=false,save_predictions=false;
    // A manually tuned receiver owns audio only. RF shift is a display
    // value and never authorizes tuning, probing or orbit observations.
    bool manual=false;
    std::string input_device="default",input_channels="left";
    std::uint64_t shift_hz=0;
    bool probes=false,prior_quiet=false,wide_if=false,if_inverted=false;
    bool sonate_fm=false; // Explicit demodulated monitor instead of USB/IF.
    tunnel::sonate::Profile sonate_profile{};
    bool sonate_auto=false; // GUI resolves TX once, passive RX listens to all Auto formats.
    unsigned usable_reply_percent=50;
    bool multipass=false,record_pass=false;
    tunnel::DownlinkConfig downlink;
    Antenna antenna=Antenna::reference;
    void select_gain(std::optional<double> dbi) {
        downlink.antenna_gain_db=dbi.value_or(0.);
        antenna=!dbi?Antenna::automatic:
            satellite::uses_vertical_antenna(*dbi)?Antenna::vertical:Antenna::directional;
    }
    bool vertical_antenna() const {
        return antenna==Antenna::automatic||antenna==Antenna::vertical;
    }
    unsigned pass_percent=0;
    SweepPolicy sweep_policy=SweepPolicy::automatic;
    // Zero selects orbit-predicted geometry; nonzero is an explicit fixture pass.
    unsigned simulation_seconds=0;
    // Optional severe attitude stress for the predicted SONATE-2 simulation.
    // It is never applied to live radio operation.
    bool simulation_sonate_tumble=false, simulation_clear_horizon=false;
    unsigned blocked_percent=0; // expected loss at each end of the pass
    // A proposal for a modeled spacecraft is bound to this exact station.
    std::shared_ptr<virtual_radio::Endpoint> virtual_station{};
    int practice_noise_db=-60;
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
struct Events {
    std::function<void(std::string)> status;
    std::function<void(std::span<const float>,bool)> samples;
    // Plot the actual post-gain uplink audio separately from receive samples.
    // It is never sent through a decoder.
    std::function<void(std::span<const float>,bool)> transmit_samples;
    std::function<void(tunnel::Message)> received;
    std::function<void(tunnel::Mission)> prediction;
    std::function<void(TimeFix,unsigned)> time_fix;
    std::function<void(std::string_view,double,std::string_view)> tuning;
    std::function<void()> plot_gap;
    // All locally required source audio was played. Receipt and cleanup
    // errors cannot turn this event into a retry authorization.
    std::function<void()> playback_complete;
};
// Locally sealed data only. No received event can create or extend a send.
// Only incomplete transfers can retain the sealed record for a new approval.
struct Outgoing {
    std::vector<tunnel::Record> records;
    unsigned divider=0;
    std::size_t repetitions=1,next=0;
    bool page=false;
    std::size_t page_exchanges=0;
    unsigned sonate_required=0;
    tunnel::sonate::Profile sonate_profile{};
    std::bitset<tunnel::sonate::coordinates> attempted;
    double last_key=0;
    std::string relay_id{};
    std::size_t total() const;
    Bytes payload() const;
    bool pending() const {return sonate_required?(!records.empty()&&attempted.any()):next<total();}
};
// RF erasure projections and playback must use the same interleaving.
struct RecordStep {
    std::size_t record,cycle;
    unsigned slot;
};
RecordStep record_step(std::size_t next,std::size_t records,std::size_t per_record);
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
                   unsigned token,bool applying,bool new_segment,
                   std::optional<bool> virtual_jump={});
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
    // The shared station owner can still be draining when the user arms.
    // USB discovery alone does not grant access to the radio.
    std::atomic_bool station_available=true;
    std::atomic_bool if_capacity=false;
    MaintenanceProbe probes;
    // Session-only, per spacecraft, shared by its alternate frequencies.
    std::map<int,ProbeWatch> watch;
    Outgoing tx;
    tunnel::Mission mission;
    // Virtual fits never enter the hardware mission, manager or shared exchange.
    std::optional<tunnel::Mission> practice;
    std::weak_ptr<virtual_radio::Endpoint> practice_station;
    std::weak_ptr<virtual_radio::Endpoint> receiver_station;
    std::shared_ptr<satellite::ObservationExchange> practice_imports;
    tunnel::Mission& model(const Settings&);
    // Only the serial DSP worker touches these receivers. The UI can retire
    // their contents during a capture without a concurrent reset.
    std::map<std::string,std::unique_ptr<tunnel::Receiver>> listeners;
    std::unique_ptr<tunnel::sonate::ProfileReceiver> sonate_rx;
    void clear_listeners() { listeners.clear();sonate_rx.reset();if_capacity=false; }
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
// Auto uses the full local pass, before readiness, edge guards or
// internal Doppler holes shorten the contiguous window available for TX.
inline constexpr double auto_pass_fraction=.5;
double minimum_auto_span(const Settings&,const satellite::Pass& local);
Window window(const satellite::Pass&,double now,unsigned percent,double train_seconds);
Window complete_window(std::span<const satellite::Pass>,double now,unsigned percent,const Train&,
                       double minimum_span_seconds=0.);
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
// Self-only visibility independent of divider eligibility, for preview and suite accounting.
std::vector<satellite::Pass> pass_geometry(const Settings&,const tunnel::Mission&,
    const tunnel::Relay&,double ready,double horizon_seconds=86400,double minimum_elevation_deg=10);
tunnel::DownlinkConfig budget(const Settings&,const tunnel::Relay&);
std::string sonate_budget_label(const tunnel::LinkBudget&,tunnel::sonate::Profile={});
struct BroadcastBudget {
    double uplink_margin_db=0,downlink_margin_db=0;
    unsigned viable=0,required=0;
    bool exchanges=false; // Individual keys for a partial train or diagnostic.
    bool fits() const {return required&&viable>=required;}
};
struct Schedule {
    unsigned divider=0;
    Train train;
    Window window;
    bool single_pass=false;
    bool extra_repair=false, limited_repair=false;
    // Geometry retained for preview reporting and deterministic simulation.
    double predicted_overlap_seconds=0;
    double minimum_span_seconds=0; // scheduled exchange span, including reply and quiet intervals
    // Time excluded by the low-elevation mask before additional packet losses.
    double edge_obstructed_seconds=0;
    double predicted_pass_start_utc=0, predicted_peak_deg=0;
    bool predicted_geometry=false;
    // Nonzero for the scheduled DP0SNX analog field. This is the minimum
    // number of distinct equations for the locally selected page class.
    unsigned sonate_required=0, fresh_positions=0;
    tunnel::sonate::Profile sonate_profile{};
    unsigned active_fields=0,available_positions=0,expected_positions=0,interruption_positions=0;
    unsigned expected_after_14=0,expected_after_23=0;
    bool reply_risk=false;
    // Screened virtual Auto pages only. A declined offer has no window.
    std::optional<unsigned> practice_positions;
    bool partial=false;
    bool receiver_excluded=false; // No offer, but Other vetoed a locally feasible broadcast.
    std::optional<BroadcastBudget> rf;
    std::size_t exchanges() const;
    double exchange_start(std::size_t index) const {return window.open+index*train.exchange;}
    double end() const {return std::min(window.close,exchange_start(exchanges()));}
};
// Snapshot the actual proposal shown to the operator. Waiting for hardware
// must never re-run Auto selection or silently move a send to another pass.
struct ApprovedPass {
    std::string relay_id;
    Schedule plan;
    satellite::Orbit orbit;
    std::optional<satellite::Adjustment> correction;
    std::uint64_t receiver=0;
    satellite::Site site{};
    std::shared_ptr<virtual_radio::Endpoint> virtual_station{};
    double end() const {return plan.end();}
};
struct Job {
    Settings settings;
    Action action=Action::monitor;
    Bytes data;
    bool file=false;
    std::optional<ApprovedPass> pass{};
};
std::optional<ApprovedPass> offer_pass(const tunnel::Mission&,const Settings&,double utc,
                                      std::size_t bytes,bool file,const Outgoing* resume=nullptr,
                                      bool noise=false);
matrix_ui::Ic7100Usb await_station(const ApprovedPass&,const matrix_ui::SatelliteHardware&,
                                   const Memory&,const Events&,std::stop_token);
inline double preparation_seconds(const Settings& s,const tunnel::Relay& relay,bool noise=false) {
    return s.live&&!noise&&!s.divider&&relay.id=="sonate-2"?7.:3.;
}
Schedule schedule_sonate(const Settings&,const tunnel::Relay&,
    std::span<const satellite::Pass> passes,double ready,std::size_t planned_bytes,
    const Outgoing* resume,const tunnel::Mission* predictions,
    std::span<const satellite::Pass> unmasked);
// Input passes are chronological. The simulation substitutes its local
// reference window, using exactly the same rate and page selection.
Schedule schedule(const Settings&,const tunnel::Relay&,std::span<const satellite::Pass>,
                  double ready,std::size_t bytes,bool file,const Outgoing* resume=nullptr,bool noise=false,
                  const tunnel::Mission* predictions=nullptr);
bool blocked_in_simulation(const Settings&,const Schedule&,std::size_t index);
std::string time_label(double utc);
std::string schedule_time_label(satellite::Site site,double utc);
std::string schedule_window_label(satellite::Site site,double start,double end);
void run(Job,Memory&,matrix_ui::SatelliteHardware,const Events&,std::stop_token,
         Radio::TransportFactory transport={});
}
