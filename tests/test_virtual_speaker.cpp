#include "datapump/virtual_radio/speaker.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/audio.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <future>
#include <iostream>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace datapump::virtual_radio;

namespace {
// A real backend owns the callback until the speaker closes. Exiting early
// simulates a failed device and would start the retry loop.
void wait_for_close(std::stop_token stop) {
    std::mutex mutex;
    std::condition_variable_any done;
    std::unique_lock lock(mutex);
    done.wait(lock,stop,[]{return false;});
}
struct MonitorEvent {
    Samples samples{};
    bool transmit=false,reset=false;
};
double rms(const Samples& samples) {
    double energy=0;
    for(std::size_t i=128;i<samples.size();++i)energy+=double(samples[i])*samples[i];
    return std::sqrt(energy/double(samples.size()-128));
}
double peak(const Samples& samples) {
    double result=0;
    for(float sample:samples) {
        if(!std::isfinite(sample))throw std::runtime_error("monitor AGC emitted a nonfinite sample");
        result=std::max(result,std::abs(double(sample)));
    }
    return result;
}
Samples tone(double amplitude,double hz=700.) {
    Samples samples{};
    for(std::size_t i=0;i<samples.size();++i)
        samples[i]=static_cast<float>(amplitude*std::sin(2*std::numbers::pi*hz*i/sample_rate));
    return samples;
}
Samples background(double amplitude) {
    Samples samples{};
    std::uint32_t state=0x13579bdf;
    for(auto& sample:samples) {
        state=1664525u*state+1013904223u;
        sample=static_cast<float>(amplitude*(double((state>>8)&0xffff)/32767.5-1.));
    }
    return samples;
}
std::vector<Samples> monitor_sequence(const std::vector<MonitorEvent>& events) {
    const auto expected=std::ranges::count_if(events,[](const auto& event){return !event.reset;});
    std::mutex mutex;
    std::condition_variable_any ready;
    std::size_t permitted=0;
    std::vector<Samples> heard;
    heard.reserve(static_cast<std::size_t>(expected));
    Speaker::Hooks hooks;
    hooks.playback=[&](const auto& next,std::stop_token stop) {
        for(std::size_t i=0;i<static_cast<std::size_t>(expected);++i) {
            {
                std::unique_lock lock(mutex);
                if(!ready.wait(lock,stop,[&]{return permitted>i;}))return;
            }
            Samples block{};
            if(next(block)!=block_size||stop.stop_requested())return;
            {
                std::lock_guard lock(mutex);
                heard.push_back(block);
            }
            ready.notify_all();
        }
        wait_for_close(stop);
    };
    Speaker speaker("default",std::move(hooks));
    Radio radio;
    std::size_t output=0;
    for(const auto& event:events) {
        if(event.reset) {
            speaker.reset();
            continue;
        }
        if(event.transmit)speaker.push_transmit(event.samples,1);
        else speaker.push(event.samples,radio,1);
        std::unique_lock lock(mutex);
        ++permitted;
        ready.notify_all();
        if(!ready.wait_for(lock,std::chrono::seconds(2),[&] {
               return heard.size()>output||speaker.failed();
           })||speaker.failed()||heard.size()<=output)
            throw std::runtime_error("injected monitor did not render its next event");
        ++output;
    }
    if(speaker.failed())throw std::runtime_error("injected monitor worker failed during AGC sequence");
    return heard;
}
void check_monitor_agc() {
    std::vector<MonitorEvent> receive;
    receive.push_back({tone(.0008)});
    receive.push_back({tone(.0008)});
    receive.push_back({background(.00001)});
    receive.push_back({tone(.0008)});
    receive.push_back({background(.00001)}); // Key-up gap between marks.
    receive.push_back({tone(.0008)});
    receive.push_back({tone(.55)});
    receive.push_back({tone(.55)});
    receive.push_back({tone(.0008)});
    for(unsigned i=0;i<62;++i)receive.push_back({tone(.0008)});
    receive.push_back({{}});
    receive.push_back({tone(.55)});
    receive.push_back({{},false,true});
    receive.push_back({tone(.0008)});
    receive.push_back({tone(.0008)});
    const auto output=monitor_sequence(receive);
    for(const auto& block:output)(void)peak(block);
    const auto startup=rms(output[0]);
    const auto settled=rms(output[1]);
    const auto weak=peak(output[3]);
    const auto noise=rms(output[2]);
    const auto gap=rms(output[4]);
    if(startup<.015||settled<.045||settled>.13)
        throw std::runtime_error("quiet Morse tone did not reach a clear monitor level");
    if(noise>settled*.04||gap>settled*.04)
        throw std::runtime_error("monitor AGC lifted the quiet floor or Morse gap too far");
    if(weak<.05)
        throw std::runtime_error("quiet keyed tone was not audibly above neighboring background");
    if(peak(output[6])>.9||peak(output[7])>.4)
        throw std::runtime_error("monitor AGC failed to limit a sudden loud signal");
    const auto after_loud=rms(output[8]);
    const auto recovered=rms(output[70]);
    if(after_loud>.035||recovered<.045)
        throw std::runtime_error("monitor gain did not release back to a weak station");
    const auto reset_start=rms(output[73]);
    if(rms(output[71])>.005||peak(output[72])>.4||
       std::abs(reset_start-startup)>startup*.2||rms(output[74])<.045)
        throw std::runtime_error("epoch reset retained AGC gain or muted the next station");

    std::vector<MonitorEvent> transmit;
    transmit.push_back({tone(.0008),true});
    transmit.push_back({tone(.0008),true});
    transmit.push_back({tone(.55),true});
    transmit.push_back({tone(.55),true});
    transmit.push_back({tone(.0008),false});
    const auto sidetone=monitor_sequence(transmit);
    if(rms(sidetone[1])<.045||peak(sidetone[3])>.4||rms(sidetone[4])<.045)
        throw std::runtime_error("sidetone gain clipped or suppressed the following weak reception");
    std::cout<<"monitor AGC rms startup="<<startup<<" settled="<<settled
             <<" strong_peak="<<std::max(peak(output[6]),peak(output[7]))
             <<" key_gap="<<gap<<" after_strong="<<after_loud
             <<" recovery="<<recovered<<'\n';
}

void check_accelerated_buffer() {
    // A 50 ms backend pull at 6x consumes fifteen simulation packets.
    // Delay the first pull until the entire buffer is waiting in the queue.
    std::promise<void> queued;
    std::promise<bool> result;
    auto ready=queued.get_future();
    auto complete=result.get_future();
    Speaker::Hooks hooks;
    hooks.playback=[&](const auto& next,std::stop_token stop) {
        if(ready.wait_for(std::chrono::seconds(2))!=std::future_status::ready)return;
        std::array<float,sample_rate/20> output{};
        const auto count=next(output);
        const auto tail=std::span(output).last(block_size/6);
        result.set_value(count==output.size()&&*std::ranges::max_element(tail)>.05f);
        wait_for_close(stop);
    };
    Speaker speaker("default",std::move(hooks));
    const auto mark=tone(.0008);
    for(unsigned i=0;i<15;++i)speaker.push_transmit(mark,6);
    queued.set_value();
    if(complete.wait_for(std::chrono::seconds(2))!=std::future_status::ready||!complete.get())
        throw std::runtime_error("6x monitor lost the end of a queued device buffer");
}
}

int main() {
    try {
        const auto outputs=speaker_devices();
        if(outputs.empty()||outputs.front().id!="default")
            throw std::runtime_error("system default audio is missing from virtual speaker choices");
        if(std::ranges::any_of(outputs,[](const auto& item) {
            return item.id==device_id||item.id.starts_with("plughw:");
        }))throw std::runtime_error("modem or radio audio endpoint was exposed as a speaker");
        bool rejected = false;
        try {
            Speaker speaker{std::string(device_id)};
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        if (!rejected) throw std::runtime_error("virtual station audio was accepted as a speaker");

        rejected = false;
        try {
            Speaker speaker("plughw:CARD=CODEC,DEV=0");
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        if (!rejected) throw std::runtime_error("plugged radio route was accepted as a speaker");

        std::mutex mutex;
        std::condition_variable_any ready;
        bool queued=false,partial=false,resume=false,finished=false;
        Samples heard{};
        Speaker::Hooks hooks;
        hooks.playback=[&](const auto& next,std::stop_token stop) {
            {
                std::unique_lock lock(mutex);
                if(!ready.wait(lock,stop,[&]{return queued;}))return;
            }
            std::array<float,block_size/2> prefix{};
            if(next(prefix)!=prefix.size()||prefix.back()<.3f)return;
            {
                std::unique_lock lock(mutex);
                partial=true;ready.notify_all();
                if(!ready.wait(lock,stop,[&]{return resume;}))return;
            }
            Samples block{};
            const auto count=next(block);
            if(count!=block_size)return;
            {
                std::lock_guard lock(mutex);
                heard=block;finished=true;
            }
            ready.notify_all();
            wait_for_close(stop);
        };
        {
            Speaker speaker("default",std::move(hooks));
            Samples stale{},tx{};
            stale.fill(.8f);tx.fill(.2f);
            speaker.push_transmit(stale,1);
            {
                std::unique_lock lock(mutex);
                queued=true;ready.notify_all();
                if(!ready.wait_for(lock,std::chrono::seconds(2),[&]{return partial;}))
                    throw std::runtime_error("monitor did not consume the first half of its old packet");
            }
            speaker.push_transmit(stale,1);
            speaker.reset();
            speaker.push_transmit(tx,1);
            {
                std::lock_guard lock(mutex);resume=true;
            }
            ready.notify_all();
            {
                std::unique_lock lock(mutex);
                if(!ready.wait_for(lock,std::chrono::seconds(2),[&]{return finished;}))
                    throw std::runtime_error("injected monitor did not receive TX sidetone");
            }
            double sum=0;
            for(std::size_t i=200;i<heard.size();++i)sum+=heard[i];
            if(std::abs(sum/double(heard.size()-200)-.2)>.02)
                throw std::runtime_error("monitor reset retained stale audio or altered TX sidetone");
        }

        std::mutex rx_mutex;
        std::condition_variable_any rx_ready;
        bool rx_started=false,rx_release=false,rx_finished=false;
        Samples rx_heard{};
        Speaker::Hooks rx_hooks;
        rx_hooks.playback=[&](const auto& next,std::stop_token stop) {
            {
                std::unique_lock lock(rx_mutex);
                rx_started=true;rx_ready.notify_all();
                if(!rx_ready.wait(lock,stop,[&]{return rx_release;}))return;
            }
            if(stop.stop_requested())return;
            Samples block{};
            if(next(block)!=block_size)return;
            {
                std::lock_guard lock(rx_mutex);rx_heard=block;rx_finished=true;
            }
            rx_ready.notify_all();
            wait_for_close(stop);
        };
        {
            Speaker speaker("default",std::move(rx_hooks));
            {
                std::unique_lock lock(rx_mutex);
                if(!rx_ready.wait_for(lock,std::chrono::seconds(2),[&]{return rx_started;}))
                    throw std::runtime_error("injected receive monitor did not start");
            }
            Samples if_block{};
            for(std::size_t i=0;i<if_block.size();++i) {
                const double t=double(i)/sample_rate;
                if_block[i]=static_cast<float>(.4*std::cos(2*std::numbers::pi*12000*t)+
                                               .2*std::cos(2*std::numbers::pi*13000*t));
            }
            Radio radio;radio.rx_mode=Mode::if12;
            speaker.push(if_block,radio,1);
            {
                std::lock_guard lock(rx_mutex);rx_release=true;
            }
            rx_ready.notify_all();
            {
                std::unique_lock lock(rx_mutex);
                if(!rx_ready.wait_for(lock,std::chrono::seconds(2),[&]{return rx_finished;}))
                    throw std::runtime_error("injected monitor did not receive RX audio");
            }
            double in_phase=0,quadrature=0,raw_power=0;
            for(std::size_t i=200;i<rx_heard.size();++i) {
                const double phase=2*std::numbers::pi*1000*i/sample_rate;
                in_phase+=rx_heard[i]*std::cos(phase);
                quadrature+=rx_heard[i]*std::sin(phase);
                raw_power+=rx_heard[i]*rx_heard[i];
            }
            if(std::hypot(in_phase,quadrature)<20||raw_power<1)
                throw std::runtime_error("received USB IF was not projected to audible baseband");
        }

        check_monitor_agc();
        check_accelerated_buffer();
        std::cout << "virtual speaker RX/TX AGC, reset and endpoint checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "virtual speaker check failed: " << error.what() << '\n';
        return 1;
    }
}
