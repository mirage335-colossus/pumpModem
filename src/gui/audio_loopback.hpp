#pragma once

#include "datapump/fast/simulation.hpp"
#include <functional>
#include <memory>
#include <span>
#include <stop_token>

namespace datapump::gui::audio_loopback {
// Continuous measured cable path for local practice. One owner supplies
// consecutive 8 kHz blocks, including silence between marks. The callback
// receives zero or more blocks of at most 1024 samples synchronously.
// Destroy and recreate the instance at a stream discontinuity. This discards
// the converters' pending lookahead, just as a capture discontinuity does.
class Cable {
public:
    Cable();
    ~Cable();
    Cable(const Cable&)=delete;
    Cable& operator=(const Cable&)=delete;
    void push(std::span<const float> pcm,const std::function<void(std::span<const float>)>& receive);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Run 8 kHz mono practice PCM through the measured 48 kHz converter and
// channel path. The receiver gets consecutive 8 kHz blocks including tails.
// No device is opened. Cancellation may leave a partial report.
fast::SimulationReport simulate(std::span<const float> pcm,const fast::SimulationSettings& settings,
    const std::function<void(std::span<const float>,const fast::SimulationReport&)>& receive,
    std::stop_token stop={});
}
