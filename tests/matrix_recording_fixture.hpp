#pragma once

#include "gui/matrix/pass_recording.hpp"

#include <chrono>
#include <stdexcept>
#include <thread>

namespace datapump::test {

// Offline generation can outrun the bounded 32-block live recorder.
// Drain each half-queue against actual writer progress. Never pace the
// live callback or treat a writer stall as a gap in the source signal.
class FixtureAudioWriter {
public:
    explicit FixtureAudioWriter(gui::matrix_ui::PassRecording& recording) : recording_(recording) {}

    void audio(const matrix::RecordedCapture& block) {
        recording_.audio(block);
        submitted_ += block.pcm.size();
        if (++blocks_ % 16) return;
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (recording_.written_samples() < submitted_) {
            if (std::chrono::steady_clock::now() >= until)
                throw std::runtime_error("Fixture write stalled. " + recording_.status());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

private:
    gui::matrix_ui::PassRecording& recording_;
    std::uint64_t submitted_{}, blocks_{};
};

} // namespace datapump::test
