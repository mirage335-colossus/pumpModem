#include "processing-telemetry.hpp"

#include "datapump/execution_resources.hpp"
#include "datapump/types.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace matrix_detector_mockup {

bool ProcessingSnapshot::any_active() const noexcept {
    return std::any_of(active_seconds.begin(), active_seconds.end(), [](const auto& duration) {
        return duration.has_value();
    });
}

ProcessingTelemetry::ProcessingTelemetry() {
    try {
        state_.cpu_capacity = datapump::execution::resource_usage().cpu_capacity;
    } catch (const datapump::Error&) {
        // Missing diagnostic counters do not prevent running a receiver job.
    }
    started_ = Clock::now();
    initial_process_cpu_ = datapump::execution::process_cpu_seconds();
}

std::optional<double> ProcessingTelemetry::elapsed_cpu_seconds() const {
    const auto current = datapump::execution::process_cpu_seconds();
    if (current && initial_process_cpu_ && *current >= *initial_process_cpu_)
        return *current - *initial_process_cpu_;
    return std::nullopt;
}

ProcessingSnapshot ProcessingTelemetry::snapshot() const {
    const std::lock_guard lock(mutex_);
    auto result = state_;
    if (result.finished) return result;
    const auto now = Clock::now();
    result.elapsed_seconds = std::chrono::duration<double>(now - started_).count();
    for (std::size_t index = 0; index < active_started_.size(); ++index) {
        if (const auto started = active_started_[index])
            result.active_seconds[index] = std::chrono::duration<double>(now - *started).count();
    }
    result.process_cpu_seconds = elapsed_cpu_seconds();
    return result;
}

void ProcessingTelemetry::set_word_search_device(std::string name, std::string detail) {
    const std::lock_guard lock(mutex_);
    if (state_.finished) return;
    state_.word_search_device = std::move(name);
    state_.word_search_detail = std::move(detail);
}

void ProcessingTelemetry::set_word_search_gpu_setup(double seconds) {
    const std::lock_guard lock(mutex_);
    if (!state_.finished) state_.word_search_gpu_setup_seconds = seconds;
}

void ProcessingTelemetry::record_word_search_gpu_command(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0.) return;
    const std::lock_guard lock(mutex_);
    if (state_.finished) return;
    state_.word_search_gpu_command_seconds = state_.word_search_gpu_command_seconds.value_or(0.) + seconds;
    ++state_.word_search_gpu_timed_assignments;
}

void ProcessingTelemetry::record_word_search_gpu_io(BlindWordGpuIo io, std::string placement) {
    const std::lock_guard lock(mutex_);
    if (state_.finished) return;
    auto& total = state_.word_search_gpu_io;
    total.row_bytes += io.row_bytes;
    total.map_bytes += io.map_bytes;
    total.result_bytes += io.result_bytes;
    total.upload_seconds += io.upload_seconds;
    total.readback_seconds += io.readback_seconds;
    total.refine_seconds += io.refine_seconds;
    state_.word_search_gpu_memory = std::move(placement);
}

void ProcessingTelemetry::finish() {
    const std::lock_guard lock(mutex_);
    if (state_.finished) return;
    state_.elapsed_seconds = std::chrono::duration<double>(Clock::now() - started_).count();
    state_.process_cpu_seconds = elapsed_cpu_seconds();
    active_started_ = {};
    state_.finished = true;
}

bool ProcessingTelemetry::begin(ProcessingStage stage) {
    const auto index = static_cast<std::size_t>(stage);
    if (index >= processing_stage_count) return false;
    const std::lock_guard lock(mutex_);
    auto& active = active_started_[index];
    if (state_.finished || active) return false;
    active = Clock::now();
    return true;
}

void ProcessingTelemetry::end(ProcessingStage stage, std::uint64_t work_units) {
    const auto ended = Clock::now();
    const std::lock_guard lock(mutex_);
    const auto index = static_cast<std::size_t>(stage);
    auto& active = active_started_[index];
    if (!active) return;
    auto& row = state_.rows[index];
    ++row.assignments;
    row.work_units += work_units;
    row.last_seconds = std::chrono::duration<double>(ended - *active).count();
    row.total_seconds += row.last_seconds;
    active.reset();
}

ProcessingAssignment::ProcessingAssignment(ProcessingTelemetry* telemetry, ProcessingStage stage,
                                           std::uint64_t work_units)
    : telemetry_(telemetry && telemetry->begin(stage) ? telemetry : nullptr), stage_(stage), work_units_(work_units) {}

ProcessingAssignment::~ProcessingAssignment() {
    if (telemetry_) telemetry_->end(stage_, work_units_);
}

} // namespace matrix_detector_mockup
