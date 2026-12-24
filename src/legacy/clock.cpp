#include "datapump/legacy/clock.hpp"
#include "datapump/legacy/clock_pair.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <utility>
#include <vector>

namespace datapump::legacy {
namespace {
// 9999-12-31T23:59:59.999Z. A finite calendar range prevents arithmetic or
// platform conversion overflow without restricting the size of a correction.
constexpr std::int64_t last_utc_ms=253402300799999LL;
constexpr std::int64_t last_utc_us=last_utc_ms*1000+999;
std::string received_utc(std::int64_t utc_ms) {
    using namespace std::chrono;
    const sys_seconds time{seconds{utc_ms/1000}};
    const auto day=floor<days>(time);
    const year_month_day date{day};
    const hh_mm_ss tod{time-day};
    char text[32];
    std::snprintf(text,sizeof text,"%04d-%02u-%02u %02u:%02u:%02u UTC",int(date.year()),
        unsigned(date.month()),unsigned(date.day()),unsigned(tod.hours().count()),
        unsigned(tod.minutes().count()),unsigned(tod.seconds().count()));
    return text;
}
long double milliseconds(ClockReview::Clock::time_point value) {
    return std::chrono::duration<long double,std::milli>(value.time_since_epoch()).count();
}
long double elapsed_ms(ClockReview::Clock::time_point newer,ClockReview::Clock::time_point older) {
    return milliseconds(newer)-milliseconds(older);
}
long double elapsed_us(ClockReview::Clock::time_point newer,ClockReview::Clock::time_point older) {
    using namespace std::chrono;
    return duration<long double,std::micro>(newer.time_since_epoch()).count()-
           duration<long double,std::micro>(older.time_since_epoch()).count();
}
std::int64_t project_us(std::int64_t target,ClockReview::Clock::time_point at,
                        ClockReview::Clock::time_point origin) {
    const auto elapsed=elapsed_us(at,origin);
    const auto result=static_cast<long double>(target)+elapsed;
    if(!std::isfinite(result)||elapsed<0||result<0||result>last_utc_us)
        throw std::runtime_error("Projected time exceeds the supported calendar range");
    return static_cast<std::int64_t>(std::llround(result));
}
std::int64_t projected(const TimeFix& fix,ClockReview::Clock::time_point at) {
    const long double result=fix.utc_ms+elapsed_ms(at,fix.observed);
    if(!std::isfinite(result)||result<0||result>last_utc_ms)
        throw std::runtime_error("Received time is outside the supported calendar range");
    return static_cast<std::int64_t>(std::llround(result));
}
ClockAccess platform_access() {
    ClockAccess access;
    access.system_ms=[] {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    };
    access.steady_now=[] {return ClockReview::Clock::now();};
    return access;
}
std::string shorten(std::string text,std::size_t size) {
    if(text.size()>size) {text.resize(size-3);text+="...";}
    return text;
}
std::vector<std::string> banner_lines(std::string_view text) {
    std::string printable;
    printable.reserve(text.size());
    for(unsigned char c:text)printable+=c>=32&&c<127?static_cast<char>(c):' ';
    text=printable;
    std::vector<std::string> lines;
    while(!text.empty()&&lines.size()<2) {
        const auto count=std::min<std::size_t>(68,text.size());
        auto boundary=text.find_last_of(" \n",count);
        if(text.size()<=68)boundary=text.size();
        else if(boundary==std::string_view::npos||boundary<20)boundary=count;
        lines.emplace_back(text.substr(0,boundary));
        text.remove_prefix(boundary);
        while(!text.empty()&&(text.front()==' '||text.front()=='\n'))text.remove_prefix(1);
    }
    if(!text.empty())lines.back()=shorten(lines.back()+"...",68);
    return lines;
}
}
ClockReview::ClockReview():ClockReview(platform_access()) {}
ClockReview::ClockReview(ClockAccess access):access_(std::move(access)) {
    if(!access_.system_ms||!access_.steady_now)
        throw std::invalid_argument("Clock review requires wall and steady clock readers");
    if(access_.set_system_ms) {
        const auto write=access_.set_system_ms;
        const auto steady=access_.steady_now;
        setter_=[write,steady](std::int64_t utc_us,Clock::time_point at,std::stop_token stop) {
            if(stop.stop_requested())throw std::runtime_error("System clock synchronization cancelled");
            const auto elapsed=elapsed_ms(steady(),at);
            if(elapsed<0||elapsed>std::chrono::duration<long double,std::milli>(maximum_age).count())
                throw std::runtime_error("Clock write has an invalid steady-clock reference");
            const auto target=static_cast<long double>(utc_us)/1000+elapsed;
            if(target<0||target>last_utc_ms)throw std::runtime_error("Clock write exceeds the supported calendar range");
            write(static_cast<std::int64_t>(std::llround(target)));
        };
    }
}
ClockReview::ClockReview(Setter setter):ClockReview(platform_access(),std::move(setter)) {}
ClockReview::ClockReview(ClockAccess access,Setter setter):ClockReview(std::move(access)) {setter_=std::move(setter);}
ClockReview::Reading ClockReview::now() const {
    const auto pair=detail::clock_pair(access_.steady_now,access_.system_ms);
    if(!pair.reliable)
        throw std::runtime_error("Clock reading was delayed. Review the correction again");
    return {pair.steady,pair.wall,std::chrono::duration<long double,std::milli>(pair.span).count()/2};
}
const char* ClockReview::rejection_text(Rejection issue) {
    switch(issue) {
    case Rejection::none:return "";
    case Rejection::source:return "Time signal source is invalid";
    case Rejection::calendar:return "Received time is outside the supported calendar range";
    case Rejection::uncertainty:return "Time signal uncertainty is invalid";
    case Rejection::future:return "Time observation has a future steady-clock reference";
    case Rejection::stale:return "Time observation is more than one hour old";
    case Rejection::wall:return "System clock is outside the supported calendar range";
    case Rejection::projection:return "Projected time exceeds the supported calendar range";
    case Rejection::clock:return "Clock reading is unavailable";
    }
    return "Time observation is invalid";
}
ClockReview::Rejection ClockReview::validate(const TimeFix& fix,const Reading& reading) const {
    if(time_source_name(fix.source).empty())return Rejection::source;
    if(!valid_radio_epoch(fix.source,fix.utc_ms))return Rejection::calendar;
    if(!std::isfinite(fix.uncertainty_ms)||
       (fix.uncertainty_ms!=-1&&(fix.uncertainty_ms<0||fix.uncertainty_ms>3600000)))
        return Rejection::uncertainty;
    const auto age=elapsed_ms(reading.steady,fix.observed);
    if(age<0)return Rejection::future;
    if(age>std::chrono::duration<long double,std::milli>(maximum_age).count())
        return Rejection::stale;
    if(reading.wall<0||reading.wall>last_utc_ms)return Rejection::wall;
    if(static_cast<long double>(fix.utc_ms)+age>last_utc_ms)return Rejection::projection;
    return Rejection::none;
}
std::string ClockReview::problem(const TimeFix& fix,const Reading& reading) const {
    return rejection_text(validate(fix,reading));
}
void ClockReview::receive(TimeFix fix) {
    // Reject immediately. Keep only a local reason code after a bad frame.
    try {rejected_=validate(fix,now());}
    catch(...) {rejected_=Rejection::clock;}
    if(rejected_==Rejection::none)latest_=fix;
    else latest_.reset();
    if(!held())status_.clear();
}
void ClockReview::invalidate_latest() {latest_.reset();rejected_=Rejection::none;if(!held())status_.clear();}
bool ClockReview::can_hold() const {
    if(!latest_)return false;
    try {return problem(*latest_,now()).empty();}catch(...) {return false;}
}
void ClockReview::hold() {
    if(!latest_)throw std::runtime_error(rejected_==Rejection::none?
        "No decoded time is available to hold":rejection_text(rejected_));
    const auto reading=now();
    if(const auto issue=problem(*latest_,reading);!issue.empty())throw std::runtime_error(issue);
    held_=latest_;average_.reset();held_at_=reading;applied_=write_started_=false;status_.clear();
}
void ClockReview::hold_average(std::span<const TimeCorrection> entries) {
    if(entries.empty()||entries.size()>16)
        throw std::runtime_error("Select 1 to 16 live corrections to average");
    const auto reading=now();
    if(reading.wall<0||reading.wall>last_utc_ms)
        throw std::runtime_error("System clock is outside the supported calendar range");
    const TimeCorrection reference{0,reading.steady,reading.wall*1000};
    std::int64_t sum=0;
    auto oldest=reading.steady;
    for(const auto& entry:entries) {
        const auto age=elapsed_us(reading.steady,entry.observed);
        if(age<0)throw std::runtime_error("Time observation has a future steady-clock reference");
        if(age>std::chrono::duration<long double,std::micro>(maximum_age).count())
            throw std::runtime_error("Time observation is more than one hour old");
        // Bound each operand before adding. Sixteen values of this size fit
        // in int64_t, as do the individual wall and correction sums.
        if(entry.wall_us<0||entry.wall_us>last_utc_us||
           entry.delta_us < -last_utc_us||entry.delta_us>last_utc_us||
           entry.wall_us+entry.delta_us<0||entry.wall_us+entry.delta_us>last_utc_us||
           static_cast<long double>(entry.wall_us+entry.delta_us)+age>last_utc_us)
            throw std::runtime_error("Projected time exceeds the supported calendar range");
        const auto wall_change=static_cast<long double>(reading.wall)*1000-entry.wall_us;
        if(std::abs(wall_change-age)>clock_step_tolerance_ms*1000+reading.spread_ms*1000+1000)
            throw std::runtime_error("System clock changed before Hold. Select fresh corrections");
        // Fold only the remaining correction into the mean. Reapplying
        // the original delta would duplicate any intervening clock step.
        sum+=entry.offset_at(reference);
        oldest=std::min(oldest,entry.observed);
    }
    const auto count=static_cast<std::int64_t>(entries.size());
    // Round once to the nearest microsecond, with ties away from zero.
    auto mean=sum/count;
    const auto remainder=sum%count;
    if(std::abs(remainder)*2>=count)mean+=remainder<0?-1:1;
    const auto target=reading.wall*1000+mean;
    if(target<0||target>last_utc_us)
        throw std::runtime_error("Projected time exceeds the supported calendar range");
    average_=Average{mean,target,static_cast<unsigned>(count),oldest};
    held_.reset();held_at_=reading;applied_=write_started_=false;status_.clear();
}
void ClockReview::release() {held_.reset();average_.reset();held_at_.reset();applied_=write_started_=false;status_.clear();}
std::string ClockReview::average_problem(const Reading& reading) const {
    if(!average_||!held_at_)return "Hold selected corrections before syncing";
    const auto age=elapsed_us(reading.steady,average_->oldest);
    if(age<0)return "Time observation has a future steady-clock reference";
    if(age>std::chrono::duration<long double,std::micro>(maximum_age).count())
        return "Time observation is more than one hour old";
    try {project_us(average_->target_us,reading.steady,held_at_->steady);}
    catch(const std::exception& error) {return error.what();}
    return {};
}
std::string ClockReview::sync_problem(const Reading& reading) const {
    if(!held()||!held_at_)return "Hold a decoded time before syncing";
    if(applied_)return "This held time has already been applied. Hold again to review another adjustment";
    if(write_started_)return "Clock application was attempted. Hold again to retry";
    if(average_) {
        if(const auto issue=average_problem(reading);!issue.empty())return issue;
    } else {
        if(const auto issue=problem(*held_,reading);!issue.empty())return issue;
        if(!held_->live)return "Historical time can be inspected but cannot set the system clock";
    }
    if(!setter_)return "System clock synchronization is unavailable on this platform";
    const auto steady_delta=elapsed_ms(reading.steady,held_at_->steady);
    const auto wall_delta=static_cast<long double>(reading.wall)-held_at_->wall;
    if(steady_delta<0||std::abs(wall_delta-steady_delta)>
       clock_step_tolerance_ms+reading.spread_ms+held_at_->spread_ms)
        return "System clock changed after Hold. Hold again to review the new correction";
    return {};
}
bool ClockReview::can_sync() const {
    try {return sync_problem(now()).empty();}catch(...) {return false;}
}
std::string ClockReview::preview(std::string_view activity) const {
    if(average_) {
        try {
            const auto reading=now();
            if(const auto issue=average_problem(reading);!issue.empty())return issue;
            std::string banner(activity);
            if(banner.empty()&&!write_started_)banner=sync_problem(reading);
            if(banner.empty())banner=status_;
            auto lines=banner_lines(banner);
            const auto target=project_us(average_->target_us,reading.steady,held_at_->steady);
            const auto correction=static_cast<long double>(target)-static_cast<long double>(reading.wall)*1000;
            char label[96];
            std::snprintf(label,sizeof label,"%+.3f ms | mean of %u | %s",
                static_cast<double>(correction/1000),average_->count,applied_?"applied":"held");
            lines.emplace_back(label);
            lines.emplace_back("UNCALIBRATED receive path");
            std::string result;
            for(const auto& line:lines) {if(!result.empty())result+='\n';result+=shorten(line,68);}
            return result;
        }catch(const std::exception& error) {return error.what();}
    }
    const auto& fix=held_?held_:latest_;
    if(!fix)return rejected_==Rejection::none?"Waiting for a valid time signal":rejection_text(rejected_);
    try {
        const auto reading=now();
        if(const auto issue=problem(*fix,reading);!issue.empty())return issue;
        const auto target=projected(*fix,reading.steady);
        const auto correction=target-reading.wall;
        const auto age=static_cast<std::int64_t>(elapsed_ms(reading.steady,fix->observed)/1000);
        std::string banner(activity);
        if(banner.empty()&&held_&&!write_started_)banner=sync_problem(reading);
        if(banner.empty()&&!status_.empty())banner=status_;
        if(banner.empty()&&held_)banner=sync_problem(reading);
        if(activity.empty()&&write_started_&&!applied_&&!status_.empty())banner+=". Hold again to retry";
        auto lines=banner_lines(banner);
        lines.push_back((correction>=0?"+":"")+std::to_string(correction)+" ms | "+std::string(time_source_name(fix->source))+
            (held_?(applied_?" | applied":" | held"):" | latest"));
        const auto age_text="Age "+std::to_string(age)+" s"+(fix->live?" | paced input":" | historical input");
        const auto uncertainty=fix->uncertainty_ms<0?std::string("UNCALIBRATED receive path"):
            "Stated uncertainty +/-"+std::to_string(static_cast<std::uint64_t>(std::ceil(fix->uncertainty_ms)))+" ms";
        if(lines.size()<3) {lines.push_back(age_text+" | RX "+received_utc(fix->utc_ms));lines.push_back(uncertainty);}
        else lines.push_back(age_text+" | "+uncertainty);
        std::string text;
        for(const auto& line:lines) {if(!text.empty())text+='\n';text+=shorten(line,68);}
        return text;
    }catch(const std::exception& error) {
        std::string text;
        for(const auto& line:banner_lines(error.what())) {if(!text.empty())text+='\n';text+=line;}
        return text;
    }
}
ClockReview ClockReview::copy_for_sync() const {
    ClockReview copy=*this;
    copy.latest_.reset();
    copy.rejected_=Rejection::none;
    copy.status_.clear();
    return copy;
}
void ClockReview::sync(std::stop_token stop) {
    try {
        auto reading=now();
        if(stop.stop_requested())throw std::runtime_error("System clock synchronization cancelled");
        if(const auto issue=sync_problem(reading);!issue.empty())throw std::runtime_error(issue);
        const auto target=average_?project_us(average_->target_us,reading.steady,held_at_->steady):
                                   projected(*held_,reading.steady)*1000;
        write_started_=true;
        setter_(target,reading.steady,stop);
        // A successful setter has already affected global state. Consume this
        // hold even if independent readback cannot confirm the requested value.
        applied_=true;
        reading=now();
        const auto expected=average_?static_cast<long double>(
            project_us(average_->target_us,reading.steady,held_at_->steady))/1000:
            static_cast<long double>(projected(*held_,reading.steady));
        if(std::abs(static_cast<long double>(reading.wall)-expected)>
           clock_step_tolerance_ms+reading.spread_ms)
            throw std::runtime_error("System clock was updated, but readback differs from the requested time by more than 50 ms");
        status_="System clock synchronized from the held time";
    }catch(const std::exception& error) {status_=error.what();throw;}
    catch(...) {status_="System clock service failed";throw std::runtime_error(status_);}
}
void ClockReview::finish_sync(const ClockReview& attempt) {
    if(average_||attempt.average_) {
        if(!average_||!attempt.average_||!held_at_||!attempt.held_at_||
           average_->target_us!=attempt.average_->target_us||
           average_->delta_us!=attempt.average_->delta_us||
           average_->count!=attempt.average_->count||average_->oldest!=attempt.average_->oldest||
           held_at_->steady!=attempt.held_at_->steady||held_at_->wall!=attempt.held_at_->wall)
            throw std::runtime_error("Clock application result no longer matches the held average");
    } else if(!held_||!attempt.held_||held_->source!=attempt.held_->source||
       held_->utc_ms!=attempt.held_->utc_ms||held_->observed!=attempt.held_->observed||
       held_->live!=attempt.held_->live||held_->uncertainty_ms!=attempt.held_->uncertainty_ms)
        throw std::runtime_error("Clock application result no longer matches the held time");
    applied_=attempt.applied_;write_started_=attempt.write_started_;status_=attempt.status_;
}
}
