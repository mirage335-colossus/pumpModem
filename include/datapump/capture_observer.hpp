#pragma once
#include "datapump/audio.hpp"
#include <atomic>
#include <memory>
#include <utility>

namespace datapump::audio {
// One serial input stream can notify a replaceable passive listener. Each
// capture owns its own handover state. Neither an exception nor a listener
// change may interrupt the modem's audio callback.
class CaptureObserver {
    using Callback=std::shared_ptr<const CaptureMonitor>;
#if defined(__cpp_lib_atomic_shared_ptr)
    std::atomic<Callback> current_;
    Callback load() const noexcept {return current_.load(std::memory_order_acquire);}
#elif defined(DATAPUMP_EXECUTION_FIBERS)
    // The Wasm scheduler switches fibers only at explicit suspension points.
    Callback current_;
    Callback load() const noexcept {return current_;}
#else
    // Older C++20 standard libraries lack atomic<shared_ptr>.
    Callback current_;
    Callback load() const noexcept {return std::atomic_load_explicit(&current_,std::memory_order_acquire);}
#endif
public:
    void set(CaptureMonitor observer) {
        Callback next=observer?std::make_shared<const CaptureMonitor>(std::move(observer)):nullptr;
#if defined(__cpp_lib_atomic_shared_ptr)
        current_.store(std::move(next),std::memory_order_release);
#elif defined(DATAPUMP_EXECUTION_FIBERS)
        current_=std::move(next);
#else
        std::atomic_store_explicit(&current_,std::move(next),std::memory_order_release);
#endif
    }
    // The capture owner closes this callback with ({},0) before destruction.
    CaptureMonitor stream() const {
        return [this,previous=Callback{},rate=std::uint32_t{}](std::span<const float> pcm,std::uint32_t hz) mutable noexcept {
            const auto notify=[](const Callback& callback,std::span<const float> data,std::uint32_t input_rate) noexcept {
                if(callback)try {(*callback)(data,input_rate);}catch(...) {}
            };
            auto next=load();
            if(next!=previous) {
                notify(previous,{},0);previous=std::move(next);rate=hz;
                if(hz)notify(previous,{},hz);
                if(pcm.empty())return;
            } else if(rate!=hz) {
                rate=hz;notify(previous,{},hz);
                if(pcm.empty())return;
            }
            notify(previous,pcm,hz);
        };
    }
};
}
