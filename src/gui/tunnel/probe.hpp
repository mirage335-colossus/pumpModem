#pragma once

#include "datapump/tunnel/mission.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace datapump::gui::tunnel_ui {

// Common station check for local drafts, maintenance probes and final job admission.
bool valid_station_callsign(std::string_view call);

using ProbeMonoClock = std::chrono::steady_clock;

// All gate inputs are supplied by the active, operator-tended session. Ages
// and quiet time are monotonic durations. UTC is sampled only when a pass is
// first seen. Scheduled slots are then held in monotonic time so a
// clock correction cannot create a late/repeated probe.
struct ProbeContext {
    ProbeMonoClock::time_point mono_now{};
    double utc_now = 0;
    double pass_start_utc = 0, pass_peak_utc = 0, pass_end_utc = 0;
    std::uint64_t pass_id = 0; // stable for this relay pass; 0 is invalid
    std::string_view relay_id;
    std::string_view callsign;
    // Age of the latest useful *other passive* RF observation. The caller
    // excludes this monitor run’s expected probe reply intervals.
    std::optional<double> useful_passive_rf_age_seconds;
    unsigned quiet_passes = 0;
    bool prior_quiet = false; // operator attestation of unknown time only
    bool recent_traffic = false, receiving_tunnel = false;
    bool enough_data = false;
    unsigned remaining_passes = 5;
    double valid_until_utc = 0;
    bool live_probe_enabled = false;
    bool operator_approval = false;
    bool pinned_supported_target = false;
    bool operator_monitoring = false;
    bool prediction_valid = false;
    bool active_user_job = false;
    bool scheduled_user_job = false;
    // The session must exclude this probe's own known return from this bit.
    bool other_station_activity = false;

    // Derived from the checked trajectory and remaining complete passes,
    // never from a packet payload. This cannot grant prediction validity.
    enum class Window { ordinary, preventive, final_opportunity };
    Window window = Window::ordinary;
    void maintenance_window(const tunnel::Forecast&);
};

// Only local monotonic intervals. No message metadata leaves memory.
struct ProbeWatch {
    using Time=ProbeMonoClock::time_point;
    // A pass only counts after at least a minute of real monitoring.
    void monitor_pass(double peak_utc,Time now,bool usable,double external_rf_utc);
    void received(Time now,bool complete);
    // Quiet monitoring belongs to a particular receiving station. A
    // station change must not bypass traffic or active reception vetoes.
    void change_station() {
        const auto hold=progress;
        const bool blocked=known_busy;
        *this=ProbeWatch{};
        progress=hold;
        known_busy=blocked;
    }
    void apply(ProbeContext&) const;
    bool protected_rx(Time now) const;
private:
    unsigned quiet=0,bursts=0;
    double peak=0.,listened=0.,last_rf=0.,burst_start=0.;
    bool interrupted=false,known_busy=false;
    std::optional<Time> progress,last_audio,pass_start;
    std::array<double,3> starts{};
    void busy();
};

inline constexpr unsigned max_probe_slots=12;
// Offset only the receive VFO. A genuine return still follows absolute
// RF while a fixed audio spur cannot masquerade as repeated motion.
constexpr double probe_rx_offset(unsigned slot) {return 20.*((slot*5)%12)-110.;}

// Track passive silence across a continuous, pinned monitoring run. A
// valid probe return enters orbit fitting, but is not third-party traffic.
// Retain at most a full train of expected return windows. On a restart
// even a saved probe observation counts as activity, conservatively.
struct ProbeHistory {
    void expect_return(double from,double until) {
        returns[next]={from,until};
        next=(next+1)%returns.size();
    }
    std::optional<double> age(double utc,std::optional<double> latest) {
        if(latest&&*latest>seen) {
            seen=*latest;
            bool echo=false;
            for(auto [from,until]:returns)
                echo|=*latest>=from&&*latest<=until;
            if(!echo)passive=latest;
        }
        if(passive)return utc-*passive;
        return {};
    }
private:
    std::array<std::pair<double,double>,max_probe_slots> returns{};
    unsigned next=0;
    double seen=0;
    std::optional<double> passive;
};

enum class ProbeBlock {
    none, disabled, no_approval, target_not_pinned, not_monitoring,
    invalid_prediction, unsupported_relay, invalid_station, recent_activity,
    insufficient_monitor_history, recent_traffic, receiving_tunnel, enough_data,
    busy, user_job, no_probe_pass,
    quiet_listen, outside_slot, slot_already_used, duty_limit, sequence_exhausted
};

struct ProbeStatus {
    ProbeBlock block = ProbeBlock::disabled;
    // At most max_probe_slots. Empty unless this pass was selected.
    std::vector<double> planned_utc;
    bool planned = false;
    bool preventive = false;
    unsigned next_slot = 0;
    double rolling_equivalent_seconds = 0;
    double available_equivalent_seconds = 0;
};

struct ProbeFrame {
    unsigned slot = 0;
    std::uint32_t sequence = 0;
    std::string status_text;
    std::string callsign, via;
};

// A process/session-owned policy. The owner retains this object across monitor
// stop / restart. It deliberately has no disk state and accepts no RX payloads.
class MaintenanceProbe {
public:
    static constexpr unsigned quiet_passes_required = 3;
    static constexpr double minimum_pass_quiet_seconds = 60.;
    static constexpr double rolling_window_seconds = 3600.;
    static constexpr double maximum_duty_fraction = .01;

    void disarm() {pass_.reset();} // keep used passes and the rolling budget
    ProbeStatus update(const ProbeContext&);
    // prepare() creates only local printable status text. The caller passes
    // that text through the existing session-owned packet waveform path.
    // reserve() must succeed with the actual rendered PCM duration before PTT.
    std::optional<ProbeFrame> prepare(const ProbeContext&, unsigned slot);
    std::optional<double> reserve(const ProbeContext&, unsigned slot, std::uint32_t sequence,
                                  double actual_pcm_seconds);

private:
    struct Charge { ProbeMonoClock::time_point at; double equivalent_seconds; };
    struct PassState {
        std::uint64_t id = 0;
        std::string relay;
        bool probe_pass = false;
        bool quiet_started = false, transmitted = false;
        ProbeMonoClock::time_point quiet_since{};
        std::vector<ProbeMonoClock::time_point> slots;
        std::vector<double> slots_utc;
        unsigned next = 0;
    };

    void expire(ProbeMonoClock::time_point now);
    double spent() const;
    std::deque<Charge> charges_;
    std::deque<std::pair<std::uint64_t, std::string>> seen_passes_;
    std::optional<PassState> pass_;
    struct Cadence {
        unsigned consecutive=0;
        double peak=0;
        ProbeMonoClock::time_point first_seen{};
    };
    std::map<int,Cadence> cadence_;
    std::uint32_t next_sequence_ = 1;
};

[[nodiscard]] std::string_view probe_block_text(ProbeBlock);

} // namespace datapump::gui::tunnel_ui
