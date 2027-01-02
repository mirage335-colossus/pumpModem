#include "fixture_satellite_radio.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/satellite/catalog.hpp"
#include "datapump/satellite/monitor.hpp"
#include "datapump/satellite/so50.hpp"
#include "datapump/station_clock.hpp"
#include "../src/satellite/dial_history.hpp"
#include "../src/satellite/matrix_tuning_history.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

using namespace datapump::satellite;
namespace {
void check(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
using fixture::FakeRadio;
using fixture::LocalRadio;
template<class Test> void await(Test test,const char* message,int limit=250) {
    for(int i=0;i<limit;++i) {
        if(test())return;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(false,message);
}
struct OpenCancellation {
    std::atomic<bool> waiting=false;
    std::atomic<unsigned> opens=0;
    std::atomic<bool> stale_command=false;
};
class CancellationOpenRadio final:public CivTransport {
    LocalRadio radio_;
    std::shared_ptr<OpenCancellation> state_;
public:
    CancellationOpenRadio(std::shared_ptr<FakeRadio> radio,std::shared_ptr<OpenCancellation> state)
        :radio_(std::move(radio)),state_(std::move(state)) {}
    bool open(std::string& error) override {return open(error,{});}
    bool open(std::string& error,std::stop_token stop) override {
        if(state_->opens.fetch_add(1)==0) {
            state_->waiting=true;
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
            while(!stop.stop_requested()&&std::chrono::steady_clock::now()<deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if(!stop.stop_requested()) {error="test permission wait expired";return false;}
            // Authorization completed concurrently with cancellation.
            // Even a successful open must not apply the abandoned plan.
        }
        return radio_.open(error);
    }
    void close() noexcept override {radio_.close();}
    bool write(std::span<const std::uint8_t> frame,Deadline end) override {
        if(state_->opens.load()==1)state_->stale_command=true;
        return radio_.write(frame,end);
    }
    bool read(std::uint8_t& byte,Deadline end) override {return radio_.read(byte,end);}
};
// Fail only restoration writes after the initial tune. All other CI-V
// traffic remains available, so this exercises the actual restore path.
class RestoreFailureRadio final:public CivTransport {
    LocalRadio radio_;
    std::atomic<bool>& fail_;
public:
    RestoreFailureRadio(std::shared_ptr<FakeRadio> radio,std::atomic<bool>& fail)
        :radio_(std::move(radio)),fail_(fail) {}
    bool open(std::string& error) override {return radio_.open(error);}
    void close() noexcept override {radio_.close();}
    bool write(std::span<const std::uint8_t> frame,Deadline end) override {
        if(fail_&&frame.size()>8&&frame[4]==0x25) {fail_=false;return false;}
        return radio_.write(frame,end);
    }
    bool read(std::uint8_t& b,Deadline end) override {return radio_.read(b,end);}
};
struct ActivationTrace {
    struct Edge {
        std::chrono::steady_clock::time_point at;
        bool on;
        FakeRadio::Bytes tone,mode,receive_mode;
    };
    std::mutex mutex;
    std::vector<Edge> edges;
    bool wake_ack_failure=false,restore_failure=false;
    std::atomic<bool> wake_seen=false;
    std::chrono::steady_clock::time_point delay_vox_after=std::chrono::steady_clock::time_point::max();
    bool delayed=false;
};
class ActivationRadio final:public CivTransport {
    std::shared_ptr<FakeRadio> state_;
    std::shared_ptr<ActivationTrace> trace_;
    LocalRadio radio_;
public:
    ActivationRadio(std::shared_ptr<FakeRadio> radio,std::shared_ptr<ActivationTrace> trace)
        :state_(radio),trace_(std::move(trace)),radio_(std::move(radio)) {}
    bool open(std::string& error) override {return radio_.open(error);}
    void close() noexcept override {radio_.close();}
    bool write(std::span<const std::uint8_t> bytes,Deadline end) override {
        const FakeRadio::Bytes cmd(bytes.begin()+4,bytes.end()-1);
        if(!trace_->delayed&&std::chrono::steady_clock::now()>=trace_->delay_vox_after&&
           cmd==FakeRadio::Bytes{0x16,0x46}) {
            trace_->delayed=true;
            std::this_thread::sleep_for(std::chrono::milliseconds(350));
        }
        if(trace_->restore_failure&&trace_->wake_seen&&cmd==FakeRadio::Bytes{0x1b,0,0,6,0x70})
            return false;
        const bool result=radio_.write(bytes,end);
        if(cmd==FakeRadio::Bytes{0x1c,0,1}||cmd==FakeRadio::Bytes{0x1c,0,0}) {
            ActivationTrace::Edge edge;
            {
                std::lock_guard lock(state_->mutex);
                edge={std::chrono::steady_clock::now(),bool(cmd.back()),
                    state_->tones[1].frequencies[0],state_->mode[1],state_->mode[0]};
            }
            {
                std::lock_guard lock(trace_->mutex);
                trace_->edges.push_back(edge);
            }
            if(edge.on&&edge.tone==FakeRadio::Bytes{0,7,0x44}) {
                trace_->wake_seen=true;
                if(trace_->wake_ack_failure){radio_.close();return false;}
            }
        }
        return result;
    }
    bool read(std::uint8_t& byte,Deadline end) override {return radio_.read(byte,end);}
};
void matrix_tuning_history() {
    detail::MatrixTuningHistory h;
    h.model(100.,100000000.,10.,100.);
    h.acknowledged(100.,100000000.);
    auto a=h.segment(100.5);
    check(a&&std::abs(a->offset_hz-5.)<1e-6&&a->rate_hz_s==10.&&a->until_utc==101.5,
          "initial Matrix tuning model");
    h.model(100.8,100000008.,12.,100.8); // No physical dial write.
    auto b=h.segment(100.9);
    check(b&&std::abs(b->offset_hz-9.2)<1e-5&&b->rate_hz_s==12.&&
          std::abs(b->until_utc-102.3)<1e-6&&b->generation==a->generation,
          "unchanged dial must refresh the timestamped model");
    h.changing(100.95,100000010.);
    auto pending=h.segment(100.96);
    check(pending&&std::abs(pending->offset_hz-9.92)<1e-5,
          "ordinary pending step must retain the last acknowledged dial");
    h.acknowledged(101.,100000010.);
    auto c=h.segment(101.05);
    check(c&&std::abs(c->offset_hz-1.)<1e-5&&c->generation==a->generation,
          "ordinary physical step broke tracking");
    // A different survey tile is a deliberate model discontinuity even if
    // its physical write has not yet completed.
    h.model(101.1,100000411.6,12.,101.1);
    check(!h.segment(101.11),"old physical dial survived tile change");
    h.acknowledged(101.2,100000413.);
    auto d=h.segment(101.25);
    check(d&&d->generation!=a->generation&&std::abs(d->offset_hz-.4)<1e-5,
          "tile change did not start a new generation");
    h.changing(101.3,100001000.);
    check(!h.segment(101.31),"unexplained physical jump remained usable");
    h.acknowledged(101.4,100001000.);
    auto jump=h.segment(101.45);
    check(jump&&jump->generation!=d->generation,"large physical jump did not break generation");
    check(!h.segment(102.61),"stale prediction accepted");
    h.model(100.9,100000010.,12.,101.3);
    check(!h.segment(101.3),"regressing model accepted");
    h.model(101.4,100000010.,0.,101.4);
    h.acknowledged(101.4,100000010.);
    check(h.segment(101.45).has_value(),"new model after regression missing");
    check(!h.clock(101.2)&&!h.segment(101.45),"clock regression retained history");
}
void matrix_tracking_if_history() {
    detail::MatrixTuningHistory h;
    constexpr double rf=435636000.,first_dial=rf+850.;
    const datapump::audio::IfBand band{-3000.,3000.,0.,1000.};
    h.model(100.,rf,0.,100.,band,first_dial);
    h.acknowledged(100.,first_dial);
    const auto first=h.segment(100.5);
    check(first&&first->offset_hz==-850.,"IF has no initial acknowledged prediction");
    // A nearly stationary predicted dial needs no repeat CI-V writes.
    // Retain its ACK anchor beyond the model history's retention period.
    for(unsigned second=101;second<=299;++second)
        h.model(second,rf,0.,second,band,first_dial);
    const auto steady=h.segment(299.5),oldest=h.segment(119.5);
    check(steady&&oldest&&steady->generation==first->generation&&
          steady->offset_hz==-850.&&oldest->offset_hz==-850.,
          "Unchanged IF prediction lost its delayed-sample dial anchor");
    constexpr double second_dial=first_dial-10.;
    check(h.continuous_tracking(300.,rf-10.,-10.,300.,band,second_dial),
          "Predicted IF Doppler step was rejected");
    check(!h.continuous_tracking(300.,rf-510.,-10.,300.,band,second_dial)&&
          !h.continuous_tracking(300.,rf-10.,-10.,300.,band,rf+3000.)&&
          !h.continuous_tracking(302.,rf-30.,-10.,302.,band,second_dial)&&
          !h.continuous_tracking(300.,rf-10.,-10.,300.,band,second_dial+20.),
          "Changed model, stale trajectory or residual retune preserved IF tracking");
    h.model(300.,rf-10.,-10.,300.,band,second_dial);
    h.changing(300.1,second_dial);
    const auto pending=h.segment(300.15);
    check(pending&&pending->generation==first->generation&&
          std::abs(pending->offset_hz+861.5)<1.e-6,
          "Pending Doppler command discarded its last acknowledged dial");
    h.acknowledged(300.2,second_dial);
    const auto moved=h.segment(300.3),before=h.segment(300.1);
    check(moved&&before&&moved->generation==first->generation&&
          before->generation==first->generation&&std::abs(moved->offset_hz+853.)<1.e-6&&
          std::abs(before->offset_hz+861.)<1.e-6&&before->until_utc==300.2,
          "Doppler ACK rewrote earlier PCM tuning or changed its generation");
    // An unexpected ACK cannot borrow permission from the predicted dial.
    h.model(300.4,rf-14.,-10.,300.4,band,second_dial-4.);
    h.changing(300.45,rf+500.);
    check(!h.segment(300.46),"Unrequested IF move retained an input segment");
    h.acknowledged(300.5,rf+500.);
    const auto unexpected=h.segment(300.55);
    check(unexpected&&unexpected->generation!=first->generation&&!h.segment(300.3),
          "Unrequested IF ACK preserved an earlier capture generation");
    h.model(300.6,rf-16.,-10.,300.6,band,second_dial-6.);
    h.changing(300.65,second_dial-6.);
    h.acknowledged(300.7,second_dial+200.);
    const auto wrong_ack=h.segment(300.75);
    check(wrong_ack&&wrong_ack->generation!=unexpected->generation,
          "Incorrect Doppler ACK retained a planned capture generation");
}
void matrix_tuning_monitor() {
    const auto now=[] {return std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();};
    auto radio=std::make_shared<FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<LocalRadio>(radio);});
    auto tuning=Monitor::matrix_tuning(monitor);
    check(!tuning(now()),"unowned Matrix dial");
    const RigPlan plan{435600000,145850000,false,false,1.};
    monitor->tune(0,plan,0,true,0,"fake-local",0,now(),435600000.);
    await([&]{return monitor->tuned(0);},"Matrix fixture did not tune");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    auto a=tuning(now());
    check(a&&!a->satellite_if&&a->offset_hz==0.&&a->rate_hz_s==0.,"acknowledged Matrix dial missing");
    monitor->tune(0,plan,0,true,0,"fake-local",0,now(),435600000.);
    check(tuning(now()).has_value(),"unchanged Matrix dial lost");
    monitor->tune(0,plan,0,true,0,"fake-local");
    check(!tuning(now()),"nontracking owner retained Matrix dial");
    monitor->stop();
    check(!tuning(now()),"stopped Matrix dial retained");
    monitor.reset();
    check(!tuning(now()),"expired Matrix owner retained");
}
void matrix_tracking_if_monitor() {
    struct Clock final:datapump::station_clock::Source {
        std::atomic<double> seconds{1800000000.};
        double utc() const noexcept override {return seconds.load();}
        std::uint64_t epoch() const noexcept override {return 1;}
    };
    const auto clock=std::make_shared<Clock>();
    struct RestoreClock {
        std::shared_ptr<datapump::station_clock::Source> previous;
        ~RestoreClock() {datapump::station_clock::station.store(std::move(previous));}
    } restore{datapump::station_clock::station.exchange(clock)};
    const auto radio=std::make_shared<FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<LocalRadio>(radio);});
    auto tuning=Monitor::matrix_tuning(monitor);
    constexpr double origin=435636000.,epoch=1800000000.;
    RigPlan plan{origin+850.,0,false,true,{},RigProfile::tunnel_if};
    plan.if_band={-3000,3000,0,1000};
    monitor->tune(0,plan,0,true,10.,"fake-local",0,epoch,origin);
    await([&]{return monitor->tuned_exactly(0,plan);},"Predicted IF initial dial was not acknowledged");
    clock->seconds=epoch+.4;
    const auto connection=monitor->connection_epoch();
    std::optional<std::uint64_t> generation;
    std::size_t writes_before=0;
    {std::lock_guard lock(radio->mutex);writes_before=radio->commands.size();}
    // Follow 2200 Hz of changing Doppler physically. This crosses the
    // old AF trajectory reset scale and the 180 s ACK history retention.
    for(unsigned t=1;t<=200;++t) {
        clock->seconds=epoch+t;
        const double rf=origin+10.*t+.005*t*t,rate=10.+.01*t;
        plan.rx_dial_hz=std::round(rf+850.);
        monitor->tune(0,plan,0,true,rate,"fake-local",0,clock->utc(),rf);
        await([&]{return monitor->tuned_exactly(0,plan);},"Physical IF VFO did not follow the next Doppler prediction");
        const auto segment=tuning(clock->utc());
        check(segment&&segment->satellite_if&&std::abs(segment->offset_hz-(rf-plan.rx_dial_hz))<1.e-6&&
              segment->rate_hz_s==rate&&monitor->connection_epoch()==connection,
              "Changing Doppler slope reset IF capture or accumulated inside the IF");
        if(!generation)generation=segment->generation;
        check(segment->generation==generation,"Doppler IF updates changed decoder generation");
        check(IfAcquisition::covers(plan.if_band,segment->offset_hz),
              "Doppler step consumed the satellite error search range");
    }
    // Fast LEO tuning can exceed the generic 1 kHz AF window in one
    // update. A continuous dated prediction still owns the same epoch.
    constexpr double last_rf=origin+2200.;
    monitor->tune(0,plan,0,true,1200.,"fake-local",0,clock->utc(),last_rf);
    clock->seconds=epoch+201.;
    plan.rx_dial_hz+=1200.;
    monitor->tune(0,plan,0,true,1200.,"fake-local",0,clock->utc(),last_rf+1200.);
    await([&]{return monitor->tuned_exactly(0,plan);},"Fast Doppler step was not acknowledged");
    const auto fast=tuning(clock->utc());
    check(fast&&fast->generation==generation&&fast->offset_hz==-850.&&
          monitor->connection_epoch()==connection,"Fast Doppler step discarded interleaved evidence");
    const auto prior=tuning(epoch+200.5);
    check(prior&&prior->offset_hz==-250.&&prior->generation==generation,
          "New Doppler ACK rewrote delayed PCM under the prior VFO");
    {std::lock_guard lock(radio->mutex);
        check(radio->commands.size()>writes_before+200&&!radio->key_entered,
              "IF tracking issued no continuing radio commands or keyed PTT");}
    check(!monitor->can_prepare_transmit(0,25.)&&!monitor->key_transmit(TransmitKeying::civ),
          "Receive-only IF tracking granted transmit authorization");
    // A different logical RF channel forces a real capture boundary.
    clock->seconds=epoch+201.1;
    plan.rx_dial_hz+=2000.;
    monitor->tune(0,plan,0,true,1200.,"fake-local",0,clock->utc(),last_rf+3320.);
    check(monitor->connection_epoch()!=connection&&!tuning(epoch+200.5),
          "Changed RF model crossed a preserved IF capture epoch");
    await([&]{return monitor->tuned_exactly(0,plan);},"New IF channel was not acknowledged");
    monitor->stop();
    check(!tuning(clock->utc())&&!radio->key_entered,"Stopped IF tracking retained capture or keyed PTT");
}
void matrix_if_monitor() {
    const auto now=[] {return std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();};
    using Bytes=FakeRadio::Bytes;
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_modes=radio->mode;
    const auto original_dials=radio->frequency;
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<LocalRadio>(radio);});
    auto tuning=Monitor::matrix_tuning(monitor);
    constexpr double model=435636000.375;
    RigPlan plan{435636700,0,false,true,{},RigProfile::tunnel_if};
    plan.if_band={-6000,6000,0};
    monitor->tune(0,plan,0,true,0,"fake-local");
    await([&]{return monitor->tuned(0);},"Matrix IF was not acknowledged");
    auto different_dial=plan;
    different_dial.rx_dial_hz+=10;
    check(monitor->tuned_exactly(0,plan)&&!monitor->tuned_exactly(0,different_dial),
          "Fixed-reference capture accepted a different dial within one tracking window");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    check(!tuning(now()),"Unmodeled IF exposed a Matrix segment");
    const auto epoch=now();
    monitor->tune(0,plan,0,true,-12.5,"fake-local",0,epoch,model);
    const auto segment=tuning(epoch);
    check(segment&&segment->satellite_if&&segment->offset_hz==-699.625&&segment->rate_hz_s==-12.5,
          "IF tracking did not retain the real RF dial, fractional target and slope");
    plan.if_band.prior=-1700;
    monitor->tune(0,plan,0,true,-12.5,"fake-local",0,epoch+.05,model-.625);
    const auto earlier=tuning(epoch),later=tuning(epoch+.05);
    check(earlier&&later&&earlier->if_band.prior==0&&later->if_band.prior==-1700&&
          later->if_band.high==6000&&later->generation==earlier->generation,
          "IF search geometry did not follow capture time on an unchanged dial");
    check(!monitor->power_ready(0,25.)&&!monitor->can_prepare_transmit(0,25.)&&
          !monitor->begin_transmit(0,25.)&&!monitor->begin_console_transmit(0)&&
          !monitor->key_transmit(TransmitKeying::civ)&&!monitor->usb_mod_level(),
          "Receiver-only Matrix IF admitted TX");
    std::array<float,4096> tone{};
    for(std::size_t i=0;i<tone.size();++i)tone[i]=float(std::sin(2*std::numbers::pi*i/48));
    monitor->audio(tone,48000);
    auto ft=Monitor::ft_corrector(monitor,0);
    std::array<float,128> out{};
    check(!ft(std::span(tone).first(out.size()),now()-.016,out),"FT correction admitted raw IF");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    check(monitor->spectrum().empty()&&monitor->take().empty(),"IF leaked into the AF detector");
    {
        std::lock_guard lock(radio->mutex);
        check(!radio->key_entered&&radio->if_output&&!radio->split&&radio->mode[0]==Bytes{5,0,1},
              "Matrix IF did not select FM FIL1 and IF output with split off");
    }
    // Use the same RX dial so only the physical profile forces the boundary.
    const RigPlan split{plan.rx_dial_hz,145969000,true,false,25.,RigProfile::data,0,true};
    monitor->tune(0,split,0,true,0,"fake-local",0,now(),split.rx_dial_hz);
    check(!tuning(epoch),"A previous IF segment crossed the AF handoff");
    await([&]{return monitor->tuned(0);},"Matrix IF could not return to the split");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    const auto audio=tuning(now());
    check(audio&&!audio->satellite_if&&audio->generation!=segment->generation&&
          monitor->can_prepare_transmit(0,25.)&&monitor->begin_transmit(0,25.),
          "Matrix IF handoff did not start a fresh AF generation and restore split preflight");
    monitor->transmitting(false);
    {
        std::lock_guard lock(radio->mutex);
        check(!radio->if_output&&radio->split&&radio->mode[0]==Bytes{1,1,1}&&
              radio->mode[1]==Bytes{0,1,1}&&!radio->key_entered,
              "Matrix split did not restore AF and the two DATA sidebands");
    }
    monitor->tune(0,plan,0,true,0,"fake-local",0,now(),plan.rx_dial_hz);
    await([&]{return monitor->tuned(0);},"Matrix split could not reacquire IF");
    check(!monitor->can_prepare_transmit(0,25.)&&!monitor->transmit_ready(),
          "IF retained split TX authorization");
    check(monitor->stop()==RadioRelease::restored&&!radio->if_output&&radio->mode==original_modes&&
          radio->frequency==original_dials,"Matrix IF did not restore the borrowed radio");
}
void legacy_if_monitor() {
    const auto now=[] {return std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();};
    using Bytes=FakeRadio::Bytes;
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_modes=radio->mode;
    const auto original_dials=radio->frequency;
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<LocalRadio>(radio);});
    auto matrix=Monitor::matrix_tuning(monitor);
    constexpr double virtual_dial=435636000.375;
    constexpr double physical_dial=435638200.;
    RigPlan plan{virtual_dial,0,false,true,{},RigProfile::data};
    plan.legacy_if_hz=physical_dial;
    plan.if_band={-6000,6000,-1700};
    monitor->tune(0,plan,0,true,-12.5,"fake-local");
    await([&]{return monitor->tuned(0);},"Legacy satellite IF was not acknowledged");
    auto legacy=Monitor::legacy_if_tuning(monitor);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    auto epoch=now();
    monitor->tune(0,plan,0,true,-12.5,"fake-local",0,epoch);
    auto first=legacy(epoch+.01);
    auto passive=Monitor::legacy_if_tuning(monitor,true);
    auto held=passive(epoch+.01);
    check(held&&held->satellite_if&&held->offset_hz==virtual_dial-physical_dial&&
          held->rate_hz_s==0&&first&&held->generation==first->generation,
          "Passive IF projection applied Doppler ahead of the satellite detector");
    check(first&&first->satellite_if&&std::abs(first->offset_hz+2199.75)<1e-5&&
          first->rate_hz_s==-12.5&&first->if_band.low==-6000&&first->if_band.high==6000&&
          first->if_band.prior==-1700,
          "Legacy IF observer did not map the acknowledged physical dial to its timestamped logical dial");
    check(!matrix(epoch),"Matrix observer claimed a Legacy physical IF window");
    check(!monitor->power_ready(0,25.)&&!monitor->can_prepare_transmit(0,25.)&&
          !monitor->begin_transmit(0,25.)&&!monitor->begin_console_transmit(0)&&
          !monitor->key_transmit(TransmitKeying::civ),
          "Legacy receive-only IF admitted a transmission");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->frequency[0]==Bytes{0,0x82,0x63,0x35,4}&&radio->if_output&&
              !radio->split&&radio->mode[0]==Bytes{5,0,1}&&!radio->key_entered,
              "Legacy IF did not tune the physical radio for wide receive");
    }
    // An unchanged physical tuning window can update its logical center and
    // slope without losing the acknowledged aperture or generation.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto update_epoch=now();
    plan.rx_dial_hz+=2.;
    monitor->tune(0,plan,0,true,8.,"fake-local",0,update_epoch);
    auto updated=legacy(update_epoch+.01);
    check(updated&&updated->generation==first->generation&&
          std::abs(updated->offset_hz+2197.545)<1e-5&&updated->rate_hz_s==8.,
          "Legacy IF model update lost its timestamped dial correction");
    auto prior_time=legacy(epoch+.05);
    check(prior_time&&std::abs(prior_time->offset_hz+2200.25)<1e-5,
          "Legacy IF historical tuning did not use the matching model epoch");
    // Switching back to the ordinary USB audio path must invalidate Legacy
    // sideband ownership and restore the original split-capable path.
    RigPlan audio{virtual_dial,145969000,true,false,25.,RigProfile::data};
    monitor->tune(0,audio,0,true,0,"fake-local",0,now(),virtual_dial);
    check(!legacy(now()),"Legacy IF segment survived an AF handoff");
    await([&]{return monitor->tuned(0);},"Legacy IF could not return to audio mode");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    const auto ordinary=matrix(now());
    check(!legacy(now())&&ordinary&&!ordinary->satellite_if&&
          monitor->can_prepare_transmit(0,25.),
          "Legacy IF handoff did not isolate ordinary Matrix/AF ownership");
    check(monitor->stop()==RadioRelease::restored&&!radio->if_output&&
          radio->mode==original_modes&&radio->frequency==original_dials,
          "Legacy IF did not restore borrowed radio state");
    monitor.reset();
    check(!legacy(now()),"stopped Legacy IF callback retained radio ownership");
}
void legacy_if_passive_tone() {
    const auto radio=std::make_shared<FakeRadio>();
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    const auto now=[] {return std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();};
    constexpr double beacon=435605000.,pitch=1500.,dial=beacon-pitch;
    constexpr int lane=6000,rate=8000,frames=2560;
    RigPlan plan{dial,0,false,true,{},RigProfile::data};
    plan.legacy_if_hz=beacon+700.;
    plan.if_band={pitch-6000,pitch+6000,pitch};
    monitor.tune(0,plan,0,true,0,"fake-local",beacon,now());
    await([&]{return monitor.tuned(0);},"Passive Legacy IF fixture did not tune");
    // Date the staged blocks after the physical settle interval, including
    // a short explicit gap that would otherwise fit arrival jitter tolerance.
    const auto start=now()+.4;
    std::this_thread::sleep_for(std::chrono::milliseconds(1450));
    std::array<float,frames> primary{},tone{},overlap{};
    std::uint32_t random=743;
    const std::array adjacent{datapump::audio::IfSlice{lane,tone},
                              datapump::audio::IfSlice{lane-1500,overlap}};
    const auto send=[&](double end){
        for(int i=0;i<frames;++i) {
            const double t=end+(i-frames)/double(rate);
            random=1664525u*random+1013904223u;
            const double noise=.01*(double(random)/4294967296.-.5);
            // The outer signal moves at -4 Hz/s. The other signal
            // appears twice, in the overlap with the half-step channel.
            tone[i]=float(.25*std::sin(2*std::numbers::pi*(pitch*t-2*t*t))+
                          .18*std::sin(2*std::numbers::pi*750*t)+noise);
            overlap[i]=float(.18*std::sin(2*std::numbers::pi*2250*t)+noise);
        }
        monitor.audio(primary,rate,start+end,adjacent);
    };
    send(.32);
    await([&]{return monitor.spectrum().size()>=2;},"Missing initial passive IF analysis");
    monitor.audio({},0);
    send(.69);
    await([&]{return monitor.spectrum().size()>=2;},"Missing passive IF analysis after gap");
    // Each fragment spans only two complete FFT frames. Four consecutive
    // peaks are required to emit power evidence.
    check(monitor.take().empty(),"Passive IF combined adjacent-channel evidence across a gap");
    send(1.01);
    await([&] {
        const auto results=monitor.take();
        if(results.empty())return false;
        check(std::count_if(results.begin(),results.end(),[&](const auto& r) {
            return r.detection.kind==Detection::power&&
                   std::abs(r.dial_hz+r.detection.audio_hz-(dial+lane+750.))<5;
        })==1,"Overlapping passive channels lost or duplicated a beacon");
        for(const auto& r:results) {
            if(r.detection.kind!=Detection::power||std::abs(r.detection.audio_hz-pitch)>5)continue;
            check(r.mode_index==0&&r.dial_hz==dial+lane&&
                  std::abs(r.dial_hz+r.detection.audio_hz-(beacon+lane-4*(r.detection.utc-start)))<1,
                  "Legacy IF passive detector lost the sideband RF origin");
            check(std::abs(r.detection.utc-(start+.37+.448))<.02,
                  "Legacy IF passive detector lost the ADC timestamp");
            return true;
        }
        return false;
    },"No passive tone at the Legacy IF aperture edge");
    monitor.stop();
}
void release_outcomes() {
    for(bool fail_restore:{false,true}) {
        auto radio=std::make_shared<FakeRadio>();
        const auto original=radio->frequency;
        std::atomic<bool> fail=false;
        Monitor monitor([&]{return std::make_unique<RestoreFailureRadio>(radio,fail);});
        check(monitor.stop()==RadioRelease::no_session,"unstarted release");
        monitor.tune(0,{436795000,145850000,false,false,1.},0,true,0,"fake-local");
        await([&]{return monitor.tuned(0);},"release fixture did not tune");
        fail=fail_restore;
        const auto outcome=monitor.stop();
        check(outcome==(fail_restore?RadioRelease::unknown:RadioRelease::restored),"incorrect restore outcome");
        check(monitor.stop()==outcome,"stop lost the previous restore outcome");
        if(fail_restore)check(!fail,"injected restore failure was not reached");
        else check(radio->frequency==original,"successful restore did not restore dials");
        monitor.tune(0,{436795000,145850000,false,false,1.},0,true,0,"fake-local");
        await([&]{return monitor.tuned(0);},"new session did not tune");
        check(monitor.stop(false)==RadioRelease::released,"skip-restore outcome");
    }
}
void voice_monitor() {
    using Bytes=FakeRadio::Bytes;
    const auto radio=std::make_shared<FakeRadio>();
    const auto frequency=radio->frequency;
    const auto tones=radio->tones;
    const auto power=radio->power;
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    RigPlan plan{436795000,145850000,false,false,1.,RigProfile::fm_voice,670};
    monitor.tune(0,plan,0,true,0,"fake-local");
    await([&]{return monitor.tuned(0);},"voice window not acknowledged");
    check(!monitor.tuned(1)&&!monitor.physical_ptt()&&!monitor.power_ready(0,1.)&&!monitor.can_prepare_transmit(0,1.)&&
          !monitor.begin_transmit(0,1.)&&!monitor.usb_mod_level(),"voice allowed computer playback");
    monitor.transmitting(true);
    check(!monitor.transmit_ready()&&!monitor.key_transmit(TransmitKeying::civ)&&
          !monitor.key_transmit(TransmitKeying::manual),"voice was software keyed");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->mode[0]==Bytes{5,0,1}&&radio->split&&radio->tones[1].encode&&
              radio->tones[1].frequencies[0]==Bytes{0,0x06,0x70},"FM split or access tone missing");
    }
    plan.tone_tenths_hz=744;
    monitor.tune(0,plan,0,true,0,"fake-local");
    await([&]{return monitor.tuned(0);},"tone-only update not acknowledged");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->tones[1].frequencies[0]==Bytes{0,0x07,0x44},"tone-only update ignored");
        radio->commands.clear();
    }
    // A power-only change must reach the TX VFO even when both dials and
    // tones are unchanged. The IC-7100 VHF scale is 50 W at 100%.
    for(const auto& [watts,raw]:{std::pair{25.,128u},std::pair{50.,255u}}) {
        plan.tx_power_watts=watts;
        monitor.tune(0,plan,0,true,0,"fake-local");
        await([&]{return monitor.rf_power_level()==raw;},"FM power-only update not acknowledged");
        std::lock_guard lock(radio->mutex);
        const Bytes expected{0x14,0x0a,std::uint8_t(raw/100),
                             std::uint8_t((raw/10%10)*16+raw%10)};
        check(radio->power[0]==Bytes({expected[2],expected[3]})&&
              std::ranges::find(radio->commands,expected)!=radio->commands.end()&&
              std::ranges::none_of(radio->commands,[](const Bytes& c){
                  return c.size()>2&&c[0]==0x25;
              }),"FM power update missed the VHF VFO or retuned a dial");
        radio->commands.clear();
    }
    {
        std::lock_guard lock(radio->mutex);
        radio->held_ptt=true;radio->keyed=1;
    }
    await([&]{return monitor.physical_ptt();},"idle voice worker did not observe microphone PTT");
    unsigned polls;
    {
        std::lock_guard lock(radio->mutex);
        polls=radio->vox_queries;radio->commands.clear();
    }
    plan.rx_dial_hz+=200;plan.tx_dial_hz-=50;plan.tx_power_watts=25.;
    monitor.tune(0,plan,0,true,0,"fake-local");
    await([&]{std::lock_guard lock(radio->mutex);return radio->vox_queries>polls;},
          "operator key no longer checked after handoff request");
    check(monitor.physical_ptt(),"microphone PTT was not held");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->keyed&&radio->split&&radio->power[0]==Bytes({2,0x55})&&
              std::ranges::all_of(radio->commands,[](const Bytes& c){
            return c==Bytes{0x16,0x46}||c==Bytes{0x1c,0};
        }),"worker changed radio while operator was transmitting");
        radio->held_ptt=false;radio->keyed=0;
    }
    await([&]{return !monitor.physical_ptt()&&monitor.rf_power_level()==128;},
          "deferred FM power change did not apply after microphone release");
    {
        std::lock_guard lock(radio->mutex);
        radio->held_ptt=true;radio->keyed=1;
    }
    await([&]{return monitor.physical_ptt();},"second microphone PTT was not observed");
    {
        std::lock_guard lock(radio->mutex);
        polls=radio->vox_queries;radio->commands.clear();
    }
    const auto parking=catalog().size();
    monitor.tune(parking,{440000000,0,false,true,{},RigProfile::quiet},0,true,0,"fake-local");
    await([&]{std::lock_guard lock(radio->mutex);return radio->vox_queries>polls;},
          "operator key no longer checked after parking request");
    check(monitor.physical_ptt()&&!monitor.tuned(parking),"parked during second microphone PTT");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->keyed&&radio->split&&radio->power[0]==Bytes({1,0x28})&&
              std::ranges::all_of(radio->commands,[](const Bytes& c){
                  return c==Bytes{0x16,0x46}||c==Bytes{0x1c,0};
              }),"worker changed radio while parking was deferred");
        radio->held_ptt=false;radio->keyed=0;
    }
    await([&]{return !monitor.physical_ptt()&&monitor.tuned(parking);},"did not resume newest plan after RX");
    check(!monitor.tuned(0)&&!monitor.begin_transmit(parking,1.),"quiet profile armed");
    {
        std::lock_guard lock(radio->mutex);
        check(!radio->split&&radio->frequency[0]==Bytes{0,0,0,0x40,4}&&radio->tones[0].squelch,
              "idle parking did not select simplex 440 MHz FM with tone squelch");
    }
    plan.profile=RigProfile::ssb_voice;plan.tone_tenths_hz=0;plan.tx_lsb=true;
    monitor.tune(0,plan,0,true,0,"fake-local");
    await([&]{return monitor.tuned(0);},"voice after quiet not acknowledged");
    check(!monitor.begin_transmit(0,1.),"SSB microphone profile armed playback");
    plan.profile=RigProfile::data;
    plan.tx_power_watts=1.;
    monitor.tune(0,plan,0,true,0,"fake-local");
    await([&]{return monitor.tuned(0);},"same-dial USB-D handoff not acknowledged");
    check(monitor.usb_mod_level()&&monitor.begin_transmit(0,1.),"data preflight did not recover from voice");
    monitor.transmitting(false);
    monitor.stop();
    check(!monitor.tuned(0)&&!monitor.physical_ptt()&&radio->frequency==frequency&&
          radio->tones==tones&&radio->power==power&&!radio->key_entered,"voice handoff lost radio snapshot or keyed TX");
}
void matrix_fm_data_monitor() {
    const auto now=[] {return std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();};
    using Bytes=FakeRadio::Bytes;
    const auto radio=std::make_shared<FakeRadio>();
    const auto saved_filter=radio->filter_width;
    const auto saved_modes=radio->mode;
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<LocalRadio>(radio);});
    const RigPlan plan{436795000,145850000,false,false,25.,RigProfile::matrix_fm_data,670,true};
    monitor->tune(0,plan,0,true,0,"fake-local",0,now(),plan.rx_dial_hz);
    await([&]{return monitor->tuned(0);},"Matrix FM split was not acknowledged");
    // Controlled capture holds a short post-retune settling interval before
    // exposing a tuning segment to DSP. Reaching tuned() confirms CI-V, not
    // that this receiver guard has elapsed.
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    auto tuning=Monitor::matrix_tuning(monitor);
    check(tuning(now()).has_value(),"Matrix FM receive dial was not exposed to the FSK receiver");
    check(monitor->power_ready(0,25.)&&monitor->begin_transmit(0,25.),
          "Matrix FM split did not pass TX preflight");
    check(!monitor->key_transmit(TransmitKeying::manual),"Matrix FM split allowed external/manual keying");
    check(monitor->key_transmit(TransmitKeying::civ),"Matrix FM split did not CI-V key");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->mode[0]==Bytes{1,1,1}&&radio->filter_width==0x26&&radio->mode[1]==Bytes{5,1,2},
              "Matrix FM split lost its 2.2 kHz USB-D receive or narrow FM-D transmit filter");
        check(radio->split&&radio->tones[1].encode&&
              radio->tones[1].frequencies[0]==Bytes{0,0x06,0x70},
              "Matrix FM uplink lost split or its 67 Hz access tone");
    }
    monitor->transmitting(false);
    monitor->stop();
    check(radio->filter_width==saved_filter&&radio->mode==saved_modes,
          "Matrix FM release did not restore the receiver width and VFO modes");

    // This profile is transmit-capable only as the explicitly configured
    // Matrix path. Receive-only surveys use another profile. Forcing the FM
    // split profile read-only must fail closed before PTT.
    auto receive_radio=std::make_shared<FakeRadio>();
    Monitor receive([receive_radio]{return std::make_unique<LocalRadio>(receive_radio);});
    auto receive_only=plan;
    receive_only.receive_only=true;
    receive.tune(0,receive_only,0,true,0,"fake-local");
    check(!receive.tuned(0)&&!receive.power_ready(0,25.)&&
          !receive.begin_transmit(0,25.)&&!receive.key_transmit(TransmitKeying::civ),
          "receive-only Matrix FM plan was accepted for transmission");
    {std::lock_guard lock(receive_radio->mutex);check(!receive_radio->key_entered,
          "receive-only Matrix FM plan reached CI-V PTT");}
    receive.stop(false);
}
void so50_last_opening() {
    using namespace std::chrono;
    const auto utc=[] {return duration<double>(system_clock::now().time_since_epoch()).count();};
    const auto found=std::ranges::find(catalog(),27607,&Mode::norad);
    check(found!=catalog().end(),"Missing SO-50 last-opening target");
    const auto mode=std::size_t(found-catalog().begin());
    auto radio=std::make_shared<FakeRadio>();
    auto trace=std::make_shared<ActivationTrace>();
    // Open the output 7 s into a 25 s reservation. Wake and full split
    // checks now fit only the second grid deadline. Delay the final VOX
    // read inside the radio's 2 s transaction, past the 200 ms guard.
    trace->delay_vox_after=steady_clock::now()+seconds(14);
    Monitor monitor([radio,trace]{return std::make_unique<ActivationRadio>(radio,trace);});
    monitor.tune(mode,{436795000,145850000,false,false,50.,RigProfile::matrix_fm_data,670,true},
                 0,true,0,"fake-local");
    check(monitor.begin_transmit(mode,50.),"SO-50 last-opening preparation failed");
    const double start=utc()-7.;
    const So50Activation bounds{start,start+2*12.288-.05,start+25.+12.288,12.288};
    auto missed=bounds;
    missed.latest_ready_utc-=12.288;
    check(!monitor.key_transmit(TransmitKeying::civ,{}, {},missed)&&!trace->wake_seen,
          "SO-50 woke the repeater without setup time left");
    const bool ready=monitor.key_transmit(TransmitKeying::civ,{}, {},bounds);
    const double keyed=utc();
    const bool beat=ready&&monitor.transmit_heartbeat();
    monitor.transmitting(false);
    monitor.stop();
    check(trace->delayed&&beat&&keyed>bounds.latest_ready_utc-2.&&keyed<bounds.latest_ready_utc&&
          std::ranges::count(trace->edges,true,&ActivationTrace::Edge::on)==2&&!radio->keyed,
          "SO-50 dropped the last valid opening during DATA key preflight");
}
void so50_activation_monitor() {
    using Bytes=FakeRadio::Bytes;
    const auto utc=[] {return std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();};
    const auto found=std::ranges::find(catalog(),27607,&Mode::norad);
    check(found!=catalog().end(),"SO-50 activation catalog missing");
    const auto mode=std::size_t(found-catalog().begin());
    const RigPlan plan{436795000,145850000,false,false,50.,RigProfile::matrix_fm_data,670,true};
    const auto limits=[&] {const double now=utc();return So50Activation{now-.1,now+25.,now+130.};};
    const auto count=[](const auto& trace) {
        std::lock_guard lock(trace->mutex);
        return std::count_if(trace->edges.begin(),trace->edges.end(),[](const auto& e){return e.on;});
    };
    for(int test=0;test<10;++test) {
        auto radio=std::make_shared<FakeRadio>();
        radio->usb_mod_level=44;
        const auto original_mode=radio->mode,original_frequency=radio->frequency,original_power=radio->power;
        const auto original_tones=radio->tones;
        auto trace=std::make_shared<ActivationTrace>();
        trace->wake_ack_failure=test==3;
        trace->restore_failure=test==4;
        Monitor monitor([radio,trace]{return std::make_unique<ActivationRadio>(radio,trace);});
        monitor.tune(mode,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(mode,50.),"SO-50 activation could not prepare full-power split");
        bool result=false;
        std::atomic<unsigned> key_checks=0;
        auto bounds=limits();
        if(test==9)bounds.opening_period_seconds=12.288;
        std::jthread playback([&](std::stop_token stop){
            result=monitor.key_transmit(TransmitKeying::civ,stop,[&] {
                return ++key_checks==1||test!=7;
            },bounds);
        });
        await([&]{return trace->wake_seen.load();},"SO-50 activation never emitted its carrier");
        if(test==1)playback.request_stop();
        if(test==2) {
            auto changed=plan;changed.receive_only=true;
            monitor.tune(mode,changed,0,true,0,"fake-local");
        }
        if(test==5) {
            std::lock_guard lock(radio->mutex);
            radio->keyed=0;
        }
        if(test==6) {
            auto changed=plan;changed.tx_power_watts=25.;
            monitor.tune(mode,changed,0,true,0,"fake-local");
        }
        if(test==8) {
            std::lock_guard lock(radio->mutex);
            radio->usb_mod_level=45;
        }
        if(test==9) {
            await([&] {
                std::lock_guard guard(trace->mutex);
                return trace->edges.size()>=2&&!trace->edges.back().on;
            },"SO-50 did not wait in RX after activation",500);
            playback.request_stop();
        }
        playback.join();
        if(test==0) {
            check(result&&count(trace)==2&&key_checks==2&&monitor.transmit_heartbeat(),
                  "SO-50 activation did not hand the verified radio to DATA");
            std::lock_guard lock(trace->mutex);
            const auto first=std::find_if(trace->edges.begin(),trace->edges.end(),[](const auto& e){return e.on;});
            check(first!=trace->edges.end(),"SO-50 missing first carrier");
            const auto off=std::find_if(first+1,trace->edges.end(),[](const auto& e){return !e.on;});
            check(off!=trace->edges.end(),"SO-50 missing RX handoff");
            const auto next=std::find_if(off+1,trace->edges.end(),[](const auto& e){return e.on;});
            check(next!=trace->edges.end()&&first->tone==Bytes{0,7,0x44}&&first->mode==Bytes{5,1,1}&&
                  first->receive_mode==Bytes{5,1,1}&&next->receive_mode==Bytes{1,1,1}&&
                  next->tone==Bytes{0,6,0x70}&&next->mode==Bytes{5,1,2}&&
                  off->at-first->at>=std::chrono::seconds(2)&&off->at-first->at<std::chrono::milliseconds(2500),
                  "SO-50 wake duration, RX handoff, access tone or FM-D filter incorrect");
        } else {
            check(!result&&count(trace)==1,"SO-50 cancellation or failed activation keyed DATA or retried wake");
            check(!monitor.key_transmit(TransmitKeying::civ,{}, {},bounds),
                  "SO-50 failed or cancelled activation was replayed");
        }
        monitor.transmitting(false);
        monitor.stop();
        {
            std::lock_guard lock(radio->mutex);
            check(!radio->keyed,"SO-50 activation left the transmitter keyed");
            if(test==0)check(radio->mode==original_mode&&radio->frequency==original_frequency&&
                radio->power==original_power&&radio->tones==original_tones,"SO-50 activation lost the radio snapshot");
        }
    }
    // These exclusions must run before even a wake carrier is sent.
    for(int test=0;test<7;++test) {
        auto radio=std::make_shared<FakeRadio>();
        auto trace=std::make_shared<ActivationTrace>();
        Monitor monitor([radio,trace]{return std::make_unique<ActivationRadio>(radio,trace);});
        const auto index=test==0?0:mode;
        auto tuned=plan;
        if(test==5)tuned.tx_dial_hz=145960000.;
        monitor.tune(index,tuned,0,true,0,"fake-local");
        check(monitor.begin_transmit(index,50.),"SO-50 ineligible activation fixture preflight");
        auto bounds=limits();
        if(test==1)bounds.latest_ready_utc=utc()+1.;
        if(test==2)bounds.earliest_utc=utc()+10.;
        if(test==3)bounds.latest_end_utc=bounds.earliest_utc+601.;
        if(test==6)bounds.opening_period_seconds=1.;
        check(!monitor.key_transmit(test==4?TransmitKeying::manual:TransmitKeying::civ,{}, {},bounds)&&!count(trace),
              "SO-50 activation keyed outside its explicit mode, timing or timer bounds");
        monitor.transmitting(false);monitor.stop();
    }
}
void explicit_transmission() {
    using Bytes=FakeRadio::Bytes;
    const RigPlan plan{435612123,145965123,true,false,.5};
    const auto count_tx=[](const std::shared_ptr<FakeRadio>& r) {
        std::lock_guard lock(r->mutex);
        return std::count(r->commands.begin(),r->commands.end(),Bytes{0x1c,0,1});
    };
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        auto meter_log=std::make_shared<TransmitMeterLog>();
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5,true,meter_log)&&monitor.key_transmit(TransmitKeying::civ),"meter preflight");
        await([&]{monitor.transmit_heartbeat();return !monitor.meter_status().empty();},"raw meters unavailable");
        const auto first=monitor.meter_peaks();
        check(first.forward==0&&first.alc==38,"raw zero PO or nonzero ALC missing from meter snapshot");
        check(first.swr==42&&first.vd==83,"initial SWR or supply voltage missing");
        check(monitor.meter_status().find("PO 0/255 (n=1)")!=std::string::npos&&
              monitor.meter_status().find("No PO indicated")!=std::string::npos&&
              monitor.meter_status().find("ALC 38/255 (n=1)")!=std::string::npos,"raw meter readout");
        std::array<Bytes,2> keyed_power;
        {
            std::lock_guard lock(radio->mutex);
            keyed_power=radio->power;
            radio->po_meter={0,5};radio->unsupported_alc=true;
            // Even extreme readings are observations only. Firmware and the
            // operator retain control of the physical equipment.
            radio->swr_meter={2,0x55};radio->vd_meter={0,0};
        }
        await([&]{monitor.transmit_heartbeat();return monitor.meter_status().find("PO 5/255")!=std::string::npos;},
              "independent raw meter peak not updated",400);
        check(monitor.meter_status().find("No PO indicated")==std::string::npos,"stale PO warning");
        check(monitor.transmit_heartbeat()&&monitor.transmit_error().empty(),"meter value interrupted playback");
        {
            std::lock_guard lock(radio->mutex);
            check(radio->keyed&&radio->power==keyed_power,"diagnostics changed PTT or RF power");
        }
        monitor.transmitting(false);
        check(!meter_log->values().empty()&&meter_log->dropped()==0,
              "TX meter timeline was not readable after radio ownership returned");
        const auto captured=meter_log->values().front();
        check(std::isfinite(captured.utc)&&captured.utc>0&&captured.tx_dial_hz==plan.tx_dial_hz&&
              captured.tx_power_watts==plan.tx_power_watts&&captured.rf_power==monitor.rf_power_level()&&
              captured.usb_mod==128,"TX meter event lost its acknowledged UTC, dial, power or raw readbacks");
        check(captured.meters.forward==0&&captured.meters.alc==38&&
              captured.meters.swr==42&&captured.meters.vd==83,
              "TX meter event lost valid zero or nonzero raw meter fields");
        const auto logged_missing=std::find_if(meter_log->values().begin(),meter_log->values().end(),
            [](const auto& sample){return sample.meters.forward==5&&!sample.meters.alc&&
                sample.meters.swr==255&&sample.meters.vd==0;});
        check(logged_missing!=meter_log->values().end(),
              "TX meter timeline did not preserve a later missing field and raw peaks");
        const auto first_send_samples=meter_log->values().size();
        TransmitMeterLog full_log;
        for(std::size_t i=0;i<TransmitMeterLog::capacity+3;++i)
            full_log.append({static_cast<double>(i),plan.tx_dial_hz,plan.tx_power_watts,{}, {},{}});
        check(full_log.values().size()==TransmitMeterLog::capacity&&full_log.dropped()==3&&
              full_log.values().front().utc==0&&full_log.values().back().utc==TransmitMeterLog::capacity-1,
              "bounded TX meter log overflow handling");
        full_log.clear();
        check(full_log.values().empty()&&full_log.dropped()==0,"new meter log did not clear its bounded storage");
        const auto last=monitor.meter_peaks();
        check(last.swr==255&&last.vd==0&&
              monitor.meter_status().find("SWR max 255/255 (n=2)")!=std::string::npos&&
              monitor.meter_status().find("Vd min 0/255 (n=2)")!=std::string::npos,
              "failed to retain maximum SWR and minimum supply on return to RX");
        check(monitor.meter_status().find("PO 5/255 (n=2)")!=std::string::npos&&
              monitor.meter_status().find("ALC 38/255 (n=1)")!=std::string::npos,
              "missing ALC response counted as an observation");
        check(last.forward==5&&last.alc==38&&monitor.transmit_error().empty()&&
              monitor.meter_status().find("ALC 38/255")!=std::string::npos,
              "normal finish lost raw peaks or reported fault");
        check(monitor.begin_transmit(0,.5)&&monitor.meter_status().empty(),"new preflight retained prior raw peaks");
        check(!monitor.meter_peaks().forward&&!monitor.meter_peaks().alc&&
              !monitor.meter_peaks().swr&&!monitor.meter_peaks().vd,"new preflight retained raw snapshot");
        check(monitor.key_transmit(TransmitKeying::civ),"second meter playback");
        await([&]{monitor.transmit_heartbeat();return monitor.meter_peaks().forward==5;},"second PO peak missing");
        monitor.transmitting(false);
        check(meter_log->values().size()==first_send_samples,
              "an uninstrumented later send appended to the completed meter log");
        check(!monitor.meter_peaks().alc,"unsupported ALC was reported as zero or inherited from last playback");
        check(!monitor.meter_peaks().swr&&!monitor.meter_peaks().vd,
              "standard playback inherited or requested extended meters");
        monitor.tune(0,plan,0,true,0,"replacement-device");
        check(!monitor.meter_peaks().forward&&!monitor.meter_peaks().alc,"meter peaks crossed equipment change");
    }
    for(bool release:{true,false}) {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"manual drain preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::manual,stop);});
        await([&]{return monitor.status().find("waiting for manual")!=std::string::npos;},"manual drain wait");
        {std::lock_guard lock(radio->mutex);radio->keyed=1;radio->held_ptt=true;}
        await([&]{return outcome!=-1;},"manual drain key not observed");
        check(outcome==1&&monitor.transmit_heartbeat(),"manual drain source not ready");
        std::atomic<bool> drained=false;
        std::jthread drain([&]{monitor.transmitting(false);drained=true;});
        await([&]{return monitor.status().find("Release manual PTT now")!=std::string::npos;},"manual release prompt missing");
        if(release) {
            std::lock_guard lock(radio->mutex);radio->held_ptt=false;radio->keyed=0;
        }
        await([&]{return drained.load();},"manual release did not finish within its bound",650);
        drain.join();output.join();
        check(monitor.transmit_error().empty()==release,"manual RX fault not retained correctly");
        {std::lock_guard lock(radio->mutex);radio->held_ptt=false;radio->keyed=0;}
        const auto error=monitor.transmit_error();
        monitor.stop(false);
        check(monitor.transmit_error()==error,"handoff erased an unconfirmed manual RX fault");
    }
    for(int ending=0;ending<4;++ending) {
        const auto radio=std::make_shared<FakeRadio>();
        {
            Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
            monitor.tune(0,plan,0,true,0,"fake-local");
            check(!monitor.key_transmit(TransmitKeying::civ),"PTT without logical approval");
            check(monitor.begin_transmit(0,.5)&&count_tx(radio)==0,"preflight keyed output");
            check(monitor.key_transmit(TransmitKeying::civ)&&monitor.transmit_heartbeat()&&count_tx(radio)==1,
                  "ready output could not key");
            if(ending==0)monitor.transmitting(false);
            if(ending==1)monitor.stop(false);
            if(ending==2) {
                std::this_thread::sleep_for(std::chrono::milliseconds(3150));
                await([&]{return !monitor.transmit_ready();},"stalled output retained control");
                check(!monitor.transmit_heartbeat(),"heartbeat revived expired transmission");
            }
            // ending==3 destroys an active session.
        }
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed,"end, stop, timeout or shutdown left PTT keyed");
    }
    for(bool manual:{false,true}) {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"throwing transport preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){
            outcome=monitor.key_transmit(manual?TransmitKeying::manual:TransmitKeying::civ,stop);
        });
        if(manual) {
            await([&]{return monitor.status().find("waiting for manual")!=std::string::npos;},"throwing manual wait");
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            std::lock_guard lock(radio->mutex);radio->keyed=1;
        }
        await([&]{return outcome!=-1;},"throwing transport did not key");
        check(outcome==1&&monitor.transmit_heartbeat(),"throwing fixture not ready");
        radio->throw_vox=true;
        await([&]{return monitor.status().find("injected local transport")!=std::string::npos;},
              "transport exception not reported");
        check(!monitor.transmit_heartbeat(),"exception retained logical TX control");
        monitor.transmitting(false);output.join();
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed,"exception unwind left opted-in physical PTT active");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"early manual exception preflight");
        {
            std::lock_guard lock(radio->mutex);
            radio->throw_vox_query=radio->vox_queries+2;
        }
        check(!monitor.key_transmit(TransmitKeying::manual),"exception during manual preflight accepted output");
        monitor.transmitting(false);
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed,"early manual exception left external PTT active");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"final power cancellation preflight");
        const auto configured=radio->frequency;
        radio->pause_power=true;
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::civ,stop);});
        await([&]{return radio->power_waiting.load();},"keying did not reach its final power read");
        output.request_stop();
        await([&]{return outcome!=-1;},"cancel blocked behind final power read");
        check(outcome==0&&!radio->key_entered,"cancelled preflight started TX before readback resumed");
        radio->pause_power=false;
        output.join();monitor.transmitting(false);
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed&&!radio->key_entered&&radio->frequency==configured,
              "cancelled final power read keyed or left VFOs exchanged");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        radio->key_delay_ms=100;
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"delayed key preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::civ,stop);});
        await([&]{return radio->key_entered.load();},"delayed key did not reach the serial owner");
        output.request_stop();output.join();monitor.transmitting(false);
        std::lock_guard lock(radio->mutex);
        check(outcome==0&&!radio->keyed,"cancellation during key acknowledgement retained PTT");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"changed manual drive preflight");
        std::atomic<int> outcome=-1;
        std::atomic<bool> current=true;
        std::jthread output([&](std::stop_token stop) {
            outcome=monitor.key_transmit(TransmitKeying::manual,stop,[&]{return current.load();});
        });
        await([&]{return monitor.status().find("waiting for manual")!=std::string::npos;},"manual drive wait");
        current=false;
        {std::lock_guard lock(radio->mutex);radio->keyed=1;}
        await([&]{return outcome!=-1;},"manual drive recheck stalled");
        check(outcome==0&&!monitor.transmit_heartbeat()&&count_tx(radio)==0,
              "stale playback authorized audio after the manual PTT wait");
        {std::lock_guard lock(radio->mutex);radio->keyed=0;}
        monitor.transmitting(false);
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"manual preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::manual,stop);});
        await([&]{return monitor.status().find("waiting for manual")!=std::string::npos;},"manual wait unavailable");
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        check(outcome==-1&&count_tx(radio)==0,"manual mode started before external key");
        {std::lock_guard lock(radio->mutex);radio->keyed=1;}
        await([&]{return outcome!=-1;},"manual key not observed");
        check(outcome==1&&monitor.transmit_heartbeat()&&count_tx(radio)==0,"manual key became automatic PTT");
        monitor.transmitting(false);output.join();
        {std::lock_guard lock(radio->mutex);check(!radio->keyed,"manual session did not request RX");}
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"cancelled manual preflight");
        std::atomic<int> outcome=-1;
        std::jthread output([&](std::stop_token stop){outcome=monitor.key_transmit(TransmitKeying::manual,stop);});
        await([&]{return monitor.status().find("waiting for manual")!=std::string::npos;},"cancel manual wait unavailable");
        output.request_stop();output.join();monitor.transmitting(false);
        check(outcome==0&&count_tx(radio)==0,"cancelled wait keyed");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5),"VOX preflight");
        {std::lock_guard lock(radio->mutex);radio->vox=1;}
        check(!monitor.key_transmit(TransmitKeying::civ)&&count_tx(radio)==0,"VOX enabled during direct keying");
    }
    {
        const auto radio=std::make_shared<FakeRadio>();
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,.5)&&monitor.key_transmit(TransmitKeying::civ),"fault fixture");
        {std::lock_guard lock(radio->mutex);radio->split=0;}
        auto moving=plan;moving.rx_dial_hz+=20;
        monitor.tune(0,moving,0,true,0,"fake-local");
        await([&]{return !monitor.transmit_ready();},"lost split retained TX control");
        check(!monitor.transmit_heartbeat(),"lost control accepted audio heartbeat");
        monitor.stop(false);
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed&&std::count(radio->commands.begin(),radio->commands.end(),Bytes{0x1c,0,1})==1,
              "fault left TX active or retried keying");
    }
}
void receive_only_scan() {
    using Bytes=FakeRadio::Bytes;
    for(auto profile:{RigProfile::console_usb,RigProfile::console_lsb,RigProfile::data}) {
        const auto radio=std::make_shared<FakeRadio>();
        const auto power=radio->power;
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        const auto index=profile==RigProfile::data?0:catalog().size()+1;
        const bool lsb=profile==RigProfile::console_lsb;
        RigPlan plan{profile==RigProfile::data?145856500.:7074000.,0,lsb,true,{},profile};
        monitor.tune(index,plan,0,true,0,"fake-local");
        await([&]{return monitor.tuned(index);},"receive-only scan did not tune");
        check(!monitor.begin_console_transmit(index)&&!monitor.begin_transmit(index,1.)&&
              !monitor.key_transmit(TransmitKeying::civ)&&!monitor.rf_power_level()&&!monitor.usb_mod_level(),
              "receive-only scan armed playback");
        monitor.transmitting(true);
        check(!monitor.transmit_ready()&&!monitor.key_transmit(TransmitKeying::manual),
              "receive-only scan armed manual playback");
        {
            std::lock_guard lock(radio->mutex);
            check(!radio->split&&radio->power==power&&radio->mode[0][0]==(lsb?0:1),
                  "receive-only scan used split, changed power or chose wrong sideband");
            radio->keyed=1;radio->held_ptt=true;
        }
        await([&]{return monitor.physical_ptt();},"receive-only scan missed microphone PTT");
        unsigned polls;
        {
            std::lock_guard lock(radio->mutex);
            polls=radio->vox_queries;radio->commands.clear();
        }
        plan.rx_dial_hz+=3000;
        monitor.tune(index,plan,0,true,0,"fake-local");
        await([&]{std::lock_guard lock(radio->mutex);return radio->vox_queries>polls;},
              "scan did not check operator PTT during retune");
        check(!monitor.tuned(index)&&monitor.physical_ptt(),"scan changed dial while keyed");
        {
            std::lock_guard lock(radio->mutex);
            check(radio->keyed&&std::ranges::all_of(radio->commands,[](const Bytes& c){
                return c==Bytes{0x16,0x46}||c==Bytes{0x1c,0};
            }),"scan changed the radio during physical PTT");
            radio->keyed=0;radio->held_ptt=false;
        }
        await([&]{return !monitor.physical_ptt()&&monitor.tuned(index);},"scan did not resume on RX");
        check(monitor.stop()==RadioRelease::restored&&radio->power==power&&!radio->key_entered,
              "scan did not release the radio cleanly");
    }
}
void console_reconnect() {
    using Bytes=FakeRadio::Bytes;
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_power=radio->power;
    std::atomic<unsigned> attempts=0;
    Monitor monitor([&] {
        if(++attempts==1)throw std::runtime_error("injected open failure");
        return std::make_unique<LocalRadio>(radio);
    });
    const auto index=catalog().size()+1;
    RigPlan plan{7074000,7074000,true,false,{},RigProfile::console_lsb};
    monitor.set_auto_reconnect(true);
    monitor.tune(index,plan,0,true,0,"same-device");
    await([&]{return monitor.status().find("injected open failure")!=std::string::npos;},"open fault missing");
    std::this_thread::sleep_for(std::chrono::milliseconds(75));
    check(attempts==1&&!monitor.tuned(index),"unbounded reconnect loop");
    await([&]{return monitor.tuned(index);},"no automatic receive retry after failed open",500);
    const auto first=monitor.connection_epoch();
    check(monitor.usb_mod_level()==128&&!monitor.rf_power_level()&&!monitor.begin_transmit(index,1.)&&
          !monitor.key_transmit(TransmitKeying::civ),"unexpected satellite control over Console");
    {
        std::lock_guard lock(radio->mutex);
        radio->mode[0]={5,0,2}; // stale VFO snapshot, USB identity unchanged
    }
    check(!monitor.begin_console_transmit(index),"stale Console state authorized TX");
    await([&]{return monitor.connection_epoch()!=first&&monitor.tuned(index);},"stale session never recovered",500);
    check(attempts==3&&!monitor.transmit_ready()&&!radio->key_entered&&
          !monitor.key_transmit(TransmitKeying::civ),"reconnect replayed failed TX preflight");
    const auto second=monitor.connection_epoch();
    check(monitor.begin_console_transmit(index)&&!monitor.key_transmit(TransmitKeying::manual)&&
          monitor.key_transmit(TransmitKeying::civ,{},[&]{return monitor.connection_epoch()==second;})&&
          monitor.transmit_heartbeat(),"fresh Console preflight or keying failed");
    monitor.tune(index,plan,0,true,0,"same-device");
    check(monitor.transmit_ready()&&monitor.connection_epoch()==second,"unchanged Console plan interrupted playback");
    await([&]{monitor.transmit_heartbeat();return monitor.meter_peaks().forward==0;},"Console PO reading missing");
    radio->throw_vox=true;
    await([&]{return monitor.connection_epoch()!=second&&!monitor.transmit_ready();},
          "keyed USB fault did not invalidate playback");
    await([&]{return monitor.tuned(index);},"listener did not recover after a keyed transport failure",500);
    check(attempts==4&&!monitor.transmit_error().empty()&&!monitor.transmit_heartbeat()&&
          !monitor.key_transmit(TransmitKeying::civ)&&!monitor.meter_peaks().forward&&!monitor.meter_peaks().alc,
          "keyed session resurrected, lost error or retained stale meters");
    {
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed&&radio->power==original_power&&
              std::count(radio->commands.begin(),radio->commands.end(),Bytes{0x1c,0,1})==1,
              "Console reconnect rekeyed, left TX active or changed RF power");
    }
    const auto third=monitor.connection_epoch();
    check(monitor.begin_console_transmit(index)&&monitor.key_transmit(TransmitKeying::civ),
          "explicit new Console playback unavailable");
    plan.rx_dial_hz+=1;plan.tx_dial_hz+=1;
    monitor.tune(index,plan,0,true,0,"same-device");
    check(!monitor.transmit_ready()&&monitor.connection_epoch()!=third,"one-Hz Console change retained TX");
    await([&]{return monitor.tuned(index);},"Console did not retune after stopping TX");
    const auto fourth=monitor.connection_epoch();
    monitor.stop();
    check(!radio->keyed&&monitor.connection_epoch()!=fourth,"stop retained radio or authorization");
}
void extended_power_monitor() {
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_power=radio->power;
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    const RigPlan plan{145965000,170100000,false,false,2.};
    monitor.tune(2,plan,0,true,0,"fake-local");
    check(monitor.begin_transmit(2,2.)&&monitor.power_ready(2,2.)&&
          monitor.rf_power_level().has_value(),"extended TX failed automatic power setup");
    check(monitor.key_transmit(TransmitKeying::civ),"extended frequency failed final radio preflight");
    monitor.transmitting(false);
    monitor.stop();
    check(!monitor.rf_power_level(),"released monitor retained RF setting");
    std::lock_guard lock(radio->mutex);
    check(radio->power==original_power,"extended power setting was not restored");
    check(std::any_of(radio->commands.begin(),radio->commands.end(),[](const auto& c){
        return c.size()==4&&c[0]==0x14&&c[1]==0x0a;
    }),"extended power was never set");
}
void minimum_power_monitor() {
    using Bytes=FakeRadio::Bytes;
    for(double watts:{.000001,.002}) {
        const auto radio=std::make_shared<FakeRadio>();
        const auto original_power=radio->power;
        const auto original_frequency=radio->frequency;
        Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
        RigPlan plan{435612123,145965123,true,false,watts};
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,watts)&&monitor.power_ready(0,watts)&&
              monitor.rf_power_level()==3,"minimum setting did not retain the station power declaration");
        check(!monitor.power_ready(0,watts/2),"minimum setting exceeded the declared planning limit");
        {
            std::lock_guard lock(radio->mutex);
            check(std::find(radio->commands.begin(),radio->commands.end(),Bytes{0x14,0x0a,0,3})!=radio->commands.end(),
                  "minimum RF POWER was not written");
        }
        check(monitor.key_transmit(TransmitKeying::civ),"verified minimum setting could not key");
        monitor.transmitting(false);
        plan.tx_power_watts=1.;
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,1.)&&monitor.power_ready(0,1.)&&monitor.rf_power_level()==5,
              "higher power did not replace the minimum setting");
        monitor.transmitting(false);
        monitor.stop();
        std::lock_guard lock(radio->mutex);
        check(radio->power==original_power&&radio->frequency==original_frequency,
              "minimum setting did not restore original radio state");
    }
}
void tracked_power_monitor() {
    using Bytes=FakeRadio::Bytes;
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_power=radio->power;
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    RigPlan plan{435612123,145965123,true,false,50.};
    plan.track_tx_power=true;
    const auto tune=[&]{monitor.tune(0,plan,0,true,0,"fake-local");};
    tune();
    await([&]{return monitor.power_ready(0,50.);},"Auto setup not acknowledged");
    {
        std::lock_guard lock(radio->mutex);
        plan.tx_power_watts=35.;tune();
        check(monitor.can_prepare_transmit(0,35.)&&!monitor.can_prepare_transmit(0,34.)&&
              !monitor.power_ready(0,35.)&&!monitor.transmit_ready(),
              "pending Auto step granted TX or blocked preparation");
    }
    check(monitor.begin_transmit(0,35.)&&monitor.rf_power_level()==179,"Auto preflight used stale power");
    plan.tx_power_watts=30.;plan.tx_dial_hz+=10;tune();
    await([&]{
        std::lock_guard lock(radio->mutex);
        return radio->frequency[1]==Bytes({0x33,0x51,0x96,0x45,1});
    },"pending Auto change stopped pre-key Doppler");
    {
        std::lock_guard lock(radio->mutex);
        check(!radio->keyed&&radio->power[0]==Bytes({1,0x79})&&!monitor.rf_power_level()&&
              !monitor.power_ready(0,30.),"preflight level changed or stale readback exposed before PTT");
    }
    check(monitor.key_transmit(TransmitKeying::civ),"Auto preflight did not authorize PTT");
    await([&]{return monitor.rf_power_level()==153;},"pending Auto change was lost after keying");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->keyed&&radio->power[0]==Bytes({1,0x53})&&radio->power[1]==original_power[1],
              "Auto step touched the wrong split band");
        radio->commands.clear();
    }
    radio->pause_power=true;
    plan.tx_power_watts=35.;tune();
    await([&]{return radio->power_waiting.load();},"keyed Auto rise skipped active register check");
    for(double watts:{40.,45.,50.}) {plan.tx_power_watts=watts;plan.tx_dial_hz+=2;tune();}
    check(!monitor.rf_power_level()&&!monitor.power_ready(0,50.),"in-flight Auto step advertised as verified");
    radio->pause_power=false;
    await([&]{return monitor.rf_power_level()==255;},"latest keyed Auto rise was not acknowledged");
    check(monitor.transmit_heartbeat()&&monitor.transmit_ready(),"Auto update lost keying lease");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->keyed&&radio->power[0]==Bytes({2,0x55})&&radio->frequency[1]==Bytes({0x39,0x51,0x96,0x45,1})&&
              std::none_of(radio->commands.begin(),radio->commands.end(),[](const Bytes& c){
            return c[0]==7||(c[0]==0x0f&&c.size()>1)||(c[0]==0x1c&&c.size()>2);
        }),"Auto step disturbed PTT or split");
    }
    monitor.transmitting(false);
    check(monitor.stop()==RadioRelease::restored&&radio->power==original_power&&!radio->keyed,
          "Auto session left borrowed RF controls or PTT active");
}
void full_power_monitor() {
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_power=radio->power;
    const auto original_frequency=radio->frequency;
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    RigPlan plan{435612123,145965123,true,false,5.};
    for(const auto& [watts,raw]:std::vector<std::pair<double,int>>{
            {5.,26},{6.,31},{40.,204},{50.,255}}) {
        plan.tx_power_watts=watts;
        monitor.tune(0,plan,0,true,0,"fake-local");
        check(monitor.begin_transmit(0,watts)&&monitor.power_ready(0,watts)&&
              monitor.rf_power_level()==raw,"planned high power was not verified literally");
        check(!monitor.power_ready(0,watts/2),"high power passed a lower planning limit");
        check(monitor.key_transmit(TransmitKeying::civ),"verified high power could not key");
        monitor.transmitting(false);
    }
    {
        std::lock_guard lock(radio->mutex);
        check(std::find(radio->commands.begin(),radio->commands.end(),
                        FakeRadio::Bytes{0x14,0x0a,2,0x55})!=radio->commands.end(),
              "100 percent RF POWER was not written");
    }
    monitor.stop();
    {
        std::lock_guard lock(radio->mutex);
        check(radio->power==original_power&&radio->frequency==original_frequency,
              "high power session did not restore radio state");
    }
    Monitor guarded([radio]{return std::make_unique<LocalRadio>(radio);});
    guarded.tune(0,plan,0,true,0,"fake-local");
    check(guarded.begin_transmit(0,50.),"full-power guard setup failed");
    {
        std::lock_guard lock(radio->mutex);
        radio->power[0]={2,0x54};
    }
    check(!guarded.key_transmit(TransmitKeying::civ),
          "changed full-power control passed preflight");
    guarded.stop();
    std::lock_guard lock(radio->mutex);
    check(radio->power[0]==FakeRadio::Bytes({2,0x54}),
          "operator power change was overwritten");
}
void moving_preflight() {
    // Hold the fake serial endpoint, never the monitor lock, so a newer
    // Doppler request cannot finish until the preparation checks have run.
    const auto radio=std::make_shared<FakeRadio>();
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    const RigPlan initial{435621000,145982000,true,false,50.};
    const auto tune=[&](RigPlan plan){monitor.tune(0,plan,0,true,0,"fake-local");};
    tune(initial);
    await([&]{return monitor.power_ready(0,50.);},"initial Matrix split not acknowledged");
    auto step=initial;
    step.rx_dial_hz-=100;step.tx_dial_hz+=33;
    {
        std::lock_guard lock(radio->mutex);
        tune(step);
        check(!monitor.power_ready(0,50.)&&monitor.can_prepare_transmit(0,50.)&&
              !monitor.transmit_ready()&&!radio->key_entered,"pending Doppler step failed preparation isolation");
        check(!monitor.can_prepare_transmit(1,50.)&&!monitor.can_prepare_transmit(0,49.),
              "preparation accepted another relay or a lower ceiling");
        const auto reject=[&](RigPlan changed) {
            tune(changed);
            check(!monitor.can_prepare_transmit(0,50.),"non-Doppler change admitted to TX preparation");
        };
        auto other=step;other.rx_dial_hz-=1;reject(other);
        other=step;other.tx_dial_hz+=68;reject(other);
        other=step;other.tx_power_watts=25.;reject(other);
        other=step;other.tx_lsb=false;reject(other);
        tune(step);
    }
    check(monitor.begin_transmit(0,50.)&&monitor.power_ready(0,50.)&&!radio->key_entered,
          "pending Doppler split was not verified before playback");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->frequency[1]==FakeRadio::Bytes({0x33,0x20,0x98,0x45,0x01}),
              "preflight did not read back the latest uplink");
    }
    monitor.transmitting(false);
    monitor.stop();
}
void powered_monitor() {
    {
        const auto muted=std::make_shared<FakeRadio>();
        muted->muted_usb_mod=true;
        Monitor rx([muted]{return std::make_unique<LocalRadio>(muted);});
        rx.tune(0,{435612123,145965123,true,false,.5},0,true,0,"fake-local");
        await([&]{return rx.tuned(0);},"muted split lost reception");
        check(rx.usb_mod_level()==0&&!rx.power_ready(0,.5)&&!rx.can_prepare_transmit(0,.5)&&!rx.begin_transmit(0,.5)&&
              rx.transmit_error().find("muted")!=std::string::npos,"muted split armed");
        rx.transmitting(true);
        check(!rx.transmit_ready()&&!rx.key_transmit(TransmitKeying::civ)&&
              !rx.key_transmit(TransmitKeying::manual)&&!muted->key_entered&&rx.tuned(0),
              "mute allowed manual or automatic playback");
        rx.stop();
    }
    const auto radio=std::make_shared<FakeRadio>();
    const auto original_power=radio->power;
    const auto original_frequency=radio->frequency;
    Monitor monitor([radio]{return std::make_unique<LocalRadio>(radio);});
    RigPlan plan{435612123,145965123,true,false,.5};
    monitor.tune(0,plan,0,true,0,"fake-local");
    check(monitor.begin_transmit(0,.5)&&monitor.power_ready(0,.5),"fresh powered monitor failed to arm");
    check(monitor.usb_mod_level()==128,"missing decoded USB MOD readback");
    {
        std::lock_guard lock(radio->mutex);radio->keyed=1;radio->commands.clear();
    }
    plan.rx_dial_hz+=50;plan.tx_dial_hz-=20;
    monitor.tune(0,plan,0,true,0,"fake-local");
    bool followed=false;
    for(int i=0;i<200&&!followed;++i) {
        {std::lock_guard lock(radio->mutex);followed=radio->frequency[1][0]==3;}
        if(!followed)std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(followed,"powered monitor stopped TX Doppler tracking");
    {
        std::lock_guard lock(radio->mutex);
        for(const auto& c:radio->commands)check(c[0]!=7&&c[0]!=0x14,"powered TX exchanged VFOs or touched drive");
        radio->keyed=0;
    }
    monitor.transmitting(false);
    {
        std::lock_guard lock(radio->mutex);radio->power[0]={0,4};radio->commands.clear();
    }
    check(!monitor.begin_transmit(0,.5)&&!monitor.key_transmit(TransmitKeying::civ)&&!radio->key_entered,
          "fresh begin ignored an operator power increase");
    {
        std::lock_guard lock(radio->mutex);
        check(radio->power[0]==FakeRadio::Bytes({0,4}),"operator power was overwritten while arming");
    }
    monitor.stop();
    // A clean independent session keeps the original snapshot through TX.
    radio->power=original_power;radio->frequency=original_frequency;radio->split=0;
    Monitor clean([radio]{return std::make_unique<LocalRadio>(radio);});
    clean.tune(0,{435612123,145965123,true,false,.5},0,true,0,"fake-local");
    check(clean.begin_transmit(0,.5),"second powered monitor failed to arm");
    clean.transmitting(false);clean.stop();
    check(radio->power==original_power&&radio->frequency==original_frequency,"TX interval lost original power snapshot");
}
void unavailable_radio() {
    Monitor monitor;
    check(!monitor.begin_transmit(0,.5)&&!monitor.power_ready(0,.5),"unconfigured radio accepted TX ownership");
    monitor.tune(0,{435600000,0,true,true},0,true,0,"/tmp/not-a-radio");
    bool failed=false;
    for(int i=0;i<200&&!failed;++i) {
        failed=monitor.status().find("Radio control failed")!=std::string::npos;
        if(!failed)std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check(failed,"invalid serial device was accepted");
    std::vector<float> samples(1024,.1f);
    monitor.audio(samples,8000);
    check(monitor.take().empty(),"audio accepted after radio failure");
    check(!monitor.begin_transmit(0,.5)&&!monitor.power_ready(0,.5),"failed radio accepted power readiness");
    monitor.transmitting(false);
    monitor.stop();
}
void ft_dial_history() {
    constexpr double center=145865000;
    for(double sign:{1.,-1.}) {
        // The virtual dial moves at 2 Hz/s for the first 5 seconds,
        // 6 Hz/s for three and then reverses. Physical steps are rounded.
        const std::deque<detail::Dial> history{
            {100,center,center,sign*2},
            {105,center+sign*9,center+sign*10,sign*6},
            {108,center+sign*27,center+sign*28,-sign*4},
            {113,center+sign*8,center+sign*8,sign*40}};
        for(const auto kind:{Detection::ft4,Detection::ft8}) {
            Detection d{kind,106,1300,0};
            d.track=FrequencyTrack{-.25,.06,20,4,42};
            const auto r=detail::associate(history,1,d,120,true);
            // FT4 endpoints 104/108 yield (28-8)/4. FT8 endpoints
            // 101/111 yield (16-2)/10. Neither uses the latest dial.
            const auto expected=sign*(kind==Detection::ft4?5.:1.4);
            check(r&&r->mode_index==1&&r->dial_hz==center+sign*9&&
                  r->detection.audio_hz==1300+sign*7&&r->virtual_rate_hz_s&&
                  std::abs(*r->virtual_rate_hz_s+r->detection.track->drift_hz_s-(expected-.25))<1.e-8,
                  "wrong FT midpoint, chord or signed RF slope");
            check(!detail::associate(history,1,d,120,false)->virtual_rate_hz_s&&
                  !detail::associate(history,1,d,107,true)->virtual_rate_hz_s,
                  "manual or incomplete FT history trained a slope");
            auto partial=history;
            partial.pop_front();
            check(!detail::associate(partial,1,d,120,true)->virtual_rate_hz_s&&
                  !detail::associate({},1,d,120,true),"missing acknowledged history trained a slope");
        }
    }
}
void ft_corrector() {
    using namespace std::chrono;
    using Bytes=FakeRadio::Bytes;
    const auto now=[] {return duration<double>(system_clock::now().time_since_epoch()).count();};
    const auto radio=std::make_shared<FakeRadio>();
    auto monitor=std::make_shared<Monitor>([radio]{return std::make_unique<LocalRadio>(radio);});
    RigPlan plan{435600000,145965123,true,false,.5};
    monitor->tune(4,plan,0,true,0,"same-device");
    await([&]{return monitor->tuned(4);},"corrector did not acquire radio");
    auto correct=Monitor::ft_corrector(monitor,4);
    auto chunked=Monitor::ft_corrector(monitor,4);
    auto wrong=Monitor::ft_corrector(monitor,3);
    constexpr double rate=8000, tau=2*std::numbers::pi;
    std::array<float,3360> tone{},mixed{},parts{};
    for(std::size_t i=0;i<tone.size();++i)tone[i]=std::cos(tau*1200*i/rate);
    check(!correct(tone,now()-1,mixed),"corrector extrapolated before first verified dial");
    std::this_thread::sleep_for(milliseconds(400));
    const double first=now();
    const auto origin=steady_clock::now();
    std::this_thread::sleep_until(origin+milliseconds(100));
    const auto step=[&](double hz,const Bytes& dial) {
        plan.rx_dial_hz=hz;
        monitor->tune(4,plan,0,true,0,"same-device");
        await([&]{std::lock_guard lock(radio->mutex);return radio->frequency[0]==dial;},"corrector dial change");
    };
    step(435600100,{0,1,0x60,0x35,4});
    std::this_thread::sleep_until(origin+milliseconds(255));
    step(435599900,{0,0x99,0x59,0x35,4});
    std::this_thread::sleep_until(origin+milliseconds(430));
    check(!wrong(tone,first,mixed)&&correct(tone,first,mixed),"verified multi-dial correction unavailable");
    const auto amplitude=[&](std::size_t offset,double frequency) {
        std::complex<double> value{};
        for(std::size_t i=0;i<320;++i)
            value+=double(mixed[offset+i])*std::polar(1.,-tau*frequency*i/rate);
        return std::abs(value)/160;
    };
    check(amplitude(240,1200)>.95&&amplitude(1360,1300)>.95&&amplitude(2800,1100)>.95&&
          amplitude(1360,1100)<.02&&amplitude(2800,1300)<.02,"wrong dial, sideband or mixer image");
    for(std::size_t pos=0;pos<tone.size();pos+=168)
        for(auto offset:{pos,pos+160}) {
            const auto count=offset==pos?160u:8u;
            check(chunked({tone.data()+offset,count},first+offset/rate,{parts.data()+offset,count}),
                  "corrector lost a contiguous short tail");
        }
    double squared_error=0;
    for(std::size_t i=0;i<parts.size();++i)squared_error+=std::pow(parts[i]-mixed[i],2);
    check(squared_error/parts.size()<.025,"Doppler mixer phase restarted at callback boundaries");
    const auto input=std::span<const float>(tone).first(160);
    auto output=std::span<float>(parts).first(160);
    check(!correct(input,first+.55,output)&&correct(input,first+.42,output),"gap did not reset mixer");
    check(!correct(input,first+.44,output.first(40))&&!correct(input,now()+2,output)&&
          !correct(input,now()-200,output),"corrector accepted bad length, future or stale data");
    check(monitor->begin_transmit(4,.5)&&monitor->key_transmit(TransmitKeying::civ),"corrector TX fixture");
    check(!correct(input,now()-.02,output),"corrector active while transmitting");
    monitor->transmitting(false);
    const double before=now();
    monitor->tune(4,plan,0,true,2000,"same-device");
    const double change=(before+now())*.5;
    // Current physical dial is 100 Hz low. A real tone at +100 Hz with
    // +2 kHz/s drift should land on 1200 Hz throughout this receive block.
    for(std::size_t i=0;i<tone.size();++i) {
        const double t=.01+i/rate;
        tone[i]=std::cos(tau*(1300*t+1000*t*t));
    }
    std::this_thread::sleep_for(milliseconds(450));
    check(correct(tone,change+.01,mixed)&&amplitude(240,1200)>.95&&amplitude(2800,1200)>.95,
          "virtual dial rate did not remove a known chirp");
    std::this_thread::sleep_for(milliseconds(400));
    auto excessive=Monitor::ft_corrector(monitor,4);
    check(!excessive(input,now()-.02,output),"corrector used a shift beyond its bound");
    monitor->stop();
    monitor->tune(4,plan,0,true,0,"same-device");
    await([&]{return monitor->tuned(4);},"corrector fixture reconnect");
    std::this_thread::sleep_for(milliseconds(400));
    auto fresh=Monitor::ft_corrector(monitor,4);
    const auto when=now()-.02;
    check(!correct(input,when,output)&&fresh(input,when,output),"stale corrector survived reconnection");
    monitor.reset();
    check(!fresh(input,when+.02,output),"corrector retained a disconnected radio");
}
void adjacent_capture_blocks() {
    // The 48 kHz USB duplex path can deliver a 160 sample main block
    // and 8 sample tail back-to-back after conversion to 8 kHz. Preserve
    // the entire rolling FT4 window when the DSP thread takes the first.
    constexpr std::size_t rate=8000, main=160, tail=8, frame=main+tail;
    constexpr std::size_t start=3616, blocks=(8*rate+frame-1)/frame;
    constexpr auto message="CQ K1ABC FN42";
    const auto tx=datapump::legacy::ftx_baseband(datapump::legacy::Mode::ft4,message);
    std::vector<float> pcm(blocks*frame);
    std::uint32_t random=127;
    for(auto& sample:pcm) {
        random=1664525u*random+1013904223u;
        sample=static_cast<float>((double(random)/4294967296.-.5)*.05);
    }
    check(start+tx.size()<=pcm.size(),"FT4 test waveform does not fit");
    for(std::size_t i=0;i<tx.size();++i) {
        const double phase=2*std::numbers::pi*1200*i/rate;
        pcm[start+i]+=static_cast<float>(std::real(std::complex<double>(tx[i])*std::polar(.2,phase)));
    }
    Monitor monitor;
    monitor.tune(4,{435600000,0,false,true},0,false);
    const auto epoch=std::chrono::steady_clock::now();
    for(std::size_t i=0;i<pcm.size();i+=frame) {
        std::this_thread::sleep_until(epoch+std::chrono::microseconds((i+frame)*1000000/rate));
        monitor.audio({pcm.data()+i,main},rate);
        monitor.audio({pcm.data()+i+main,tail},rate);
    }
    await([&] {
        for(const auto& event:monitor.take())
            if(event.mode_index==4&&event.detection.kind==Detection::ft4&&event.detection.text==message&&
               event.detection.qth&&std::abs(event.detection.audio_hz-1200)<5)return true;
        return false;
    },"adjacent duplex capture blocks lost the FT4 window",600);
}
void stepped_dial() {
    Monitor monitor;
    constexpr int rate=8000,block=1024,blocks_per_step=4;
    constexpr double initial=435600000,slew=1000;
    std::vector<float> pcm(block);
    std::uint32_t random=441;
    double phase=0;
    monitor.tune(7,{initial,0,true,true},0,false,slew);
    check(!monitor.begin_transmit(7,.5)&&!monitor.power_ready(7,.5),"manual receive dial authorized automatic TX");
    for(int part=0;part<20;++part) {
        const int step=part/blocks_per_step;
        if(part&&part%blocks_per_step==0)
            monitor.tune(7,{initial+step*512.,0,true,true},0,false,slew);
        for(int i=0;i<block;++i) {
            // The RF signal moves continuously while the receiver moves in
            // 512 Hz steps every 0.512 s.
            const double t=double(part*block+i)/rate;
            const double f=1000+slew*t-step*512.;
            random=1664525u*random+1013904223u;
            pcm[i]=static_cast<float>(.3*std::sin(phase)+.03*(double(random)/4294967296.-.5));
            phase=std::remainder(phase+2*std::numbers::pi*f/rate,2*std::numbers::pi);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(128));
        monitor.audio(pcm,rate);
    }
    bool second_step=false;
    for(int i=0;i<30&&!second_step;++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        for(const auto& r:monitor.take()) {
            if(r.detection.kind==Detection::power&&r.dial_hz>=initial+512&&
               r.dial_hz<=initial+2048&&r.mode_index==7&&
               std::abs(r.detection.audio_hz-1452)<40)second_step=true;
        }
    }
    check(second_step,"stepped dial physical frequency mapping");
}
void cancel_permission_open(bool change_window) {
    auto radio=std::make_shared<FakeRadio>();
    auto state=std::make_shared<OpenCancellation>();
    Monitor monitor([radio,state]{return std::make_unique<CancellationOpenRadio>(radio,state);});
    const RigPlan plan{436795000,145850000,false,false,1.};
    monitor.tune(0,plan,0,true,0,"fake-local");
    await([&]{return state->waiting.load();},"serial open did not enter the permission wait");
    auto next=plan;
    if(change_window)next.rx_dial_hz+=5000;
    else {
        const auto began=std::chrono::steady_clock::now();
        monitor.stop(false);
        check(std::chrono::steady_clock::now()-began<std::chrono::seconds(1),
              "stop waited for an abandoned permission prompt");
    }
    monitor.tune(0,next,0,true,0,"fake-local");
    await([&]{return monitor.tuned(0);},"fresh radio open did not recover after prompt cancellation");
    check(state->opens.load()>=2&&!state->stale_command,"cancelled open applied a stale plan");
    monitor.stop(false);
}
}
int main(int argc,char**argv) {
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
    try {
        if(argc==2&&std::string_view(argv[1])=="--so50-last-opening") {
            so50_last_opening();std::cout<<"SO-50 last opening passed\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--so50-activation") {
            so50_activation_monitor();std::cout<<"SO-50 activation checks passed\n";return 0;
        }
        if(argc==2&&std::string_view(argv[1])=="--matrix-if-track") {
            matrix_tuning_history();matrix_tracking_if_history();matrix_tuning_monitor();
            matrix_tracking_if_monitor();matrix_if_monitor();legacy_if_monitor();
            std::cout<<"Matrix Doppler IF checks passed\n";return 0;
        }
        Monitor monitor;
        check(monitor.status().find("off")!=std::string::npos,"initially off");
        monitor.tune(4,{435600000,0,true,true},0,false);
        check(monitor.status().find("operator")!=std::string::npos,"manual mode");
        // Real-time input is necessary because the capture timestamps describe
        // arrival. A deterministic weak noise floor avoids a zero-power FFT.
        constexpr int rate=8000,block=1024;
        std::vector<float> samples(block);
        std::uint32_t random=123;
        for(int part=0;part<8;++part) {
            for(int i=0;i<block;++i) {
                random=1664525u*random+1013904223u;
                const double noise=(double(random)/4294967296.-.5)*.1;
                const int n=part*block+i;
                samples[i]=static_cast<float>(.2*std::sin(2*std::numbers::pi*1000*n/rate)+noise);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(128));
            monitor.audio(samples,rate);
        }
        std::vector<Reception> events;
        for(int i=0;i<50&&events.empty();++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            events=monitor.take();
        }
        bool found=false;
        for(const auto& event:events) {
            if(event.detection.kind==Detection::power&&std::abs(event.detection.audio_hz-1000)<10) {
                check(event.mode_index==4&&event.dial_hz==435600000,"dial association");
                found=true;
            }
        }
        check(found,"passive tone detection");
        const auto rows=monitor.spectrum();
        check(!rows.empty()&&rows.size()<=spectrum_history_rows,"bounded spectrum snapshot");
        const auto& last=rows.back();
        const auto peak=std::max_element(last.begin(),last.end())-last.begin();
        check(std::abs(double(peak+39)*8000/1024-1000)<10,"spectrum frequency");
        monitor.tune(4,{435600020,0,true,true},0,false);
        check(monitor.spectrum()==rows,"normal Doppler step lost waterfall history");
        monitor.tune(5,{145800000,0,true,true},0,false);
        check(monitor.take().empty(),"window change clears old events");
        check(monitor.spectrum()==rows,"window change blanked the display");
        for(int part=0;part<4;++part) {
            std::this_thread::sleep_for(std::chrono::milliseconds(128));
            monitor.audio(samples,rate);
        }
        auto updated=monitor.spectrum();
        for(int i=0;i<100&&updated.size()<=rows.size()+1;++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            updated=monitor.spectrum();
        }
        SpectrumRow separator;
        separator.fill(160);
        check(updated.size()>rows.size()+1&&updated.size()<=spectrum_history_rows&&
              std::equal(rows.begin(),rows.end(),updated.begin())&&updated[rows.size()]==separator&&
              updated.back()!=separator,"missing old rows, retune marker or new rows");
        for(const auto& r:monitor.take())check(r.mode_index==5,"old detections crossed receive window");
        monitor.audio({},0);
        check(monitor.spectrum().empty(),"gap clears spectrum");
        monitor.stop();
        check(monitor.status().find("off")!=std::string::npos,"stop");
        monitor.tune(2,{10489598450.,2400098450.,false,false},0,false);
        check(monitor.status().find("operator")!=std::string::npos,"manual RF inherited the CI-V encoding limit");
        monitor.stop();
        monitor.tune(5,{0,0,true,true},0,false);
        check(monitor.status().find("Invalid")!=std::string::npos,"invalid plan");
        unavailable_radio();
        moving_preflight();
        powered_monitor();
        extended_power_monitor();
        minimum_power_monitor();
        full_power_monitor();
        tracked_power_monitor();
        release_outcomes();
        voice_monitor();
        matrix_fm_data_monitor();
        so50_activation_monitor();
        receive_only_scan();console_reconnect();
        explicit_transmission();
        ft_corrector();
        adjacent_capture_blocks();
        stepped_dial();
        ft_dial_history();
        cancel_permission_open(false);
        cancel_permission_open(true);
        matrix_tuning_history();matrix_tracking_if_history();matrix_tuning_monitor();
        matrix_tracking_if_monitor();matrix_if_monitor();legacy_if_monitor();
        legacy_if_passive_tone();
        std::cout<<"Satellite monitor passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
#endif
}
