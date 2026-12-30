#include "datapump/virtual_radio/speaker.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/audio.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <iostream>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <thread>

using namespace datapump::virtual_radio;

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
        std::condition_variable ready;
        bool started=false,release=false,finished=false;
        Samples heard{};
        Speaker::Hooks hooks;
        hooks.playback=[&](const auto& next,std::stop_token stop) {
            {
                std::unique_lock lock(mutex);
                started=true;ready.notify_all();
                ready.wait(lock,[&]{return release||stop.stop_requested();});
            }
            if(stop.stop_requested())return;
            Samples block{};
            const auto count=next(block);
            if(count!=block_size)return;
            {
                std::lock_guard lock(mutex);
                heard=block;finished=true;
            }
            ready.notify_all();
        };
        {
            Speaker speaker("default",std::move(hooks));
            {
                std::unique_lock lock(mutex);
                if(!ready.wait_for(lock,std::chrono::seconds(2),[&]{return started;}))
                    throw std::runtime_error("injected monitor did not start");
            }
            Samples stale{},tx{};
            stale.fill(.8f);tx.fill(.2f);
            speaker.push_transmit(stale,1);
            speaker.reset();
            speaker.push_transmit(tx,1);
            {
                std::lock_guard lock(mutex);release=true;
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
        std::condition_variable rx_ready;
        bool rx_started=false,rx_release=false,rx_finished=false;
        Samples rx_heard{};
        Speaker::Hooks rx_hooks;
        rx_hooks.playback=[&](const auto& next,std::stop_token stop) {
            {
                std::unique_lock lock(rx_mutex);
                rx_started=true;rx_ready.notify_all();
                rx_ready.wait(lock,[&]{return rx_release||stop.stop_requested();});
            }
            if(stop.stop_requested())return;
            Samples block{};
            if(next(block)!=block_size)return;
            {
                std::lock_guard lock(rx_mutex);rx_heard=block;rx_finished=true;
            }
            rx_ready.notify_all();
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

        std::cout << "virtual speaker RX/TX, reset and endpoint checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "virtual speaker check failed: " << error.what() << '\n';
        return 1;
    }
}
