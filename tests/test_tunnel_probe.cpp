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
    c.quiet_passes = 3;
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
    const auto plan=policy.update(c);
    check(plan.planned && plan.planned_utc.size()==max_probe_slots,"No full probe train");
    ProbeHistory history;
    PacketCarrier carrier;
    double worst=0.;
    for(unsigned slot=0;slot<plan.planned_utc.size();++slot) {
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
        const double offset=probe_rx_offset(slot)-31.;
        const double dial=wide?std::round(rf(start+.25)+offset):
            tunnel::sideband_dial(rf(start+.35)+offset,rf(start+2.85)+offset,0.);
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
    std::cout<<(wide?"IF":"USB-D")<<" probe train: "<<mission.observation_count(relay->id)
        <<" observations, worst error "<<worst<<" Hz\n";
    check(worst<10.&&mission.observation_count(relay->id)>=6,"Moving probe returns did not reach the orbit learner");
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
    c.quiet_passes = 2;
    check(policy.update(c).block == ProbeBlock::insufficient_monitor_history,
          "new monitor without RF evidence bypassed three-pass quiet gate");
    c.quiet_passes = 3;
    c.active_user_job = true;
    check(policy.update(c).block == ProbeBlock::user_job, "active user message did not take priority");
    c.active_user_job = false;
    c.scheduled_user_job = true;
    check(policy.update(c).block == ProbeBlock::user_job, "scheduled user message did not take priority");
    c.scheduled_user_job = false;
    c.quiet_passes=0;
    c.prior_quiet=true;
    c.recent_traffic=true;
    check(policy.update(c).block==ProbeBlock::recent_traffic,"Prior confirmation overrode known traffic");
    c.recent_traffic=false;
    c.receiving_tunnel=true;
    check(policy.update(c).block==ProbeBlock::receiving_tunnel,"In-progress Tunnel reception interrupted");
    c.receiving_tunnel=false;
    c.utc_now=c.pass_start_utc;
    check(policy.update(c).planned,"Explicit prior quiet was ignored");
    for(unsigned i=1;i<=4;++i) {
        const auto start=900.+5400.*i;
        auto p=context(t0+std::chrono::minutes(i*90),i+1,"sonate-2",start,start,start+100.,start+180.);
        check(policy.update(p).planned==(i%2==0),"Ordinary eligible passes did not alternate");
    }
}

void test_monitored_passes() {
    using namespace std::chrono;
    ProbeWatch watch;
    MaintenanceProbe policy;
    const auto visit=[&](int i,bool usable=true,bool traffic=false) {
        const double start=100000.+5400.*i;
        const auto t=Mono::time_point{}+minutes(90*i);
        auto c=context(t,i+1,"iss-vhf",start,start,start+140.,start+300.);
        for(int j=0;j<=65;++j) {
            const auto time=t+seconds(j);
            watch.monitor_pass(start+140.+j%2,time,usable,traffic?start+(j/12)*12.:0.);
            if(j==0) {
                watch.apply(c);
                if(i<=4)check(policy.update(c).block==ProbeBlock::insufficient_monitor_history,
                               "Cold start counted a partial, muted or duplicate visit");
            }
        }
        c.mono_now+=seconds(65);c.utc_now+=65;
        watch.apply(c);
        return c;
    };
    visit(0);visit(1,false);
    // Missing audio cannot contribute another pass, nor can a clock step.
    watch.monitor_pass(300000.,Mono::time_point{}+minutes(92),true,0.);
    visit(2,false);visit(3);visit(4);
    auto c=visit(5);
    check(c.quiet_passes==3&&policy.update(c).planned,"First pass following three monitored quiet visits skipped");
    watch.received(c.mono_now,false);
    watch.apply(c);
    check(policy.update(c).block==ProbeBlock::receiving_tunnel,"Partial stripe failed to end train");
    watch.received(c.mono_now,true);
    c=visit(6);c.prior_quiet=true;
    check(c.quiet_passes==0&&policy.update(c).block==ProbeBlock::recent_traffic,
          "Confirmed message did not restart monitoring");
    visit(7);visit(8);
    c=visit(9,true,true);
    check(c.recent_traffic&&c.quiet_passes==0,"Plentiful APRS traffic did not restart monitoring");
    visit(10);visit(11);visit(12);
    c=visit(13);
    check(c.quiet_passes==3&&!c.recent_traffic&&policy.update(c).planned,
          "Traffic veto prevented probing after three new quiet passes");
    watch.change_station();
    watch.apply(c);
    check(!c.quiet_passes,"Quiet credit survived a receiver change");
    watch.received(c.mono_now,true);
    watch.change_station();
    watch.apply(c);
    check(c.receiving_tunnel&&c.recent_traffic,"Receiver change defeated traffic protection");
}

void test_preventive_window() {
    const auto mono=Mono::time_point{}+std::chrono::hours(100);
    MaintenanceProbe policy;
    datapump::tunnel::Forecast f;
    f.observed=true;
    auto c=context(mono,1,"sonate-2",1000.,1000.,1150.,1300.);
    f.valid_until_utc=c.pass_peak_utc+40.*3600.;
    c.maintenance_window(f);
    check(policy.update(c).block==ProbeBlock::enough_data,"Freshly checked model solicited unnecessary packets");
    f.valid_until_utc=c.pass_peak_utc+8.*3600.;
    f.passes={{6600.,6900.,6750.,45.},{8900.,8950.,8925.,6.}};
    c.maintenance_window(f);
    check(c.remaining_passes==2&&c.window==ProbeContext::Window::final_opportunity,
          "Counted a grazing pass as a complete future validation opportunity");
    f.renewal_credit=2;
    c.maintenance_window(f);
    check(c.remaining_passes==1&&c.window==ProbeContext::Window::preventive,
          "Remaining opportunities ignored the first independent check");
    f.renewal_credit=0;f.passes.clear();
    for(unsigned i=0;i<3;++i) {
        const double start=1000.+i*5400.;
        auto p=context(mono+std::chrono::minutes(i*90),i+1,"sonate-2",start,start,start+150.,start+300.);
        p.maintenance_window(f);
        check(policy.update(p).planned==(i!=2),"Scarce opportunity cadence did not pause after two visits");
    }
    f.packet_arc_ready=true;c.maintenance_window(f);
    check(policy.update(c).block==ProbeBlock::enough_data,"An acquired dense arc did not stop the train");
    f.packet_arc_ready=false;f.valid_until_utc=c.pass_peak_utc+45.;c.maintenance_window(f);
    MaintenanceProbe other;
    check(other.update(c).block==ProbeBlock::invalid_prediction,"Train extended past prediction validity");
}

void test_shared_airtime() {
    MaintenanceProbe scheduler;
    const auto t0=Mono::time_point{}+std::chrono::hours(1);
    const auto exercise=[&](int elapsed,std::string_view relay,unsigned count,bool allowed) {
        const double start=10000.+elapsed;
        auto c=context(t0+std::chrono::seconds(elapsed),elapsed+1,relay,start,start,start+200.,start+400.);
        const auto plan=scheduler.update(c);
        check(plan.planned && plan.planned_utc.size()>=count,"Missing budget test train");
        for(unsigned slot=0;slot<count;++slot) {
            c.utc_now=plan.planned_utc[slot];
            c.mono_now=t0+std::chrono::duration_cast<Mono::duration>(
                std::chrono::duration<double>(c.utc_now-10000.));
            const auto frame=scheduler.prepare(c,slot);
            check(frame.has_value(),"Failed to render a planned packet");
            check(scheduler.reserve(c,slot,frame->sequence,1.35).has_value()==allowed,
                  "Shared airtime limit was lost across targets or held beyond one hour");
        }
        scheduler.disarm();
    };
    exercise(0,"sonate-2",12,true); // 35.4 of 36 equivalent seconds
    exercise(800,"iss-vhf",1,false);
    // Next ISS pass is a listening pass, then the original charges expire.
    auto skip=context(t0+std::chrono::seconds(6000),3,"iss-vhf",16000.,16000.,16200.,16400.);
    check(!scheduler.update(skip).planned,"Expected an interval of passive listening");
    exercise(11200,"iss-vhf",1,true);
}

void test_slot_train_clock_step_busy_and_budget() {
    MaintenanceProbe policy;
    const auto t0 = Mono::time_point{} + std::chrono::hours(200);
    auto pass = context(t0, 2, "iss-vhf", 1000, 1000, 1100, 1180);
    check(policy.update(pass).block==ProbeBlock::quiet_listen,"Missing initial listen");
    pass.mono_now+=std::chrono::seconds(59);
    pass.utc_now+=59.;
    check(policy.update(pass).block==ProbeBlock::quiet_listen,"Quiet minute truncated");
    const auto frozen=policy.update(pass);
    const auto first=frozen.planned_utc.at(0);
    pass.mono_now=t0+std::chrono::duration_cast<Mono::duration>(std::chrono::duration<double>(first-1000.));
    pass.utc_now = 50000; // large wall-clock step cannot move the frozen slots
    const auto before = policy.update(pass);
    check(before.block == ProbeBlock::none && before.planned_utc[0] == first,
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

    // Outside traffic suppresses the remaining preplanned slots and restarts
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

    policy.disarm();
    auto same=context(t0+std::chrono::minutes(2),3,"iss-uhf",1120,1000,1101,1180);
    check(!policy.update(same).planned,"Switching ISS band or restarting duplicated a physical pass");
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
        test_monitored_passes();
        test_preventive_window();
        test_regenerated_probe(false);
        test_regenerated_probe(true);
        test_probe_fit();
        test_shared_airtime();
        test_slot_train_clock_step_busy_and_budget();
        std::cout << "Tunnel maintenance probe policy checks passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr << "Tunnel maintenance probe: " << e.what() << '\n';
        return 1;
    }
}
