#include "datapump/legacy/clock.hpp"
#include <chrono>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace datapump::legacy;
using namespace std::chrono;
namespace {
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
template<class Action>void rejects(Action action,std::string_view expected) {
    try {action();}catch(const std::exception& error) {
        if(std::string_view(error.what()).find(expected)!=std::string_view::npos)return;
        throw;
    }
    throw std::runtime_error("Expected clock action rejection");
}
struct Fake {
    ClockReview::Clock::time_point steady{milliseconds(123456)};
    std::int64_t wall=1800000000000LL;
    int writes=0;
    std::int64_t written=0;
    bool deny=false,bad_readback=false;
    ClockAccess access(bool supported=true) {
        ClockAccess io{[this]{return wall;},[this]{return steady;},{}};
        if(supported)io.set_system_ms=[this](std::int64_t target) {
            ++writes;written=target;
            if(deny)throw std::runtime_error("Clock permission denied");
            wall=target+(bad_readback?100:0);
        };
        return io;
    }
    void advance(milliseconds amount) {steady+=amount;wall+=amount.count();}
    TimeFix fix(std::int64_t correction=125) const {return {TimeSource::wwv,wall+correction,steady,true};}
};
void preview_and_hold() {
    Fake f;ClockReview review(f.access());
    require(!review.can_hold()&&!review.can_sync()&&!review.held(),"Empty receiver enabled clock action");
    require(review.preview().find("Waiting")!=std::string::npos,"Missing initial clock explanation");
    review.receive(f.fix());
    require(review.preview().starts_with("+125 ms"),"Correction is missing the positive sign or units");
    require(review.preview().find("UNCALIBRATED")!=std::string::npos,"Unknown path uncertainty was hidden");
    require(review.can_hold()&&!review.can_sync()&&f.writes==0,"Receiving time modified the clock");
    review.hold();require(review.held()&&review.can_sync()&&f.writes==0,"Hold modified the clock");
    f.advance(seconds(37));
    review.receive({TimeSource::dcf_am,f.wall-932,f.steady,true,14.2});
    require(review.preview().starts_with("+125 ms | WWV/WWVH | held\nAge 37 s"),"Later reception replaced held time");
    const auto target=f.wall+125;
    review.sync();
    require(f.writes==1&&f.written==target,"Sync applied the old instant instead of advancing held time");
    require(review.preview().find("\n+0 ms")!=std::string::npos,"Successful sync correction did not reach zero");
    require(review.preview().find("synchronized")!=std::string::npos,"Clock success was not visible");
    require(!review.can_sync(),"Consumed hold permitted another clock write");
    rejects([&]{review.sync();},"already been applied");
    require(f.writes==1,"Repeated sync wrote the clock");
    review.release();
    require(!review.held()&&review.preview().starts_with("-1057 ms | DCF77 AM"),"Release did not restore latest observation");
    require(review.preview().find("+/-15 ms")!=std::string::npos,"Stated uncertainty was not rounded conservatively");
    review.hold();review.sync();
    require(f.writes==2&&f.written==target-1057,"Negative adjustment was incorrect");
}
void intervening_steps() {
    for(auto step:{-1000,1000}) {
        Fake f;ClockReview review(f.access());review.receive(f.fix());review.hold();
        f.advance(seconds(7));f.wall+=step;
        require(!review.can_sync(),"Host clock step retained a stale preview authorization");
        require(review.preview().find("System clock changed after Hold")!=std::string::npos,"Host clock step missing from preview");
        rejects([&]{review.sync();},"System clock changed");
        require(f.writes==0,"Stale clock preview caused a write");
        review.hold();require(review.can_sync(),"Holding again failed to refresh the host clock comparison");
        review.sync();require(f.writes==1,"Refreshed clock preview was not applicable");
    }
}
void stale_and_historical() {
    Fake f;ClockReview review(f.access());
    review.receive(f.fix());review.hold();f.advance(hours(1)+milliseconds(1));
    require(!review.can_hold()&&!review.can_sync(),"Stale time remained actionable");
    rejects([&]{review.hold();},"one hour old");
    rejects([&]{review.sync();},"one hour old");
    review.release();auto old=f.fix(-3500);old.live=false;
    review.receive(old);require(review.can_hold(),"Historical time cannot be inspected");review.hold();
    require(review.preview().find("\n-3500 ms")!=std::string::npos&&review.preview().find("historical input")!=std::string::npos,
        "Historical correction was hidden or mislabeled");
    require(!review.can_sync(),"Historical recording enabled system clock writes");
    rejects([&]{review.sync();},"Historical time");require(f.writes==0,"Historical time caused a clock write");
}
void invalid_observations() {
    Fake f;ClockReview review(f.access());
    auto invalid=[&](TimeFix fix,std::string_view expected) {
        review.release();review.receive(std::move(fix));
        require(!review.can_hold()&&!review.can_sync(),"Malformed time enabled clock actions");
        rejects([&]{review.hold();},expected);
        require(f.writes==0,"Malformed time caused a clock write");
    };
    auto fix=f.fix();fix.source=TimeSource::unknown;invalid(fix,"source");
    require(!review.has_reading(),"Invalid source was retained");
    fix=f.fix();fix.source=static_cast<TimeSource>(255);invalid(fix,"source");
    fix=f.fix();fix.utc_ms=std::numeric_limits<std::int64_t>::min();invalid(fix,"calendar");
    fix=f.fix();fix.utc_ms=std::numeric_limits<std::int64_t>::max();invalid(fix,"calendar");
    fix=f.fix();fix.observed+=milliseconds(1);invalid(fix,"future");
    fix=f.fix();fix.observed-=hours(1)+milliseconds(1);invalid(fix,"one hour old");
    fix=f.fix();fix.uncertainty_ms=std::numeric_limits<double>::infinity();invalid(fix,"uncertainty");
    fix=f.fix();fix.uncertainty_ms=std::numeric_limits<double>::quiet_NaN();invalid(fix,"uncertainty");
    fix=f.fix();fix.uncertainty_ms=1e100;invalid(fix,"uncertainty");
    fix=f.fix();fix.uncertainty_ms=-2;invalid(fix,"uncertainty");
    fix=f.fix();fix.uncertainty_ms=-0.5;invalid(fix,"uncertainty");
    review.receive(f.fix());review.hold();
    fix=f.fix();fix.source=TimeSource::unknown;review.receive(fix);
    require(review.held()&&review.can_sync()&&review.preview().starts_with("+125 ms"),
            "Invalid latest observation changed a previously reviewed hold");
    review.release();
    require(!review.has_reading()&&!review.can_hold(),"Invalid latest observation survived release");
    review.release();review.receive(f.fix());review.hold();f.steady-=seconds(1);
    require(!review.can_sync(),"Backwards monotonic clock allowed a write");
}
void write_failure_and_platform() {
    Fake f;ClockReview review(f.access());review.receive(f.fix());review.hold();f.deny=true;
    rejects([&]{review.sync();},"permission denied");
    require(review.preview().find("permission denied")!=std::string::npos,"Clock write failure was hidden");
    require(!review.can_sync()&&review.can_hold(),"Uncertain write outcome did not require a refreshed hold");
    f.deny=false;review.hold();review.sync();
    require(f.writes==2&&review.preview().find("permission denied")==std::string::npos,"Successful retry retained a stale error");
    review.release();review.receive(f.fix(-400));review.hold();f.bad_readback=true;
    rejects([&]{review.sync();},"was updated");require(!review.can_sync(),"Bad readback permitted repeat application");
    Fake unsupported;ClockReview browser(unsupported.access(false));browser.receive(unsupported.fix());browser.hold();
    require(!browser.can_sync()&&browser.preview().find("unavailable")!=std::string::npos,"Unsupported platform offered clock sync");
    rejects([&]{browser.sync();},"unavailable");require(unsupported.writes==0,"Unsupported clock backend was called");
}
void large_correction() {
    Fake f;ClockReview review(f.access());
    auto fix=f.fix();fix.utc_ms-=365LL*24*3600*1000;
    review.receive(fix);review.hold();
    require(review.can_sync(),"A wrong system date cannot be corrected");
    f.advance(seconds(11));review.sync();
    require(f.written==fix.utc_ms+11000,"Large date correction overflowed or applied an old instant");
}
void isolated_worker_snapshot() {
    Fake f;ClockReview review(f.access());
    review.receive(f.fix());review.hold();
    review.receive({TimeSource::dcf_am,f.wall-932,f.steady,true});
    auto worker=review.copy_for_sync();
    require(worker.held()&&worker.can_sync(),"Worker lost the reviewed hold");
    worker.sync();review.finish_sync(worker);
    require(!review.can_sync()&&f.writes==1,"Worker result failed to consume the hold");
    worker.release();
    require(!worker.has_reading(),"Worker retained an unrelated latest observation");
    review.release();
    require(review.has_reading(),"Worker discarded the GUI's newer observation");
}
void platform_read_only() {
    // Exercise the default readers and platform selection without calling sync.
    ClockReview review;
    const auto wall=duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    review.receive({TimeSource::wwv,wall,ClockReview::Clock::now(),false});
    require(review.can_hold(),"Default clock readers could not form an observation");
    review.hold();require(!review.can_sync(),"Read-only platform check enabled a write");
    review.release();
    review.receive({TimeSource::wwv,wall,ClockReview::Clock::now(),true});review.hold();
    require(!review.can_sync()&&review.preview().find("unavailable")!=std::string::npos,
        "Browser build obtained a native clock setter");
}
}
int main() {
    try {
        preview_and_hold();intervening_steps();stale_and_historical();invalid_observations();
        write_failure_and_platform();large_correction();isolated_worker_snapshot();platform_read_only();
        std::cout<<"Legacy time preview, held projection and injected clock writes passed\n";
    }catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
