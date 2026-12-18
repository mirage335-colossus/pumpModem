#pragma once
#include "datapump/legacy/modem.hpp"
#include <cstddef>
#include <functional>
#include <memory>

namespace datapump::legacy {
// One continuous, mono 8 kHz input. Call reset on a real capture discontinuity.
// Callbacks borrow text only for the duration of the call. A fixed Config
// identifies a decoder track until that transmission has gone quiet.
class SignalBrowser {
public:
    using Callback=std::function<void(Config,std::string_view)>;
    SignalBrowser(unsigned squelch,Callback);
    ~SignalBrowser();
    SignalBrowser(const SignalBrowser&)=delete;
    SignalBrowser& operator=(const SignalBrowser&)=delete;
    void push(std::span<const float>);
    // Publish already decoded short tails. This never manufactures quiet PCM.
    void flush();
    void reset();
    std::size_t track_count() const;
    // Latches a refused proposal until reset, so a later quiet period cannot
    // hide an interval whose discovery coverage was limited by admission.
    bool overloaded() const;
    static constexpr std::size_t track_limit=48;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
