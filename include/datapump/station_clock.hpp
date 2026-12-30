#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>

namespace datapump::station_clock {
// Receiver and slot scheduler share the active sample timeline. Timeouts
// and operating-system clock administration always use their own clocks.
struct Source {
    virtual ~Source() = default;
    virtual double utc() const noexcept = 0;
    virtual std::uint64_t epoch() const noexcept = 0;
};
inline std::atomic<std::shared_ptr<Source>> station;
inline auto endpoint() noexcept {return station.load();}
inline double utc_now() noexcept {
    if(auto e=endpoint())return e->utc();
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
inline auto now() noexcept {
    using namespace std::chrono;
    if(auto e=endpoint())return system_clock::time_point(duration_cast<system_clock::duration>(duration<double>(e->utc())));
    return system_clock::now();
}
}
