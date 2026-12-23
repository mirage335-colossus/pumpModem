#pragma once

#include "datapump/audio.hpp"
#include <functional>
#include <stop_token>
#include <string>
#include <utility>

namespace datapump::gui::matrix_ui {

// Own one ordinary native-rate input stream. The observer receives a zero-rate
// end marker at each discontinuity and on every exit. An empty block with a
// nonzero rate starts a segment. No output stream is opened.
inline void capture_satellite(const std::string& device, audio::CaptureMonitor observer,
                              std::function<void()> on_ready, std::stop_token stop, bool exclusive_audio=false,
                              audio::ChannelMode channels=audio::ChannelMode::left_mono) {
    if (!observer) throw Error("Satellite capture requires an audio observer");
    struct Segment {
        const audio::CaptureMonitor& observer;
        bool active=false;
        void end() noexcept {
            if (!active) return;
            active=false;
            try { observer({},0); } catch (...) {}
        }
        ~Segment() { end(); }
    } segment{observer};
    // Clear any prior segment before opening the device, including on failure.
    observer({},0);
    std::uint32_t rate=0;
    bool announced=false;
    audio::Options options;
    options.capture_channels=channels;
    options.exclusive=exclusive_audio;
    options.capture_rate_mode=audio::CaptureRateMode::native;
    options.minimum_hardware_rate=8000;
    options.maximum_hardware_rate=192000;
    options.capture_discontinuity=[&] { segment.end(); };
    audio::capture(48000,device,[&](std::span<const float> pcm) {
        if(stop.stop_requested())return false;
        if(pcm.empty())return true;
        if(!rate)throw Error("Satellite capture did not report a native sample rate");
        if(!segment.active) {
            segment.active=true;
            observer({},rate);
            if(!announced) {
                announced=true;
                if(on_ready)on_ready();
            }
        }
        observer(pcm,rate);
        return !stop.stop_requested();
    },stop,[&](const audio::StreamFormat& format) {
        if(format.logical_rate!=format.hardware_rate||format.logical_rate<8000||format.logical_rate>192000)
            throw Error("Satellite capture requires native mono audio at 8–192 kHz");
        if(rate!=format.logical_rate) {
            segment.end();
            rate=format.logical_rate;
        }
    },std::move(options));
}

}
