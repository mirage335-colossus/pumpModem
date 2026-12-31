#pragma once
#include "datapump/fast/session.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace datapump::fast::detail {
bool received_text_matches(const ReceivedFile&,std::string_view);

// Capture callbacks can arrive late. Estimate the ADC-to-steady-clock offset
// from the earliest arrival in two adjacent sample windows. Refresh UTC
// independently so changing the system clock is not mistaken for driver lag.
class CaptureClockAnchor {
public:
    double observe(std::size_t count,std::uint32_t rate,double utc_seconds,double steady_seconds) noexcept {
        past_frames_+=count;
        const auto window=(past_frames_-1)/(std::uint64_t{rate}*32);
        if(window!=window_) {
            previous_=window==window_+1?current_:unobserved;
            current_=unobserved;
            window_=window;
        }
        const auto origin=steady_seconds-static_cast<double>(past_frames_)/rate;
        current_=std::min(current_,origin);
        return (utc_seconds-steady_seconds)+std::min(previous_,current_);
    }

private:
    static constexpr double unobserved=std::numeric_limits<double>::infinity();
    std::uint64_t past_frames_=0,window_=0;
    double previous_=unobserved,current_=unobserved;
};

// A stop arriving during worker teardown cannot revoke a receive result that
// was already published after physical completion. Before that publication,
// stopping remains cancellation and cannot expose completed source bytes.
inline void finish_worker(Snapshot& out,bool stop_requested) {
    if(stop_requested)out.clock_correction.reset();
    out.cancelled=stop_requested&&!out.complete&&!out.playback_complete;
    if(out.cancelled) {
        out.complete=false;out.authenticated=false;out.file.reset();out.sent_file.reset();
        out.status=out.loopback_test?"Cable test cancelled; transfer incomplete":"Cancelled; transfer incomplete";
    }
    out.active=false;out.transmitting=false;out.listening=false;
}
}
