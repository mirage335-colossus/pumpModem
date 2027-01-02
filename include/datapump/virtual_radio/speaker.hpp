#pragma once

#include "frame.hpp"
#include <atomic>
#include <cstdint>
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
    struct Stats {
        std::uint64_t underruns=0;
        std::uint64_t dropped=0;
        unsigned queued=0;
        bool started=false;
    };

    struct Hooks {
        std::function<void(const std::function<std::size_t(std::span<float>)>&,
                           std::stop_token)> playback;
        // Fraction of the selected speed used for a complete device pull.
        // Runs on the sink thread, before that pull returns.
        std::function<void(double)> playback_ratio;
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
    Stats stats() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Same choices presented by the virtual transceiver's Audio device row.
std::vector<audio::Device> speaker_devices();

} // namespace datapump::virtual_radio
