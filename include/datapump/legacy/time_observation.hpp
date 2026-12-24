#pragma once
#include "datapump/legacy/bpl.hpp"
#include "datapump/legacy/time_calibration.hpp"
#include "datapump/legacy/lf_time.hpp"
#include "datapump/legacy/ticks.hpp"
#include "datapump/legacy/wwvb_extended.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>
#include <variant>

namespace datapump::legacy {
// Display evidence only. Even a validated clock produces only a time of day
// here. No date, capture timestamp, live flag, text or ownership handle.
struct TimeOfDay {
    TimeSource source{};
    std::uint32_t seconds=0;
};
struct HlaObservation {
    std::uint16_t day=0;
    std::uint8_t hour=0,minute=0;
};
enum class TimeIndicator : std::uint8_t {
    searching,silent,wwvb_pending,code_markers,ambiguous_wwv,ambiguous_dcf
};
using TimeEvidence=std::variant<TimeIndicator,LfProgress,TickObservation,
    WwvbExtendedObservation,BplObservation,HlaObservation,TimeOfDay>;
struct TimeNotice {
    std::uint16_t hz=0;
    TimeEvidence evidence{};
};
struct TimeProgress {
    std::uint64_t seconds=0;
    TimeNotice notice{};
    detail::CarrierReading carrier{}; // zero seconds = no coherent estimate
    std::optional<std::int32_t> sample_ppb{};
    // Conservative diagnostic envelope in ppb for the sample-clock estimate.
    // Zero means unavailable. UINT16_MAX means the bound exceeded this wire
    // representation. This is a residual-based screen, not calibration metrology.
    std::uint16_t sample_uncertainty_ppb=0;
    // Initial half-second screen. This flag is never a timing reference.
    std::optional<bool> activity{};
    std::uint8_t line_seconds=0; // at most 16 one-second support intervals
    bool live:1=false;
    bool modulation:1=false; // Repeated pulse envelope, for scan scheduling only.
    bool tone_scale:1=false; // 10–12 s standard tone instead of the long code fit.
    bool spacing_variable:1=false; // Differential phase swings, never a correction.
    bool line_variable:1=false; // Measured RF variation exceeds the joint fit tolerance.
    // A fading WWV line can independently check the direction and scale
    // of a proposed RF shift. Never reinterpret it as a phase lock.
    std::int16_t line_millihz=0;
    std::uint16_t line_error_millihz=0; // zero = absent
    // Add this integer translation to both the carrier and line residuals.
    // It is zero unless wide WWV USB acquisition was explicitly requested.
    std::int16_t coarse_hz=0;
};
static_assert(std::is_trivially_copyable_v<TimeNotice> && sizeof(TimeNotice)<=32);
static_assert(std::is_trivially_copyable_v<TimeProgress> && sizeof(TimeProgress)<=64);

// Keep at most the last sixteen display observations between polls, across
// all capture segments. These never enter the chat queue or clock review.
class TimeLog {
public:
    static constexpr std::size_t capacity=16;
    void push(TimeNotice value) noexcept {
        if(size_==capacity) {
            for(std::size_t i=1;i<capacity;++i)entries_[i-1]=entries_[i];
            --size_;
        }
        entries_[size_++]=value;
    }
    std::span<const TimeNotice> entries() const noexcept {return {entries_.data(),size_};}
    void clear() noexcept {size_=0;}
private:
    std::array<TimeNotice,capacity> entries_{};
    std::size_t size_=0;
};
static_assert(std::is_trivially_copyable_v<TimeLog> && sizeof(TimeLog)<=528);
}
