#include "../../src/fast/cable_loopback.hpp"
#include "../../src/fast/receive_pcm_queue.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

using namespace datapump::fast::detail;

namespace {
unsigned assertions=0;
void check(bool condition,const char* message) {
    ++assertions;
    if(!condition)throw std::runtime_error(message);
}
template<class F> void rejects(F&& action,const char* message) {
    bool failed=false;
    try {action();} catch(const std::exception&) {failed=true;}
    check(failed,message);
}
}

int main() {
    check(cable_rescale_samples_ceil(44100,44100,48000)==48000,
        "A one-second TX endpoint did not map exactly to the 48 kHz capture clock");
    check(cable_rescale_samples_ceil(1,44100,48000)==2,
        "A fractional capture endpoint rounded down and could truncate support");
    check(cable_rescale_samples_floor(1,44100,48000)==1,
        "A hard capture quota rounded up and admitted an extra frame");
    check(cable_rescale_samples_floor(44100,44100,48000)==48000,
        "A one-second capture quota did not map exactly to the 48 kHz clock");
    check(cable_rescale_samples_ceil(48000,48000,44100)==44100,
        "A one-second RX endpoint did not map exactly to the 44.1 kHz clock");
    check(cable_rescale_samples_ceil(11025,44100,96000)==24000,
        "A quarter-second preroll did not scale to the 96 kHz capture clock");
    check(cable_capture_preroll(44100)==11025&&cable_capture_preroll(96000)==24000,
        "Cable preroll is not one quarter second in actual capture samples");
    check(cable_capture_preroll(48001)==12001,
        "Fractional capture-rate preroll rounded below one quarter second");
    rejects([]{(void)cable_rescale_samples_ceil(1,0,48000);},
        "A zero TX sample rate was accepted");
    rejects([]{(void)cable_rescale_samples_ceil(1,44100,192001);},
        "A capture clock above the qualified 192 kHz bound was accepted");
    rejects([]{(void)cable_rescale_samples_ceil(std::numeric_limits<std::uint64_t>::max(),1,192000);},
        "A converted sample bound overflow was accepted");
    ReceivePcmQueue queue(4);
    const std::array<float,4> initial{1,2,3,4};
    check(queue.push(initial),"The bounded capture queue rejected a fitting initial block");
    std::atomic<bool> entered=false,accepted=false,done=false;
    std::thread producer([&] {
        entered.store(true,std::memory_order_release);
        const std::array<float,2> tail{5,6};
        accepted.store(queue.push_wait(tail,{}),std::memory_order_release);
        done.store(true,std::memory_order_release);
    });
    while(!entered.load(std::memory_order_acquire))std::this_thread::yield();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    const bool waited=!done.load(std::memory_order_acquire);
    std::array<float,2> first{};
    const auto first_count=queue.pop(first);
    producer.join();
    check(waited,"An advertised blocking provider would overrun instead of waiting for bounded queue space");
    check(first_count==2&&first==std::array<float,2>{1,2},
        "The receiver did not free the oldest queued samples in order");
    check(accepted.load(std::memory_order_acquire),
        "Queue-space notification did not resume the bounded capture producer");
    std::array<float,4> remainder{};
    check(queue.pop(remainder)==4&&remainder==std::array<float,4>{3,4,5,6},
        "Blocking capture changed FIFO order or lost samples");
    std::cout<<"fast_native_capture_rate_contract assertions="<<assertions<<"\n";
}
