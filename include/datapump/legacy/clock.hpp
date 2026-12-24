#pragma once
#include "datapump/legacy/radio_time.hpp"
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <type_traits>

namespace datapump::legacy {
// Local audio metadata only. The gap to callback arrival is not the
// propagation delay or a calibration of the receiver's filters.
struct CaptureTiming {
    enum class Source : std::uint8_t { unknown,arrival,provider,extrapolated,uncertain };
    Source source=Source::unknown;
    std::int32_t callback_lag_us=0;
};
struct TimeFix {
    TimeSource source=TimeSource::unknown;
    // UTC at the specified steady-clock observation, already corrected for
    // decoder delay. The capture owner supplies the observation timestamp.
    std::int64_t utc_ms=0;
    std::chrono::steady_clock::time_point observed{};
    // Historical files may be inspected, but cannot authorize a clock write.
    bool live=false;
    // -1 means that the complete receive-path uncertainty is unknown.
    double uncertainty_ms=-1;
    CaptureTiming timing{};
};
static_assert(std::is_trivially_copyable_v<TimeFix> && sizeof(TimeFix)<=64);
struct ClockAccess {
    std::function<std::int64_t()> system_ms;
    std::function<std::chrono::steady_clock::time_point()> steady_now;
    // An immediate fake or native write. Empty unless provided explicitly.
    // GUI platform services use the dated Setter interface below instead.
    std::function<void(std::int64_t)> set_system_ms;
};
// An operator-visible live correction paired with the local wall and
// monotonic clocks at observation. Positive values advance the local clock.
// The producer must exclude historical and unvalidated observations.
struct TimeCorrection {
    std::int64_t delta_us=0;
    std::chrono::steady_clock::time_point observed{};
    std::int64_t wall_us=0;
    // Compare bounded local observations at one instant, even if the wall
    // moved relative to the steady clock since the older observation.
    std::int64_t offset_at(const TimeCorrection& at) const noexcept {
        using namespace std::chrono;
        const auto elapsed=round<microseconds>(at.observed.time_since_epoch())-
                           round<microseconds>(observed.time_since_epoch());
        return delta_us+(wall_us-at.wall_us)+elapsed.count();
    }
};
static_assert(std::is_trivially_copyable_v<TimeCorrection>);
// GUI-owned state. Receiving or holding time never invokes the setter.
class ClockReview {
public:
    using Clock=std::chrono::steady_clock;
    using Setter=std::function<void(std::int64_t target_utc_microseconds,
        Clock::time_point target_at,std::stop_token)>;
    static constexpr auto maximum_age=std::chrono::hours(1);
    static constexpr std::int64_t clock_step_tolerance_ms=50;
    ClockReview();
    explicit ClockReview(ClockAccess access);
    explicit ClockReview(Setter setter);
    ClockReview(ClockAccess access,Setter setter);
    void receive(TimeFix);
    void invalidate_latest();
    std::string preview(std::string_view activity={}) const;
    bool has_reading() const {return held_||average_||latest_;}
    bool can_hold() const;
    void hold();
    // Snapshot the arithmetic mean of explicitly selected live corrections.
    // This never sets the clock. Each entry's age and wall continuity are
    // checked again before a write.
    void hold_average(std::span<const TimeCorrection>);
    bool held() const {return held_.has_value()||average_.has_value();}
    void release();
    bool can_sync() const;
    // Explicit user action only. Rechecks freshness and the host clock before
    // writing. Invoking the setter consumes this hold, including on an error
    // because a platform service can fail after applying the clock update.
    void sync(std::stop_token stop={});
    // A worker receives only the held observation and local clock controls.
    ClockReview copy_for_sync() const;
    // Merge an asynchronous attempt's outcome without replacing observations
    // received while that attempt was running. The held identity must match.
    void finish_sync(const ClockReview& attempt);
private:
    struct Reading {Clock::time_point steady;std::int64_t wall;long double spread_ms;};
    enum class Rejection {none,source,calendar,uncertainty,future,stale,wall,projection,clock};
    static const char* rejection_text(Rejection);
    Rejection validate(const TimeFix&,const Reading&) const;
    Reading now() const;
    std::string problem(const TimeFix&,const Reading&) const;
    std::string sync_problem(const Reading&) const;
    std::string average_problem(const Reading&) const;
    struct Average {
        std::int64_t delta_us=0, target_us=0;
        unsigned count=0;
        Clock::time_point oldest{};
    };
    ClockAccess access_;
    Setter setter_;
    std::optional<TimeFix> latest_,held_;
    std::optional<Average> average_;
    std::optional<Reading> held_at_;
    Rejection rejected_=Rejection::none;
    bool applied_=false,write_started_=false;
    std::string status_;
};
}
