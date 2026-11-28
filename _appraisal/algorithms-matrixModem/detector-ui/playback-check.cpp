#include "playback.hpp"

#include <cmath>
#include <cstdio>

namespace {
using matrix_detector_mockup::PlaybackSpeed;
using matrix_detector_mockup::PlaybackState;
using matrix_detector_mockup::PlaybackTimeline;

bool near(double left, double right) {
    return std::abs(left - right) < 1e-9;
}

bool verify(const char* name, bool passed) {
    std::printf("%s: %s\n", name, passed ? "PASS" : "FAIL");
    return passed;
}
} // namespace

int main() {
    bool passed = true;
    PlaybackTimeline timeline(30.72, 192);
    passed &= verify("starts at zero with no revealed samples",
                     near(timeline.source_seconds(0), 0)
                         && timeline.reached_rows(0) == 0
                         && timeline.visible_acquired_rows(0) == 0
                         && timeline.state(0) == PlaybackState::Paused);

    timeline.play(10);
    passed &= verify("fit mode reveals rows along the three-second replay",
                     near(timeline.source_seconds(11.5), 15.36)
                         && timeline.reached_rows(11.5) == 96
                         && timeline.first_row(11.5) == 32
                         && timeline.visible_acquired_rows(11.5) == 64);

    timeline.scroll_to_first_row(10, 11.5);
    passed &= verify("manual scroll holds its history anchor as replay advances",
                     !timeline.following()
                         && timeline.first_row(12) == 10);

    timeline.set_speed(PlaybackSpeed::Half, 12);
    passed &= verify("speed change preserves source position",
                     near(timeline.source_seconds(12), 20.48)
                         && near(timeline.source_seconds(14), 21.48));

    timeline.pause(14);
    passed &= verify("pause holds source time and stops the clock",
                     near(timeline.source_seconds(25), 21.48)
                         && timeline.state(25) == PlaybackState::Paused);

    timeline.play(25);
    passed &= verify("resume continues from the paused source position",
                     near(timeline.source_seconds(27), 22.48));

    timeline.follow(27);
    passed &= verify("follow moves the view to the acquired tail",
                     timeline.following()
                         && timeline.first_row(27) == timeline.maximum_first_row(27));

    timeline.restart(30);
    passed &= verify("restart clears playback and history position",
                     near(timeline.source_seconds(30), 0)
                         && timeline.reached_rows(30) == 0
                         && timeline.first_row(30) == 0
                         && timeline.following());
    timeline.set_speed(PlaybackSpeed::FitToThreeSeconds, 30);

    passed &= verify("playback finishes at the trace end",
                     near(timeline.source_seconds(33), 30.72)
                         && timeline.reached_rows(33) == 192
                         && timeline.state(33) == PlaybackState::Finished);

    timeline.play(33);
    passed &= verify("play at the end restarts the trace",
                     near(timeline.source_seconds(33), 0)
                         && timeline.state(33) == PlaybackState::Playing);

    timeline.set_speed(PlaybackSpeed::Double, 33);
    passed &= verify("faster replay uses source seconds per wall second",
                     near(timeline.source_seconds(34), 2));

    PlaybackTimeline with_trailing_receipt(2.24, 12, 64, 3.0, 0.16);
    with_trailing_receipt.play(0);
    const double before_receipt_wall_seconds = 3.0 * 1.92 / 2.24 + 0.01;
    passed &= verify("all source rows appear before trailing receiver receipt ends",
                     with_trailing_receipt.reached_rows(before_receipt_wall_seconds) == 12
                         && with_trailing_receipt.source_seconds(before_receipt_wall_seconds) < 2.24
                         && with_trailing_receipt.state(before_receipt_wall_seconds) == PlaybackState::Playing);

    return passed ? 0 : 1;
}
