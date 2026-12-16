#pragma once

#include "datapump/matrix/receiver.hpp"
#include "../resource_monitor.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <ratio>

namespace datapump::gui::matrix_ui {

// No selection lets the plot show the busiest device before work begins.
// Once assigned, an unknown identity must leave a gap in the trace.
inline std::optional<GpuIdentity> processing_gpu(const matrix::Processing& processing,
                                                 const ResourceHistory* history) {
    const auto* simulation = processing.simulation_work ? &*processing.simulation_work : nullptr;
    const GpuIdentity receiver{processing.device_uuid, processing.device_pci_address};
    const auto reporting = [&](const GpuIdentity& identity) {
        if (!history || history->samples.empty()) return false;
        const auto* gpu = find_gpu_usage(identity, history->samples.back().gpus);
        return gpu && gpu->busy_percent.has_value();
    };
    const bool projected_or_scored = processing.gpu_assignments() != 0;
    if (projected_or_scored && reporting(receiver)) return receiver;
    if (simulation && simulation->render_vulkan.assignments) {
        GpuIdentity renderer{};
        std::uint64_t most_samples = 0;
        for (const auto& adapter : simulation->render_adapters) {
            if (adapter.render.units <= most_samples) continue;
            most_samples = adapter.render.units;
            renderer.pci_address = adapter.pci_address;
            renderer.uuid = std::ranges::any_of(adapter.uuid, [](auto b) { return b != 0; }) ?
                std::optional{adapter.uuid} : std::nullopt;
        }
        if (!projected_or_scored || reporting(renderer)) return renderer;
    }
    if (projected_or_scored) return receiver;
    return std::nullopt;
}

// Simulation render assignments and receiver assignments are both jobs.
// Their sample/cell unit totals have different meanings and are never added.
inline std::array<std::uint64_t,2> processing_job_counts(const matrix::Processing& processing) {
    const auto* simulation=processing.simulation_work ? &*processing.simulation_work : nullptr;
    return {processing.cpu_assignments()+(simulation ? simulation->render_cpu.assignments : 0),
            processing.total_gpu_assignments()};
}

// Counts completed work when progress is published to the GUI.
// Coalescing within a tenth of a second bounds history during fast replay.
class ActivityWindow {
public:
    using Clock = std::chrono::steady_clock;
    using Counts = std::array<std::uint64_t, 2>;

    void begin_session() { previous_ = {}; }

    void reset() {
        buckets_.clear();
        previous_ = {};
        recent_ = {};
        ++revision_;
    }

    void update(Counts cumulative, Clock::time_point now) {
        const auto current = std::chrono::floor<Resolution>(now);
        const auto before = recent_;
        while (!buckets_.empty() && current - buckets_.front().time >= std::chrono::seconds(10)) {
            for (std::size_t i = 0; i < recent_.size(); ++i) recent_[i] -= buckets_.front().counts[i];
            buckets_.pop_front();
        }
        Counts delta{};
        for (std::size_t i = 0; i < recent_.size(); ++i) {
            delta[i] = cumulative[i] >= previous_[i] ? cumulative[i] - previous_[i] : cumulative[i];
            recent_[i] += delta[i];
        }
        previous_ = cumulative;
        if (delta != Counts{}) {
            if (buckets_.empty() || buckets_.back().time != current) buckets_.push_back({current, {}});
            for (std::size_t i = 0; i < recent_.size(); ++i) buckets_.back().counts[i] += delta[i];
        }
        if (recent_ != before) ++revision_;
    }

    const Counts& recent() const { return recent_; }
    std::uint64_t revision() const { return revision_; }

private:
    using Resolution = std::chrono::duration<std::int64_t, std::deci>;
    struct Bucket {
        std::chrono::time_point<Clock, Resolution> time;
        Counts counts;
    };
    std::deque<Bucket> buckets_;
    Counts previous_{}, recent_{};
    std::uint64_t revision_ = 0;
};

} // namespace datapump::gui::matrix_ui
