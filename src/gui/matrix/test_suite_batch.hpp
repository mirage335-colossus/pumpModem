#pragma once

#include "test_suite.hpp"
#include "test_suite_admission.hpp"
#include "datapump/execution.hpp"

#include <mutex>
#include <random>
#include <span>

namespace datapump::gui::matrix_ui {

enum class SuitePhase { queued, running, passed, failed, skipped, cancelled };

struct SuiteRow {
    SuitePhase phase = SuitePhase::queued;
    unsigned percent = 0;
    std::array<std::uint64_t, 2> assignments{};
    std::string detail;
};

using SuiteResources = std::function<std::shared_ptr<const ResourceHistory>()>;

// Cases own independent receivers. Each case has a fixed lease on the suite's
// software worker budget, shared by that receiver and its sample renderer.
inline void run_suite_batch(std::span<const SuiteCase> cases, matrix::Compute compute,
                           const SuiteResources& resources,
                           const std::function<void(std::span<const SuiteRow>, bool)>& observe,
                           std::stop_token stop) {
    using namespace std::chrono_literals;
    using Clock = execution::Clock;
    constexpr std::uint64_t memory_headroom = 128ULL * 1024 * 1024;
    const auto free_after_reserve = [memory_headroom](std::uint64_t bytes) {
        return bytes - std::min(bytes, memory_headroom);
    };

    std::vector<SuiteRow> rows(cases.size());
    for (std::size_t i = 0; i < cases.size(); ++i) {
        if (cases[i].plan.fits) continue;
        rows[i].phase = SuitePhase::skipped;
        rows[i].detail = "Skipped · " + cases[i].plan.limit;
    }
    const auto host = execution::host_resources();
    const auto worker_budget = 2u * std::clamp(host.hardware_threads, 1u, 2048u);
    const auto stack = execution::worker_stack_bytes();
    const auto memory_budget = host.available_memory_bytes.value_or(0);
    const auto queued = unsigned(std::ranges::count(rows, SuitePhase::queued, &SuiteRow::phase));
    auto case_limit = std::max(1u, std::min(queued, worker_budget / 2));
#ifdef DATAPUMP_EXECUTION_FIBERS
    // The wasm host schedules cooperative tasks on one browser thread.
    case_limit = 1;
#endif
    // Use the estimates at the minimum useful lane count to plan the number
    // of leases. Actual admission also charges the assigned lanes and checks
    // current telemetry before adding another receiver.
    unsigned memory_slots = 0;
    std::uint64_t estimated_bytes = 0;
    for (const auto& test : cases) {
        if (!test.plan.fits || memory_slots == case_limit) continue;
        const auto bytes = suite_case_memory(test, 2, stack, compute);
        if (bytes > free_after_reserve(memory_budget) - estimated_bytes) continue;
        estimated_bytes += bytes;
        ++memory_slots;
    }
    case_limit = std::max(1u, memory_slots);
    // On a small CPU-only allocation, give two cases enough lanes for the
    // renderer and phase preparation to overlap before adding more roots.
    const bool constrained_cpu = compute == matrix::Compute::cpu && host.hardware_threads <= 3;
    const unsigned initial = std::min(case_limit, constrained_cpu ? 2u : 3u);
    const auto lanes_per_case = worker_budget / case_limit;

    struct ActiveCase {
        std::size_t index;
        unsigned lanes;
        std::uint64_t memory;
        execution::Task worker;
    };
    execution::Mutex mutex;
    execution::StopCondition updated;
    std::uint64_t revision = 0, published = 0;
    std::vector<ActiveCase> active;
    active.reserve(case_limit);
    std::random_device entropy;
    std::mt19937_64 seeds((std::uint64_t(entropy()) << 32) ^ entropy());

    auto next_growth = Clock::now() + 2s;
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
        const auto headroom = suite_headroom(history.get(), compute, now);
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

        if (!stop.stop_requested()) {
            unsigned leased = 0;
            std::uint64_t reserved = 0;
            for (const auto& job : active) {
                leased += job.lanes;
                reserved += job.memory;
            }
            std::unique_lock lock(mutex);
            auto waiting = unsigned(std::ranges::count(rows, SuitePhase::queued, &SuiteRow::phase));
            for (std::size_t i = 0; i < rows.size() && active.size() < target && !stop.stop_requested(); ++i) {
                auto& row = rows[i];
                if (row.phase != SuitePhase::queued) continue;
                const auto spare = worker_budget - leased;
                const bool solo = active.empty() && (case_limit == 1 || waiting == 1 ||
                    free_after_reserve(headroom.ram_available.value_or(memory_budget)) / 2 <
                        suite_case_memory(cases[i], lanes_per_case, stack, compute) ||
                    (headroom.vram_available && *headroom.vram_available < 2 * suite_gpu_case_memory));
                auto lanes = solo || waiting == 1 ? spare : lanes_per_case;
                if (constrained_cpu && active.size() < initial && !solo && waiting > 1)
                    lanes = std::min(spare, worker_budget / initial);
                if (lanes < lanes_per_case) break;
                auto memory = suite_case_memory(cases[i], lanes, stack, compute);
                const auto reservation_limit = free_after_reserve(memory_budget);
                const auto parallel_headroom = std::min(reservation_limit - std::min(reserved, reservation_limit),
                    free_after_reserve(headroom.ram_available.value_or(memory_budget)));
                if (!active.empty()) {
                    if (memory > parallel_headroom && lanes > lanes_per_case) {
                        lanes = lanes_per_case;
                        memory = suite_case_memory(cases[i], lanes, stack, compute);
                    }
                    if (memory > parallel_headroom || (headroom.vram_available &&
                        (active.size() + 1) * suite_gpu_case_memory > *headroom.vram_available)) continue;
                }

                row.phase = SuitePhase::running;
                changed = true;
                --waiting;
                const auto seed = seeds();
                const auto date = std::chrono::time_point_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now());
                try {
                    execution::Task worker([&, i, lanes, seed, date](std::stop_token child_stop) {
                        std::stop_source cancellation;
                        const auto cancel = [&] { cancellation.request_stop(); };
                        std::stop_callback cancel_batch(stop, cancel);
                        std::stop_callback cancel_child(child_stop, cancel);
                        SuiteResult result;
                        try {
                            result = simulate_suite_case(cases[i], compute, seed, date,
                                [&](unsigned percent, const matrix::Processing& work) {
                                    const auto render_cpu = work.simulation_work ? work.simulation_work->render_cpu.assignments : 0;
                                    std::lock_guard guard(mutex);
                                    auto& current = rows[i];
                                    current.percent = std::min(percent, 99u);
                                    current.assignments = {work.cpu_assignments() + render_cpu, work.total_gpu_assignments()};
                                    ++revision;
                                    updated.notify_one();
                                }, cancellation.get_token(), lanes);
                        } catch (const std::exception& error) {
                            result.detail = std::string("Failed · ") + error.what();
                        }
                        std::lock_guard guard(mutex);
                        auto& current = rows[i];
                        current.phase = result.passed ? SuitePhase::passed : cancellation.stop_requested()
                            ? SuitePhase::cancelled : SuitePhase::failed;
                        current.detail = current.phase == SuitePhase::cancelled ? "Cancelled" : std::move(result.detail);
                        current.detail += " · seed " + std::to_string(seed);
                        ++revision;
                        updated.notify_one();
                    });
                    leased += lanes;
                    reserved += memory;
                    active.push_back({i, lanes, memory, std::move(worker)});
                } catch (const std::exception& error) {
                    row.phase = SuitePhase::failed;
                    row.detail = std::string("Failed to start case · ") + error.what();
                }
            }
        }

        std::vector<SuiteRow> snapshot;
        bool finished;
        {
            std::lock_guard lock(mutex);
            finished = active.empty() && std::ranges::none_of(rows, [](const auto& row) {
                return row.phase == SuitePhase::queued;
            });
            if (changed || finished || revision != published) {
                snapshot = rows;
                published = revision;
            }
        }
        if (!snapshot.empty() || finished) observe(snapshot, finished);
        if (finished) return;
        std::unique_lock lock(mutex);
        const auto changed_since_publication = [&] { return revision != published; };
        if (stop.stop_requested()) updated.wait_for(lock, 100ms, changed_since_publication);
        else updated.wait_for(lock, stop, 100ms, changed_since_publication);
    }
}

} // namespace datapump::gui::matrix_ui
