#pragma once

#include "datapump/fast/simulation.hpp"
#include <functional>
#include <span>
#include <stop_token>

namespace datapump::gui::audio_loopback {
// Run 8 kHz mono practice PCM through the measured 48 kHz converter and
// channel path. The receiver gets consecutive 8 kHz blocks including tails.
// No device is opened. Cancellation may leave a partial report.
fast::SimulationReport simulate(std::span<const float> pcm,const fast::SimulationSettings& settings,
    const std::function<void(std::span<const float>,const fast::SimulationReport&)>& receive,
    std::stop_token stop={});
}
