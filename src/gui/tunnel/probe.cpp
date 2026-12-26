#include "probe.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace datapump::gui::tunnel_ui {
bool valid_station_callsign(std::string_view call) {
    // Match the session's live station requirements and reject identifiers the
    // AX.25 packet renderer cannot encode before showing a probe as available.
    if(call.empty() || call.size() > 9 || call.front() == '-' || call.back() == '-') return false;
    unsigned base = 0;
    bool dash = false;
    for(char c : call) {
        if(c == '-') { if(dash) return false; dash = true; continue; }
        if(dash) {
            if(c < '0' || c > '9') return false;
        } else {
            if(!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
            ++base;
        }
    }
    const auto base_call = call.substr(0, call.find('-'));
    const auto dash_at = call.find('-');
    if(dash_at != std::string_view::npos) {
        const auto suffix = call.substr(dash_at + 1);
        if(suffix.empty() || suffix.size() > 2) return false;
        unsigned ssid = 0;
        for(char c : suffix) {
            if(c < '0' || c > '9') return false;
            ssid = ssid * 10u + static_cast<unsigned>(c - '0');
        }
        if(ssid > 15) return false;
    }
    return base_call != "N0CALL" && base >= 1 && base <= 6 &&
        std::ranges::any_of(base_call, [](char c) { return c >= '0' && c <= '9'; }) &&
        std::ranges::any_of(base_call, [](char c) { return c >= 'A' && c <= 'Z'; });
}

namespace {
using Clock = ProbeMonoClock;
constexpr double spacing_seconds=12.;
constexpr double slot_lateness_seconds = 5.;
constexpr double keyed_guard_seconds = .25;
constexpr double tail_seconds=slot_lateness_seconds+6.;

bool supported(const tunnel::Relay* r) {
    return r && r->format == tunnel::RelayFormat::ax25_afsk1200_fm &&
        (r->digipeater_path == "ARISS" || r->digipeater_path == "DP0SNX") &&
        tunnel::available(*r, 1);
}

ProbeBlock base_block(const ProbeContext& c) {
    if(!c.live_probe_enabled) return ProbeBlock::disabled;
    if(!c.operator_approval) return ProbeBlock::no_approval;
    if(!c.pinned_supported_target) return ProbeBlock::target_not_pinned;
    if(!c.operator_monitoring) return ProbeBlock::not_monitoring;
    if(!c.prediction_valid||!std::isfinite(c.utc_now))return ProbeBlock::invalid_prediction;
    if(!supported(tunnel::relay(c.relay_id))) return ProbeBlock::unsupported_relay;
    if(!valid_station_callsign(c.callsign)) return ProbeBlock::invalid_station;
    if(c.active_user_job || c.scheduled_user_job) return ProbeBlock::user_job;
    if(c.recent_traffic) return ProbeBlock::recent_traffic;
    if(c.receiving_tunnel) return ProbeBlock::receiving_tunnel;
    if(!c.prior_quiet&&c.quiet_passes<MaintenanceProbe::quiet_passes_required)
        return ProbeBlock::insufficient_monitor_history;
    if(c.enough_data)return ProbeBlock::enough_data;
    // A passive observation can veto the current minute. A single hit on
    // a previous pass need not rule out an entire day of maintenance.
    if(c.useful_passive_rf_age_seconds &&
       (!std::isfinite(*c.useful_passive_rf_age_seconds)||
        *c.useful_passive_rf_age_seconds<MaintenanceProbe::minimum_pass_quiet_seconds))
        return ProbeBlock::recent_activity;
    return ProbeBlock::none;
}

// Allow one minute for actual listening and leave room for the last echo.
// Short passes can still supply a sparse check if they span at least 80 s.
unsigned capacity(double start,double peak,double end,double expiry) {
    if(expiry>0.)end=std::min(end,expiry);
    const double half=std::min(peak-start-MaintenanceProbe::minimum_pass_quiet_seconds,
                               end-peak-tail_seconds);
    if(!(half>=40.))return 0;
    return 1+unsigned(std::min(double(max_probe_slots-1),std::floor(2.*half/spacing_seconds)));
}
} // namespace

void ProbeWatch::busy() {
    interrupted=known_busy=true;
    quiet=0;
}

void ProbeWatch::monitor_pass(double peak_utc,Time now,bool usable,double external) {
    if(!std::isfinite(peak_utc)||peak_utc<=0.) return;
    // A new fit or clock step can move the predicted peak. Neither that
    // nor switching ISS channels can manufacture an additional visit.
    if(!pass_start || (peak_utc>peak+1800. && now-*pass_start>std::chrono::minutes(30))) {
        if(pass_start && !interrupted && listened>=MaintenanceProbe::minimum_pass_quiet_seconds) {
            quiet=std::min(quiet+1,MaintenanceProbe::quiet_passes_required);
            if(quiet==MaintenanceProbe::quiet_passes_required)known_busy=false;
        }
        peak=peak_utc;
        pass_start=now;
        interrupted=protected_rx(now);
        listened=0.;
        bursts=0;
        starts={};
        last_audio.reset();
    }
    if(!usable || std::abs(peak-peak_utc)>1800.) {last_audio.reset();return;}
    if(last_audio && now>*last_audio && now-*last_audio<=std::chrono::seconds(2))
        listened+=std::chrono::duration<double>(now-*last_audio).count();
    last_audio=now;
    if(!(external>last_rf && std::isfinite(external) && std::abs(external-peak)<1800.))return;
    // Overlapping detector windows on one burst are not separate packets.
    if(!bursts || external-last_rf>=4.) {
        starts[bursts%3]=burst_start=external;
        ++bursts;
    }
    last_rf=external;
    if(bursts>=6 || (bursts>=3 && external-starts[bursts%3]<=60.) ||
        external-burst_start>=10.)busy();
}

void ProbeWatch::received(Time now,bool complete) {
    progress=now;
    interrupted=true;
    if(complete)busy();
}
bool ProbeWatch::protected_rx(Time now) const {
    // Even a single stripe protects the remaining LEO pass across a
    // retune or stop/start. A partial assembly can outlive the pass.
    return progress && now-*progress<std::chrono::minutes(20);
}
void ProbeWatch::apply(ProbeContext& c) const {
    c.quiet_passes=quiet;
    c.recent_traffic=known_busy;
    c.receiving_tunnel=protected_rx(c.mono_now);
}

void ProbeContext::maintenance_window(const tunnel::Forecast& forecast) {
    window=Window::ordinary;
    valid_until_utc=forecast.probe_until_utc>0.?forecast.probe_until_utc:forecast.valid_until_utc;
    // Reserve the full later checks required by the frozen model.
    // Two half-credits make one dense visit. Count only complete future
    // opportunities through expiry, leaving headroom for missed returns.
    remaining_passes=forecast.observed ? (5-std::min(4u,forecast.renewal_credit))/2 :
        5-std::min(4u,forecast.training_passes);
    const auto remaining=valid_until_utc-pass_peak_utc;
    enough_data=forecast.packet_arc_ready ||
        (forecast.observed && remaining>36.*3600.);
    if(!std::isfinite(remaining)||remaining<=0.||
       !capacity(pass_start_utc,pass_peak_utc,pass_end_utc,valid_until_utc))return;
    if(!forecast.observed && remaining>2.*86400.)return;
    unsigned later=0;
    for(const auto& p:forecast.passes)
        if(p.start_utc>pass_end_utc&&capacity(p.start_utc,p.peak_utc,p.end_utc,valid_until_utc))++later;
    if(later<remaining_passes)window=Window::final_opportunity;
    else if(later<2*remaining_passes || remaining<=12.*3600.)window=Window::preventive;
}

void MaintenanceProbe::expire(ProbeMonoClock::time_point now) {
    while(!charges_.empty() &&
          std::chrono::duration<double>(now - charges_.front().at).count() >= rolling_window_seconds)
        charges_.pop_front();
}

double MaintenanceProbe::spent() const {
    double total = 0;
    for(const auto& c : charges_) total += c.equivalent_seconds;
    return total;
}

ProbeStatus MaintenanceProbe::update(const ProbeContext& c) {
    expire(c.mono_now);
    ProbeStatus status;
    status.preventive = c.window != ProbeContext::Window::ordinary;
    status.rolling_equivalent_seconds = spent();
    status.available_equivalent_seconds = std::max(0., maximum_duty_fraction * rolling_window_seconds -
                                                         status.rolling_equivalent_seconds);
    if(auto b = base_block(c); b != ProbeBlock::none) {
        if(b==ProbeBlock::recent_traffic)
            cadence_[tunnel::relay(c.relay_id)->norad].consecutive=0;
        if(pass_&&pass_->id==c.pass_id&&pass_->relay==c.relay_id) {
            pass_->quiet_started=false;
            if(pass_->transmitted || c.receiving_tunnel || c.recent_traffic || c.enough_data)
                pass_->next=unsigned(pass_->slots.size());
        }
        status.block = b;
        return status;
    }
    if(!pass_ || pass_->id != c.pass_id || pass_->relay != c.relay_id) {
        if(!c.prediction_valid || !std::isfinite(c.utc_now) || c.utc_now < 0 ||
           !std::isfinite(c.pass_start_utc) || !std::isfinite(c.pass_peak_utc) ||
           !std::isfinite(c.pass_end_utc) || c.pass_id == 0 ||
           !(c.pass_start_utc <= c.pass_peak_utc && c.pass_peak_utc <= c.pass_end_utc) ||
           c.utc_now<c.pass_start_utc||c.utc_now>c.pass_end_utc||
           !capacity(c.pass_start_utc,c.pass_peak_utc,c.pass_end_utc,c.valid_until_utc)) {
            status.block = ProbeBlock::invalid_prediction;
            return status;
        }
        // Both bands of the ISS share one cadence. Airtime is shared by
        // all spacecraft. Re-arming must not restart the current train.
        auto& cadence=cadence_[tunnel::relay(c.relay_id)->norad];
        const auto key = std::pair{c.pass_id, std::string(c.relay_id)};
        if(std::ranges::find(seen_passes_, key) != seen_passes_.end() ||
           (cadence.peak && (c.pass_peak_utc<=cadence.peak+1800. ||
                             c.mono_now-cadence.first_seen<=std::chrono::minutes(30)))) {
            status.block = ProbeBlock::no_probe_pass;
            return status;
        }
        PassState p;
        p.id = c.pass_id;
        p.relay = std::string(c.relay_id);
        // Normally alternate. If waiting would exhaust the remaining
        // validation opportunities allow a second pass, then listen.
        const bool scarce=c.window==ProbeContext::Window::final_opportunity;
        p.probe_pass = cadence.consecutive < (scarce?2u:1u);
        cadence={p.probe_pass?cadence.consecutive+1:0,c.pass_peak_utc,c.mono_now};
        if(p.probe_pass) {
            const auto n=capacity(c.pass_start_utc,c.pass_peak_utc,c.pass_end_utc,c.valid_until_utc);
            const double end=c.valid_until_utc>0.?std::min(c.pass_end_utc,c.valid_until_utc):c.pass_end_utc;
            const double before=c.pass_peak_utc-c.pass_start_utc-minimum_pass_quiet_seconds;
            const double after=end-tail_seconds-c.pass_peak_utc;
            // Give the first three returns enough leverage for a
            // 70-second sparse check when geometry permits. Spreading
            // them across the peak also avoids sampling just one flank.
            const double step=std::clamp((before+after-(n-3)*spacing_seconds)/2.,
                                         spacing_seconds,36.);
            const double span=2.*step+(n-3)*spacing_seconds;
            // Vary the sampled flank across visits using only the scheduled
            // peak. Identical early returns at every peak provide little
            // diversity for separating orbit phase from oscillator bias.
            const double phase=std::fmod(std::floor(c.pass_peak_utc/60.),3.);
            const double lead=std::clamp(step*(.5+.75*phase),span-after,std::max(before,span-after));
            for(unsigned i=0;i<n;++i) {
                const auto utc=c.pass_peak_utc-lead+std::min(i,2u)*step+
                    (i>2?(i-2)*spacing_seconds:0.);
                p.slots_utc.push_back(utc);
                p.slots.push_back(c.mono_now+std::chrono::duration_cast<Clock::duration>(
                    std::chrono::duration<double>(utc-c.utc_now)));
            }
        }
        pass_ = std::move(p);
        seen_passes_.push_back(key);
        if(seen_passes_.size() > 256) seen_passes_.pop_front();
    }
    auto& p = *pass_;
    status.planned = p.probe_pass;
    status.planned_utc = p.slots_utc;
    // Missing an early slot cannot shift or duplicate any later packet.
    while(p.next<p.slots.size() &&
          std::chrono::duration<double>(c.mono_now-p.slots[p.next]).count()>slot_lateness_seconds)
        ++p.next;
    status.next_slot = p.next;
    if(!p.probe_pass) {
        status.block = ProbeBlock::no_probe_pass;
        return status;
    }

    // Quiet listening starts only once the pass is actually present and no
    // non-own activity is observed. It restarts on outside traffic. Expected
    // packet returns from this preplanned train must not set the input bit.
    if(c.other_station_activity) {
        p.quiet_started = false;
        // Busy after key-up ends this train. Never retry a missed slot.
        if(p.transmitted)p.next=p.slots.size();
        status.block = ProbeBlock::busy;
        return status;
    } else if(c.utc_now >= c.pass_start_utc) {
        if(!p.quiet_started) {
            p.quiet_since = c.mono_now;
            p.quiet_started = true;
        }
    }
    if(p.next>=p.slots.size()) {
        status.block=ProbeBlock::slot_already_used;
        return status;
    }
    if(!p.quiet_started || std::chrono::duration<double>(c.mono_now - p.quiet_since).count() <
                              minimum_pass_quiet_seconds) {
        status.block = ProbeBlock::quiet_listen;
        return status;
    }
    if(next_sequence_ == 0) {
        status.block = ProbeBlock::sequence_exhausted;
        return status;
    }
    if(status.available_equivalent_seconds <= 0.) {
        status.block = ProbeBlock::duty_limit;
        return status;
    }
    if(c.mono_now < p.slots[p.next] - std::chrono::seconds(3) ||
       c.mono_now > p.slots[p.next] + std::chrono::duration_cast<Clock::duration>(
                          std::chrono::duration<double>(slot_lateness_seconds))) {
        status.block = ProbeBlock::outside_slot;
        return status;
    }
    status.block = ProbeBlock::none;
    return status;
}

std::optional<ProbeFrame> MaintenanceProbe::prepare(const ProbeContext& c, unsigned slot) {
    const auto status = update(c);
    if(status.block != ProbeBlock::none || !pass_ || !pass_->probe_pass || slot != pass_->next ||
       slot >= pass_->slots.size()) return {};
    if(next_sequence_ == 0) return {};
    const auto* r = tunnel::relay(c.relay_id);
    if(!supported(r)) return {};

    // Keep one complete half-second analysis window even on a relay
    // with a short flag preamble, regardless of the 250 ms hop phase.
    char text[96]{};
    const auto n = std::snprintf(text, sizeof(text), ">DP TUNNEL PROBE %06u 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", next_sequence_);
    if(n <= 0 || static_cast<std::size_t>(n) >= sizeof(text)) return {};
    const std::string status_text(text, static_cast<std::size_t>(n));
    return ProbeFrame{slot, next_sequence_, status_text, std::string(c.callsign),
                      std::string(r->digipeater_path)};
}

std::optional<double> MaintenanceProbe::reserve(const ProbeContext& c, unsigned slot,
                                                std::uint32_t sequence,
                                                double actual_pcm_seconds) {
    const auto frame = prepare(c, slot);
    if(!frame || frame->sequence != sequence || !std::isfinite(actual_pcm_seconds) ||
       actual_pcm_seconds <= 0 || actual_pcm_seconds > 1.35) return {};
    const double charge = 2. * actual_pcm_seconds + keyed_guard_seconds;
    expire(c.mono_now);
    if(spent() + charge > maximum_duty_fraction * rolling_window_seconds + 1.e-9) return {};

    // Reserve before the caller keys the radio: any subsequent PTT/audio
    // failure still consumes this budget entry and this slot; no response-
    // triggered retry. The actual PCM duration is charged here.
    pass_->transmitted=true;
    ++pass_->next;
    next_sequence_ = next_sequence_ >= 999999u ? 0u : next_sequence_ + 1u;
    charges_.push_back({c.mono_now, charge});
    return charge;
}

std::string_view probe_block_text(ProbeBlock b) {
    switch(b) {
        case ProbeBlock::none: return "Probe slot available";
        case ProbeBlock::disabled: return "Live maintenance probes are disabled";
        case ProbeBlock::no_approval: return "Operator approval is required";
        case ProbeBlock::target_not_pinned: return "Pin one supported relay target";
        case ProbeBlock::not_monitoring: return "Operator-tended live monitoring is required";
        case ProbeBlock::invalid_prediction: return "A valid current pass prediction is required";
        case ProbeBlock::unsupported_relay: return "Relay does not support approved 1200 baud packet";
        case ProbeBlock::invalid_station: return "Configure a valid station callsign";
        case ProbeBlock::recent_activity: return "Recent useful passive RF activity suppresses probes";
        case ProbeBlock::insufficient_monitor_history: return "Waiting for three monitored quiet passes";
        case ProbeBlock::recent_traffic: return "Traffic observed · waiting for three new quiet passes";
        case ProbeBlock::receiving_tunnel: return "Protecting Tunnel reception";
        case ProbeBlock::enough_data: return "Sufficient Doppler evidence for now";
        case ProbeBlock::busy: return "Other-station activity suppresses this probe slot";
        case ProbeBlock::user_job: return "A user transmission or scheduled job has priority";
        case ProbeBlock::no_probe_pass: return "Listening pass between probe trains";
        case ProbeBlock::quiet_listen: return "Listen quietly for at least 60 seconds in this pass";
        case ProbeBlock::outside_slot: return "Probe slot is not open or has passed";
        case ProbeBlock::slot_already_used: return "No more slots remain in this preplanned train";
        case ProbeBlock::duty_limit: return "Rolling equivalent airtime limit reached";
        case ProbeBlock::sequence_exhausted: return "Local probe sequence exhausted";
    }
    return "Probe suppressed";
}

} // namespace datapump::gui::tunnel_ui
