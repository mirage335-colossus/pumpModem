#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace datapump::fast::detail {

inline constexpr std::uint64_t completion_unlock_seconds = 45;
inline constexpr std::uint64_t completion_degraded_seconds = 90;

// Receiver policy. All positions use the delivered input PCM clock. The
// caller supplies contiguous, scored intervals after confirmed acquisition.
// Transport waits, missing input and unprocessed queue data supply no ticks.
class CompletionWatch {
public:
    enum class Lock { unlocked, possible, locked };

    explicit CompletionWatch(std::uint32_t sample_rate) noexcept : rate_(sample_rate) {}

    void arm(std::uint64_t tick) noexcept {
        cursor_ = tick;
        unlocked_ = 0;
        clear_degraded();
        armed_ = true;
    }

    void interrupt() noexcept { armed_ = false; }
    bool armed() const noexcept { return armed_; }

    // A plausible physical signal breaks a continuous absence run even when
    // its address is unknown. Mostly confirmed lock over half the degraded
    // horizon establishes recovery. Individual good apertures cannot erase
    // a loss episode, and individual weak apertures cannot keep it alive
    // throughout an otherwise healthy transmission.
    bool observe(std::uint64_t past, Lock state) noexcept {
        if (!armed_ || !rate_ || past <= cursor_) return false;
        const auto span = past - cursor_;
        cursor_ = past;

        const bool unconfirmed = state != Lock::locked;
        unlocked_ = state == Lock::unlocked ? unlocked_ + span : 0;
        if (!unconfirmed && !degraded_) return false;
        degraded_ = true;
        return unlocked_ >= completion_unlock_seconds * rate_ ||
            observe_degraded(span, unconfirmed);
    }

private:
    void clear_degraded() noexcept {
        degraded_ = false;
        head_ = filled_ = second_ticks_ = second_unconfirmed_ = 0;
        recent_unconfirmed_ = recovery_unconfirmed_ = 0;
    }

    bool degraded_due() const noexcept {
        return filled_ == history_.size() &&
            recent_unconfirmed_ > completion_degraded_seconds * rate_ / 2;
    }

    // Use exact sample totals in one-second buckets. Checking each complete
    // second bounds storage and keeps old good intervals out of the decision.
    bool observe_degraded(std::uint64_t span, bool unconfirmed) noexcept {
        constexpr auto recovery_seconds = completion_degraded_seconds / 2;
        while (span) {
            const auto ticks = static_cast<std::uint32_t>(std::min<std::uint64_t>(span, rate_ - second_ticks_));
            second_ticks_ += ticks;
            if (unconfirmed) second_unconfirmed_ += ticks;
            span -= ticks;
            if (second_ticks_ != rate_) continue;
            if (filled_ >= recovery_seconds) {
                const auto oldest = (head_ + history_.size() - recovery_seconds) % history_.size();
                recovery_unconfirmed_ -= history_[oldest];
            }
            if (filled_ == history_.size()) recent_unconfirmed_ -= history_[head_];
            else ++filled_;
            history_[head_] = second_unconfirmed_;
            recent_unconfirmed_ += second_unconfirmed_;
            recovery_unconfirmed_ += second_unconfirmed_;
            head_ = (head_ + 1) % history_.size();
            second_ticks_ = second_unconfirmed_ = 0;
            // Older lock may still dominate the recovery window just as a
            // signal disappears. Only current confirmed lock can establish
            // recovery and clear the accumulated loss-of-lock evidence.
            if (!unconfirmed && filled_ >= recovery_seconds &&
                recovery_unconfirmed_ * 2 < recovery_seconds * rate_) {
                clear_degraded();
                return false;
            }
            if (unconfirmed && degraded_due()) return true;
        }
        // Earlier loss can make the deadline due, but a presently verified
        // physical lock blocks completion. Check again on the first new
        // unconfirmed aperture, even inside the same one-second bucket.
        return unconfirmed && degraded_due();
    }

    std::uint32_t rate_;
    std::uint64_t cursor_ = 0, unlocked_ = 0;
    std::array<std::uint32_t, completion_degraded_seconds> history_{};
    std::size_t head_ = 0, filled_ = 0;
    std::uint32_t second_ticks_ = 0, second_unconfirmed_ = 0;
    std::uint64_t recent_unconfirmed_ = 0, recovery_unconfirmed_ = 0;
    bool armed_ = false, degraded_ = false;
};

} // namespace datapump::fast::detail
