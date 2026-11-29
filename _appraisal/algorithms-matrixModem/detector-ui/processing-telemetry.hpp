#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>

namespace matrix_detector_mockup {

enum class ProcessingStage { Waveform, Helper, Filter, Transform, WordSearch, Fine, Readout, Count };

inline constexpr auto processing_stage_count = static_cast<std::size_t>(ProcessingStage::Count);

struct ProcessingRow {
    std::uint64_t assignments{};
    std::uint64_t work_units{};
    double total_seconds{};
    double last_seconds{};
};

struct ProcessingSnapshot {
    std::array<ProcessingRow, processing_stage_count> rows{};
    std::optional<ProcessingStage> active;
    double active_seconds{};
    double elapsed_seconds{};
    std::optional<double> process_cpu_seconds;
    std::optional<double> cpu_capacity;
    bool finished{};
};

// One simulation job owns the writer. Readers may take bounded copies while
// it runs. Timing is in the compute clock domain and freezes at finish().
class ProcessingTelemetry {
public:
    ProcessingTelemetry();
    ProcessingSnapshot snapshot() const;
    void finish();

private:
    friend class ProcessingAssignment;
    using Clock = std::chrono::steady_clock;

    bool begin(ProcessingStage stage);
    void end(std::uint64_t work_units);
    std::optional<double> elapsed_cpu_seconds() const;

    mutable std::mutex mutex_;
    Clock::time_point started_;
    Clock::time_point active_started_;
    std::optional<double> initial_process_cpu_;
    ProcessingSnapshot state_;
};

// Record one serial assignment. A null sink allows the same receiver code to
// run without instrumentation. The job must outlive its active assignment.
class ProcessingAssignment {
public:
    ProcessingAssignment(ProcessingTelemetry* telemetry, ProcessingStage stage, std::uint64_t work_units = 1);
    ~ProcessingAssignment();
    ProcessingAssignment(const ProcessingAssignment&) = delete;
    ProcessingAssignment& operator=(const ProcessingAssignment&) = delete;

private:
    ProcessingTelemetry* telemetry_;
    std::uint64_t work_units_;
};

} // namespace matrix_detector_mockup
