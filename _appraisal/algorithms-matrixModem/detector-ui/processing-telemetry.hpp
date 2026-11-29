#pragma once

#include "word-search.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

namespace matrix_detector_mockup {

enum class ProcessingStage { Waveform, Helper, Filter, Transform, WordSearch, WordSearchGpu, Fine, Readout, Count };

inline constexpr auto processing_stage_count = static_cast<std::size_t>(ProcessingStage::Count);

struct ProcessingRow {
    std::uint64_t assignments{};
    std::uint64_t work_units{};
    double total_seconds{};
    double last_seconds{};
};

struct ProcessingSnapshot {
    std::array<ProcessingRow, processing_stage_count> rows{};
    std::array<std::optional<double>, processing_stage_count> active_seconds{};
    std::string word_search_device;
    std::string word_search_detail;
    std::optional<double> word_search_gpu_setup_seconds;
    std::optional<double> word_search_gpu_command_seconds;
    std::uint64_t word_search_gpu_timed_assignments{};
    BlindWordGpuIo word_search_gpu_io;
    std::string word_search_gpu_memory;
    double elapsed_seconds{};
    std::optional<double> process_cpu_seconds;
    std::optional<double> cpu_capacity;
    bool finished{};

    bool any_active() const noexcept;
};

// One receiver job owns this monitor. Its CPU and GPU routes may overlap.
// Readers can take snapshots while it runs. Timing freezes at finish().
class ProcessingTelemetry {
public:
    ProcessingTelemetry();
    ProcessingSnapshot snapshot() const;
    void set_word_search_device(std::string name, std::string detail = {});
    void set_word_search_gpu_setup(double seconds);
    void record_word_search_gpu_command(double seconds);
    void record_word_search_gpu_io(BlindWordGpuIo, std::string placement);
    void finish();

private:
    friend class ProcessingAssignment;
    using Clock = std::chrono::steady_clock;

    bool begin(ProcessingStage stage);
    void end(ProcessingStage stage, std::uint64_t work_units);
    std::optional<double> elapsed_cpu_seconds() const;

    mutable std::mutex mutex_;
    Clock::time_point started_;
    std::array<std::optional<Clock::time_point>, processing_stage_count> active_started_;
    std::optional<double> initial_process_cpu_;
    ProcessingSnapshot state_;
};

// Record one assignment on a route. Separate routes may be active together.
// A null sink allows the same receiver code to run without instrumentation.
class ProcessingAssignment {
public:
    ProcessingAssignment(ProcessingTelemetry* telemetry, ProcessingStage stage, std::uint64_t work_units = 1);
    ~ProcessingAssignment();
    ProcessingAssignment(const ProcessingAssignment&) = delete;
    ProcessingAssignment& operator=(const ProcessingAssignment&) = delete;
    void set_work_units(std::uint64_t work_units) noexcept { work_units_ = work_units; }

private:
    ProcessingTelemetry* telemetry_;
    ProcessingStage stage_;
    std::uint64_t work_units_;
};

} // namespace matrix_detector_mockup
