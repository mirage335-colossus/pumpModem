#pragma once

#include "frame.hpp"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

namespace datapump::virtual_radio {

// Optional local headphone/speaker tap. It is fed from the already mixed
// receive samples and has no access to station transmit controls.
class Speaker {
public:
    explicit Speaker(std::string device);
    ~Speaker();
    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

    void push(const Samples&, const Radio&, unsigned speed);
    bool failed() const noexcept { return failed_.load(); }

private:
    std::string device_;
    std::mutex mutex_;
    std::condition_variable_any ready_;
    std::deque<Samples> queue_;
    std::jthread worker_;
    std::atomic_bool failed_{false};
    std::atomic_uint speed_{1};
    void run(std::stop_token);
};

} // namespace datapump::virtual_radio
