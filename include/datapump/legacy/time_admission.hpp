#pragma once
#include "datapump/legacy/clock.hpp"
#include "datapump/legacy/frequencies.hpp"
#include <cmath>

namespace datapump::legacy::detail {
constexpr bool source_allowed(TimePreset preset,TimeSource source) noexcept {
    using P=TimePreset;
    using S=TimeSource;
    if(preset==P::automatic||preset==P::ambiguous_dcf) {
        // General discovery never enables the extra preset-only receivers.
        switch(source) {
        case S::dcf_am:return preset!=P::ambiguous_dcf;
        case S::wwv:case S::wwvb_am:case S::msf:case S::jjy:
        case S::bpc:case S::als:case S::rbu:case S::pcsk:return true;
        default:return false;
        }
    }
    switch(preset) {
    case P::wwv:case P::wwv_usb:return source==S::wwv;
    case P::lf60:return source==S::wwvb_am||source==S::wwvb_pm||source==S::msf||source==S::jjy;
    case P::jjy:return source==S::jjy;
    case P::dcf:return source==S::dcf_am||source==S::dcf_pm;
    case P::mikes:return source==S::mikes;
    case P::bpc:return source==S::bpc;
    case P::als:return source==S::als;
    case P::rbu:return source==S::rbu;
    case P::pcsk:return source==S::pcsk;
    default:return false;
    }
}

// The decoder controls only its ID, whole-second UTC and the measured edge.
// Timestamp, pacing and maximum processed sample are owned by the capture.
struct TimeCapture {
    std::chrono::steady_clock::time_point end{};
    double seconds=0;
    std::uint64_t processed=0;
    bool live=false;
    std::optional<TimeFix> accept(TimePreset preset,TimeSource source,
        std::int64_t utc,std::uint64_t index) const noexcept {
        if(!source_allowed(preset,source)||!valid_radio_frame(source,utc)||
           !processed||index>processed||!std::isfinite(seconds)||seconds<0)return {};
        const double delay=seconds-static_cast<double>(index)/sample_rate;
        // A full minute can elapse between the reported edge and the last
        // pulse. Bound the conversion before forming a native duration.
        if(delay<0||delay>std::chrono::duration<double>(ClockReview::maximum_age).count())return {};
        using Clock=std::chrono::steady_clock;
        const auto age=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(delay));
        if(end<Clock::time_point::min()+age)return {};
        return TimeFix{source,utc,end-age,live};
    }
};
}
