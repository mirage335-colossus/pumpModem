#pragma once
#include "datapump/execution_resources.hpp"
#include "datapump/virtual_radio/diagnostics.hpp"
#include "datapump/virtual_radio/frame.hpp"
#include "datapump/virtual_radio/speaker.hpp"

#include <array>
#include <chrono>
#include <mutex>
#include <optional>

namespace datapump::virtual_radio {

class DiagnosticLog {
    using Clock=std::chrono::steady_clock;
    struct Entry {
        Diagnostic event{};
        std::uint64_t epoch{};
        unsigned rate{};
        double wall{},cpu{};
    };
    static constexpr unsigned capacity=512;
    std::mutex lock;
    std::array<Entry,capacity> recent{};
    std::uint64_t written=0;
    std::uint64_t origin_epoch=0;
    double origin_utc=0;
    Clock::time_point start=Clock::now();
    const std::optional<double> cpu_start=execution::process_cpu_seconds();
    bool closed=false;
public:
    void append(Diagnostic,double utc,std::uint64_t epoch,unsigned rate);
    std::string report(bool guest,double utc,std::uint64_t epoch,unsigned rate,
                       const Radio&,double sample_ppm,double rf_ppm,
                       std::optional<Speaker::Stats> monitor,bool monitor_failed);
    void clear();
};
}
