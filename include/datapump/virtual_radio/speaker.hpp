#pragma once

#include "frame.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace datapump::audio {struct Device;}

namespace datapump::virtual_radio {

// Optional local headphone/speaker tap. It is fed from the already mixed
// receive samples and has no access to station transmit controls.
class Speaker {
public:
    struct Hooks {
        std::function<void(const std::function<std::size_t(std::span<float>)>&,
                           std::stop_token)> playback;
    };
    explicit Speaker(std::string device, Hooks hooks={});
    ~Speaker();
    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

    void push(const Samples&, const Radio&, unsigned speed);
    // Locally monitor the guest's submitted 48 kHz transmit baseband.
    void push_transmit(const Samples&, unsigned speed);
    // Drop queued and filter history after a station time discontinuity.
    void reset() noexcept;
    bool failed() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Same choices presented by the virtual transceiver's Audio device row.
std::vector<audio::Device> speaker_devices();

} // namespace datapump::virtual_radio
