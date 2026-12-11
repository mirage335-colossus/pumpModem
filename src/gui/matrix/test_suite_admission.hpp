#pragma once

#include "../resource_monitor.hpp"
#include "test_suite_plan.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace datapump::gui::matrix_ui {

inline constexpr std::uint64_t suite_gpu_case_memory = 128ull * 1024 * 1024;

// Admission estimate for one suite DATA word and its quiet slot. Charge the
// known receiver geometry and leave room for simulation staging, temporary
// vectors and allocator growth. GPU drivers and host-page residency prevent
// this estimate from being an exact process memory ceiling.
inline std::uint64_t suite_case_memory(const SuiteCase& test, unsigned workers, std::size_t worker_stack_bytes,
                                       matrix::Compute compute = matrix::Compute::automatic) {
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
        // A renderer can keep per-adapter ray/entropy staging and host-visible Vulkan buffers.
        if (compute != matrix::Compute::cpu && samples <= std::numeric_limits<std::uint32_t>::max())
            bytes += 96 * mib * std::min(workers, search.vulkan_adapter_limit);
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
    std::optional<std::uint64_t> ram_available, vram_available;
};

inline SuiteHeadroom suite_headroom(const ResourceHistory* history, matrix::Compute compute,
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
    if (latest.ram && latest.ram->capacity_bytes) result.ram_available = available(*latest.ram);
    if (compute != matrix::Compute::cpu)
        for (const auto& gpu : latest.gpus) {
            if (!gpu.vram || !gpu.vram->capacity_bytes) continue;
            const auto free = available(*gpu.vram);
            if (!result.vram_available || free < *result.vram_available) result.vram_available = free;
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
            if (!gpu.busy_percent || *gpu.busy_percent > 100) continue;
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

} // namespace datapump::gui::matrix_ui
