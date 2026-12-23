#include "legacy/clock_job.hpp"
#include "legacy/controller.hpp"
#include "datapump/legacy/frequencies.hpp"
#include "legacy_pcsk_fixture.hpp"
#include <algorithm>
#include <array>
#include <thread>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <cmath>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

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
    legacy::TimeFix fix(std::int64_t delta=125,legacy::TimeSource source=legacy::TimeSource::wwv) const {
        return {source,wall.load()+delta,steady(),true};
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
    job.receive(f.fix(-777,legacy::TimeSource::dcf_am));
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
    job.release();require(job.preview().starts_with("-902 ms | DCF77 AM"),"Completion overwrote a newer latest observation");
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
// NIST WWVB amplitude code, independently encoded from the published field
// positions. The 1003.7 Hz beat represents a small tuning error on USB.
std::vector<float> wwvb_audio() {
    using Frame=std::array<int,60>;
    const sys_time<milliseconds> first=sys_days{year{2026}/December/18}+hours{23}+minutes{56};
    std::vector<float> pcm;
    pcm.reserve(182*8000);
    double phase=.371;
    constexpr double step=2*std::numbers::pi*1003.7/8000;
    for(int minute=0;minute<4;++minute) {
        const auto date_time=first+minutes{minute};
        const auto day=floor<days>(date_time);
        const year_month_day date{day};
        const hh_mm_ss tod{date_time-day};
        const int doy=static_cast<int>((day-sys_days{date.year()/January/1}).count()+1);
        const int y=int(date.year())%100;
        const int h=static_cast<int>(tod.hours().count());
        const int m=static_cast<int>(tod.minutes().count());
        Frame frame{};
        for(int i:{0,9,19,29,39,49,59})frame[i]=2;
        const auto msb=[&](int pos,int count,int value) {
            for(int i=0;i<count;++i)frame[pos+i]=(value>>(count-i-1))&1;
        };
        msb(1,3,m/10);msb(5,4,m%10);
        msb(12,2,h/10);msb(15,4,h%10);
        msb(22,2,doy/100);msb(25,4,(doy/10)%10);msb(30,4,doy%10);
        msb(45,4,y/10);msb(50,4,y%10);
        frame[36]=frame[38]=1;frame[55]=date.year().is_leap();
        for(int sec=0;sec<60&&pcm.size()<182*8000;++sec) {
            const double width=frame[sec]==2?.8:frame[sec]==1?.5:.2;
            for(int i=0;i<8000;++i) {
                const double amp=i<width*8000?.14:1.;
                // WWVB's phase code begins 100 ms after the amplitude edge.
                const auto symbol=(pcm.size()+7200)/8000;
                const double flip=(symbol*7+symbol/3)%5<2?-1.:1.;
                pcm.push_back(static_cast<float>(.5*amp*flip*std::cos(phase)));
                phase+=step;
                if(phase>2*std::numbers::pi)phase-=2*std::numbers::pi;
            }
        }
    }
    return pcm;
}
void world_map_time_preset() {
    using F=gui::ui::Field;
    using C=gui::ui::Command;
    std::atomic<int> writes=0;
    gui::legacy_ui::Controller controller([]{return false;},[&](auto,auto,std::stop_token) {++writes;});
    controller.selected(true);
    controller.radio_page(false);
    controller.console_page(false);
    const auto& frequencies=legacy::frequencies();
    const auto entry=std::find_if(frequencies.begin(),frequencies.end(),[](const auto& f) {
        return f.group=="Time"&&f.label.find("WWVB / MSF / JJY 60 kHz")!=std::string_view::npos;
    });
    require(entry!=frequencies.end(),"60 kHz time preset is missing");
    const auto id=std::to_string(1+(entry-frequencies.begin()));
    controller.select(F::legacy_time_preset,id);
    require(controller.field(F::legacy_time_preset).selected==id,"World map did not select the 60 kHz preset");
    require(controller.field(F::legacy_dial).text=="59000"&&controller.field(F::legacy_sideband).selected=="USB",
            "60 kHz preset did not configure the 1 kHz USB beat");
    const auto& preview=controller.field(F::legacy_time_review).text;
    require(preview.find("Waiting")!=preview.npos,"World map omitted waiting state");
    const auto capture=controller.observer();
    const auto pcm=wwvb_audio();
    capture({},8000);
    bool progress=false;
    // Feed accelerated test audio with a bounded queue. This deliberately
    // makes the result historical, which must never authorize a clock write.
    for(std::size_t i=0;i<pcm.size();i+=4000) {
        capture(std::span(pcm).subspan(i,std::min<std::size_t>(4000,pcm.size()-i)),8000);
        controller.poll();
        if(i<100*8000&&preview.find("s audio")!=preview.npos&&
           preview.find("LF beat")!=preview.npos)progress=true;
        std::this_thread::sleep_for(milliseconds(35));
    }
    require(progress,"World map did not show LF beat and audio progress");
    wait([&]{controller.poll();return preview.find("2026-12-18")!=preview.npos;});
    require(preview.find("WWVB AM")!=preview.npos,"World map omitted the received UTC source");
    require(preview.find("historical input")!=preview.npos,"Accelerated input was marked as live");
    require(controller.enabled(C::legacy_hold_time),"Decoded historical time could not be reviewed");
    controller.activate(C::legacy_hold_time);
    require(!controller.enabled(C::legacy_sync_clock)&&writes==0,"Decoded audio changed the clock");
    controller.activate(C::legacy_hold_time);
    controller.select(F::legacy_time_preset,"auto");
    controller.poll();
    require(!controller.enabled(C::legacy_hold_time)&&preview.find("Waiting")!=preview.npos,
            "Retuning retained a stale time fix");
    capture({},0);
    controller.close();wait([&]{controller.poll();return controller.ready_to_close();});
    require(writes==0,"World map performed an unsolicited clock write");
}
void formatting_and_poll() {
    Fake f;gui::legacy_ui::ClockJob job(f.access(),f.setter());
    auto fix=f.fix();fix.source=static_cast<legacy::TimeSource>(255);job.receive(fix);
    require(!job.has_reading()&&!job.can_hold()&&job.preview().find("source")!=std::string::npos,
            "Invalid source was retained by the GUI");
    job.receive(f.fix());job.hold();
    valid_layout(job.preview());job.poll();f.advance(seconds(1));require(job.poll(),"Observation age failed to update GUI revision");
    f.wall+=1000;require(job.poll()&&!job.can_sync(),"Clock step failed to update action state");
    require(job.preview().starts_with("System clock changed after Hold"),"A material clock change was below the preview");
    valid_layout(job.preview());
    gui::legacy_ui::ClockJob unavailable;require(!unavailable.can_sync(),"Default review has an unsolicited platform setter");
}
}
int main() {
    try {
        delayed_service_and_latest();invalidation_during_service();denied_and_cancelled();formatting_and_poll();monitor_to_clock_controls();world_map_time_preset();
        std::cout<<"Legacy asynchronous clock review, cancellation and latest observations passed\n";
    }catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
