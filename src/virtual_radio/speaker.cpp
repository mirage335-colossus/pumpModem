#include "datapump/virtual_radio/speaker.hpp"
#include "datapump/virtual_radio/device.hpp"

#include "datapump/audio.hpp"

#include "monitor_route.hpp"

#include <algorithm>
#include <chrono>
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
// At most 640 ms at the selected rate. The monitor can discard
// excess audio without delaying the radio or changing a modem sample.
constexpr std::size_t queue_blocks_at_1x = 32;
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
// Look ahead one already-buffered packet. A new strong mark needs the
// lower gain before its first sample. Hold it through Morse spaces and
// raise it gradually during a fade. Time constants are in speaker frames.
class MonitorGain {
    static constexpr double maximum=128.;
    static constexpr std::size_t hold_frames=sample_rate*180/1000;
    std::size_t hold_=0;
    double gain_=0;
public:
    void apply(std::span<float> samples) {
        double peak=0;
        for(float x:samples)peak=std::max(peak,std::abs(double(x)));
        // Leave ordinary sidetones at unity. A fixed gain ceiling keeps
        // quiet intervals quiet, including when the input is exactly zero.
        const double target=peak>.35?.35/peak:peak<.18?.18/std::max(peak,.18/maximum):1.;
        const double start=std::min(gain_,target);
        if(!gain_||target<=gain_) {
            gain_=target;
            hold_=hold_frames;
        } else if(hold_>=samples.size())hold_-=samples.size();
        else {
            // 60 dB/s brings very weak reception back in about a second.
            gain_=std::min(target,gain_*std::pow(1000.,double(samples.size()-hold_)/sample_rate));
            hold_=0;
        }
        const auto ramp=start? samples.size():std::min<std::size_t>(samples.size(),sample_rate/500);
        for(std::size_t i=0;i<samples.size();++i) {
            const double gain=i<ramp?std::lerp(start,gain_,double(i+1)/ramp):gain_;
            samples[i]=static_cast<float>(gain*samples[i]);
        }
    }
};

// A simulation packet represents 20 ms on the radio clock. The decoder
// can stall that clock. Estimate its delivered rate over many packets,
// then trim slowly to keep enough local PCM to bridge a burst of DSP.
// This clock is downstream of the anti-alias filter and never controls RF.
struct PlayoutClock {
    using Clock=std::chrono::steady_clock;
    Clock::time_point first{},window{};
    std::size_t packets=0;
    double ratio=1.,reserve=.16;
    void push(unsigned speed,bool wide_if) {
        const auto now=Clock::now();
        // Scheduled IF search can pause for several device buffers at
        // once. Keep the lower latency for normal voice and keying.
        if(speed>1||wide_if)reserve=.36;
        if(first==Clock::time_point{}) {first=window=now;return;}
        ++packets;
        const double elapsed=std::chrono::duration<double>(now-window).count();
        if(elapsed<.32)return;
        const double measured=packets*double(block_size)/(sample_rate*speed*elapsed);
        ratio=window==first?measured:std::lerp(ratio,measured,.5);
        packets=0;
        window=now;
    }
    double rate(double queued,unsigned speed) const {
        // The first partial measurement covers the startup reserve.
        const double elapsed=std::chrono::duration<double>(Clock::now()-first).count();
        if(elapsed<.12)return 1.;
        const double estimate=window==first?
            packets*double(block_size)/(sample_rate*speed*elapsed):ratio;
        const auto nominal=std::clamp(estimate,.25/speed,1.);
        const double lead=queued/nominal;
        if(nominal>.98&&lead>=reserve*.75)return 1.;
        return std::clamp(nominal+(queued-reserve*nominal)*1.5,.25/speed,1.);
    }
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
    struct Block {
        Samples samples;
        bool transmit,wide_if;
    };
    std::string device;
    std::mutex mutex;
    std::condition_variable_any ready;
    std::deque<Block> queue;
    std::jthread worker;
    std::atomic_bool failed{false};
    unsigned speed=1;
    std::uint64_t generation=0;
    PlayoutClock pacing;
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
        if(speed!=factor) {
            queue.clear();++generation;pacing={};
            speed=factor;
            ready.notify_one();
        }
        if(factor!=1&&factor!=2&&factor!=6)return;
        pacing.push(factor,radio&&radio->rx_mode==Mode::if12);
        if(queue.size()==queue_blocks_at_1x*factor)queue.pop_front();
        queue.push_back({input,!radio,radio&&radio->rx_mode==Mode::if12});
        ready.notify_one();
    }
    void reset() {
        std::lock_guard lock(mutex);
        queue.clear();++generation;pacing={};
        ready.notify_all();
    }
    void play(std::stop_token stop) {
        // The simulator supplies whole 20 ms blocks. Project and decimate on
        // the playback worker so neither device stalls nor AGC block the radio.
        static_assert(block_size%6==0);
        IfDemodulator demodulator;
        AudioDecimator decimator;
        MonitorGain rx,tx;
        Samples current{};
        std::size_t cursor=0,end=0;
        double fraction=0;
        float previous=0;
        bool priming=false;
        bool transmitting=false,wide_if=false;
        std::uint64_t active_generation=~std::uint64_t{};
        const auto count = [&](std::span<float> out) -> std::size_t {
            using namespace std::chrono;
            // Leave time for resampling and the device write even if no
            // packets arrive. Waiting a full buffer duration on every empty
            // callback would eventually underrun a real, paced speaker.
            const auto deadline=steady_clock::now()+duration<double>(.4*double(out.size())/sample_rate);
            std::size_t produced=0;
            double step=0;
            while(produced<out.size()) {
                std::unique_lock lock(mutex);
                if(stop.stop_requested())return 0;
                if(active_generation!=generation) {
                    // Also discard any partial output assembled before a
                    // skip, even if the backend asked for several packets.
                    active_generation=generation;
                    cursor=end=produced=0;
                    fraction=step=0;previous=0;
                    priming=queue.size()*(block_size/speed)<out.size();
                    demodulator.reset();decimator.reset();
                    rx={};tx={};
                }
                if(!step) {
                    if(priming) {
                        // Don't drain each short burst as soon as it arrives.
                        // Return silence until the first reserve is ready.
                        if(queue.empty()||steady_clock::now()-pacing.first<duration<double>(pacing.reserve)) {
                            ready.wait_until(lock,stop,deadline,[&]{return active_generation!=generation;});
                            if(stop.stop_requested())return 0;
                            if(active_generation!=generation)continue;
                            std::ranges::fill(out,0.f);
                            return out.size();
                        }
                        priming=false;
                    }
                    const auto available=end-cursor+queue.size()*(block_size/speed);
                    step=pacing.rate(double(available)/sample_rate,speed);
                }
                if(cursor<end) {
                    lock.unlock();
                    while(cursor<end&&produced<out.size()) {
                        out[produced++]=std::lerp(previous,current[cursor],float(fraction));
                        fraction+=step;
                        if(fraction>=1.) {
                            fraction-=1.;
                            previous=current[cursor++];
                        }
                    }
                    continue;
                }
                if(queue.empty()) {
                    // A paused decoder, skip or muted speed must not strand
                    // the device waiting indefinitely for its next write.
                    if(!ready.wait_until(lock,stop,deadline,[&] {
                        return !queue.empty()||active_generation!=generation;
                    })) {
                        if(stop.stop_requested())return 0;
                        priming=true;
                        pacing={};
                        std::ranges::fill(out.subspan(produced),0.f);
                        return out.size();
                    }
                    continue;
                }
                auto block=std::move(queue.front());queue.pop_front();
                const auto factor=speed;
                lock.unlock();
                if(transmitting!=block.transmit||wide_if!=block.wide_if) {
                    transmitting=block.transmit;wide_if=block.wide_if;
                    demodulator.reset();decimator.reset();
                    previous=0;fraction=0;
                }
                if(wide_if)block.samples=demodulator.process(block.samples);
                decimator.configure(factor);
                cursor=end=0;
                for(std::size_t i=0;i<block_size;i+=factor) {
                    for(unsigned n=0;n<factor;++n)decimator.push(block.samples[i+n]);
                    current[end++]=decimator.sample();
                }
                (transmitting?tx:rx).apply(std::span(current).first(end));
            }
            return produced;
        };
        audio::Options options;
        options.virtual_monitor=true;
        if(hooks.playback)hooks.playback(count,stop);
        else audio::playback(sample_rate,device,count,stop,{},audio::ChannelMode::left_mono,std::move(options));
    }

    void run(std::stop_token stop) {
        // Reopen only the selected route after a transient sink failure.
        // Bound retries and interrupt their delay on disable or station close.
        for(unsigned attempt=0;!stop.stop_requested();++attempt) {
            try {play(stop);}
            catch(...) {}
            if(stop.stop_requested())return;
            if(attempt==2) {failed=true;return;}
            std::unique_lock lock(mutex);
            ready.wait_for(lock,stop,std::chrono::milliseconds(150*(attempt+1)),[]{return false;});
            queue.clear();++generation;pacing={};
        }
    }
};

Speaker::Speaker(std::string device,Hooks hooks):impl_(std::make_unique<Impl>(std::move(device),std::move(hooks))){}
Speaker::~Speaker()=default;
void Speaker::push(const Samples& samples,const Radio& radio,unsigned speed){impl_->enqueue(samples,&radio,speed);}
void Speaker::push_transmit(const Samples& samples,unsigned speed){impl_->enqueue(samples,nullptr,speed);}
void Speaker::reset() noexcept {try{impl_->reset();}catch(...){}}
bool Speaker::failed() const noexcept{return impl_->failed.load(std::memory_order_relaxed);}

} // namespace datapump::virtual_radio
