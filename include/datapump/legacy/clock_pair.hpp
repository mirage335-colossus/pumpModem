#pragma once
#include "datapump/station_clock.hpp"
#include <chrono>

namespace datapump::legacy::detail {
// Associate a wall reading with the midpoint of two nearby steady reads.
// A preemption between clocks must not masquerade as audio latency.
template<class Wall> struct ClockPair {
    std::chrono::steady_clock::time_point steady;
    Wall wall;
    std::chrono::steady_clock::duration span;
    bool reliable;
};
inline auto clock_pair(const auto& steady,const auto& wall) {
    using namespace std::chrono;
    ClockPair<decltype(wall())> result{};
    for(unsigned i=0;i<3;++i) {
        const auto start=steady();
        const auto utc=wall();
        const auto end=steady();
        result={start+(end-start)/2,utc,end-start,end>=start&&end-start<=milliseconds(2)};
        if(result.reliable)break;
    }
    return result;
}
inline auto clock_pair() {
    using namespace std::chrono;
    if(auto source=station_clock::endpoint()) {
        // Legacy dates successive buffers by subtracting their steady points.
        // Both coordinates must advance at the sample rate, including at 6×.
        const auto elapsed=duration<double>(source->utc());
        return ClockPair<system_clock::time_point>{
            steady_clock::time_point(duration_cast<steady_clock::duration>(elapsed)),
            system_clock::time_point(duration_cast<system_clock::duration>(elapsed)),{},true};
    }
    return clock_pair(steady_clock::now,system_clock::now);
}
}
