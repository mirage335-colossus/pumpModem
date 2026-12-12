#pragma once

#include "../resource_monitor.hpp"
#include "test_suite_plan.hpp"
#include "datapump/matrix/session.hpp"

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

// Admission estimate for one suite DATA word and its quiet slot. Charge the
// known receiver geometry and leave room for simulation staging, temporary
// vectors and allocator growth. GPU drivers and host-page residency prevent
// this estimate from being an exact process memory ceiling.
inline std::uint64_t suite_case_memory(const SuiteCase& test, unsigned workers, std::size_t worker_stack_bytes,
                                       unsigned renderer_adapters, unsigned scoring_adapters) {
    constexpr std::uint64_t mib = 1024 * 1024;
    constexpr auto bins = 2 * matrix::cell_samples;
    const auto& profile = test.plan.profile;
    const auto& search = test.plan.search;
    const bool rolling = profile.long_tone_energy();
    const bool deepest = profile.long_checkpoint_factor() == matrix::max_long_checkpoint_factor;
    const auto address_count = profile.utc_exact_calendar() ?
        (deepest ? matrix::max_long_utc_candidates : matrix::max_utc_candidates) : matrix::max_utc_menu;
    const auto tones = std::uint64_t{profile.tone_count()};
    const auto samples = std::uint64_t{profile.block_samples()};
    const auto tracked_starts = 2 * search.tracking_radius_steps(profile) + 1;
    // At most four coarse receive groups and no more than 16 starts per group.
    const auto coarse_starts = 4 * std::clamp<std::uint64_t>(1024 / tones, 1, 16);
    const auto rows = tones * (rolling ? tracked_starts : std::max<std::uint64_t>(tracked_starts, coarse_starts));
    const auto maps = address_count * tones * (sizeof(matrix::Tone) + (matrix::words + 1) * sizeof(std::uint32_t));
    // Power planes, with room for the IQ and clipped components of a compact tile.
    const auto tile = rows * bins * (rolling ? 2 * sizeof(float) : 6 * sizeof(float));
    auto bytes = 96 * mib + maps + tile;
    if (rolling) {
        // Receiver keeps rolling cumulative projection rows, not the full IQ word.
        const auto step = profile.acquisition_step_samples();
        constexpr auto receive_batch = 16 * matrix::long_tone_checkpoint_cells * matrix::cell_samples;
        const auto retained = samples + (tracked_starts + 1) * step + receive_batch;
        const auto columns = search.long_diffuse_translations ? 3 * matrix::grid_positions : bins;
        bytes += ((retained + step - 1) / step + 1) * columns * sizeof(std::uint32_t);
        if (search.long_carrier_wander_hz > 0)
            bytes += (2 * tones * bins * sizeof(float)) * workers;
        const auto paths = std::uint64_t{test.plan.estimated_carrier_paths};
        const auto centers = std::uint64_t{test.plan.estimated_carrier_centers};
        const auto carrier_rows = std::uint64_t{test.plan.estimated_carrier_projection_rows};
        // Each path owns section offsets in addition to its metadata. The
        // raw section plane is retained even when a second, adaptive plane is used.
        bytes += paths * (128 + carrier_rows * sizeof(int)) + carrier_rows * bins * sizeof(float);
        bytes += search.wide_offset_section_bins.size() * bins * sizeof(float);
        const auto scoring_devices = std::min({workers, search.vulkan_adapter_limit, scoring_adapters});
        if (scoring_devices && paths) {
            constexpr auto maximum_bytes = 4 * sizeof(std::uint32_t);
            const auto apertures = search.spread ? 2u : 1u;
            const auto scores_per_center = std::uint64_t{address_count} * apertures;
            if (profile.bounded_carrier_scoring()) {
                constexpr unsigned dense_paths_per_claim = 8, shared_paths_per_claim = 64, audit_paths = 8;
                constexpr auto hypothesis_bytes = 5 * sizeof(std::uint32_t);
                const bool shared_rows = carrier_rows == tones;
                const auto claim_paths = shared_rows ? shared_paths_per_claim : dense_paths_per_claim;
                const auto shift_limit = static_cast<std::uint64_t>(
                    1 + 2 * std::ceil(search.carrier_radius_hz / (profile.bin_spacing_hz() / 2.)));
                const auto per_path = std::min(centers, shift_limit) * scores_per_center;
                const auto per_claim = std::min(paths, std::uint64_t{claim_paths}) * per_path;
                // The bounded mixed scorer only retains one Peak per path.
                // Each device can keep the shared claim and dense fallback scratch.
                bytes += paths * (128 + sizeof(std::size_t) + 4 * sizeof(std::uint32_t)) + sizeof(std::size_t);
                bytes += 2 * audit_paths * per_path * maximum_bytes;
                bytes += scoring_devices * (per_claim * (maximum_bytes + hypothesis_bytes) +
                                            dense_paths_per_claim * apertures * tones * bins * sizeof(float));
                if (shared_rows) bytes += paths * tones * sizeof(std::uint32_t) + apertures * tones * bins * sizeof(float);
            } else {
                // Other moving-carrier plans retain one result per hypothesis for the onset.
                bytes += centers * scores_per_center * maximum_bytes;
            }
        }
        // A renderer can keep per-adapter ray/entropy staging and host-visible Vulkan buffers.
        // This is bounded by the render batch, including for deep holds past the 32-bit sample range.
        bytes += 96 * mib * std::min({workers, search.vulkan_adapter_limit, renderer_adapters});
    } else {
        // One stored source word and receiver IQ with growth room. Quiet is streamed.
        bytes += 3 * samples * sizeof(matrix::Sample);
    }
    constexpr auto limit = std::numeric_limits<std::uint64_t>::max();
    if (workers && worker_stack_bytes > (limit - bytes) / workers) return limit;
    return bytes + std::uint64_t{worker_stack_bytes} * workers;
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
inline std::uint64_t suite_additional_ram(std::optional<std::uint64_t> available,
        std::optional<std::uint64_t> initial_resident, std::optional<std::uint64_t> current_resident,
        std::uint64_t reserved) {
    constexpr std::uint64_t margin = 128ULL * 1024 * 1024;
    const auto free = available.value_or(0);
    const auto resident = initial_resident && current_resident && *current_resident > *initial_resident ?
        std::min(reserved, *current_resident - *initial_resident) : 0;
    const auto usable = free - std::min(free, margin);
    return usable - std::min(usable, reserved - resident);
}

} // namespace datapump::gui::matrix_ui
