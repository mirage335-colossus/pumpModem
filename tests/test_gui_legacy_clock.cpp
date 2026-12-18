#include "legacy/clock_job.hpp"
#include "legacy/controller.hpp"
#include "legacy_pcsk_fixture.hpp"
#include <thread>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>

using namespace datapump;
using namespace std::chrono;
namespace {
void require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
struct Fake {
    std::atomic<std::int64_t> wall=1800000000000LL,steady_ms=123456,written=0;
    std::atomic<unsigned> writes=0;
    std::atomic<bool> entered=false,deny=false,after_write_error=false;
    std::mutex mutex;
    std::condition_variable_any changed;
    bool allowed=false;
    legacy::ClockReview::Clock::time_point steady() const {
        return legacy::ClockReview::Clock::time_point(milliseconds(steady_ms.load()));
    }
    legacy::ClockAccess access() {
        return {[this]{return wall.load();},[this]{return steady();},{}};
    }
    legacy::TimeFix fix(std::int64_t delta=125,std::string source="WWV/WWVH") const {
        return {std::move(source),wall.load()+delta,steady()};
    }
    gui::legacy_ui::ClockJob::Setter setter() {
        return [this](std::int64_t utc_us,auto reference,std::stop_token stop) {
            entered.store(true,std::memory_order_release);changed.notify_all();
            std::unique_lock lock(mutex);
            if(!changed.wait(lock,stop,[this]{return allowed;}))
                throw std::runtime_error("Injected clock operation cancelled");
            if(deny.load())throw std::runtime_error("Injected clock permission denied");
            if(stop.stop_requested())throw std::runtime_error("Injected clock operation cancelled");
            const auto elapsed=duration_cast<microseconds>(steady()-reference).count();
            written=(utc_us+elapsed)/1000;
            wall=written.load();++writes;
            if(after_write_error.load())throw std::runtime_error("Service readback failed after update");
        };
    }
    void advance(milliseconds value) {wall+=value.count();steady_ms+=value.count();}
    void allow() {{std::lock_guard lock(mutex);allowed=true;}changed.notify_all();}
};
template<class Predicate>void wait(Predicate done) {
    const auto due=steady_clock::now()+seconds(2);
    while(!done()) {
        if(steady_clock::now()>due)throw std::runtime_error("Clock task did not finish within two seconds");
        execution::pump();execution::sleep_for(milliseconds(1));
    }
}
void valid_layout(const std::string& text) {
    unsigned lines=0;
    for(std::size_t begin=0;begin<=text.size();) {
        auto end=text.find('\n',begin);if(end==std::string::npos)end=text.size();
        require(end-begin<=68,"Time preview exceeds 68 columns");++lines;
        if(end==text.size())break;
        begin=end+1;
    }
    require(lines<=4,"Time preview exceeds four lines");
}
void delayed_service_and_latest() {
    Fake f;gui::legacy_ui::ClockJob job(f.access(),f.setter());
    require(job.poll()&&!job.poll(),"Unchanged time review caused repeat revisions");
    job.receive(f.fix());job.hold();job.sync();
    require(job.busy()&&!job.can_sync()&&!job.can_hold(),"Asynchronous clock controls stayed enabled");
    wait([&]{return f.entered.load(std::memory_order_acquire);});
    require(f.writes==0,"Clock was written before fake permission completed");
    f.advance(seconds(23));
    job.receive(f.fix(-777,"DCF77"));
    require(job.preview().find("+125 ms | WWV/WWVH | held")!=std::string::npos,"New reception changed the busy held selection");
    valid_layout(job.preview());
    bool rejected=false;
    try {job.release();}catch(const std::exception&) {rejected=true;}
    require(rejected,"Release replaced a held time during application");
    const auto target=f.wall+125;f.allow();
    wait([&]{job.poll();return !job.busy();});
    require(f.writes==1&&f.written==target,"Dated service target did not include authorization delay");
    require(job.preview().starts_with("System clock synchronized"),"Clock completion was not presented");
    require(!job.can_sync(),"Completed asynchronous hold could be applied twice");
    job.release();require(job.preview().starts_with("-902 ms | DCF77"),"Completion overwrote a newer latest observation");
    valid_layout(job.preview());
    job.close();require(job.ready_to_close(),"Idle clock job did not close");
}
void invalidation_during_service() {
    Fake f;gui::legacy_ui::ClockJob job(f.access(),f.setter());job.receive(f.fix());job.hold();job.sync();
    wait([&]{return f.entered.load(std::memory_order_acquire);});
    job.invalidate_latest();require(job.held(),"Invalidating latest lost the operator's hold");
    f.allow();wait([&]{job.poll();return !job.busy();});
    job.release();require(!job.can_hold()&&job.preview().starts_with("Waiting"),"Completion resurrected invalidated latest time");
}
void denied_and_cancelled() {
    {
        Fake f;f.deny=true;gui::legacy_ui::ClockJob job(f.access(),f.setter());
        job.receive(f.fix());job.hold();job.sync();f.allow();
        wait([&]{job.poll();return !job.busy();});
        require(f.writes==0&&job.preview().starts_with("Injected clock permission denied"),"Asynchronous permission failure was hidden");
        valid_layout(job.preview());
        require(!job.can_sync()&&job.can_hold(),"Failed service outcome kept its old write authorization");
        f.deny=false;job.hold();job.sync();wait([&]{job.poll();return !job.busy();});
        require(f.writes==1&&job.preview().find("permission denied")==std::string::npos,"Successful retry kept an obsolete error");
    }
    {
        Fake f;f.after_write_error=true;gui::legacy_ui::ClockJob job(f.access(),f.setter());
        job.receive(f.fix());job.hold();job.sync();f.allow();
        wait([&]{job.poll();return !job.busy();});
        require(f.writes==1&&!job.can_sync()&&job.can_hold(),"Service failure after a write retained stale authorization");
        require(job.preview().starts_with("Service readback failed after update"),"Service readback failure was hidden");
        valid_layout(job.preview());
    }
    {
        Fake f;gui::legacy_ui::ClockJob job(f.access(),f.setter());
        job.receive(f.fix());job.hold();job.sync();wait([&]{return f.entered.load(std::memory_order_acquire);});
        job.close();
        wait([&]{return job.ready_to_close();});
        job.poll();require(!job.busy()&&!job.can_sync()&&!job.can_hold()&&f.writes==0,"Closing did not cancel pending clock application");
    }
}
void monitor_to_clock_controls() {
    using C=gui::ui::Command;
    using F=gui::ui::Field;
    std::atomic<int> attempts=0;
    std::atomic<std::int64_t> requested=0;
    gui::legacy_ui::Controller controller([]{return false;},[&](std::int64_t utc_us,auto,std::stop_token) {
        requested=utc_us;
        ++attempts;
        throw std::runtime_error("Injected permission failure");
    });
    controller.selected(true);
    const auto capture=controller.observer();
    const auto pcm=pcsk_fixture::signal(1000,1.871,std::numbers::pi/5,false,false,false,false,2);
    const auto start=steady_clock::now();
    capture({},8000);
    // Use the normal callback-arrival path. The extra test time is the
    // shortest two-packet PCSK broadcast, with no actual device or setter.
    for(std::size_t i=0;i<pcm.size();i+=800) {
        const auto n=std::min<std::size_t>(800,pcm.size()-i);
        std::this_thread::sleep_until(start+microseconds((i+n)*125));
        capture(std::span(pcm).subspan(i,n),8000);
        controller.poll();
    }
    wait([&]{controller.poll();return controller.enabled(C::legacy_hold_time);});
    const auto& preview=controller.field(F::legacy_time_review).text;
    require((preview.starts_with("+")||preview.starts_with("-"))&&preview.find(" ms | PCSK225")!=preview.npos&&
            preview.find("UNCALIBRATED")!=preview.npos,"Missing signed PCSK clock preview");
    controller.activate(C::legacy_sync_clock);
    require(!controller.enabled(C::legacy_sync_clock)&&attempts==0,"Received time bypassed Hold");
    controller.activate(C::legacy_hold_time);
    require(controller.enabled(C::legacy_sync_clock)&&attempts==0&&preview.find("held")!=preview.npos,
            "Hold changed the clock or failed to admit the held observation");
    capture({},0);controller.poll();
    controller.activate(C::legacy_sync_clock);
    wait([&]{controller.poll();return preview.find("Injected permission failure")!=preview.npos;});
    require(attempts==1&&requested/1000>pcsk_fixture::epoch+4500&&!controller.enabled(C::legacy_sync_clock),
            "Clock action did not advance the captured reference or allowed a double write");
    controller.activate(C::legacy_hold_time);
    require(!controller.enabled(C::legacy_hold_time)&&preview.find("Waiting")!=preview.npos,
            "Ended input left a stale reading actionable after Release");
    controller.close();wait([&]{controller.poll();return controller.ready_to_close();});
}
void formatting_and_poll() {
    Fake f;gui::legacy_ui::ClockJob job(f.access(),f.setter());
    auto fix=f.fix();fix.source=std::string(96,'A');job.receive(fix);job.hold();
    valid_layout(job.preview());job.poll();f.advance(seconds(1));require(job.poll(),"Observation age failed to update GUI revision");
    f.wall+=1000;require(job.poll()&&!job.can_sync(),"Clock step failed to update action state");
    require(job.preview().starts_with("System clock changed after Hold"),"A material clock change was below the preview");
    valid_layout(job.preview());
    gui::legacy_ui::ClockJob unavailable;require(!unavailable.can_sync(),"Default review has an unsolicited platform setter");
}
}
int main() {
    try {
        delayed_service_and_latest();invalidation_during_service();denied_and_cancelled();formatting_and_poll();monitor_to_clock_controls();
        std::cout<<"Legacy asynchronous clock review, cancellation and latest observations passed\n";
    }catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
