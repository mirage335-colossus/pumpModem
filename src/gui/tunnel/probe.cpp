#include "probe.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace datapump::gui::tunnel_ui {
namespace {
using Clock = ProbeMonoClock;
constexpr double slot_offset_seconds[3] = {-40., 0., 40.};
constexpr double slot_lateness_seconds = 5.;
constexpr double keyed_guard_seconds = .25;
constexpr double last_return_seconds = slot_offset_seconds[2]+slot_lateness_seconds+6.;

bool usable_callsign(std::string_view call) {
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
    return base >= 1 && base <= 6 &&
        std::ranges::any_of(base_call, [](char c) { return c >= '0' && c <= '9'; }) &&
        std::ranges::any_of(base_call, [](char c) { return c >= 'A' && c <= 'Z'; });
}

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
    if(!usable_callsign(c.callsign)) return ProbeBlock::invalid_station;
    const auto quiet = c.window == ProbeContext::Window::ordinary
        ? MaintenanceProbe::evidence_quiet_seconds : MaintenanceProbe::preventive_quiet_seconds;
    if(c.useful_passive_rf_age_seconds) {
        if(!std::isfinite(*c.useful_passive_rf_age_seconds) ||
           *c.useful_passive_rf_age_seconds < quiet)
            return ProbeBlock::recent_activity;
    } else if(!std::isfinite(c.monitor_age_seconds) ||
              c.monitor_age_seconds < quiet) {
        return ProbeBlock::insufficient_monitor_history;
    }
    if(c.active_user_job || c.scheduled_user_job) return ProbeBlock::user_job;
    return ProbeBlock::none;
}

bool valid_probe_arc(const ProbeContext& c) {
    const double first = c.pass_peak_utc + slot_offset_seconds[0];
    const double last = c.pass_peak_utc + slot_offset_seconds[2];
    return first >= c.pass_start_utc + MaintenanceProbe::minimum_pass_quiet_seconds &&
        last <= c.pass_end_utc &&
        last - first <= 90. && c.utc_now >= c.pass_start_utc && c.utc_now <= c.pass_end_utc;
}
} // namespace

void ProbeContext::maintenance_window(const tunnel::Forecast& forecast) {
    window = Window::ordinary;
    // A 48-hour silence test alone would never allow preventive work on
    // a 48-hour fit. Use at most the final day, inside the 24-hour pass
    // forecast. Neither a published orbit nor an RX-only seed qualifies.
    const auto remaining = forecast.valid_until_utc - pass_peak_utc;
    if(!forecast.observed || !std::isfinite(remaining) || remaining > 86400. ||
       remaining <= last_return_seconds || pass_end_utc < pass_peak_utc + last_return_seconds)
        return;
    unsigned later = 0;
    for(const auto& p : forecast.passes) {
        if(p.start_utc > pass_end_utc &&
           p.peak_utc + slot_offset_seconds[0] >= p.start_utc + MaintenanceProbe::minimum_pass_quiet_seconds &&
           p.peak_utc + last_return_seconds <= p.end_utc &&
           p.peak_utc + last_return_seconds < forecast.valid_until_utc)
            ++later;
    }
    // Four future passes give the alternating plan two more chances to
    // supplement passive checks. Wait if those are available, except in
    // the last half day when the next quiet stretch may exhaust the fit.
    if(!later) window = Window::final_opportunity;
    else if(later < 4 || remaining <= 12. * 3600.) window = Window::preventive;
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
        status.block = b;
        return status;
    }
    if(!pass_ || pass_->id != c.pass_id || pass_->relay != c.relay_id) {
        if(!c.prediction_valid || !std::isfinite(c.utc_now) || c.utc_now < 0 ||
           !std::isfinite(c.pass_start_utc) || !std::isfinite(c.pass_peak_utc) ||
           !std::isfinite(c.pass_end_utc) || c.pass_id == 0 ||
           !(c.pass_start_utc <= c.pass_peak_utc && c.pass_peak_utc <= c.pass_end_utc) ||
           !valid_probe_arc(c)) {
            status.block = ProbeBlock::invalid_prediction;
            return status;
        }
        // A repeated update for the same pass is idempotent. Alternation is
        // global to this controller, so two selected relays cannot each spend
        // a separate full probe cadence.
        const auto key = std::pair{c.pass_id, std::string(c.relay_id)};
        if(std::ranges::find(seen_passes_, key) != seen_passes_.end()) {
            status.block = ProbeBlock::no_probe_pass;
            return status;
        }
        PassState p;
        p.id = c.pass_id;
        p.relay = std::string(c.relay_id);
        // Start with a listening pass unless this is the final complete
        // chance before expiry. Never schedule consecutive eligible passes.
        p.probe_pass = have_eligible_pass_ ? !last_probe_pass_
            : c.window == ProbeContext::Window::final_opportunity;
        have_eligible_pass_ = true;
        last_probe_pass_ = p.probe_pass;
        for(unsigned i = 0; i < 3; ++i) {
            p.slots_utc[i] = c.pass_peak_utc + slot_offset_seconds[i];
            p.slots[i] = c.mono_now + std::chrono::duration_cast<Clock::duration>(
                std::chrono::duration<double>(p.slots_utc[i] - c.utc_now));
        }
        pass_ = std::move(p);
        seen_passes_.push_back(key);
        if(seen_passes_.size() > 256) seen_passes_.pop_front();
    }
    auto& p = *pass_;
    status.planned = p.probe_pass;
    status.planned_utc = p.slots_utc;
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
        if(p.next)p.next=p.slots.size();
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
       slot >= pass_->used.size() || pass_->used[slot]) return {};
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
       actual_pcm_seconds <= 0 || actual_pcm_seconds > 5.) return {};
    const double charge = 2. * actual_pcm_seconds + keyed_guard_seconds;
    expire(c.mono_now);
    if(spent() + charge > maximum_duty_fraction * rolling_window_seconds + 1.e-9) return {};

    // Reserve before the caller keys the radio: any subsequent PTT/audio
    // failure still consumes this budget entry and this slot; no response-
    // triggered retry. The actual PCM duration is charged here.
    const unsigned claimed_slot = pass_->next++;
    pass_->used[claimed_slot] = true;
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
        case ProbeBlock::insufficient_monitor_history: return "More passive monitoring needed before probes";
        case ProbeBlock::busy: return "Other-station activity suppresses this probe slot";
        case ProbeBlock::user_job: return "A user transmission or scheduled job has priority";
        case ProbeBlock::no_probe_pass: return "This is not the alternating probe pass";
        case ProbeBlock::quiet_listen: return "Listen quietly for at least 60 seconds in this pass";
        case ProbeBlock::outside_slot: return "Probe slot is not open or has passed";
        case ProbeBlock::slot_already_used: return "No more slots remain in this preplanned train";
        case ProbeBlock::duty_limit: return "Rolling equivalent airtime limit reached";
        case ProbeBlock::sequence_exhausted: return "Local probe sequence exhausted";
    }
    return "Probe suppressed";
}

} // namespace datapump::gui::tunnel_ui
