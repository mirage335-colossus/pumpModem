#pragma once

#include "../resource_monitor.hpp"
#include "test_suite.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/workspace.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace datapump::gui::matrix_ui {

inline constexpr std::uint64_t suite_gpu_case_memory = 128ull * 1024 * 1024;

// Keep suite admission on the same model as live receive and dry-run simulation.
// The estimate covers one receiver, its configured renderer/scorer routes and
// the suite's known carrier geometry; aggregate leases are accounted by the
// batch scheduler.
inline std::uint64_t suite_case_memory(const SuiteCase& test, unsigned workers, std::size_t worker_stack_bytes,
                                       unsigned renderer_adapters, unsigned scoring_adapters,
                                       const matrix::Search* selected = nullptr) {
    const auto& profile = test.plan.profile;
    const auto& search = selected ? *selected : test.plan.search;
    const auto paths = test.plan.estimated_carrier_paths;
    std::optional<matrix::WorkspaceCarrier> carrier;
    if (paths || test.plan.estimated_carrier_centers || test.plan.estimated_carrier_projection_rows) {
        carrier = matrix::WorkspaceCarrier{paths, test.plan.estimated_carrier_centers,
                                           test.plan.estimated_carrier_projection_rows};
    }
    const auto payloads = test.admission_test ? std::span<const std::uint16_t>{} : suite_case_payloads(test);
    const auto filter = suite_uses_ssb_filter(test) ? test.ssb_filter : matrix::SsbFilter::off;
    auto source_bytes = test.admission_test ? matrix::simulation_false_admission_source_workspace_bytes(profile, filter) :
        matrix::simulation_source_workspace_bytes(profile, payloads.size(), {},
            test.overlap_db.has_value(), test.fhss.channels.enabled() && test.fhss.loss_percent != 0, filter);
    if (!test.admission_test && test.carrier) {
        // Suite simulations use declared oscillators and do not request
        // captured-IQ Auxiliary monitoring.
        const auto quiet = std::uint64_t(std::ranges::count(payloads, matrix::quiet_transmit_slot));
        source_bytes = matrix::simulation_carrier_workspace_bytes(source_bytes, quiet, true,
            profile.fhss.enabled(), false, search.carrier_radius_hz);
    }
    return matrix::estimate_workspace_bytes(profile, search,
        {.workers = workers, .renderer_adapters = renderer_adapters,
         .scoring_adapters = scoring_adapters, .simulation_source_bytes = source_bytes,
         .worker_stack_bytes = worker_stack_bytes}, carrier);
}

struct SuiteHeadroom {
    std::optional<double> cpu_busy, gpu_busy;
    std::optional<std::uint64_t> ram_available, resident_memory_bytes, vram_available;
    std::chrono::steady_clock::time_point observed_at{};
};

inline bool suite_gpu_matches(const GpuUsage& sample, const matrix::SimulationAdapter& adapter) {
    return (sample.uuid && *sample.uuid == adapter.uuid &&
            std::ranges::any_of(adapter.uuid, [](auto byte) { return byte != 0; })) ||
           (sample.pci_address && adapter.pci && sample.pci_address == adapter.pci);
}

inline SuiteHeadroom suite_headroom(const ResourceHistory* history, matrix::Compute compute,
                                  std::span<const matrix::SimulationAdapter> adapters,
                                  std::chrono::steady_clock::time_point now) {
    SuiteHeadroom result;
    if (!history || history->samples.empty()) return result;
    const auto fresh = [&](const ResourceSample& sample) {
        return sample.observed_at <= now && now - sample.observed_at <= std::chrono::seconds(3);
    };
    const auto& latest = history->samples.back();
    if (!fresh(latest)) return result;
    const auto available = [](const execution::MemoryUsage& usage) {
        return usage.capacity_bytes - std::min(usage.capacity_bytes, usage.used_bytes);
    };
    result.observed_at = latest.observed_at;
    if (latest.ram && latest.ram->capacity_bytes) result.ram_available = available(*latest.ram);
    result.resident_memory_bytes = latest.resident_memory_bytes;
    // Only required GPU jobs wait for device headroom. An integrated card's
    // carved-out VRAM is not its complete workspace budget; an unreported
    // compatible adapter may also still have usable memory. The accelerators
    // enforce their own buffer admission when a case uses them.
    if (compute == matrix::Compute::gpu) {
        for (const auto& adapter : adapters) {
            const auto gpu = std::ranges::find_if(latest.gpus, [&](const auto& value) {
                return suite_gpu_matches(value, adapter);
            });
            if (adapter.integrated || gpu == latest.gpus.end() || !gpu->vram || !gpu->vram->capacity_bytes) {
                result.vram_available.reset();
                break;
            }
            result.vram_available = std::max(result.vram_available.value_or(0), available(*gpu->vram));
        }
    }

    unsigned cpu_samples = 0, gpu_samples = 0, visited = 0;
    double cpu_busy = 0, gpu_busy = 0;
    for (auto at = history->samples.rbegin(); at != history->samples.rend() && visited < 3 && fresh(*at);
         ++at, ++visited) {
        if (at->cpu_busy_percent && std::isfinite(*at->cpu_busy_percent)) {
            cpu_busy += std::clamp(*at->cpu_busy_percent, 0., 100.);
            ++cpu_samples;
        }
        if (compute == matrix::Compute::cpu) continue;
        unsigned devices = 0, utilization = 0;
        for (const auto& gpu : at->gpus) {
            if (!gpu.busy_percent || *gpu.busy_percent > 100 ||
                std::ranges::none_of(adapters, [&](const auto& adapter) { return suite_gpu_matches(gpu, adapter); })) continue;
            utilization += *gpu.busy_percent;
            ++devices;
        }
        if (devices) {
            gpu_busy += double(utilization) / devices;
            ++gpu_samples;
        }
    }
    if (cpu_samples) result.cpu_busy = cpu_busy / cpu_samples;
    if (gpu_samples) result.gpu_busy = gpu_busy / gpu_samples;
    return result;
}

// The live free-RAM reading already excludes resident pages. Charge the
// outstanding part of each lease, using only matched host/process samples
// for that credit. A missing footprint keeps the estimate conservative.
inline std::uint64_t suite_workspace_headroom(std::uint64_t fixed_budget, unsigned percent,
        std::uint64_t leased, std::optional<std::uint64_t> available,
        std::optional<std::uint64_t> initial_resident, std::optional<std::uint64_t> current_resident) {
    const auto free = available ? *available : matrix::workspace_available_bytes();
    const auto resident = initial_resident && current_resident && *current_resident > *initial_resident ?
        std::min(leased, *current_resident - *initial_resident) : 0;
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    const auto total_available = free > maximum - resident ? maximum : free + resident;
    const auto live_budget = matrix::workspace_fraction(total_available, percent);
    const auto usable = std::min(fixed_budget, live_budget);
    return usable - std::min(usable, leased);
}

enum class SuiteWorkspaceDecision { admit, queue, reject };

inline SuiteWorkspaceDecision suite_workspace_decision(std::uint64_t required,
        std::uint64_t fixed_budget, std::uint64_t headroom, bool has_active_cases) {
    if (required > fixed_budget) return SuiteWorkspaceDecision::reject;
    if (required <= headroom) return SuiteWorkspaceDecision::admit;
    return has_active_cases ? SuiteWorkspaceDecision::queue : SuiteWorkspaceDecision::reject;
}

} // namespace datapump::gui::matrix_ui
