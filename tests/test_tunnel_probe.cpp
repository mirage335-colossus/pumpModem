#include "gui/tunnel/probe.hpp"
#include "tunnel_probe_arc.hpp"
#include "gui/tunnel/packet_carrier.hpp"
#include "gui/tunnel/session.hpp"
#include <algorithm>
#include "datapump/tunnel/transmit.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace datapump::gui::tunnel_ui;
using Mono = ProbeMonoClock;

void check(bool ok, const char* why) {
    if(!ok) throw std::runtime_error(why);
}

ProbeContext context(Mono::time_point mono, std::uint64_t pass, std::string_view relay,
                     double utc, double start, double peak, double end) {
    ProbeContext c;
    c.mono_now = mono;
    c.utc_now = utc;
    c.pass_id = pass;
    c.pass_start_utc = start;
    c.pass_peak_utc = peak;
    c.pass_end_utc = end;
    c.relay_id = relay;
    c.callsign = "AB3PI";
    c.useful_passive_rf_age_seconds = MaintenanceProbe::evidence_quiet_seconds;
    c.monitor_age_seconds = MaintenanceProbe::evidence_quiet_seconds;
    c.live_probe_enabled = true;
    c.operator_approval = true;
    c.pinned_supported_target = true;
    c.operator_monitoring = true;
    c.prediction_valid = true;
    return c;
}

std::vector<float> waveform(const ProbeFrame& frame) {
    const auto payload = std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(frame.status_text.data()), frame.status_text.size());
    return datapump::tunnel::transmit(frame.callsign, frame.via, payload);
}

void test_regenerated_probe(bool wide) {
    using namespace datapump;
    const auto* relay=tunnel::relay("sonate-2");
    tunnel::Mission mission;
    mission.station({30.5052,-97.8203,240.});
    mission.receiver(1234);
    const auto orbit=mission.orbit(relay->norad);
    const auto windows=mission.forecast(relay->id,orbit->epoch_utc(),5.,86400.);
    const auto pass=std::ranges::max_element(windows.passes,{},&satellite::Pass::peak_elevation_deg);
    check(pass!=windows.passes.end(),"No synthetic probe pass");
    MaintenanceProbe policy;
    const auto t0=Mono::time_point{}+std::chrono::hours(100);
    auto c=context(t0,1,relay->id,pass->start_utc,pass->start_utc,pass->peak_utc,pass->end_utc);
    check(policy.update(c).block==ProbeBlock::no_probe_pass,"First pass was used");
    c.pass_id=2;
    const auto plan=policy.update(c);
    check(plan.planned,"No probe windows on alternate pass");
    ProbeHistory history;
    PacketCarrier carrier;
    double worst=0.;
    for(unsigned slot=0;slot<3;++slot) {
        const double time=plan.planned_utc[slot];
        c.utc_now=time;
        c.mono_now=t0+std::chrono::duration_cast<Mono::duration>(std::chrono::duration<double>(time-pass->start_utc));
        c.useful_passive_rf_age_seconds=history.age(time,mission.last_observation(relay->norad));
        const auto frame=policy.prepare(c,slot);
        check(frame.has_value(),"Expected a scheduled individual packet");
        const auto up=waveform(*frame);
        check(policy.reserve(c,slot,frame->sequence,up.size()/48000.).has_value(),"Probe budget");
        const auto reply=tunnel::transmit(frame->callsign,frame->via,
            Bytes(frame->status_text.begin(),frame->status_text.end()),{true,18,4});
        const auto rf=[&](double utc) {
            return relay->downlink_hz*(1.-orbit->at(utc,mission.station())->range_rate_km_s/299792.458)+31.;
        };
        // Use the pass Doppler slope and a different fractional-window
        // arrival for each keying. No user messages or AX.25 receiver.
        const double start=time+up.size()/48000.;
        history.expect_return(time,start+2.);
        const double dial=std::round(rf(start+.25)-31.-(wide?0.:550.));
        tunnel::DownlinkConfig config;
        config.front_end=wide?tunnel::FrontEnd::if12:tunnel::FrontEnd::usb;
        config.spread=tunnel::Spread::none;config.loss_db=135.;
        config.seed=42+slot;config.add_noise=true;
        config.reply_delay_seconds=0;
        config.rf_offset_hz=rf(start)-dial;
        config.rf_drift_hz_s=rf(start+.5)*2-rf(start)*2;
        auto captured=tunnel::simulate_downlink(reply,config).samples;
        const unsigned lead=2000+3333*slot;
        captured.insert(captured.begin(),lead,0.f);
        captured.resize(captured.size()+24000);
        const double first=start-lead/48000.;
        if(wide)carrier.consume_if(mission,*relay,first,dial,captured,true);
        else carrier.consume(mission,*relay,first,dial,captured,true);
        const auto m=carrier.last_measurement();
        if(!m) throw std::runtime_error("Short regenerative reply was missed at slot "+std::to_string(slot)+(wide?" IF":" USB"));
        worst=std::max(worst,std::abs(m->absolute_rf_hz-rf(m->utc)));
    }
    std::cout<<(wide?"IF":"USB-D")<<" three probe returns: "<<mission.observation_count(relay->id)
        <<" observations, worst error "<<worst<<" Hz\n";
    check(worst<10.&&mission.observation_count(relay->id)>=3,"Moving probe returns did not reach the orbit learner");
}

void test_gates_and_alternation() {
    MaintenanceProbe policy;
    const auto t0 = Mono::time_point{} + std::chrono::hours(100);
    auto c = context(t0, 1, "sonate-2", 1000, 900, 1000, 1080);
    c.live_probe_enabled = false;
    check(policy.update(c).block == ProbeBlock::disabled, "disabled probe path was not inert");
    c.live_probe_enabled = true;
    c.operator_approval = false;
    check(policy.update(c).block == ProbeBlock::no_approval, "missing operator approval was accepted");
    c.operator_approval = true;
    c.pinned_supported_target = false;
    check(policy.update(c).block == ProbeBlock::target_not_pinned, "unpinned target was accepted");
    c.pinned_supported_target = true;
    c.operator_monitoring = false;
    check(policy.update(c).block == ProbeBlock::not_monitoring, "unattended probe was accepted");
    c.operator_monitoring = true;
    c.prediction_valid = false;
    check(policy.update(c).block == ProbeBlock::invalid_prediction, "stale prediction was accepted");
    c.prediction_valid = true;
    c.useful_passive_rf_age_seconds = 10;
    check(policy.update(c).block == ProbeBlock::recent_activity, "recent RF evidence did not inhibit probing");
    c.useful_passive_rf_age_seconds.reset();
    c.monitor_age_seconds = 10;
    check(policy.update(c).block == ProbeBlock::insufficient_monitor_history,
          "new monitor without RF evidence bypassed 48-hour quiet gate");
    c.monitor_age_seconds = MaintenanceProbe::evidence_quiet_seconds;
    c.active_user_job = true;
    check(policy.update(c).block == ProbeBlock::user_job, "active user message did not take priority");
    c.active_user_job = false;
    c.scheduled_user_job = true;
    check(policy.update(c).block == ProbeBlock::user_job, "scheduled user message did not take priority");
    c.scheduled_user_job = false;
    c.prediction_valid = true;
    c.utc_now = 900;
    c.pass_start_utc = 900; c.pass_peak_utc = 1000; c.pass_end_utc = 1080;
    check(policy.update(c).block == ProbeBlock::no_probe_pass,
          "first eligible pass was not skipped by alternating cadence");

    auto next = context(t0 + std::chrono::minutes(2), 2, "sonate-2", 1000, 1000, 1100, 1180);
    check(policy.update(next).block == ProbeBlock::quiet_listen, "pass did not begin in quiet-listen state");
    next.mono_now += std::chrono::seconds(59);
    next.utc_now += 59;
    check(policy.update(next).block == ProbeBlock::quiet_listen, "less than one minute of quiet was accepted");
    next.mono_now += std::chrono::seconds(1);
    next.utc_now += 1;
    const auto ready = policy.update(next);
    check(ready.planned && ready.block == ProbeBlock::none && ready.next_slot == 0,
          "second eligible pass did not expose first preplanned slot");
}

void test_preventive_window() {
    constexpr double hour=3600.;
    const auto mono=Mono::time_point{}+std::chrono::hours(100);
    const auto at_start=[&](unsigned pass,double start) {
        auto c=context(mono+std::chrono::seconds(static_cast<int>(start)),pass,
                       "sonate-2",start,start,start+150.,start+300.);
        c.useful_passive_rf_age_seconds=18.*hour;
        return c;
    };
    auto c=at_start(1,1000.);
    datapump::tunnel::Forecast f;
    f.valid_until_utc=c.pass_peak_utc+20.*hour;
    MaintenanceProbe policy;
    c.maintenance_window(f);
    check(policy.update(c).block==ProbeBlock::recent_activity,
          "Unverified geometry shortened the ordinary passive wait");
    f.corrected=true;
    c.maintenance_window(f);
    check(policy.update(c).block==ProbeBlock::recent_activity,
          "A phase-only estimate shortened the preventive wait");
    f.observed=true;
    f.valid_until_utc=c.pass_peak_utc+30.*hour;
    c.maintenance_window(f);
    check(policy.update(c).block==ProbeBlock::recent_activity,"Preventive work began before the final day");
    f.valid_until_utc=c.pass_peak_utc+20.*hour;
    for(unsigned n=1;n<=4;++n) {
        const auto start=c.pass_start_utc+n*2.*hour;
        f.passes.push_back({start,start+300.,start+150.,45.});
    }
    c.maintenance_window(f);
    check(policy.update(c).block==ProbeBlock::recent_activity,"Ample later opportunities did not defer probes");
    f.valid_until_utc=c.pass_peak_utc+11.*hour;
    c.maintenance_window(f);
    check(c.window==ProbeContext::Window::preventive,"Final half day did not preserve early opportunities");
    f.valid_until_utc=c.pass_peak_utc+20.*hour;
    f.passes.resize(1);
    c.maintenance_window(f);
    check(c.window==ProbeContext::Window::preventive &&
          policy.update(c).block==ProbeBlock::no_probe_pass,"Alternation lost with a complete later pass");

    // An extra grazing pass and a pass straddling expiry are not options.
    c=at_start(2,f.passes.front().start_utc);
    f.passes.push_back({c.pass_end_utc+800.,c.pass_end_utc+900.,c.pass_end_utc+850.,5.});
    f.passes.push_back({f.valid_until_utc-180.,f.valid_until_utc+180.,f.valid_until_utc-20.,50.});
    c.maintenance_window(f);
    check(c.window==ProbeContext::Window::final_opportunity,"Ineligible future arcs concealed last chance");
    c.prediction_valid=false;
    check(policy.update(c).block==ProbeBlock::invalid_prediction,"Prevention overrode stale TX");
    c.prediction_valid=true;
    c.useful_passive_rf_age_seconds=11.*hour;
    check(policy.update(c).block==ProbeBlock::recent_activity,"Preventive probes ignored fresh RF");
    c.useful_passive_rf_age_seconds.reset();
    c.monitor_age_seconds=11.*hour;
    check(policy.update(c).block==ProbeBlock::insufficient_monitor_history,
          "Short listening history enabled preventive probing");
    c.monitor_age_seconds=12.*hour;
    MaintenanceProbe first;
    check(first.update(c).block==ProbeBlock::quiet_listen,
          "Cold-start alternation discarded the only remaining complete pass");
    const auto planned=policy.update(c);
    check(planned.preventive&&planned.planned&&planned.block==ProbeBlock::quiet_listen,
          "Scarce, checked fit did not receive a preventive plan");
    c.mono_now+=std::chrono::seconds(110);
    c.utc_now+=110.;
    c.operator_approval=false;
    check(!policy.prepare(c,0),"Preventive packet bypassed explicit approval");
    c.operator_approval=true;
    const auto packet=policy.prepare(c,0);
    check(packet&&policy.reserve(c,0,packet->sequence,waveform(*packet).size()/48000.),
          "A checked trajectory could not be probed before expiry");
    c.other_station_activity=true;
    check(policy.update(c).block==ProbeBlock::busy,"Preventive train did not yield to traffic");
    c=at_start(3,c.pass_start_utc+2.*hour);
    c.maintenance_window(f);
    check(policy.update(c).block==ProbeBlock::no_probe_pass,"Prevention allowed consecutive probe passes");
    f.valid_until_utc=c.pass_peak_utc+45.;
    c.maintenance_window(f);
    check(c.window==ProbeContext::Window::ordinary,
          "A train potentially extending beyond expiry received a shorter quiet window");
}

void test_slot_train_clock_step_busy_and_budget() {
    MaintenanceProbe policy;
    const auto t0 = Mono::time_point{} + std::chrono::hours(200);
    auto c = context(t0, 1, "iss-vhf", 1000, 900, 1000, 1080);
    check(policy.update(c).block == ProbeBlock::no_probe_pass, "alternation setup failed");

    auto pass = context(t0 + std::chrono::minutes(3), 2, "iss-vhf", 1000, 1000, 1100, 1180);
    check(policy.update(pass).block == ProbeBlock::quiet_listen, "initial listen state missing");
    pass.mono_now += std::chrono::seconds(60);
    pass.utc_now = 50000; // large wall-clock step cannot move the frozen slots
    const auto before = policy.update(pass);
    check(before.block == ProbeBlock::none && before.planned_utc[0] == 1060,
          "wall-clock step invalidated the monotonic pass plan");

    auto frame = policy.prepare(pass, 0);
    check(frame && frame->status_text.starts_with(">DP TUNNEL PROBE ") &&
          frame->callsign == "AB3PI" && frame->via == "ARISS",
          "probe is not recognizable printable APRS status using the selected station and relay path");
    auto samples = waveform(*frame);
    check(samples.size() >= 24000 && samples.size() <= 240000,
          "probe PCM is not one short 48 kHz packet");
    const double duration = double(samples.size()) / 48000.;
    const auto charge = policy.reserve(pass, 0, frame->sequence, duration);
    check(charge && std::abs(*charge - (2 * duration + .25)) < 1e-9,
          "actual packet, keyed guard and equivalent reply were not reserved");
    check(!policy.reserve(pass, 0, frame->sequence, duration), "one slot was claimable twice");

    // Outside traffic suppresses only the next preplanned slot and restarts
    // quiet time. The existing return is explicitly not routed as outside
    // activity by the caller; there is no decoder-to-retry path here.
    pass.mono_now += std::chrono::seconds(40);
    pass.utc_now = 5040;
    pass.other_station_activity = true;
    check(policy.update(pass).block == ProbeBlock::busy, "outside activity did not suppress a slot");
    pass.other_station_activity = false;
    pass.mono_now += std::chrono::seconds(60);
    pass.utc_now = 1100;
    check(policy.update(pass).block == ProbeBlock::slot_already_used,
          "late slot was retried after a busy interruption");
    check(!policy.prepare(pass, 1), "late slot produced a response-driven substitute probe");

    // A fresh preplanned slot can still fit if listening was quiet throughout.
    // Simulate a separate eligible pass/target against the same global ledger.
    auto pass3 = context(t0 + std::chrono::minutes(10), 3, "iss-vhf", 2000, 1900, 2000, 2080);
    check(policy.update(pass3).block == ProbeBlock::no_probe_pass,
          "every-other-pass cadence was reset by an interruption");
    auto pass4 = context(t0 + std::chrono::minutes(12), 4, "sonate-2", 3000, 3000, 3100, 3180);
    check(policy.update(pass4).block == ProbeBlock::quiet_listen, "second target did not share policy state");
    pass4.mono_now += std::chrono::seconds(60);
    pass4.utc_now += 60;
    auto candidate = policy.prepare(pass4, 0);
    check(candidate.has_value(), "second target did not receive the next alternate slot");
    check(!policy.reserve(pass4, 0, candidate->sequence, 4.4),
          "single over-budget probe was allowed past the combined 1% duty ceiling");
    const auto actual_samples = waveform(*candidate);
    const double actual_seconds = double(actual_samples.size()) / 48000.;
    check(policy.reserve(pass4, 0, candidate->sequence, actual_seconds).has_value(),
          "valid short probe did not reserve remaining rolling airtime");
    check(!policy.reserve(pass4, 0, candidate->sequence, actual_seconds),
          "retry after local audio/PTT failure was not prevented");
}
}

int main() {
    try {
        check(survey_offset(14.,false,false)==0&&survey_offset(14.,true,true)==0&&
              survey_offset(48.,true,true,-2700.)==-2700.&&survey_offset(48.,false,true,-2700.)==0.&&
              survey_offset(14.,true,false)==900.&&survey_offset(26.,true,false)==-900.,
              "USB search must be bounded to unprotected stale RX");
        test_gates_and_alternation();
        test_preventive_window();
        test_regenerated_probe(false);
        test_regenerated_probe(true);
        test_probe_fit();
        test_slot_train_clock_step_busy_and_budget();
        std::cout << "Tunnel maintenance probe policy checks passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr << "Tunnel maintenance probe: " << e.what() << '\n';
        return 1;
    }
}
