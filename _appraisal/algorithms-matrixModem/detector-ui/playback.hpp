#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace matrix_detector_mockup {

enum class PlaybackSpeed {
    FitToThreeSeconds,
    FitToThirtySeconds,
    OneFifth,
    Normal,
    Fivefold
};

enum class PlaybackState {
    Paused,
    Playing,
    Finished
};

// Maps a completed trace onto a replay clock. The caller supplies monotonic
// seconds, which keeps the class deterministic and independent of FLTK.
class PlaybackTimeline {
public:
    PlaybackTimeline(double source_duration_seconds,
                     std::size_t source_rows,
                     std::size_t visible_rows = 64,
                     double row_duration_seconds = 0.0,
                     double row_origin_seconds = 0.0)
        : duration_(std::max(0.0, source_duration_seconds)),
          total_rows_(source_rows),
          visible_rows_(std::max<std::size_t>(1, visible_rows)),
          row_origin_(std::clamp(row_origin_seconds, 0.0, duration_)),
          row_duration_(row_duration_seconds > 0
                            ? row_duration_seconds
                            : source_rows > 0
                                  ? (duration_ - row_origin_) / static_cast<double>(source_rows)
                                  : 0.0),
          speed_(PlaybackSpeed::FitToThreeSeconds) {}

    void play(double now_seconds) {
        if (source_position(now_seconds) >= duration_) {
            source_position_ = 0;
            anchor_time_ = now_seconds;
        } else {
            source_position_ = source_position(now_seconds);
            anchor_time_ = now_seconds;
        }
        playing_ = duration_ > 0;
        update_follow_tail(now_seconds);
    }

    void pause(double now_seconds) {
        source_position_ = source_position(now_seconds);
        anchor_time_ = now_seconds;
        playing_ = false;
    }

    void restart(double now_seconds) {
        source_position_ = 0;
        anchor_time_ = now_seconds;
        playing_ = duration_ > 0;
        following_ = true;
        first_row_ = 0;
    }

    void set_speed(PlaybackSpeed speed, double now_seconds) {
        source_position_ = source_position(now_seconds);
        anchor_time_ = now_seconds;
        speed_ = speed;
    }

    double source_seconds(double now_seconds) const {
        return source_position(now_seconds);
    }

    std::size_t reached_rows(double now_seconds) const {
        if (total_rows_ == 0 || row_duration_ <= 0) return 0;
        const double elapsed = source_position(now_seconds) - row_origin_;
        const double supported = std::floor(elapsed / row_duration_ + 1e-10);
        return std::min(total_rows_, static_cast<std::size_t>(std::max(0.0, supported)));
    }

    std::size_t visible_rows() const {
        return std::min(visible_rows_, total_rows_);
    }

    std::size_t visible_acquired_rows(double now_seconds) const {
        const auto first = first_row(now_seconds);
        const auto reached = reached_rows(now_seconds);
        if (reached <= first) return 0;
        return std::min(visible_rows(), reached - first);
    }

    std::size_t first_row(double now_seconds) const {
        if (following_) return maximum_first_row(now_seconds);
        return std::min(first_row_, maximum_first_row(now_seconds));
    }

    std::size_t maximum_first_row(double now_seconds) const {
        const auto reached = reached_rows(now_seconds);
        return reached > visible_rows() ? reached - visible_rows() : 0;
    }

    std::size_t total_rows() const { return total_rows_; }
    double duration_seconds() const { return duration_; }
    PlaybackSpeed speed() const { return speed_; }
    bool following() const { return following_; }

    PlaybackState state(double now_seconds) const {
        if (duration_ > 0 && source_position(now_seconds) >= duration_)
            return PlaybackState::Finished;
        return playing_ ? PlaybackState::Playing : PlaybackState::Paused;
    }

    void scroll_to_first_row(std::size_t requested_first_row, double now_seconds) {
        first_row_ = std::min(requested_first_row, maximum_first_row(now_seconds));
        following_ = false;
    }

    void follow(double now_seconds) {
        following_ = true;
        update_follow_tail(now_seconds);
    }

private:
    double duration_{};
    std::size_t total_rows_{};
    std::size_t visible_rows_{};
    double row_origin_{};
    double row_duration_{};
    PlaybackSpeed speed_{};
    double source_position_{};
    double anchor_time_{};
    std::size_t first_row_{};
    bool playing_{};
    bool following_{true};

    double rate() const {
        switch (speed_) {
        case PlaybackSpeed::FitToThreeSeconds: return duration_ / 3.0;
        case PlaybackSpeed::FitToThirtySeconds: return duration_ / 30.0;
        case PlaybackSpeed::OneFifth: return 0.20;
        case PlaybackSpeed::Normal: return 1.0;
        case PlaybackSpeed::Fivefold: return 5.0;
        }
        return 1.0;
    }

    double source_position(double now_seconds) const {
        if (!playing_) return source_position_;
        const double elapsed = std::max(0.0, now_seconds - anchor_time_);
        if (speed_ == PlaybackSpeed::FitToThreeSeconds
            || speed_ == PlaybackSpeed::FitToThirtySeconds) {
            const double remaining = std::max(0.0, duration_ - source_position_);
            const double finish_after = remaining / rate();
            const double endpoint_tolerance = 1e-12 * std::max(1.0, finish_after);
            if (elapsed + endpoint_tolerance >= finish_after) return duration_;
        }
        return std::min(duration_, source_position_ + elapsed * rate());
    }

    void update_follow_tail(double now_seconds) {
        if (following_) first_row_ = maximum_first_row(now_seconds);
    }
};

} // namespace matrix_detector_mockup
