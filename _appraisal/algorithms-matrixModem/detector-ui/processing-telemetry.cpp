#include "processing-telemetry.hpp"

#include "datapump/execution_resources.hpp"
#include "datapump/types.hpp"

namespace matrix_detector_mockup {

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
    if (result.active)
        result.active_seconds = std::chrono::duration<double>(now - active_started_).count();
    result.process_cpu_seconds = elapsed_cpu_seconds();
    return result;
}

void ProcessingTelemetry::finish() {
    const std::lock_guard lock(mutex_);
    if (state_.finished) return;
    state_.elapsed_seconds = std::chrono::duration<double>(Clock::now() - started_).count();
    state_.process_cpu_seconds = elapsed_cpu_seconds();
    state_.active.reset();
    state_.finished = true;
}

bool ProcessingTelemetry::begin(ProcessingStage stage) {
    const std::lock_guard lock(mutex_);
    if (state_.finished || state_.active || stage == ProcessingStage::Count) return false;
    active_started_ = Clock::now();
    state_.active = stage;
    return true;
}

void ProcessingTelemetry::end(std::uint64_t work_units) {
    const auto ended = Clock::now();
    const std::lock_guard lock(mutex_);
    if (!state_.active) return;
    auto& row = state_.rows[static_cast<std::size_t>(*state_.active)];
    ++row.assignments;
    row.work_units += work_units;
    row.last_seconds = std::chrono::duration<double>(ended - active_started_).count();
    row.total_seconds += row.last_seconds;
    state_.active.reset();
}

ProcessingAssignment::ProcessingAssignment(ProcessingTelemetry* telemetry, ProcessingStage stage,
                                           std::uint64_t work_units)
    : telemetry_(telemetry && telemetry->begin(stage) ? telemetry : nullptr), work_units_(work_units) {}

ProcessingAssignment::~ProcessingAssignment() {
    if (telemetry_) telemetry_->end(work_units_);
}

} // namespace matrix_detector_mockup
