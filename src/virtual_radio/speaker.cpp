#include "datapump/virtual_radio/speaker.hpp"
#include "datapump/virtual_radio/device.hpp"

#include "datapump/audio.hpp"

#include <algorithm>
#include "monitor_route.hpp"
#include <cmath>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace datapump::virtual_radio {
namespace {
constexpr std::size_t queue_blocks = 8;
constexpr std::size_t hilbert_taps = 129;

std::array<double, hilbert_taps> hilbert_coefficients() {
    std::array<double, hilbert_taps> coefficients{};
    constexpr auto middle = static_cast<long>(hilbert_taps / 2);
    for (std::size_t i = 0; i < hilbert_taps; ++i) {
        const auto k = static_cast<long>(i) - middle;
        if (k == 0 || k % 2 == 0) continue;
        const auto index = static_cast<double>(i);
        const auto center = static_cast<double>(k);
        const double window = 0.42 - 0.5 * std::cos(2 * std::numbers::pi * index / (hilbert_taps - 1)) +
                              0.08 * std::cos(4 * std::numbers::pi * index / (hilbert_taps - 1));
        coefficients[i] = 2.0 / (std::numbers::pi * center) * window;
    }
    return coefficients;
}

class IfDemodulator {
public:
    void reset() {
        delay_.fill(0);
        position_=0;
        phase_index_=0;
        low_i_=low_q_=0;
    }
    Samples process(const Samples& input) {
        Samples output{};
        constexpr double omega = 2.0 * std::numbers::pi * 12000.0 / sample_rate;
        for (std::size_t n = 0; n < input.size(); ++n) {
            delay_[position_] = std::isfinite(input[n]) ? input[n] : 0.f;
            double quadrature = 0;
            for (std::size_t tap = 0; tap < hilbert_taps; ++tap) {
                const auto index = (position_ + hilbert_taps - tap) % hilbert_taps;
                quadrature += coefficients_[tap] * delay_[index];
            }
            const auto aligned = delay_[(position_ + hilbert_taps - hilbert_taps / 2) % hilbert_taps];
            const double phase = omega * static_cast<double>(phase_index_);
            // Select the positive USB half of the IF and translate its carrier
            // to zero. A bounded one-pole low pass removes the image band.
            const double i = aligned * std::cos(phase) + quadrature * std::sin(phase);
            const double q = quadrature * std::cos(phase) - aligned * std::sin(phase);
            constexpr double alpha = 0.67;
            low_i_ += alpha * (i - low_i_);
            low_q_ += alpha * (q - low_q_);
            output[n] = static_cast<float>(std::clamp(low_i_, -1.0, 1.0));
            phase_index_ = (phase_index_ + 1) % sample_rate;
            position_ = (position_ + 1) % hilbert_taps;
        }
        return output;
    }

private:
    std::array<double, hilbert_taps> coefficients_ = hilbert_coefficients();
    std::array<double, hilbert_taps> delay_{};
    std::size_t position_ = 0;
    std::uint64_t phase_index_ = 0;
    double low_i_ = 0, low_q_ = 0;
};

class AudioDecimator {
public:
    unsigned rate = 0;
    void configure(unsigned factor) {
        if (rate == factor) return;
        rate = factor;
        double sum = 0;
        const double cutoff = 0.48 / static_cast<double>(factor);
        for (std::size_t i = 0; i < coefficients_.size(); ++i) {
            const auto displacement = static_cast<double>(i) - static_cast<double>(coefficients_.size() / 2);
            const double argument = 2 * cutoff * displacement;
            const double sinc = std::abs(argument) < 1e-12 ? 1.0 :
                std::sin(std::numbers::pi * argument) / (std::numbers::pi * argument);
            const double window = 0.42 - 0.5 * std::cos(2 * std::numbers::pi * static_cast<double>(i) /
                                static_cast<double>(coefficients_.size() - 1)) +
                                  0.08 * std::cos(4 * std::numbers::pi * static_cast<double>(i) /
                                static_cast<double>(coefficients_.size() - 1));
            coefficients_[i] = 2 * cutoff * sinc * window;
            sum += coefficients_[i];
        }
        if (std::abs(sum) > 1e-12)
            for (auto& coefficient : coefficients_) coefficient /= sum;
    }

    void push(float input) {
        history_[position_] = std::isfinite(input) ? input : 0.f;
        position_ = (position_ + 1) % history_.size();
    }
    void reset() {
        history_.fill(0.f);
        position_=0;
    }

    float sample() const {
        double output = 0;
        for (std::size_t tap = 0; tap < coefficients_.size(); ++tap)
            output += coefficients_[tap] * history_[(position_ + history_.size() - 1 - tap) % history_.size()];
        return static_cast<float>(std::clamp(output, -1.0, 1.0));
    }

private:
    std::array<double, 129> coefficients_{};
    std::array<float, 129> history_{};
    std::size_t position_ = 0;
};
}

std::vector<audio::Device> speaker_devices() {
    std::vector<audio::Device> result{{"default","System default audio"}};
    try {
        for(auto& item:audio::devices()) {
            if(item.id=="default"||!monitor_route_allowed(item.id))continue;
            result.push_back(std::move(item));
        }
    } catch(...) {}
    return result;
}

struct Speaker::Impl {
    struct Block {Samples samples;std::uint64_t generation;};
    std::string device;
    std::mutex mutex;
    std::condition_variable_any ready;
    std::deque<Block> queue;
    std::jthread worker;
    std::atomic_bool failed{false};
    std::atomic_uint speed{1};
    std::atomic_uint64_t generation{0};
    IfDemodulator demodulator;
    Speaker::Hooks hooks;

    explicit Impl(std::string selected,Speaker::Hooks injected):device(std::move(selected)),hooks(std::move(injected)) {
        const auto devices=speaker_devices();
        if(std::ranges::none_of(devices,[&](const auto& item){return item.id==device;}))
            throw std::invalid_argument("The selected local speaker output is unavailable.");
        worker=std::jthread([this](std::stop_token stop){run(stop);});
    }
    ~Impl() {
        worker.request_stop();ready.notify_all();
        if(worker.joinable())worker.join();
    }

    void enqueue(const Samples& input,const Radio* radio,unsigned factor) {
        std::lock_guard lock(mutex);
        if(speed.exchange(factor,std::memory_order_relaxed)!=factor) {
            queue.clear();++generation;demodulator.reset();
        }
        if(factor!=1&&factor!=2&&factor!=6) {ready.notify_one();return;}
        Samples rendered=input;
        if(radio&&radio->rx_mode==Mode::if12)rendered=demodulator.process(input);
        if(queue.size()==queue_blocks)queue.pop_front();
        queue.push_back({std::move(rendered),generation});
        ready.notify_one();
    }
    void reset() {
        std::lock_guard lock(mutex);
        queue.clear();++generation;demodulator.reset();
        ready.notify_all();
    }
    void run(std::stop_token stop) {
      try {
        // Keep the local device at 48 kHz. A fixed anti-alias low pass before
        // stride selection keeps accelerated listening within its passband.
        std::size_t sample_index = 0;
        Samples current{};
        bool have_block = false;
        std::uint64_t current_generation=0,active_generation=~std::uint64_t{};
        unsigned previous_speed=0;
        AudioDecimator decimator;
        const auto count = [&](std::span<float> out) -> std::size_t {
            std::size_t produced = 0;
            while (produced < out.size() && !stop.stop_requested()) {
                const auto factor = speed.load(std::memory_order_relaxed);
                if (factor != 1 && factor != 2 && factor != 6) {
                    have_block=false;sample_index=0;decimator.reset();
                    std::fill(out.begin() + static_cast<std::ptrdiff_t>(produced), out.end(), 0.f);
                    return out.size();
                }
                if(factor!=previous_speed) {
                    previous_speed=factor;have_block=false;sample_index=0;decimator.reset();
                }
                decimator.configure(factor);
                float filtered = 0;
                for (unsigned n = 0; n < factor; ++n) {
                    if (!have_block) {
                        std::unique_lock lock(mutex);
                        ready.wait(lock, stop, [&] { return !queue.empty(); });
                        if (stop.stop_requested()) return 0;
                        auto next=std::move(queue.front());queue.pop_front();
                        if(next.generation!=active_generation) {
                            active_generation=next.generation;
                            sample_index=0;decimator.reset();
                        }
                        current=std::move(next.samples);
                        current_generation=next.generation;
                        have_block = true;
                    }
                    if(current_generation!=generation) {have_block=false;continue;}
                    decimator.push(current[sample_index]);
                    if (++sample_index == block_size) {
                        sample_index = 0;
                        have_block = false;
                    }
                }
                filtered = decimator.sample();
                out[produced++] = filtered;
            }
            return produced;
        };
        audio::Options options;
        options.virtual_monitor = true;
        if(hooks.playback)hooks.playback(count,stop);
        else audio::playback(sample_rate, device, count, stop, {}, audio::ChannelMode::left_mono,
                             std::move(options));
      } catch (...) {failed.store(true,std::memory_order_relaxed);}
    }
};

Speaker::Speaker(std::string device,Hooks hooks):impl_(std::make_unique<Impl>(std::move(device),std::move(hooks))){}
Speaker::~Speaker()=default;
void Speaker::push(const Samples& samples,const Radio& radio,unsigned speed){impl_->enqueue(samples,&radio,speed);}
void Speaker::push_transmit(const Samples& samples,unsigned speed){impl_->enqueue(samples,nullptr,speed);}
void Speaker::reset() noexcept {try{impl_->reset();}catch(...){}}
bool Speaker::failed() const noexcept{return impl_->failed.load(std::memory_order_relaxed);}

} // namespace datapump::virtual_radio
