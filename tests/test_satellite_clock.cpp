#include "satellite_clock.hpp"
#include "satellite_clock_receipt.hpp"
#include "tunnel_clock_replay.hpp"

#include <atomic>
#include <cmath>
#include <iostream>
#include <thread>

using namespace datapump::gui;
using namespace std::chrono_literals;
namespace {
namespace fs=std::filesystem;
constexpr double epoch=1800000060.;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
struct Fixture {
    fs::path path;
    std::atomic<unsigned> attempts=0;
    std::atomic<bool> correct=false;
    SatelliteClock::Time origin{};
    double jump=0;
    bool allow=true;
    fast_ui::ClockControl control{{},[this](std::int64_t micros,auto when,std::stop_token stop) {
        ++attempts;
        if(!allow||stop.stop_requested())throw std::runtime_error("Permission unavailable");
        const auto seconds=std::chrono::duration<double>(when-origin).count();
        correct=micros==std::llround((epoch+seconds+jump)*1e6)-1000000;
    }};
    SatelliteClock clock;
    Fixture() {
        path=fs::temp_directory_path()/("datapump-sat-time-"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
        check(fs::create_directory(path),"test directory unavailable");
        feed();
    }
    ~Fixture(){std::error_code ec;fs::remove_all(path,ec);}
    void feed(double start=epoch,int delta=-1000) {
        for(unsigned i=1;i<=4;++i) {
            const double midpoint=start-i*7.5+2.972+2.*1500./299792.458-.001*delta;
            clock.evidence.observe_legacy(true,i,midpoint,30.,1500.,start);
        }
    }
    void tick(int seconds,bool visible=true,bool safe=true,bool writes=true) {
        clock.tick(origin+std::chrono::seconds(seconds),epoch+seconds+jump,visible,safe,writes,path,control);
    }
    void wait(int t) {
        for(int i=0;i<1000&&clock.status().starts_with("Applying");++i) {
            std::this_thread::sleep_for(2ms);tick(t);
        }
    }
};
void update() {
    Fixture f;
    f.tick(0);
    check(f.clock.status().find("-1000 ms in 180 min")!=std::string::npos,"missing signed clock notice");
    for(int t=1;t<=10799;++t)f.tick(t);
    check(f.attempts==0&&fs::is_empty(f.path),"update or write before three-hour wait");
    f.tick(10800,true,false);
    check(!f.attempts&&f.clock.status().find("waiting for radio")!=std::string::npos,
          "updated during protected radio operation");
    f.tick(10801);f.wait(10801);
    check(f.attempts==1&&f.correct&&f.clock.status().starts_with("Applied "),"wrong or missing clock step");
    check(!f.clock.evidence.proposal(epoch+10802),"prior evidence survived the step");
    check(std::abs(SatelliteClockReceipt::last(f.path).value()-(epoch+10800.))<1e-5,"incorrect receipt");
    SatelliteClock other;
    other.tick({},epoch+15000,true,true,true,f.path,f.control);
    check(other.status().starts_with("Daily limit"),"second modem ignored the last receipt");
}
void terrestrial_update() {
    Fixture f;
    f.clock.evidence.reset();
    const auto broadcast=[&](int seconds) {
        const auto observe=[&](unsigned source,unsigned hz,int correction) {
            const double host=epoch+seconds;
            f.clock.evidence.observe_broadcast(source,hz,correction,
                host+.001*correction,host+.1);
        };
        observe(SatelliteClockEvidence::wwvb,60000,-1000);
        observe(SatelliteClockEvidence::msf,60000,-1000);
        observe(SatelliteClockEvidence::dcf77,77500,2200); // one bad source
    };
    broadcast(0);
    f.tick(0);
    check(f.clock.status().find("-1000 ms in 180 min")!=std::string::npos,
          "terrestrial full-UTC quorum did not start the operator notice");
    // The scanner revisits active signals every five minutes during the
    // visible notice. This verifies rolling anchors retain a stable rate.
    for(int t=5;t<=10800;t+=5) {
        if(t%300==0)broadcast(t);
        f.tick(t);
    }
    f.wait(10800);
    check(f.attempts==1&&f.correct&&f.clock.status().starts_with("Applied "),
          "terrestrial evidence did not survive the full three-hour review");
    check(!f.clock.evidence.proposal(epoch+10801.)&&!f.clock.evidence.has_broadcast(),
          "accepted system time step retained old terrestrial votes");
    // A buffered observation from before Clear cannot start a second review.
    f.clock.reject(epoch+10801.);
    f.clock.evidence.observe_broadcast(SatelliteClockEvidence::wwvb,60000,-1000,
                                       epoch+10800.,epoch+10802.);
    check(!f.clock.evidence.has_broadcast(),"Clear accepted a queued pre-clear time frame");
    broadcast(10803);
    f.tick(10803);
    check(f.clock.status().find("min · Clear received")!=std::string::npos&&f.attempts==1,
          "fresh terrestrial evidence bypassed the renewed review or daily limit");
    SatelliteClock other;
    other.tick({},epoch+15000,true,true,true,f.path,f.control);
    check(other.status().starts_with("Daily limit"),
          "terrestrial clock step did not retain the existing daily receipt safeguard");
}
void below_threshold() {
    Fixture f;
    f.clock.evidence.reset();f.feed(epoch,999);
    for(int t=0;t<=10801;++t)f.tick(t);
    check(!f.attempts&&fs::is_empty(f.path)&&f.clock.status().find("below 1 s")!=std::string::npos,
          "subsecond drift automatically adjusted the clock");
}
void invalidation() {
    Fixture f;
    for(int t=0;t<3600;++t)f.tick(t);
    for(int t=3600;t<3900;++t)f.tick(t,false);
    for(int t=3900;t<=10800;++t)f.tick(t);
    check(!f.attempts&&f.clock.status().find("5 min")!=std::string::npos,"hidden page counted as notice");
    f.jump=.5;f.tick(10801);
    check(!f.clock.evidence.proposal(epoch+10802),"external clock jump reused stale votes");
    f.feed(epoch+10800.);
    check(!f.clock.can_clear(),"buffered FT reports restored a proposal after an external clock step");
    f.feed(epoch+10815.);f.tick(10815);
    f.clock.cancel();
    check(f.clock.status()=="Off"&&!f.clock.evidence.proposal(epoch+10816),"cancellation lost");
    f.feed(epoch+10830.);
    for(int t=10830;t<=21630;++t)f.tick(t,true,true,false);
    check(!f.attempts&&fs::is_empty(f.path),"clock changed or wrote despite disabled saving");
    f.tick(21631);
    check(f.clock.status().find("180 min")!=std::string::npos,"missing renewed notice after saving disabled");
}
void denied() {
    Fixture f;f.allow=false;
    for(int t=0;t<=10800;++t)f.tick(t);
    f.wait(10800);
    check(f.attempts==1&&f.clock.status().find("failed")!=std::string::npos&&fs::is_empty(f.path),
          "failed OS operation counted as a successful adjustment");
    f.allow=true;
    for(int t=10801;t<=11701;++t)f.tick(t);
    f.wait(11701);
    check(f.attempts==2&&f.correct&&f.clock.status().starts_with("Applied "),"permission failure could not recover");
}

void reject_notice() {
    Fixture f;
    for(int t=0;t<10800;++t)f.tick(t);
    check(f.clock.can_clear()&&f.clock.status().find("1 min · Clear received")!=std::string::npos,
          "the last minute of review did not show how to reject the proposal");
    const double cleared=epoch+10799.;
    check(f.clock.evidence.observation_utc(cleared)==cleared-1.,"missing provisional receive correction");
    f.clock.reject(cleared);
    check(f.clock.status()=="Waiting for FT4/FT8 agreement"&&!f.clock.can_clear()&&
          f.clock.evidence.observation_utc(cleared)==cleared,"Clear received retained the rejected proposal");

    // Replay an entire buffered consensus and an FT4 transmission whose
    // midpoint is after the click but whose leading edge preceded it.
    f.feed(epoch+10800.);
    f.clock.evidence.observe_legacy(true,7,cleared+1.,30.,1500.,cleared+5.);
    f.tick(10800);
    check(!f.clock.can_clear()&&!f.clock.evidence.proposal(cleared+5.)&&!f.attempts,
          "a buffered pre-clear burst restored the rejected clock proposal");

    // Fresh reception may propose again, but it owes the operator another
    // full review period from the new evidence.
    f.feed(epoch+10830.);
    f.tick(10830);
    check(f.clock.status().find("-1000 ms in 180 min")!=std::string::npos,
          "fresh reports did not restart the complete notice period");
    for(int t=10831;t<21630;++t)f.tick(t);
    check(f.attempts==0&&fs::is_empty(f.path),
          "a rejected proposal or buffered report bypassed the new notice");
    f.tick(21630);
    f.wait(21630);
    check(f.attempts==1&&f.correct&&f.clock.status().starts_with("Applied "),
          "fresh evidence could not complete a new clock review");
}

void reject_keeps_daily_limit() {
    Fixture f;
    for(int t=0;t<=10800;++t)f.tick(t);
    f.wait(10800);
    check(f.attempts==1&&f.clock.status().starts_with("Applied "),
          "daily-limit fixture did not make its initial adjustment");
    check(SatelliteClockReceipt::last(f.path).has_value(),"initial receipt was not retained");

    f.clock.reject(epoch+10801.);
    f.tick(10802);
    check(f.clock.status().starts_with("Daily limit")&&f.attempts==1&&
          SatelliteClockReceipt::last(f.path).has_value(),
          "Clear received erased the completed adjustment's daily limit");
    f.feed(epoch+10845.);
    for(int t=10845;t<=21645;++t)f.tick(t);
    check(f.attempts==1&&f.clock.status().find(" min · Clear received")!=std::string::npos,
          "a new three-hour review bypassed the daily limit");
}

void reject_during_preparation() {
    Fixture f;
    std::atomic<bool> cancelled=false;
    f.control.check=[&](std::stop_token stop) {
        for(int i=0;i<1000&&!stop.stop_requested();++i)std::this_thread::sleep_for(1ms);
        cancelled=stop.stop_requested();
        if(cancelled)throw std::runtime_error("cancelled");
    };
    for(int t=0;t<=10800;++t)f.tick(t);
    check(f.clock.status().starts_with("Applying"),"clock preparation did not start");
    f.clock.reject(epoch+10800.);
    for(int i=0;i<1000&&f.clock.can_clear();++i) {
        std::this_thread::sleep_for(1ms);f.tick(10800);
    }
    check(cancelled&&!f.clock.can_clear()&&!f.attempts&&fs::is_empty(f.path)&&
          f.clock.status()=="Waiting for FT4/FT8 agreement","cancelled preparation wrote or retried");
}

void broadcast_replay() {
    using datapump::test::BroadcastClockReplay;
    for(int ppm:{18,-18,35,-35}) {
        const BroadcastClockReplay trace(ppm,7);
        std::cout<<"Broadcast "<<ppm<<" ppm, "<<trace.steps()<<" steps, "
                 <<trace.host_rms_ms()<<" ms host RMS, "<<trace.receive_rms_ms()
                 <<" ms RX RMS, worst "<<trace.worst_receive_ms()<<" ms, "
                 <<trace.jumps()<<" RX jumps over 250 ms\n";
        check(trace.steps()>=6&&trace.first_step_s()>=10800&&
              trace.receive_rms_ms()<50&&trace.worst_receive_ms()<250&&trace.jumps()==0,
              "noisy terrestrial timekeeping lost orbital observation alignment");
    }
    // A late entrance with a large initial error must wait for both services.
    const BroadcastClockReplay waiting(0,1,false,1500);
    check(waiting.first_signal_s()>=720&&waiting.first_receive_fix_s()>waiting.first_signal_s()&&
          waiting.first_step_s()>=waiting.first_receive_fix_s()+10800&&
          waiting.receive_error(600)==waiting.host_error(600),
          "startup used a timing oracle or skipped the visible review");
    const BroadcastClockReplay rejected(18,1,true);
    check(rejected.first_step_s()>=20*3600&&
          rejected.receive_error(17*3600)==rejected.host_error(17*3600),
          "clear did not revoke provisional RX or require a fresh three-hour review");
}

void drifting(int ppm,bool sparse=false,bool alternating=false) {
    Fixture f;
    f.clock.cancel();
    std::atomic<int> applied=0;
    double offset=0.;
    int previous=-86400,announced=-1;
    int steps=0;
    f.control.set=[&](std::int64_t target,auto when,std::stop_token) {
        const double elapsed=std::chrono::duration<double>(when-f.origin).count();
        applied=int(std::llround((target*.000001-(epoch+elapsed+offset)) * 1000.));
    };
    // Boundary case with regular reports and a daily two-hour interruption.
    // Also try sparse 97-minute opportunities, unequal transmitter timing,
    // one outlier, and skipped passes. The alternating case sees only two
    // callers per pass. No true time enters the estimator.
    const int interval=sparse?97*60:900;
    for(int t=0;t<=7*86400;t+=5) {
        if(t)offset+=ppm*1.e-6*5.;
        const double utc=epoch+t+offset;
        if(t%interval==0&&(t%86400<51000||t%86400>=58200)) {
            for(unsigned i=1;i<=(alternating?2u:sparse?5u:4u);++i) {
                const auto caller=alternating?i+2*((t/interval)%2):i;
                const double error=!sparse?0.:i==5?.65:.014*(i-(alternating?1.5:2.5))+.004*std::sin(t+i);
                const double middle=utc-i*7.5+2.972+2.*1500./299792.458+error;
                f.clock.evidence.observe_legacy(true,caller,middle,30.,1500.,utc);
            }
        }
        const auto tick=[&] {
            f.clock.tick(f.origin+std::chrono::seconds(t),epoch+t+offset,true,true,true,f.path,f.control);
        };
        tick();
        if(f.clock.status().find(" min · Clear received")!=std::string::npos&&announced<0)announced=t;
        if(!f.clock.status().starts_with("Applying"))continue;
        for(int i=0;i<1000&&!applied;++i)std::this_thread::sleep_for(1ms);
        const int step=applied.exchange(0);
        std::cout<<(alternating?"alternating pairs ":"")<<"drift "<<ppm<<" ppm at "<<t
                 <<" s, "<<step<<" ms, prior offset "<<offset<<" s\n";
        check(t-previous>=86400&&announced>=0&&t-announced>=10800,"notice or daily guard was bypassed");
        check(step*ppm<0&&std::abs(step)>=1000&&std::abs(step)<=4320,"FT4 wrap reversed or exceeded adjustment");
        offset+=step*.001;
        check(std::abs(offset)<.015,"drift fit dated the clock step to an earlier observation");
        for(int i=0;i<1000&&f.clock.status().starts_with("Applying");++i) {
            std::this_thread::sleep_for(1ms);tick();
        }
        check(f.clock.status().starts_with("Applied "),"clock step or publication failed");
        previous=t;announced=-1;++steps;
    }
    check(steps==7,"continuous drift starved a daily clock update");
}
}
int main() try {
    update();terrestrial_update();below_threshold();invalidation();denied();reject_notice();reject_keeps_daily_limit();
    reject_during_preparation();
    broadcast_replay();
    drifting(50);drifting(-50);drifting(35,true);drifting(-35,true);
    drifting(35,true,true);drifting(-35,true,true);
    drifting(50,true,true);drifting(-50,true,true);
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
