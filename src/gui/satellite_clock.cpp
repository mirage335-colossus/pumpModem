#include "satellite_clock.hpp"
#include "satellite_clock_receipt.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace datapump::gui {
namespace {
using namespace std::chrono_literals;
constexpr double wait_seconds=3*3600.;
std::string amount(int delta) {
    return (delta>0?"+":"")+std::to_string(delta)+" ms";
}
}

SatelliteClock::~SatelliteClock(){cancel_.request_stop();}
void SatelliteClock::clear_notice() {
    proposed_.reset();
    notice_seconds_=0;
}
void SatelliteClock::cancel() {
    cancel_.request_stop();
    evidence.reset();clear_notice();last_tick_.reset();last_utc_.reset();
    status_="Off";
}
void SatelliteClock::tick(Time now,double utc,bool visible,bool safe,bool writes,
                          const std::filesystem::path& root,const fast_ui::ClockControl& control) {
    using namespace std::chrono;
    if(worker_.valid()) {
        if(!visible||!safe||!writes)cancel_.request_stop();
        if(worker_.wait_for(0s)!=std::future_status::ready)return;
        try {
            const bool recorded=worker_.get();
            status_="Applied "+amount(applying_)+(recorded?" · daily limit":" · clock receipt failed");
            success_=now;receipt_=utc;checked_=true;
            evidence.reset();clear_notice();
            last_tick_=now;last_utc_=utc;
            return;
        } catch(const std::exception&) {
            // Recheck the receipt before retrying. A second instance
            // could have won the daily update during the notice period.
            checked_=false;
            status_="Clock update failed · check access and UTC";
            retry_=now+15min;
        }
    }
    if(!std::isfinite(utc)||utc<1||utc>253402300799.) {cancel();return;}
    const double elapsed=last_tick_?duration<double>(now-*last_tick_).count():0.;
    const bool jumped=elapsed<0.||(last_utc_&&std::abs((utc-*last_utc_)-elapsed)>.075);
    last_tick_=now;last_utc_=utc;
    if(jumped) {
        evidence.reset();clear_notice();checked_=false;
        status_="Clock changed · collecting new timing";
        return;
    }
    if(!visible)return;
    if(!writes) {
        clear_notice();status_="Enable Auto clock on Screensaver";return;
    }
    if(!control.set||root.empty()) {
        clear_notice();status_="Clock update unavailable";return;
    }
    if(now<retry_)return;
    if(!checked_) {
        try {receipt_=SatelliteClockReceipt::last(root);checked_=true;}
        catch(const std::exception&) {
            status_="Check clock receipt and directory access";
            retry_=now+15min;return;
        }
    }
    if((success_&&now-*success_<24h)||(receipt_&&utc-*receipt_<86400.)) {
        if(!status_.starts_with("Applied "))status_="Daily limit · already adjusted";
        clear_notice();return;
    }
    const auto next=evidence.proposal(utc);
    if(!next||*next==0||*next< -4320||*next>4320) {
        clear_notice();status_="Waiting for FT4/FT8 agreement";return;
    }
    if(std::abs(*next)<1000) {
        clear_notice();status_=amount(*next)+" · below 1 s threshold";return;
    }
    // Count only intervals during which the notice can be seen. A long
    // suspension, hidden tab or material change cannot authorize a step.
    if(!proposed_||std::abs(*proposed_-*next)>100||(*proposed_>0)!=(*next>0)) {
        proposed_=next;notice_seconds_=0.;
    } else if(elapsed<=5.)notice_seconds_+=elapsed;
    if(notice_seconds_<wait_seconds) {
        status_=amount(*next)+" in "+std::to_string(int(std::ceil((wait_seconds-notice_seconds_)/60.)))+
            " min · cancel on Screensaver";
        return;
    }
    if(!safe) {
        status_=amount(*next)+" pending · waiting for radio";
        return;
    }
#if defined(__EMSCRIPTEN__) || defined(DATAPUMP_EXECUTION_FIBERS)
    status_="Automatic clock update unavailable";
#else
    // No received bytes or coordinates cross this boundary. The platform
    // adapter uses a monotonic reference to compensate for setup latency.
    cancel_=std::stop_source{};
    applying_=*next;
    status_="Applying "+amount(applying_);
    try {
        worker_=std::async(std::launch::async,[root,control,now,utc,delta=*next,stop=cancel_.get_token()] {
            if(control.check)control.check(stop);
            return SatelliteClockReceipt::apply(root,utc,delta,[&] {
                if(stop.stop_requested())throw std::runtime_error("Clock update cancelled");
                control.set(std::llround(utc*1.e6)+std::int64_t(delta)*1000,now,stop);
            });
        });
    } catch(const std::exception&) {
        retry_=now+15min;status_="Could not start clock update";
    }
#endif
}
} // namespace datapump::gui
