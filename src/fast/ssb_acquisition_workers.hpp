#pragma once

#include "datapump/execution.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <functional>
#include <limits>
#include <mutex>
#include <new>
#include <stdexcept>
#include <stop_token>
#include <system_error>
#include <utility>
#include <vector>

namespace datapump::fast::detail {

// One receiver owns this pool and lends it to its numerical stages. A batch
// borrows its callable only until for_each returns; workers never retain an
// input view or a result after that barrier. The calling task is one lane.
class SsbWorkPool {
    struct Helper {
        execution::Task task;
        execution::Context context = 0;
    };
public:
    explicit SsbWorkPool(unsigned total_lanes) : lanes_(total_lanes) {
        if (!lanes_) throw std::invalid_argument("Fast SSB numerical pool needs at least one lane");
    }
    ~SsbWorkPool() { close(); }
    SsbWorkPool(const SsbWorkPool&) = delete;
    SsbWorkPool& operator=(const SsbWorkPool&) = delete;

    bool for_each(std::size_t count, const std::function<void(std::size_t)>& action,
                  std::stop_token stop = {}) {
        std::unique_lock lock(mutex_);
        if (busy_) throw std::logic_error("Fast SSB numerical pool does not allow nested or concurrent batches");
        if (!action) throw std::invalid_argument("Fast SSB numerical pool needs an action");
        if (shutdown_.stop_requested() || stop.stop_requested()) return false;
        if (!count) return true;
        busy_ = true;
        controller_ = execution::current_context();
        try {
            start_helpers(count, lock);
        } catch (...) {
            busy_ = false;
            controller_ = 0;
            ready_.notify_all();
            throw;
        }
        if (shutdown_.stop_requested() || stop.stop_requested()) {
            busy_ = false;
            controller_ = 0;
            ready_.notify_all();
            return false;
        }
        action_ = &action;
        count_ = count;
        next_ = 0;
        // A few chunks per lane balance the triangular QR work without a
        // lock operation for every individual source column.
        grain_ = std::max<std::size_t>(1, count / (4ULL * (helpers_.size() + 1)));
        batch_stop_ = stop;
        failure_ = {};
        failure_index_ = count;
        published_ = true;
        ready_.notify_all();
        drain(lock);
        ready_.wait(lock, [&] { return active_chunks_ == 0; });
        const auto failure = failure_;
        const bool complete = !shutdown_.stop_requested() && !stop.stop_requested();
        published_ = false;
        action_ = nullptr;
        batch_stop_ = {};
        failure_ = {};
        busy_ = false;
        controller_ = 0;
        ready_.notify_all();
        lock.unlock();
        if (failure) std::rethrow_exception(failure);
        return complete;
    }

    unsigned worker_budget() const noexcept { return lanes_; }
    unsigned started_helpers() const {
        std::lock_guard lock(mutex_);
        return static_cast<unsigned>(helpers_.size());
    }
    bool serial_fallback() const {
        std::lock_guard lock(mutex_);
        return fallback_;
    }
    std::error_code start_error() const {
        std::lock_guard lock(mutex_);
        return start_error_;
    }
    std::size_t workspace_bytes() const {
        std::lock_guard lock(mutex_);
        return workspace_locked();
    }
    std::size_t reserved_bytes(std::size_t stack_bytes) const {
        std::lock_guard lock(mutex_);
        const auto owned = workspace_locked();
        const auto limit = std::numeric_limits<std::size_t>::max();
        if (helpers_.size() && stack_bytes > (limit - owned) / helpers_.size()) return limit;
        return owned + helpers_.size() * stack_bytes;
    }

    // An external owner may cancel and close a batch; its executing callbacks
    // finish before the helpers are joined. Closing from one of this pool's
    // own callbacks is a programming error, just like a nested batch.
    void close() {
        {
            std::lock_guard lock(mutex_);
            const auto context = execution::current_context();
            if (busy_ && (context == controller_ || std::ranges::any_of(helpers_,
                    [&](const Helper& helper) { return helper.context == context; })))
                throw std::logic_error("Fast SSB numerical pool cannot close inside its own callback");
            shutdown_.request_stop();
            ready_.notify_all();
        }
        // Multiple external close requests share one join operation.
        std::lock_guard closing(close_mutex_);
        std::unique_lock lock(mutex_);
        ready_.wait(lock, [&] { return !busy_; });
        stop_helpers(lock);
    }

private:
    bool work_ready() const {
        return published_ && next_ < count_ && !batch_stop_.stop_requested() && !shutdown_.stop_requested();
    }

    void start_helpers(std::size_t count, std::unique_lock<execution::Mutex>& lock) {
        if (fallback_) return;
        const auto wanted = std::min<std::size_t>(lanes_ - 1, count - 1);
        try {
            helpers_.reserve(wanted);
            while (helpers_.size() < wanted) {
                const auto index = helpers_.size();
                // No batch is published while new helpers are being started.
                // The mutex also prevents a helper inspecting its slot before
                // emplace_back has completed.
#ifdef DATAPUMP_FAST_APPRAISAL_START_HELPER
                DATAPUMP_FAST_APPRAISAL_START_HELPER(index);
#endif
                helpers_.push_back({execution::Task([this, index] { run(index); }), 0});
            }
        } catch (const std::system_error& error) {
            fallback_ = true;
            start_error_ = error.code();
            stop_helpers(lock);
        } catch (const std::bad_alloc&) {
            fallback_ = true;
            start_error_ = std::make_error_code(std::errc::not_enough_memory);
            stop_helpers(lock);
        }
    }

    void stop_helpers(std::unique_lock<execution::Mutex>& lock) {
        helpers_stopping_ = true;
        ready_.notify_all();
        lock.unlock();
        for (auto& helper : helpers_) if (helper.task.joinable()) helper.task.join();
        lock.lock();
        helpers_.clear();
        helpers_stopping_ = false;
    }

    void drain(std::unique_lock<execution::Mutex>& lock) {
        while (work_ready()) {
            const auto first = next_;
            const auto end = first + std::min(grain_, count_ - first);
            next_ = end;
            ++active_chunks_;
            const auto* const action = action_;
            const auto stop = batch_stop_;
            lock.unlock();
            std::exception_ptr failure;
            auto failed_index = end;
            for (auto i = first; i < end; ++i) {
                if (stop.stop_requested() || shutdown_.stop_requested()) break;
                try { (*action)(i); }
                catch (...) {
                    // Continue independent work so exception order is the
                    // public index order, not thread completion order.
                    if (!failure) { failure = std::current_exception(); failed_index = i; }
                }
            }
            lock.lock();
            if (failure && failed_index < failure_index_) {
                failure_ = std::move(failure);
                failure_index_ = failed_index;
            }
            --active_chunks_;
            ready_.notify_all();
        }
    }

    void run(std::size_t index) {
        std::unique_lock lock(mutex_);
        helpers_[index].context = execution::current_context();
        for (;;) {
            ready_.wait(lock, [&] { return helpers_stopping_ || shutdown_.stop_requested() || work_ready(); });
            if (helpers_stopping_ || shutdown_.stop_requested()) return;
            drain(lock);
        }
    }

    std::size_t workspace_locked() const noexcept {
        // The execution abstraction owns each helper's launch closure and
        // stop bookkeeping. Charge a conservative allowance in addition to
        // actual retained task slots; stacks are charged separately.
        constexpr std::size_t launch_bytes = 256;
        const auto limit = std::numeric_limits<std::size_t>::max();
        auto bytes = sizeof(*this);
        if (helpers_.capacity() > (limit - bytes) / sizeof(Helper)) return limit;
        bytes += helpers_.capacity() * sizeof(Helper);
        if (helpers_.size() > (limit - bytes) / launch_bytes) return limit;
        return bytes + helpers_.size() * launch_bytes;
    }

    const unsigned lanes_;
    mutable execution::Mutex mutex_;
    execution::Mutex close_mutex_;
    execution::StopCondition ready_;
    std::stop_source shutdown_;
    std::vector<Helper> helpers_;
    bool busy_ = false, published_ = false, helpers_stopping_ = false, fallback_ = false;
    execution::Context controller_ = 0;
    const std::function<void(std::size_t)>* action_ = nullptr;
    std::stop_token batch_stop_;
    std::size_t count_ = 0, next_ = 0, grain_ = 1, active_chunks_ = 0;
    std::size_t failure_index_ = 0;
    std::exception_ptr failure_;
    std::error_code start_error_;
};

} // namespace datapump::fast::detail
