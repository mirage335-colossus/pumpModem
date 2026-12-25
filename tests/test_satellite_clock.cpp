#include "satellite_clock.hpp"
#include "satellite_clock_receipt.hpp"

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

void drifting(int ppm,bool sparse=false) {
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
    // one outlier, and skipped passes. No true time enters the estimator.
    const int interval=sparse?97*60:900;
    for(int t=0;t<=7*86400;t+=5) {
        if(t)offset+=ppm*1.e-6*5.;
        const double utc=epoch+t+offset;
        if(t%interval==0&&(t%86400<51000||t%86400>=58200)) {
            for(unsigned i=1;i<=(sparse?5u:4u);++i) {
                const double error=!sparse?0.:i==5?.65:.014*(i-2.5)+.004*std::sin(t+i);
                const double middle=utc-i*7.5+2.972+2.*1500./299792.458+error;
                f.clock.evidence.observe_legacy(true,i,middle,30.,1500.,utc);
            }
        }
        const auto tick=[&] {
            f.clock.tick(f.origin+std::chrono::seconds(t),epoch+t+offset,true,true,true,f.path,f.control);
        };
        tick();
        if(f.clock.status().find(" min · cancel")!=std::string::npos&&announced<0)announced=t;
        if(!f.clock.status().starts_with("Applying"))continue;
        for(int i=0;i<1000&&!applied;++i)std::this_thread::sleep_for(1ms);
        const int step=applied.exchange(0);
        std::cout<<"drift "<<ppm<<" ppm at "<<t<<" s, "<<step<<" ms, prior offset "<<offset<<" s\n";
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
    update();below_threshold();invalidation();denied();
    drifting(50);drifting(-50);drifting(35,true);drifting(-35,true);
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
