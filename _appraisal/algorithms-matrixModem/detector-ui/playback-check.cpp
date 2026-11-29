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

    timeline.set_speed(PlaybackSpeed::OneFifth, 12);
    passed &= verify("speed change preserves source position",
                     near(timeline.source_seconds(12), 20.48)
                         && near(timeline.source_seconds(14), 20.88));

    timeline.pause(14);
    passed &= verify("pause holds source time and stops the clock",
                     near(timeline.source_seconds(25), 20.88)
                         && timeline.state(25) == PlaybackState::Paused);

    timeline.play(25);
    passed &= verify("resume continues from the paused source position",
                     near(timeline.source_seconds(27), 21.28));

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

    timeline.set_speed(PlaybackSpeed::Fivefold, 33);
    passed &= verify("fivefold replay uses source seconds per wall second",
                     near(timeline.source_seconds(34), 5));

    PlaybackTimeline with_trailing_receipt(2.24, 12, 64, 0.16);
    with_trailing_receipt.play(0);
    passed &= verify("three-second replay shows rows before final receipt",
                     with_trailing_receipt.reached_rows(2.99) == 12
                         && with_trailing_receipt.source_seconds(2.99) < 2.24
                         && with_trailing_receipt.state(2.99) == PlaybackState::Playing);
    passed &= verify("three-second replay ends exactly at final receipt",
                     near(with_trailing_receipt.source_seconds(3.0), 2.24)
                         && with_trailing_receipt.reached_rows(3.0) == 12
                         && with_trailing_receipt.state(3.0) == PlaybackState::Finished);

    with_trailing_receipt.restart(4.0);
    with_trailing_receipt.set_speed(PlaybackSpeed::FitToThirtySeconds, 4.0);
    passed &= verify("thirty-second replay shows rows before final receipt",
                     with_trailing_receipt.reached_rows(33.99) == 12
                         && with_trailing_receipt.source_seconds(33.99) < 2.24
                         && with_trailing_receipt.state(33.99) == PlaybackState::Playing);
    passed &= verify("thirty-second replay ends exactly at final receipt",
                     near(with_trailing_receipt.source_seconds(34.0), 2.24)
                         && with_trailing_receipt.reached_rows(34.0) == 12
                         && with_trailing_receipt.state(34.0) == PlaybackState::Finished);

    with_trailing_receipt.restart(40.0);
    with_trailing_receipt.set_speed(PlaybackSpeed::OneFifth, 40.0);
    passed &= verify("one-fifth replay is 0.20 source seconds per second",
                     near(with_trailing_receipt.source_seconds(41.0), 0.20));
    with_trailing_receipt.set_speed(PlaybackSpeed::Normal, 41.0);
    passed &= verify("normal replay is one source second per second",
                     near(with_trailing_receipt.source_seconds(42.0), 1.20));
    with_trailing_receipt.set_speed(PlaybackSpeed::Fivefold, 42.0);
    passed &= verify("fivefold speed change keeps the source position",
                     near(with_trailing_receipt.source_seconds(42.0), 1.20)
                         && near(with_trailing_receipt.source_seconds(42.1), 1.70));

    PlaybackTimeline blind(4.0, 12, 8, 0.16, 1.345);
    blind.set_speed(PlaybackSpeed::Normal, 0.0);
    blind.play(0.0);
    passed &= verify("blind replay advances through the leading capture interval",
                     near(blind.source_seconds(1.345), 1.345)
                         && blind.reached_rows(1.345) == 0
                         && blind.reached_rows(1.504) == 0
                         && blind.maximum_first_row(1.504) == 0);
    passed &= verify("first blind row is shown only after the estimated aperture ends",
                     blind.reached_rows(1.505) == 1
                         && blind.visible_acquired_rows(1.505) == 1);
    passed &= verify("blind capture tail advances after every row is visible",
                     blind.reached_rows(3.265) == 12
                         && blind.first_row(3.265) == 4
                         && blind.state(3.265) == PlaybackState::Playing
                         && blind.state(4.0) == PlaybackState::Finished);

    blind.restart(5.0);
    blind.set_speed(PlaybackSpeed::FitToThreeSeconds, 5.0);
    passed &= verify("blind three-second replay spans leading capture and trailing receipts",
                     blind.reached_rows(6.0) == 0
                         && near(blind.source_seconds(7.0), 8.0 / 3.0)
                         && blind.reached_rows(7.0) == 8
                         && blind.reached_rows(8.0) == 12
                         && blind.state(8.0) == PlaybackState::Finished);

    return passed ? 0 : 1;
}
