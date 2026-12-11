#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <ratio>

namespace datapump::gui::matrix_ui {

// Counts completed work when progress is published to the GUI.
// Coalescing within a tenth of a second bounds history during fast replay.
class ActivityWindow {
public:
    using Clock = std::chrono::steady_clock;
    using Counts = std::array<std::uint64_t, 2>;

    void begin_session() { previous_ = {}; }

    void reset() {
        buckets_.clear();
        previous_ = {};
        recent_ = {};
        ++revision_;
    }

    void update(Counts cumulative, Clock::time_point now) {
        const auto current = std::chrono::floor<Resolution>(now);
        const auto before = recent_;
        while (!buckets_.empty() && current - buckets_.front().time >= std::chrono::seconds(10)) {
            for (std::size_t i = 0; i < recent_.size(); ++i) recent_[i] -= buckets_.front().counts[i];
            buckets_.pop_front();
        }
        Counts delta{};
        for (std::size_t i = 0; i < recent_.size(); ++i) {
            delta[i] = cumulative[i] >= previous_[i] ? cumulative[i] - previous_[i] : cumulative[i];
            recent_[i] += delta[i];
        }
        previous_ = cumulative;
        if (delta != Counts{}) {
            if (buckets_.empty() || buckets_.back().time != current) buckets_.push_back({current, {}});
            for (std::size_t i = 0; i < recent_.size(); ++i) buckets_.back().counts[i] += delta[i];
        }
        if (recent_ != before) ++revision_;
    }

    const Counts& recent() const { return recent_; }
    std::uint64_t revision() const { return revision_; }

private:
    using Resolution = std::chrono::duration<std::int64_t, std::deci>;
    struct Bucket {
        std::chrono::time_point<Clock, Resolution> time;
        Counts counts;
    };
    std::deque<Bucket> buckets_;
    Counts previous_{}, recent_{};
    std::uint64_t revision_ = 0;
};

} // namespace datapump::gui::matrix_ui
