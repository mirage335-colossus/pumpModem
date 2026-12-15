#pragma once

#include "test_suite.hpp"
#include "test_suite_admission.hpp"
#include "datapump/crypto.hpp"
#include "datapump/execution.hpp"

#include <mutex>
#include <span>

namespace datapump::gui::matrix_ui {

enum class SuitePhase { queued, running, passed, failed, skipped, cancelled };
enum class SuiteWaitReason { none, browser, cpu_workers, ram, vram, utilization };

struct SuiteBatchStatus {
    SuiteWaitReason wait_reason = SuiteWaitReason::none;
    unsigned workers_leased = 0, worker_budget = 0;
    std::size_t accelerators = 0, renderer_adapters = 0;
    std::uint64_t workspace_budget_bytes = 0, workspace_leased_bytes = 0;
    std::uint64_t peak_workspace_leased_bytes = 0;
    bool operator==(const SuiteBatchStatus&) const = default;
};

struct SuiteStageTimes {
    double phase = 0, render = 0, receiver = 0, observer = 0, phase_overlap = 0;
    double projection = 0, carrier_search = 0;
    double vulkan_setup = 0;
    std::uint64_t phase_increments = 0;
    std::size_t peak_host_render_buffers = 0;
};

struct SuiteVulkanMemory {
    std::size_t adapters_opened = 0, adapters_used = 0;
    std::size_t used_buffer_bytes = 0, used_device_local_bytes = 0;
    unsigned allocation_retries = 0, mapping_retries = 0;
    unsigned device_local_fallback_buffers = 0, host_fallback_buffers = 0;
};

struct SuiteRow {
    SuitePhase phase = SuitePhase::queued;
    double percent = 0, progress_seconds = 0;
    unsigned worker_lanes = 0;
    unsigned peak_concurrent_cases = 0;
    std::uint64_t workspace_leased_bytes = 0;
    double launch_offset_seconds = 0;
    double overlapping_case_seconds = 0;
    std::array<std::uint64_t, 2> receive_assignments{}, render_assignments{};
    matrix::Work overlap_mix;
    std::array<std::uint64_t, 2> energy_hypotheses{}, rolling_cells{}, rendered_samples{};
    std::uint64_t admission_certificates = 0;
    matrix::Work carrier_restart;
    std::uint64_t carrier_restart_quiet_bounds = 0, carrier_restart_words = 0;
    std::optional<float> carrier_restart_maximum, carrier_restart_maximum_cutoff;
    std::optional<double> channel_center_fading_db;
    SuiteVulkanMemory vulkan_memory;
    std::vector<matrix::AdapterWork> receiver_adapters;
    std::vector<matrix::SimulationAdapterWork> render_adapters;
    unsigned render_workspace_deferrals = 0, render_workspace_recoveries = 0;
    std::string projection_route, projection_status, render_status;
    std::optional<SuiteStageTimes> stages;
    std::optional<SuiteReceiverService> receive_service;
    matrix::SimulationWork::VulkanStages vulkan_timing;
    std::optional<double> wall_seconds;
    std::optional<SuiteDataEvidence> data;
    std::optional<matrix::SimulationOscillatorReport> oscillators;
    std::optional<matrix::UtcTime> scheduled_data_utc;
    std::optional<std::uint64_t> propagation_seed;
    std::vector<matrix::SimulationDataOutage> data_outages;
    std::string detail;
};

inline std::array<std::uint64_t, 2> rolling_cell_counts(const matrix::Processing& processing) {
    const auto total = processing.projection.units;
    const auto gpu_fft = std::min(total, processing.projection_vulkan.units);
    const auto gpu_tensor = std::min(total - gpu_fft, processing.projection_matrix_dft.units);
    return {total - gpu_fft - gpu_tensor, gpu_fft + gpu_tensor};
}

using SuiteResources = std::function<std::shared_ptr<const ResourceHistory>()>;

// Search validates the explicit worker count of each receiver separately.
inline constexpr unsigned suite_case_worker_limit = 1024;

// Unrelated DATA defeats the cheap quiet bound on a broad restart search.
// The CPU can then score the UTC addresses of one onset in parallel. Give
// that work room even when the ordinary fair share is only two lanes.
inline unsigned suite_restart_lanes(const SuiteCase& test, unsigned worker_budget) {
    const auto& plan = test.plan;
    if (test.admission_test != AdmissionTest::wrong_key || !plan.search.carrier_restart_bins)
        return 0;
    const auto slots = 2 * matrix::utc_search_radius / plan.profile.utc_key_slot();
    const auto limit = std::min(worker_budget / 2, unsigned(slots + 1));
    // The planner's work ratio ranks pressure relative to a fast waveform.
    // It is a scheduling hint, never an exemption from a resource check.
    return unsigned(std::ceil(std::min(double(limit), plan.estimated_receiver_work)));
}

inline std::vector<unsigned> suite_lane_targets(std::span<const SuiteCase> cases,
                                                unsigned worker_budget, unsigned case_limit) {
    const auto base = std::min(worker_budget / case_limit, suite_case_worker_limit);
    std::vector<unsigned> lanes(cases.size());
    unsigned accepted = 0;
    for (std::size_t i = 0; i < cases.size(); ++i) {
        if (!cases[i].plan.fits) continue;
        lanes[i] = base;
        ++accepted;
    }
    if (accepted != case_limit || base == suite_case_worker_limit || accepted * base == worker_budget)
        return lanes;

    // Give the spare lanes to cases with more estimated work left per lane.
    // Include a sample-count term for rendering and ingest on easy searches.
    // The result ranks initial leases; it does not predict processing times.
    std::vector<double> work(cases.size());
    for (std::size_t i = 0; i < cases.size(); ++i) {
        if (!lanes[i]) continue;
        const auto& plan = cases[i].plan;
        // A fast waveform may require thousands of words of continuous
        // observation even though one word is inexpensive to process.
        if (cases[i].admission_test)
            work[i] = false_admission_duration(plan.profile) *
                (plan.estimated_receiver_work + plan.profile.iq_rate_hz() / matrix::sample_rate);
        else
            work[i] = plan.estimated_receiver_work * plan.word_seconds +
                plan.profile.mean_word_seconds() * plan.profile.iq_rate_hz() / matrix::sample_rate;
    }
    for (auto spare = worker_budget - accepted * base; spare; --spare) {
        auto best = cases.size();
        double largest = -1.;
        for (std::size_t i = 0; i < cases.size(); ++i) {
            if (!lanes[i] || lanes[i] == suite_case_worker_limit) continue;
            const auto load = work[i] / lanes[i];
            if (load <= largest) continue;
            best = i;
            largest = load;
        }
        if (best == cases.size()) break;
        ++lanes[best];
    }
    return lanes;
}

// Cases own independent receivers. Each case has a fixed lease on the suite's
// software worker budget, shared by that receiver and its sample renderer.
inline void run_suite_batch(std::span<const SuiteCase> cases, matrix::Compute compute,
                           const SuiteResources& resources,
                           const std::function<void(std::span<const SuiteRow>, bool, const SuiteBatchStatus&)>& observe,
                           std::stop_token stop, unsigned workspace_percent = 0) {
    using namespace std::chrono_literals;
    using Clock = execution::Clock;
    const auto batch_started = Clock::now();
    std::vector<SuiteRow> rows(cases.size());
    for (std::size_t i = 0; i < cases.size(); ++i) {
        if (cases[i].plan.fits) continue;
        rows[i].phase = SuitePhase::skipped;
        rows[i].detail = "Skipped · " + cases[i].plan.limit;
    }
    const auto queued = unsigned(std::ranges::count(rows, SuitePhase::queued, &SuiteRow::phase));
    if (!queued) {
        observe(rows, true, {});
        return;
    }
    const auto host = execution::host_resources();
    // Freeze the user's percentage against the memory available when this
    // suite starts. External applications still affect the live admission
    // headroom below, but cannot silently resize already-issued suite leases.
    const auto workspace_budget = std::uint64_t{matrix::workspace_budget_bytes(workspace_percent)};
    const auto worker_budget = 2u * std::clamp(host.hardware_threads, 1u, 2048u);
    const auto stack = execution::worker_stack_bytes();
    const auto adapters = compute == matrix::Compute::cpu || stop.stop_requested()
        ? std::vector<matrix::SimulationAdapter>{} : matrix::simulation_adapters();
    const auto renderer_adapters = unsigned(std::ranges::count(adapters, true, &matrix::SimulationAdapter::renders));
    const auto initial_resident = execution::process_resident_bytes();
    auto sampled_memory = host.available_memory_bytes;
    auto sampled_resident = initial_resident;
    auto case_limit = std::max(1u, std::min(queued, worker_budget / 2));
#ifdef DATAPUMP_EXECUTION_FIBERS
    // The wasm host schedules cooperative tasks on one browser thread.
    case_limit = 1;
#endif
    // On a small CPU-only allocation, give two cases enough lanes for the
    // renderer and phase preparation to overlap before adding more roots.
    const bool constrained_cpu = compute != matrix::Compute::gpu && adapters.empty() && host.hardware_threads <= 3;
    const unsigned initial = std::min(case_limit, constrained_cpu ? 2u : 3u);
    const auto lanes_per_case = worker_budget / case_limit;
    const auto lane_targets = suite_lane_targets(cases, worker_budget, case_limit);

    struct ActiveCase {
        std::size_t index;
        unsigned lanes;
        std::uint64_t memory;
        execution::Task worker;
    };
    execution::Mutex mutex;
    execution::StopCondition updated;
    bool progress_pending = false;
    unsigned in_flight = 0;
    auto last_case_transition = batch_started;
    // Called with the results lock held, before changing which cases have
    // been admitted and are still outstanding. This measures suite overlap,
    // independent of whether the cases used the same device at that instant.
    const auto record_overlap = [&](Clock::time_point now) {
        if (in_flight > 1) {
            const auto seconds = std::chrono::duration<double>(now - last_case_transition).count();
            for (auto& row : rows)
                if (row.phase == SuitePhase::running) row.overlapping_case_seconds += seconds;
        }
        last_case_transition = now;
    };
    std::vector<ActiveCase> active;
    active.reserve(case_limit);
    // Bind seeds to cases before admission, independently of scheduling.
    const auto seeds = random_simulation_seeds(cases.size());

    auto next_growth = Clock::now() + 2s;
    auto next_memory_sample = Clock::now();
    Clock::time_point next_progress_update{};
    Clock::time_point vram_sample{};
    std::uint64_t vram_leased_since_sample = 0;
    std::uint64_t peak_workspace_leased = 0;
    SuiteBatchStatus published_status;
    unsigned target = initial;
    for (;;) {
        bool changed = false;
        {
            std::unique_lock lock(mutex);
            if (stop.stop_requested()) {
                for (auto& row : rows) {
                    if (row.phase != SuitePhase::queued) continue;
                    row.phase = SuitePhase::cancelled;
                    row.detail = "Cancelled";
                    changed = true;
                }
            }
            // A terminal row has released its DSP allocations. Join without
            // the results lock so closing a worker cannot block publication.
            for (auto it = active.begin(); it != active.end();) {
                if (rows[it->index].phase == SuitePhase::running) {
                    ++it;
                    continue;
                }
                lock.unlock();
                it->worker.join();
                lock.lock();
                it = active.erase(it);
                changed = true;
            }
        }

        const auto history = resources ? resources() : nullptr;
        const auto now = Clock::now();
        const auto headroom = suite_headroom(history.get(), compute, adapters, now);
        if (now >= next_memory_sample) {
            sampled_memory = execution::host_resources().available_memory_bytes;
            if (!sampled_memory) sampled_memory = matrix::workspace_available_bytes();
            sampled_resident = execution::process_resident_bytes();
            next_memory_sample = now + 500ms;
        }
        const bool use_history = headroom.ram_available &&
            (!sampled_memory || *headroom.ram_available <= *sampled_memory);
        const auto available_ram = use_history ? headroom.ram_available : sampled_memory;
        const auto resident_ram = use_history ? headroom.resident_memory_bytes : sampled_resident;
        if (headroom.observed_at != vram_sample) {
            vram_sample = headroom.observed_at;
            vram_leased_since_sample = 0;
        }
        if (!stop.stop_requested() && now >= next_growth) {
            constexpr double busy_target = 90.;
            const bool gpu_headroom = headroom.gpu_busy && *headroom.gpu_busy < busy_target;
            const bool cpu_headroom = headroom.cpu_busy && *headroom.cpu_busy < busy_target;
            if (target < case_limit && (cpu_headroom || gpu_headroom || !headroom.cpu_busy)) {
                // Scale sooner on a large idle allocation and give the new
                // receivers time to warm up before looking at utilization again.
                const auto cpu = headroom.cpu_busy.value_or(busy_target);
                const auto gpu = headroom.gpu_busy.value_or(busy_target);
                const auto extra = std::min(cpu, gpu) < 55. ? std::max(1u, target / 2) : 1u;
                target = std::min(case_limit, target + extra);
            }
            next_growth = now + 2s;
        }

        SuiteBatchStatus status{.worker_budget = worker_budget, .accelerators = adapters.size(),
            .renderer_adapters = renderer_adapters, .workspace_budget_bytes = workspace_budget};
        std::uint64_t reserved = 0;
        for (const auto& job : active) {
            status.workers_leased += job.lanes;
            reserved += job.memory;
        }
        status.workspace_leased_bytes = reserved;
        if (!stop.stop_requested()) {
            std::unique_lock lock(mutex);
            auto waiting = unsigned(std::ranges::count(rows, SuitePhase::queued, &SuiteRow::phase));
            for (std::size_t i = 0; i < rows.size() && active.size() < target && !stop.stop_requested(); ++i) {
                auto& row = rows[i];
                if (row.phase != SuitePhase::queued) continue;
                const auto spare = worker_budget - status.workers_leased;
                if (spare < 2) {
                    status.wait_reason = SuiteWaitReason::cpu_workers;
                    break;
                }
                auto search = cases[i].plan.search;
                search.compute = compute;
                search.grouped_carrier_corrections = false;
                const auto estimate = [&](unsigned lanes) {
                    return suite_case_memory(cases[i], lanes, stack, renderer_adapters,
                                             static_cast<unsigned>(adapters.size()), &search);
                };
                const auto parallel_headroom = suite_workspace_headroom(workspace_budget, workspace_percent,
                    reserved, available_ram, initial_resident, resident_ram);
                const auto minimum_memory = estimate(2);
                if (minimum_memory > workspace_budget) {
                    row.phase = SuitePhase::skipped;
                    row.detail = "Skipped · workspace requires " + std::to_string(minimum_memory) +
                        " bytes; configured budget is " + std::to_string(workspace_budget) + " bytes";
                    changed = true;
                    --waiting;
                    continue;
                }
                if (active.empty() && minimum_memory > parallel_headroom) {
                    row.phase = SuitePhase::skipped;
                    row.detail = "Skipped · workspace requires " + std::to_string(minimum_memory) +
                        " bytes; current headroom is " + std::to_string(parallel_headroom) + " bytes";
                    changed = true;
                    --waiting;
                    continue;
                }
                const bool tight_start = active.empty() && parallel_headroom / 2 < estimate(lanes_per_case);
                // Keep at least one hardware thread's worth of software lanes
                // for another case while the queue is non-empty. A case that
                // starts during memory pressure can still use all logical CPUs.
                const auto restart_lanes = suite_restart_lanes(cases[i], worker_budget);
                auto wanted = std::max(lane_targets[i], restart_lanes);
                if (case_limit == 1 || (waiting == 1 && active.empty())) wanted = spare;
                else if (tight_start) wanted = worker_budget / 2;
                else if (constrained_cpu && active.size() < initial) wanted = worker_budget / initial;
                // Leases are fixed until completion. Leave a short remainder
                // to a lighter queued case instead of stranding this search
                // at two lanes for the entire exposure.
                if (spare < restart_lanes) {
                    status.wait_reason = SuiteWaitReason::cpu_workers;
                    continue;
                }
                auto lanes = std::min({wanted, spare, suite_case_worker_limit});
                auto memory = estimate(lanes);
                // Reduce concurrency only when the workspace lease requires it.
                // Preserve the selected CPU/GPU worker allocation when the
                // configured budget admits it.
                while (memory > parallel_headroom && lanes > 2) {
                    lanes = std::max(2u, lanes / 2);
                    memory = estimate(lanes);
                }
                const auto workspace_decision = suite_workspace_decision(memory, workspace_budget,
                    parallel_headroom, !active.empty());
                if (workspace_decision == SuiteWorkspaceDecision::queue) {
                    status.wait_reason = SuiteWaitReason::ram;
                    continue;
                }
                if (workspace_decision == SuiteWorkspaceDecision::reject) {
                    row.phase = SuitePhase::skipped;
                    row.detail = "Skipped · workspace requires " + std::to_string(memory) +
                        " bytes; current headroom is " + std::to_string(parallel_headroom) + " bytes";
                    changed = true;
                    --waiting;
                    continue;
                }
                if (!active.empty() && headroom.vram_available &&
                    vram_leased_since_sample + suite_gpu_case_memory > *headroom.vram_available) {
                    status.wait_reason = SuiteWaitReason::vram;
                    continue;
                }

                // Keep the admitted lanes and make grouped scratch optional
                // when the machine cannot accommodate it alongside this case.
                if (compute == matrix::Compute::automatic && !adapters.empty() &&
                    !search.wide_offset_section_bins.empty()) {
                    search.grouped_carrier_corrections = true;
                    const auto grouped = estimate(lanes);
                    search.grouped_carrier_corrections = grouped <= parallel_headroom;
                    if (search.grouped_carrier_corrections) memory = grouped;
                }

                const auto seed = seeds[i];
                const auto date = std::chrono::time_point_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now());
                const auto launch = Clock::now();
                record_overlap(launch);
                row.phase = SuitePhase::running;
                changed = true;
                --waiting;
                try {
                    auto outages = cases[i].admission_test ? std::vector<matrix::SimulationDataOutage>{} :
                        suite_data_outages(cases[i], suite_case_payloads(cases[i]), seed);
                    execution::Task worker([&, i, lanes, seed, date, memory, outages,
                                             grouped = search.grouped_carrier_corrections](std::stop_token child_stop) {
                        std::stop_source cancellation;
                        const auto cancel = [&] { cancellation.request_stop(); };
                        std::stop_callback cancel_batch(stop, cancel);
                        std::stop_callback cancel_child(child_stop, cancel);
                        const auto started = Clock::now();
                        SuiteResult result;
                        try {
                            result = simulate_suite_case(cases[i], compute, seed, date,
                                [&](double percent, const matrix::Processing& work) {
                                    std::lock_guard guard(mutex);
                                    auto& current = rows[i];
                                    current.percent = std::min(percent, cases[i].admission_test ? 99.99 : 99.);
                                    current.progress_seconds = std::chrono::duration<double>(Clock::now() - started).count();
                                    current.receive_assignments = {work.cpu_assignments(), work.gpu_assignments()};
                                    current.energy_hypotheses = {work.cpu.units, work.gpu.units};
                                    if (work.rolling_projection) current.rolling_cells = rolling_cell_counts(work);
                                    current.admission_certificates = work.long_wander_admission_certified;
                                    current.carrier_restart = work.carrier_restart;
                                    current.carrier_restart_quiet_bounds = work.carrier_restart_quiet_bounds;
                                    current.carrier_restart_words = work.carrier_restart_words;
                                    current.carrier_restart_maximum = work.carrier_restart_maximum;
                                    current.carrier_restart_maximum_cutoff = work.carrier_restart_maximum_cutoff;
                                    current.projection_route = work.projection_route;
                                    current.projection_status = work.projection_status;
                                    if (const auto& render = work.simulation_work) {
                                        current.channel_center_fading_db = render->channel_center_fading_db;
                                        current.overlap_mix = render->overlap_mix;
                                        current.render_assignments = {render->render_cpu.assignments + render->overlap_mix.assignments,
                                                                      render->render_vulkan.assignments};
                                        current.rendered_samples = {render->render_cpu.units, render->render_vulkan.units};
                                        current.stages = SuiteStageTimes{.phase = render->phase_seconds,
                                            .render = render->render_seconds, .receiver = render->receiver_seconds,
                                            .observer = render->observer_seconds, .phase_overlap = render->phase_overlap_seconds,
                                            .projection = work.projection.total_seconds,
                                            .carrier_search = work.long_wander.total_seconds,
                                            .vulkan_setup = render->vulkan_setup_seconds,
                                            .phase_increments = render->phase_increments,
                                            .peak_host_render_buffers = render->peak_buffer_bytes};
                                        current.vulkan_timing = render->render_vulkan_stages;
                                        auto& memory = current.vulkan_memory;
                                        memory = {.adapters_opened = render->render_adapters.size()};
                                        for (const auto& adapter : render->render_adapters) {
                                            memory.allocation_retries += adapter.memory.allocation_retries;
                                            memory.mapping_retries += adapter.memory.mapping_retries;
                                            memory.device_local_fallback_buffers += adapter.memory.device_local_fallback_buffers;
                                            memory.host_fallback_buffers += adapter.memory.host_fallback_buffers;
                                            if (!adapter.render.assignments) continue;
                                            ++memory.adapters_used;
                                            memory.used_buffer_bytes += adapter.memory.buffer_bytes;
                                            memory.used_device_local_bytes += adapter.memory.device_local_bytes;
                                        }
                                        current.render_workspace_deferrals = render->render_workspace_deferrals;
                                        current.render_workspace_recoveries = render->render_workspace_recoveries;
                                        current.render_status = render->render_status;
                                    }
                                    progress_pending = true;
                                }, cancellation.get_token(), lanes, std::size_t(memory), grouped, outages, {}, unsigned(i));
                        } catch (const std::exception& error) {
                            result.detail = std::string("Failed · ") + error.what();
                        }
                        std::lock_guard guard(mutex);
                        auto& current = rows[i];
                        const auto finished = Clock::now();
                        record_overlap(finished);
                        --in_flight;
                        current.phase = result.passed ? SuitePhase::passed : cancellation.stop_requested()
                            ? SuitePhase::cancelled : SuitePhase::failed;
                        current.wall_seconds = std::chrono::duration<double>(finished - started).count();
                        current.data = result.data;
                        current.oscillators = result.oscillators;
                        current.scheduled_data_utc = result.scheduled_data_utc;
                        if (current.phase != SuitePhase::cancelled) {
                            current.receive_service = result.receive_service;
                            if (adapters.size() > 1) {
                                current.receiver_adapters = std::move(result.receiver_adapters);
                                current.render_adapters = std::move(result.render_adapters);
                            }
                        }
                        current.detail = current.phase == SuitePhase::cancelled ? "Cancelled" : std::move(result.detail);
                        updated.notify_one();
                    });
                    status.workers_leased += lanes;
                    reserved += memory;
                    status.workspace_leased_bytes = reserved;
                    if (headroom.vram_available) vram_leased_since_sample += suite_gpu_case_memory;
                    active.push_back({i, lanes, memory, std::move(worker)});
                    ++in_flight;
                    for (auto& other : rows)
                        if (other.phase == SuitePhase::running)
                            other.peak_concurrent_cases = std::max(other.peak_concurrent_cases, in_flight);
                    row.worker_lanes = lanes;
                    row.workspace_leased_bytes = memory;
                    row.launch_offset_seconds = std::chrono::duration<double>(launch - batch_started).count();
                    row.propagation_seed = seed;
                    row.data_outages = std::move(outages);
                } catch (const std::exception& error) {
                    row.phase = SuitePhase::failed;
                    row.detail = std::string("Failed to start case · ") + error.what();
                }
            }
            if (!waiting) status.wait_reason = SuiteWaitReason::none;
#ifdef DATAPUMP_EXECUTION_FIBERS
            else status.wait_reason = SuiteWaitReason::browser;
#else
            else if (status.wait_reason == SuiteWaitReason::none)
                status.wait_reason = worker_budget - status.workers_leased < 2 ?
                    SuiteWaitReason::cpu_workers : SuiteWaitReason::utilization;
#endif
        }

        peak_workspace_leased = std::max(peak_workspace_leased, reserved);
        status.peak_workspace_leased_bytes = peak_workspace_leased;
        std::vector<SuiteRow> snapshot;
        bool finished;
        {
            std::lock_guard lock(mutex);
            finished = active.empty() && std::ranges::none_of(rows, [](const auto& row) {
                return row.phase == SuitePhase::queued;
            });
            // The observer copies and formats the whole suite. Coalesce
            // recurring sample progress while keeping case transitions prompt.
            const auto publish_at = Clock::now();
            if (changed || finished || status != published_status ||
                (progress_pending && publish_at >= next_progress_update)) {
                snapshot = rows;
                progress_pending = false;
                next_progress_update = publish_at + 250ms;
                published_status = status;
            }
        }
        if (!snapshot.empty() || finished) observe(snapshot, finished, status);
        if (finished) return;
        std::unique_lock lock(mutex);
        const auto case_finished = [&] {
            return std::ranges::any_of(active, [&](const auto& job) {
                return rows[job.index].phase != SuitePhase::running;
            });
        };
        if (stop.stop_requested()) updated.wait_for(lock, 100ms, case_finished);
        else updated.wait_for(lock, stop, 100ms, case_finished);
    }
}

} // namespace datapump::gui::matrix_ui
