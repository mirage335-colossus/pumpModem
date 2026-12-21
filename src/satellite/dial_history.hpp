#pragma once

#include "datapump/satellite/monitor.hpp"
#include "datapump/satellite/relay_tracking.hpp"

#include <algorithm>
#include <deque>

namespace datapump::satellite::detail {

// Each segment starts at a known physical dial and a continuous virtual
// frequency. Closed windows and unacknowledged retunes discard the history.
struct Dial {
    double utc, hz, virtual_hz, virtual_rate;
};
inline double virtual_at(const Dial& d,double utc) {
    return d.virtual_hz+d.virtual_rate*(utc-d.utc);
}

// A late decode belongs to the dial at its measured midpoint, even if the
// USB radio has since stepped or reversed its tuning direction.
inline std::optional<Reception> associate(const std::deque<Dial>& history,std::size_t mode,
                                          const Detection& event,double audio_end,bool automatic) {
    const auto at=[&](double t) {
        return std::find_if(history.rbegin(),history.rend(),[&](const Dial& d){return d.utc<=t;});
    };
    const auto mid=at(event.utc);
    if(mid==history.rend())return {};
    Reception result{mode,mid->hz,event};
    result.detection.audio_hz+=virtual_at(*mid,event.utc)-mid->hz;
    if(automatic&&event.track&&event.kind!=Detection::power) {
        const auto h=RelayTracking::half_interval(event.kind);
        const auto left=at(event.utc-h),right=at(event.utc+h);
        if(left!=history.rend()&&right!=history.rend()&&event.utc+h<=audio_end)
            result.virtual_rate_hz_s=(virtual_at(*right,event.utc+h)-virtual_at(*left,event.utc-h))/(2*h);
    }
    return result;
}
}
