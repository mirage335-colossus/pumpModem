#include <atomic>
#include <cstddef>
#include <system_error>

namespace {
std::atomic<int> fail_helper{-1};
std::atomic<unsigned> helper_attempts{0};
void before_helper_start(std::size_t index) {
    ++helper_attempts;
    if (fail_helper.load() == static_cast<int>(index))
        throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again));
}
}
#define DATAPUMP_FAST_APPRAISAL_START_HELPER(index) before_helper_start(index)
#include "fast/ssb_acquisition_workers.hpp"
#undef DATAPUMP_FAST_APPRAISAL_START_HELPER

#include <array>
#include <barrier>
#include <chrono>
#include <iostream>
#include <latch>
#include <limits>
#include <semaphore>
#include <stdexcept>
#include <string>
#include <vector>

using datapump::fast::detail::SsbWorkPool;
namespace {
void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
template<class F> void rejects(F&& action, const char* message) {
    bool rejected = false;
    try { action(); }
    catch (const std::logic_error&) { rejected = true; }
    require(rejected, message);
}
void raise_peak(std::atomic<unsigned>& peak, unsigned value) {
    auto prior = peak.load();
    while (prior < value && !peak.compare_exchange_weak(prior, value)) {}
}

void exact_visits_reuse_and_charge() {
    SsbWorkPool pool(4);
    require(pool.worker_budget() == 4 && !pool.started_helpers(), "Pool eagerly started helpers");
    const auto empty_charge = pool.workspace_bytes();
    std::array<std::atomic<unsigned>, 17> visits{};
    std::array<std::size_t, 17> result{};
    std::atomic<unsigned> active{0}, peak{0};
    std::atomic<bool> caller_seen{false};
    const auto caller = datapump::execution::current_context();
    std::barrier first_lanes(4);
    require(pool.for_each(visits.size(), [&](std::size_t i) {
        const auto running = active.fetch_add(1) + 1;
        raise_peak(peak, running);
        if (datapump::execution::current_context() == caller) caller_seen = true;
        ++visits[i];
        if (i < 4) first_lanes.arrive_and_wait();
        result[i] = i * i + 7;
        --active;
    }), "Ordinary pool batch was cancelled");
    require(peak == 4 && caller_seen && !active, "Pool did not include the caller within its four-lane ceiling");
    for (std::size_t i = 0; i < visits.size(); ++i)
        require(visits[i] == 1 && result[i] == i * i + 7, "Pool lost or duplicated an independent index");
    require(pool.started_helpers() == 3 && !pool.serial_fallback() && !pool.start_error(),
        "Pool helper startup diagnostics disagree with actual work");
    require(pool.workspace_bytes() > empty_charge &&
        pool.reserved_bytes(4096) == pool.workspace_bytes() + 3 * 4096,
        "Idle started helpers were not charged with their retained storage and stacks");
    require(pool.reserved_bytes(std::numeric_limits<std::size_t>::max()) ==
        std::numeric_limits<std::size_t>::max(), "Pool stack charge overflowed");

    std::vector<std::size_t> second(257);
    require(pool.for_each(second.size(), [&](std::size_t i) { second[i] = 3 * i + 1; }),
        "Reused pool did not complete its next batch");
    for (std::size_t i = 0; i < second.size(); ++i)
        require(second[i] == 3 * i + 1, "Reused pool retained a prior callback or range");
    require(pool.started_helpers() == 3, "Reused pool changed its helper ceiling");
    pool.close();
    require(!pool.started_helpers() && pool.reserved_bytes(4096) == pool.workspace_bytes(),
        "Closed pool retained a live stack charge");
    require(!pool.for_each(1, [](std::size_t) { throw std::runtime_error("closed callback ran"); }),
        "Closed pool accepted a new batch");
    pool.close();
}

void lowest_index_exception_and_barrier() {
    SsbWorkPool pool(4);
    std::array<std::atomic<unsigned>, 8> visits{};
    std::atomic<unsigned> active{0};
    std::latch later_failure(1);
    std::string message;
    try {
        (void)pool.for_each(visits.size(), [&](std::size_t i) {
            struct Active {
                std::atomic<unsigned>& count;
                ~Active() { --count; }
            } guard{active};
            ++active;
            ++visits[i];
            if (i == 0) {
                later_failure.wait();
                throw std::runtime_error("index zero");
            }
            if (i == 3) {
                later_failure.count_down();
                throw std::runtime_error("index three");
            }
        });
    } catch (const std::runtime_error& error) { message = error.what(); }
    require(message == "index zero", "Pool propagated completion order instead of lowest failing index");
    require(active == 0, "Pool exception escaped while callbacks were still running");
    for (const auto& count : visits) require(count == 1, "Exception lost independent lower-index evidence");
    require(pool.for_each(1, [](std::size_t) {}), "A completed callback exception poisoned the pool");
}

void cancellation_and_serial() {
    SsbWorkPool serial(1);
    unsigned calls = 0;
    std::stop_source stopped;
    stopped.request_stop();
    require(!serial.for_each(9, [&](std::size_t) { ++calls; }, stopped.get_token()) && calls == 0,
        "Pre-cancelled work executed");
    std::stop_source during;
    require(!serial.for_each(20, [&](std::size_t i) {
        require(i == calls++, "Serial pool changed public index order");
        if (i == 3) during.request_stop();
    }, during.get_token()) && calls == 4 && !serial.started_helpers(),
        "Serial cancellation credited unstarted work or started helpers");
    require(serial.for_each(3, [&](std::size_t) { ++calls; }) && calls == 7,
        "Cancellation poisoned a later independent batch");

    SsbWorkPool parallel(4);
    std::stop_source cancel;
    std::atomic<unsigned> entered{0}, active{0};
    std::barrier first_lanes(4, [&]() noexcept { cancel.request_stop(); });
    require(!parallel.for_each(17, [&](std::size_t) {
        ++active;
        ++entered;
        first_lanes.arrive_and_wait();
        --active;
    }, cancel.get_token()), "Parallel cancellation was reported complete");
    require(entered == 4 && active == 0, "Parallel cancellation escaped its barrier or started more work");
    require(parallel.for_each(1, [](std::size_t) {}), "Cancelled pool could not be reused");
}

void rejected_nested_and_concurrent_batches() {
    SsbWorkPool pool(4);
    std::atomic<unsigned> rejected{0};
    require(pool.for_each(17, [&](std::size_t i) {
        if (i != 0) return;
        rejects([&] { (void)pool.for_each(1, [](std::size_t) {}); }, "Nested numerical batch was accepted");
        rejects([&] { pool.close(); }, "Numerical callback closed its own active pool");
        ++rejected;
    }) && rejected == 1, "Nested-batch rejection disrupted its containing batch");

    std::latch entered(1), release(1);
    std::exception_ptr thread_error;
    datapump::execution::Task controller([&] {
        try {
            require(pool.for_each(17, [&](std::size_t i) {
                if (i == 0) { entered.count_down(); release.wait(); }
            }), "Concurrent-rejection fixture was cancelled");
        } catch (...) { thread_error = std::current_exception(); }
    });
    entered.wait();
    bool concurrent_rejected = false;
    try { (void)pool.for_each(1, [](std::size_t) {}); }
    catch (const std::logic_error&) { concurrent_rejected = true; }
    release.count_down();
    controller.join();
    if (thread_error) std::rethrow_exception(thread_error);
    require(concurrent_rejected, "Concurrent numerical batch was accepted");
}

struct HelperExitObservation {
    std::atomic<bool> observed{false};
    std::binary_semaphore one_exit{0};
};
struct HelperExitProbe {
    HelperExitObservation* observation = nullptr;
    ~HelperExitProbe() {
        if (observation && !observation->observed.exchange(true)) observation->one_exit.release();
    }
};
HelperExitProbe& helper_exit_probe() {
    thread_local HelperExitProbe probe;
    return probe;
}

void external_close_barrier_and_competing_closers() {
    // This observation outlives the pool and every helper that refers to it.
    HelperExitObservation helper_exit;
    SsbWorkPool pool(4);
    const auto warm_caller = datapump::execution::current_context();
    std::barrier warm_lanes(4);
    require(pool.for_each(17, [&](std::size_t i) {
        if (datapump::execution::current_context() != warm_caller)
            helper_exit_probe().observation = &helper_exit;
        if (i < 4) warm_lanes.arrive_and_wait();
    }) && pool.started_helpers() == 3, "Close fixture did not warm all three helper exit probes");

    std::latch held_callback_entered(1), release_callback(1), closers_started(2);
    std::atomic<unsigned> active{0}, entered{0}, completed{0};
    std::array<std::exception_ptr, 3> errors{};
    bool batch_completed = true;
    datapump::execution::Task controller([&] {
        try {
            batch_completed = pool.for_each(17, [&](std::size_t i) {
                ++active;
                ++entered;
                if (i == 0) {
                    held_callback_entered.count_down();
                    release_callback.wait();
                }
                ++completed;
                --active;
            });
        } catch (...) { errors[0] = std::current_exception(); }
    });
    held_callback_entered.wait();
    std::array<datapump::execution::Task, 2> closers;
    for (std::size_t i = 0; i < closers.size(); ++i)
        closers[i] = datapump::execution::Task([&, i] {
            const bool had_active_callbacks = active.load() != 0;
            closers_started.count_down();
            try {
                require(had_active_callbacks, "External close was not requested during callback work");
                pool.close();
                require(active == 0 && entered == completed,
                    "External close returned before its callbacks joined");
            } catch (...) { errors[i + 1] = std::current_exception(); }
        });
    // An idle helper can exit only after close publishes shutdown. The held
    // callback keeps the batch busy until this actual overlap is observed;
    // announcing a close call just before invocation would not prove it.
    closers_started.wait();
    const bool close_overlapped_batch = helper_exit.one_exit.try_acquire_for(std::chrono::seconds(10));
    // Always unblock and join the fixture, even if a broken implementation
    // misses the observation. The watchdog is not a performance assertion.
    release_callback.count_down();
    for (auto& closer : closers) closer.join();
    controller.join();
    for (const auto& error : errors) if (error) std::rethrow_exception(error);
    require(close_overlapped_batch && !batch_completed,
        "External close did not actually cancel the still-active batch");
    require(!pool.started_helpers() && pool.reserved_bytes(4096) == pool.workspace_bytes() &&
        active == 0 && entered == completed,
        "Competing close operations left callbacks or helper stack charges behind");
    require(!pool.for_each(1, [](std::size_t) { throw std::runtime_error("callback escaped close"); }),
        "Externally closed pool accepted more work");
}

void startup_failure_replays_serially() {
    const auto before = helper_attempts.load();
    fail_helper = 1; // Start one actual helper, then fail before publication.
    SsbWorkPool pool(4);
    const auto caller = datapump::execution::current_context();
    std::array<unsigned, 17> visits{};
    require(pool.for_each(visits.size(), [&](std::size_t i) {
        require(datapump::execution::current_context() == caller, "Fallback batch escaped the serial caller");
        ++visits[i];
    }), "Startup fallback lost its unchanged batch");
    fail_helper = -1;
    require(helper_attempts == before + 2 && pool.serial_fallback() && !pool.started_helpers() &&
        pool.start_error() == std::errc::resource_unavailable_try_again,
        "Partial startup was not closed and reported as serial fallback");
    for (const auto count : visits) require(count == 1, "Startup fallback lost or duplicated an index");
    require(pool.for_each(2, [](std::size_t) {}) && helper_attempts == before + 2,
        "Failed startup was silently retried or blocked serial reuse");

    SsbWorkPool reused(4);
    require(reused.for_each(2, [](std::size_t) {}) && reused.started_helpers() == 1,
        "Growing-pool startup fixture did not retain its first helper");
    fail_helper = 2;
    const auto growing_before = helper_attempts.load();
    std::size_t count = 0;
    require(reused.for_each(17, [&](std::size_t i) {
        require(datapump::execution::current_context() == caller && i == count++,
            "Growing-pool fallback did not replay on the serial caller");
    }), "Growing-pool fallback lost its batch");
    fail_helper = -1;
    require(count == 17 && helper_attempts == growing_before + 2 && reused.serial_fallback() &&
        !reused.started_helpers(), "Growing-pool failure retained an old or partially started helper");
}
}

int main() try {
    rejects([] { SsbWorkPool invalid(0); }, "Zero-lane numerical pool was accepted");
    exact_visits_reuse_and_charge();
    lowest_index_exception_and_barrier();
    cancellation_and_serial();
    rejected_nested_and_concurrent_batches();
    external_close_barrier_and_competing_closers();
    startup_failure_replays_serially();
    std::cout << "Fast bounded numerical work pool contract passed\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
