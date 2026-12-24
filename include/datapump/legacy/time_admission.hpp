#pragma once
#include "datapump/legacy/clock.hpp"
#include "datapump/legacy/frequencies.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace datapump::legacy::detail {
// The USB dial is 1 kHz below the advertised RF. Search only the selected
// outlet's 20 ppm excursion with room for several Hz of tuning/path error.
constexpr int wwv_search_limit(unsigned rf_hz) noexcept {
    switch(rf_hz) {
    case 2500000:case 5000000:case 10000000:case 15000000:case 20000000:case 25000000:
        return int(rf_hz/50000)+5;
    default:return 0;
    }
}

// Only a deliberately selected Time preset enables the radio time decoders.
// An arbitrary dial frequency or a general discovery request is insufficient.
constexpr bool time_preset_enabled(TimePreset preset) noexcept {
    using P=TimePreset;
    switch(preset) {
    case P::wwv:case P::wwv_usb:case P::hla:case P::mikes:case P::lf60:
    case P::jjy:case P::dcf:case P::bpc:case P::als:case P::pcsk:
    case P::rbu:case P::bpl:case P::bpm:case P::lol:case P::rwm:case P::vlf:
        return true;
    default:return false;
    }
}
constexpr bool source_allowed(TimePreset preset,TimeSource source) noexcept {
    using P=TimePreset;
    using S=TimeSource;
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

// Smooth only the capture timestamps of already admitted observations.
// Project a short series to the latest UTC edge, allowing slow sample-clock
// skew. A new source, skipped minute, discontinuity or replay starts over.
// This cannot create a fix, change its UTC, or improve its trust level.
class TimeAlignment {
    std::array<TimeFix,9> history_{};
    unsigned count_=0;
public:
    TimeFix refine(TimeFix fix) noexcept {
        using namespace std::chrono;
        if(!fix.live||!valid_radio_frame(fix.source,fix.utc_ms)) {
            count_=0;
            return fix;
        }
        if(count_) {
            const auto& last=history_[count_-1];
            const auto step=fix.utc_ms-last.utc_ms;
            if(last.source!=fix.source||step<=0||step>60000||fix.observed<=last.observed||
               std::abs(duration<double,std::milli>(fix.observed.time_since_epoch()).count()-
                        duration<double,std::milli>(last.observed.time_since_epoch()).count()-step)>50.)
                count_=0;
        }
        if(count_==history_.size()) {
            std::move(history_.begin()+1,history_.end(),history_.begin());
            --count_;
        }
        history_[count_++]=fix;
        if(count_<3)return fix;
        // Median pairwise slope, then median intercept. A delayed audio
        // callback need not move the proposed time by the same amount.
        std::array<double,9> t{},delta{};
        std::array<double,36> slopes{};
        unsigned n=0;
        for(unsigned i=0;i<count_;++i) {
            t[i]=double(history_[i].utc_ms-fix.utc_ms);
            delta[i]=duration<double,std::milli>(history_[i].observed-fix.observed).count()-t[i];
            for(unsigned j=0;j<i;++j)slopes[n++]=(delta[i]-delta[j])/(t[i]-t[j]);
        }
        const auto median=[](auto& values,unsigned size) {
            std::sort(values.begin(),values.begin()+size);
            return .5*(values[size/2]+values[(size-1)/2]);
        };
        const double slope=median(slopes,n);
        if(std::abs(slope)>.0005)return fix;
        for(unsigned i=0;i<count_;++i)delta[i]-=t[i]*slope;
        const auto shift=median(delta,count_);
        if(std::abs(shift)<=25.&&fix.observed>steady_clock::time_point::min()+seconds(1)&&
           fix.observed<steady_clock::time_point::max()-seconds(1))
            fix.observed+=duration_cast<steady_clock::duration>(duration<double,std::milli>(shift));
        return fix;
    }
};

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
