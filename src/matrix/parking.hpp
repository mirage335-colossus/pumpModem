#pragma once

#include "datapump/execution.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>

namespace datapump::matrix::detail {

// One waiting place for each lane of a round. Lanes that wait on one shared
// condition return through its mutex one after another, so waking them took
// a time that grew with their number, and every lane that woke for nothing
// held that mutex against the lanes with work. Here each lane waits on its
// own condition. A wake for all lanes spreads as a tree: the caller wakes a
// few waiting lanes, and each of those wakes a few more before it returns.
// The tree is over lane numbers. Whoever reaches a lane that is not waiting
// goes on into that lane's part of the tree, so no waiting lane depends on a
// busy one.
class Parking {
public:
    explicit Parking(std::size_t lanes) : slots_(std::make_unique<Slot[]>(lanes)), lanes_(lanes) {}

    std::size_t size() const noexcept { return lanes_; }

    // Waits until the lane is woken or `timeout` has passed. `changed` reads
    // the state the lane waits for. It is read once more after the lane is
    // marked as waiting, so a change made before a wake that missed the lane
    // is not slept through. A wake posted since the lane's last wait returns
    // at once. The caller looks at the state again either way.
    template <class Changed>
    void wait(std::size_t lane, std::chrono::microseconds timeout, Changed changed) {
        auto& slot = slots_[lane];
        {
            std::lock_guard lock(slot.mutex);
            slot.waiting = true;
        }
        const bool already = changed();
        std::uint64_t wave = 0;
        std::size_t first = 0;
        {
            std::unique_lock lock(slot.mutex);
            if (!already) slot.ready.wait_for(lock, timeout, [&] { return slot.posted != slot.seen; });
            slot.waiting = false;
            slot.seen = slot.posted;
            if (slot.handed != slot.spread) {
                wave = slot.spread = slot.handed;
                first = slot.first;
            }
        }
        if (wave) spread(first, lane - first + 1, wave);
    }

    // Wakes every waiting lane numbered `first` or above.
    void wake_all(std::size_t first = 0) {
        if (first < lanes_) spread(first, 0, waves_.fetch_add(1, std::memory_order_relaxed) + 1);
    }

    // Wakes one waiting lane numbered from `first` up to `last`, and says
    // whether one was waiting. A lane already woken does not count.
    bool wake_one(std::size_t first, std::size_t last) {
        for (auto lane = first; lane < last && lane < lanes_; ++lane) {
            auto& slot = slots_[lane];
            {
                std::lock_guard lock(slot.mutex);
                if (!slot.waiting || slot.posted != slot.seen) continue;
                ++slot.posted;
            }
            slot.ready.notify_one();
            return true;
        }
        return false;
    }

private:
    struct alignas(64) Slot {
        execution::Mutex mutex;
        execution::Condition ready;
        std::uint64_t posted = 0, seen = 0; // Wakes posted to the lane, and how many it has taken.
        // The wave whose part of the tree the lane was last handed, the one
        // it last spread, and the lane that tree starts from.
        std::uint64_t handed = 0, spread = 0;
        std::size_t first = 0;
        bool waiting = false;
    };
    static constexpr std::size_t fanout = 4;

    // Position 0 is the caller, and position p is lane first + p - 1. Every
    // lane is posted the wake, waiting or not, so one about to wait returns
    // at once. A waiting lane with nothing left to spread is handed its part
    // of the tree. For any other lane the caller goes on into that part.
    void spread(std::size_t first, std::size_t position, std::uint64_t wave) {
        for (auto child = fanout * position + 1; child <= fanout * position + fanout; ++child) {
            const auto lane = first + child - 1;
            if (lane >= lanes_) return;
            auto& slot = slots_[lane];
            bool waiting = false, handed = false;
            {
                std::lock_guard lock(slot.mutex);
                ++slot.posted;
                waiting = slot.waiting;
                if (waiting && slot.handed == slot.spread) {
                    slot.handed = wave;
                    slot.first = first;
                    handed = true;
                }
            }
            if (waiting) slot.ready.notify_one();
            if (!handed) spread(first, child, wave);
        }
    }

    std::unique_ptr<Slot[]> slots_;
    std::size_t lanes_;
    std::atomic<std::uint64_t> waves_{0};
};

} // namespace datapump::matrix::detail
