#pragma once

#include <chrono>
#include <memory>
#include <string>

namespace datapump::legacy {
// Local straight-key practice. Call the control methods from one UI owner.
// Only start_audio opens an output device. No radio control is performed.
class MorsePractice {
public:
    using Clock=std::chrono::steady_clock;
    MorsePractice();
    ~MorsePractice();
    MorsePractice(const MorsePractice&)=delete;
    MorsePractice& operator=(const MorsePractice&)=delete;
    // 5–60 WPM and 300–1200 Hz. Changing settings releases an active key.
    void configure(unsigned wpm,double tone_hz);
    void key(bool down,Clock::time_point now=Clock::now());
    void tick(Clock::time_point now=Clock::now());
    // Enter one explicit element, useful for dot/dash keyboard buttons.
    void element(bool dash,Clock::time_point now=Clock::now());
    void clear();
    std::string text() const;
    std::string marks() const;
    bool down() const;
    void start_audio(std::string device);
    void stop_audio();
    bool audio_active() const;
    std::string error() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
