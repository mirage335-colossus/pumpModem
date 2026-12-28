#include "datapump/matrix/workspace.hpp"

#include "datapump/execution_resources.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/runtime.hpp"
#include "datapump/types.hpp"

#include "carrier_correction.hpp"
#include "coded_mfsk.hpp"
#include "guard_projection.hpp"
#include "interference.hpp"
#include "long_power.hpp"
#include "pilot_tuner.hpp"
#include "carrier_trajectory.hpp"
#include "restart_scoring.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten/heap.h>
#include <malloc.h>
#endif

namespace datapump::matrix {
namespace {

constexpr std::uint64_t mib = 1024ull * 1024;
constexpr std::uint64_t receiver_base_bytes = 96 * mib;
constexpr std::uint64_t renderer_staging_bytes = 96 * mib;
// Vulkan scoring and projection can use coherent host-resident mappings.
// Include their 64 MiB and 16 MiB workspaces, plus the 16 MiB map shadow,
// separately from any device-local capacity checks.
constexpr std::uint64_t adapter_host_workspace_bytes = 96 * mib;

std::uint64_t add(std::uint64_t a, std::uint64_t b) {
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    return b > maximum - a ? maximum : a + b;
}

std::uint64_t multiply(std::uint64_t a, std::uint64_t b) {
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    return a && b > maximum / a ? maximum : a * b;
}

std::uint64_t round_up_divide(std::uint64_t value, std::uint64_t divisor) {
    if (!divisor) return std::numeric_limits<std::uint64_t>::max();
    return value / divisor + (value % divisor != 0);
}

WorkspaceCarrier estimate_carrier(const Profile& profile, const Search& search) {
    if (profile.wide_offset_pool() && search.long_carrier_wander_hz > 0) {
        if (const auto geometry = detail::wide_offset_trajectory(profile, search)) {
            const auto work = geometry->harmonic ?
                detail::wide_offset_harmonic_work(profile, search, *geometry) :
                detail::wide_offset_polynomial_work(profile, search, *geometry);
            return {work.paths, work.centers, work.rows};
        }
    }

    if (search.long_carrier_wander_hz <= 0) return {};
    // The ordinary carrier bank is small and bounded by Search validation.
    // Match Receiver's normalized frequency units before enumerating it.
    auto motion = search;
    const auto scale = profile.iq_rate_hz() / sample_rate;
    motion.carrier_radius_hz /= scale;
    motion.long_carrier_wander_hz /= scale;
    motion.drift_trial_hz_per_second /= scale * scale;
    if (motion.diffuse_covariance_hz) *motion.diffuse_covariance_hz /= scale;
    motion.covariance_delay_ms *= scale;
    const auto geometry = detail::carrier_trajectories(profile, motion);
    WorkspaceCarrier result{.paths = geometry.paths.size(), .rows = geometry.rows()};
    for (const auto& path : geometry.paths)
        result.centers = add(result.centers, static_cast<std::uint64_t>(
            path.last_shift - path.first_shift + 1));
    return result;
}

std::size_t clamp_size(std::uint64_t value) {
    return static_cast<std::size_t>(std::min<std::uint64_t>(value,
        std::numeric_limits<std::size_t>::max()));
}

} // namespace

std::uint64_t workspace_available_bytes() {
#ifdef __EMSCRIPTEN__
    // Emscripten reports module memory, not browser/device RAM. Combine free
    // allocator blocks with room for linear-memory growth, then cap the
    // unknown-host estimate so an unbounded WASM maximum is not treated as
    // physically available RAM.
    constexpr std::uint64_t maximum_module_headroom = 512 * mib;
    const auto current = static_cast<std::uint64_t>(emscripten_get_heap_size());
    const auto maximum = static_cast<std::uint64_t>(emscripten_get_heap_max());
    const auto allocator_free = static_cast<std::uint64_t>(mallinfo().fordblks);
    const auto growth = maximum > current ? maximum - current : 0;
    return std::min(add(allocator_free, growth), maximum_module_headroom);
#else
    const auto host = execution::host_resources();
    if (host.available_memory_bytes) return *host.available_memory_bytes;
    // The older runtime probe is a fallback only when the native resource
    // helper completed successfully but cannot report free memory.
    return runtime::available_memory_bytes();
#endif
}

std::size_t workspace_budget_bytes(unsigned percent) {
    return clamp_size(workspace_fraction(workspace_available_bytes(), percent));
}

std::uint64_t estimate_workspace_bytes(const Profile& profile, const Search& search,
                                      WorkspaceUse use, std::optional<WorkspaceCarrier> carrier) {
    // One 32 ms look, window, double-length FFT and plan, power bins
    // and the simulated IF history. The largest supported clock is 32 kHz.
    if (detail::PilotTuner::eligible(profile, search))
        use.simulation_source_bytes = add(use.simulation_source_bytes, 64 * 1024);
    use.simulation_source_bytes = add(use.simulation_source_bytes, detail::LineGuard::workspace(profile, search));
    const auto tones = std::uint64_t{profile.tone_count()};
    const auto samples = std::uint64_t{profile.max_word_samples()};
    const auto bins = std::uint64_t{2 * cell_samples};
    const auto rolling = profile.long_tone_energy();
    const auto addresses = profile.utc_exact_calendar() ? profile.utc_candidate_limit() : max_utc_menu;
    if (profile.coded_mfsk) {
        // Rebase one bank while retaining every other acquisition layout.
        const auto code = add(sizeof(detail::MfskCode), multiply(tones, sizeof(detail::MfskCode::Placement)));
        const auto banks = profile.mfsk_layout_count() + 1u;
        auto bytes = add(receiver_base_bytes, multiply(banks * addresses, code));
        bytes = add(bytes, detail::MfskBank::workspace(profile, search));
        bytes = add(bytes, multiply(detail::MfskBank::input_capacity(profile, search), sizeof(Sample)));
        if (search.keep_detector) {
            // A complete block can arrive in one callback alongside the
            // last acquisition observation. Projection scratch is reused.
            const auto depth = profile.mfsk_interleave_depth();
            bytes = add(bytes, multiply(tones, (depth + 1) * sizeof(DetectorRow)));
            if (search.keep_tone_scope) {
                bytes = add(bytes, multiply(tones, sizeof(Tone) + depth * sizeof(ScopeTone) +
                    sizeof(std::complex<double>) + 512 * sizeof(Sample)));
            }
        }
        const auto projection_devices = search.compute != Compute::cpu && search.projection_compute != StageCompute::cpu ?
            std::min({use.workers, search.vulkan_adapter_limit, use.scoring_adapters}) : 0;
        bytes = add(bytes,multiply(16*mib,projection_devices));
        // MFSK uses the ordinary scorer's bounded workspace, independent
        // of the FFT projector. Include its host row-index staging too.
        const auto scoring_devices = search.compute == Compute::cpu ? 0u :
            std::min({use.workers, search.vulkan_adapter_limit, use.scoring_adapters});
        bytes = add(bytes, multiply(64*mib + tones*sizeof(std::uint32_t), scoring_devices));
        const auto renderer_devices = std::min({use.workers, search.vulkan_adapter_limit,
                                                use.renderer_adapters});
        bytes = add(bytes, multiply(renderer_staging_bytes, renderer_devices));
        bytes = add(bytes, use.simulation_source_bytes);
        return add(bytes, multiply(use.worker_stack_bytes, use.workers));
    }
    const auto tracked_starts = std::uint64_t{2} * search.tracking_radius_steps(profile) + 1;
    const auto rolling_starts = std::max(tracked_starts, std::uint64_t{profile.short_ssb_confirmation_starts()});
    const auto coarse_starts = profile.sub9() ? sub9_starts_per_group :
        4 * std::clamp<std::uint64_t>(1024 / std::max<std::uint64_t>(1, tones), 1, 16);
    const auto rows = multiply(tones, rolling ? rolling_starts : std::max(tracked_starts, coarse_starts));
    const auto map_per_tone = sizeof(Tone) + (std::uint64_t{words} + 1) * sizeof(std::uint32_t);
    const auto maps = multiply(multiply(addresses, tones), map_per_tone);
    // Sub9 retains raw power, both contrast planes and the noise-weighted retry.
    const auto sub9_planes = search.spread ? 8u : 7u;
    const auto tile_bytes_per_cell = (rolling ? 2u : profile.sub9() ? sub9_planes : 6u) * sizeof(float);
    const auto tile = multiply(multiply(rows, bins), tile_bytes_per_cell);
    const auto scoring_devices = std::min({use.workers, search.vulkan_adapter_limit, use.scoring_adapters});
    auto bytes = add(receiver_base_bytes, add(maps, tile));
    bytes = add(bytes, multiply(adapter_host_workspace_bytes, scoring_devices));
    if (search.carrier_restart_bins) {
        const auto planes = *search.carrier_restart_bins ? 2u : 1u;
        const auto power_rows = multiply(multiply(tones, bins), sizeof(float));
        const auto jobs = std::min<std::uint64_t>(use.workers, addresses);
        bytes = add(bytes, multiply(planes, power_rows));
        bytes = add(bytes, multiply(jobs, detail::carrier_restart_scratch_bytes(profile.tone_count())));
    }

    if (rolling) {
        const auto step = profile.acquisition_step_samples();
        constexpr auto receive_batch = detail::LongPower::maximum_batch_samples;
        if (detail::LongPower::device_candidate(search) || search.long_diffuse_projection || profile.wide_offset_pool())
            bytes = add(bytes, detail::LongPower::staging_bytes);
        const auto window = std::max(multiply(rolling_starts, step), std::uint64_t{profile.short_ssb_confirmation_history()});
        const auto retained = add(add(add(samples, step), window), receive_batch);
        const auto columns = search.long_diffuse_translations ? 3 * grid_positions : bins;
        const auto prefix_rows = add(round_up_divide(retained, step), 1);
        bytes = add(bytes, multiply(multiply(prefix_rows, columns), sizeof(std::uint32_t)));
        if (search.long_carrier_wander_hz > 0) {
            const auto per_worker = multiply(multiply(2 * tones, bins), sizeof(float));
            bytes = add(bytes, multiply(per_worker, use.workers));
        }

        const auto trajectory = carrier ? *carrier : estimate_carrier(profile, search);
        const auto paths = std::uint64_t{trajectory.paths};
        const auto centers = std::uint64_t{trajectory.centers};
        const auto carrier_rows = std::uint64_t{trajectory.rows};
        // Path records and section offsets coexist with the projected carrier
        // plane. Adaptive section apertures add their own retained plane.
        bytes = add(bytes, multiply(paths, add(128, multiply(carrier_rows, sizeof(int)))));
        bytes = add(bytes, multiply(multiply(carrier_rows, bins), sizeof(float)));
        bytes = add(bytes, multiply(multiply(search.wide_offset_section_bins.size(), bins), sizeof(float)));

        if (scoring_devices && paths) {
            constexpr auto peak_bytes = 4 * sizeof(std::uint32_t);
            const auto apertures = search.spread ? 2u : 1u;
            const auto scores_per_center = multiply(addresses, apertures);
            if (profile.bounded_carrier_scoring()) {
                // Grouping uses a prefix of the worker pool only if each
                // admitted lane can get a full group. Charge all such owners.
                const auto grouped_lanes = std::min<std::uint64_t>(use.workers, paths / detail::carrier_correction_group);
                if (grouped_lanes > 1 && detail::group_carrier_corrections(profile, search, paths, carrier_rows)) {
                    const auto planes = 2 * detail::carrier_correction_group * grouped_lanes;
                    bytes = add(bytes, multiply(multiply(planes * tones, bins), sizeof(float)));
                }
                constexpr std::uint64_t dense_paths_per_claim = 8, shared_paths_per_claim = 64;
                constexpr std::uint64_t audit_paths = 8;
                constexpr auto hypothesis_bytes = 5 * sizeof(std::uint32_t);
                const bool shared_rows = carrier_rows == tones;
                const auto claim_paths = shared_rows ? shared_paths_per_claim : dense_paths_per_claim;
                const auto shift_limit = 1 + 2 * static_cast<std::uint64_t>(std::ceil(
                    search.carrier_radius_hz / (profile.bin_spacing_hz() / 2.)));
                const auto per_path = multiply(std::min(centers, shift_limit), scores_per_center);
                const auto per_claim = multiply(std::min(paths, claim_paths), per_path);
                bytes = add(bytes, add(multiply(paths, 128 + sizeof(std::size_t) +
                                                4 * sizeof(std::uint32_t)), sizeof(std::size_t)));
                bytes = add(bytes, multiply(multiply(2 * audit_paths, per_path), peak_bytes));
                const auto per_device = add(multiply(per_claim, peak_bytes + hypothesis_bytes),
                    multiply(multiply(dense_paths_per_claim * apertures * tones, bins), sizeof(float)));
                bytes = add(bytes, multiply(scoring_devices, per_device));
                if (shared_rows) {
                    bytes = add(bytes, multiply(multiply(paths, tones), sizeof(std::uint32_t)));
                    bytes = add(bytes, multiply(multiply(apertures * tones, bins), sizeof(float)));
                }
            } else {
                bytes = add(bytes, multiply(multiply(centers, scores_per_center), peak_bytes));
            }
        }
        const auto renderer_devices = std::min({use.workers, search.vulkan_adapter_limit,
                                                use.renderer_adapters});
        bytes = add(bytes, multiply(renderer_staging_bytes, renderer_devices));
    } else {
        // Source word, synthesized receive IQ, and conservative staging.
        bytes = add(bytes, multiply(multiply(3, samples), sizeof(Sample)));
        // The optional standard tone scope preserves original impulses.
        // Include staging and two maximum fixed-calendar input chunks.
        if (search.keep_detector && search.keep_tone_scope && detail::LineGuard::eligible(profile, search))
            bytes = add(bytes, multiply(add(multiply(3, samples), 2 * 131072), sizeof(Sample)));
        if (!search.configured_start && !search.fine_phase_search && detail::ManualGuardProjection::supports(profile)) {
            // One conditioned arrival-fit window shared by all frequency trials.
            bytes = add(bytes, multiply(add(samples, 2 * profile.tone_samples()), sizeof(Sample)));
        }
    }

    bytes = add(bytes, use.simulation_source_bytes);
    bytes = add(bytes, multiply(use.worker_stack_bytes, use.workers));
    return bytes;
}

void require_workspace_bytes(std::size_t budget, std::uint64_t required) {
    if (required <= budget) return;
    char message[192]{};
    std::snprintf(message, sizeof(message),
                  "Matrix DSP workspace needs %.1f MiB; configured budget is %.1f MiB",
                  static_cast<double>(required) / mib, static_cast<double>(budget) / mib);
    throw Error(message);
}

std::uint64_t fit_workspace_bytes(const Profile& profile, Search& search, WorkspaceUse use,
                                  std::uint64_t budget, std::optional<WorkspaceCarrier> carrier) {
    const auto required = estimate_workspace_bytes(profile, search, use, carrier);
    if (required <= budget || !search.grouped_carrier_corrections || !use.scoring_adapters ||
        search.compute != Compute::automatic || !profile.bounded_carrier_scoring() ||
        !search.spread || search.wide_offset_section_bins.empty()) return required;

    search.grouped_carrier_corrections = false;
    return estimate_workspace_bytes(profile, search, use, carrier);
}

void check_operation_workspace(const Profile& profile, Search& search,
                              std::uint64_t simulation_source_bytes, bool can_render_on_device) {
    if (!search.workspace_bytes) return;

    const auto workers = search.workers ? search.workers :
        2 * execution::host_resources(false).hardware_threads;
    WorkspaceUse use;
    use.workers = workers;
    use.worker_stack_bytes = execution::worker_stack_bytes();
    use.simulation_source_bytes = simulation_source_bytes;
    if (search.compute != Compute::cpu) {
        const auto adapters = simulation_adapters();
        use.scoring_adapters = static_cast<unsigned>(adapters.size());
        if (can_render_on_device)
            use.renderer_adapters = static_cast<unsigned>(std::ranges::count_if(adapters,
                [](const auto& adapter) { return adapter.renders; }));
    }
    const auto required = fit_workspace_bytes(profile, search, use, *search.workspace_bytes);
    require_workspace_bytes(*search.workspace_bytes, required);
}

} // namespace datapump::matrix
