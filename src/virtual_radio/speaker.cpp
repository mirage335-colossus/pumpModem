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
#include <utility>

namespace datapump::virtual_radio {
namespace {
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
    unsigned passband_hz = 0;
    void configure(unsigned factor, unsigned bandwidth_hz) {
        if (rate == factor && passband_hz == bandwidth_hz) return;
        rate = factor;
        passband_hz = bandwidth_hz;
        double sum = 0;
        // The decimator FIR also acts as the local receiver's speaker
        // passband. For USB/LSB audio, frequencies above the selected
        // receiver bandwidth are out of band and should not reach the AGC.
        // Keep the existing anti-alias cutoff for unfiltered routes.
        const double high = bandwidth_hz ?
            std::min(0.48 / static_cast<double>(factor),
                     static_cast<double>(std::clamp(bandwidth_hz,200u,6000u)) / sample_rate) :
            0.48 / static_cast<double>(factor);
        for (std::size_t i = 0; i < coefficients_.size(); ++i) {
            const auto displacement = static_cast<double>(i) - static_cast<double>(coefficients_.size() / 2);
            const double argument = 2 * high * displacement;
            const double sinc = std::abs(argument) < 1e-12 ? 1.0 :
                std::sin(std::numbers::pi * argument) / (std::numbers::pi * argument);
            const double window = 0.42 - 0.5 * std::cos(2 * std::numbers::pi * static_cast<double>(i) /
                                static_cast<double>(coefficients_.size() - 1)) +
                                  0.08 * std::cos(4 * std::numbers::pi * static_cast<double>(i) /
                                static_cast<double>(coefficients_.size() - 1));
            coefficients_[i] = 2 * high * sinc * window;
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

// Each packet is 20 ms on the radio clock. A scheduled search may delay
// a whole batch, then the stations catch up or run at a lower sustained
// speed. Only the speaker resampler uses this estimate.
struct PlayoutClock {
    using Clock=std::chrono::steady_clock;
    // Compare arrivals a full four-second field apart. Measuring a short
    // interval across just the search or its recovery bends a steady tone.
    static constexpr auto cycle=4*sample_rate/block_size;
    std::array<Clock::time_point,cycle> history{};
    Clock::time_point first{},window{};
    std::size_t packets=0;
    // Capacity in 20 ms packets at 1×. Leave room for the station's
    // 250 ms catch-up burst above the Tunnel reserve without waiting
    // for that extra audio before starting playback.
    bool tunnel=false;
    std::size_t queue_limit() const {return tunnel?40:32;}
    double ratio=1.,reserve=.16,peak_queue=0.,trend=0.;

    bool primed(std::size_t blocks,unsigned speed) const {
        if(!blocks||Clock::now()-first<std::chrono::duration<double>(reserve))return false;
        // A search may have occupied most of that elapsed time. Count
        // usable audio at the actual playout rate before starting Tunnel.
        return !tunnel||blocks*block_size>=reserve*sample_rate*speed*ratio;
    }
    void push(unsigned speed,bool wide_if,bool packet_rx) {
        const auto now=Clock::now();
        // Cover a ~420 ms Tunnel search plus two 50 ms device pulls.
        // Keep the shorter delay for ordinary listening and sidetones.
        if(packet_rx) {
            reserve=.52;
            tunnel=true;
        }
        else if(speed>1||wide_if)reserve=std::max(reserve,.36);
        const auto n=packets++;
        const auto prior=std::exchange(history[n%cycle],now);
        if(!n) {first=window=now;return;}
        const bool startup=window==first;
        if(now-window<(startup?std::chrono::milliseconds(300):std::chrono::milliseconds(500)))return;
        const auto elapsed=std::chrono::duration<double>(now-(n>=cycle?prior:first)).count();
        const double nominal=std::min(n,cycle)*double(block_size)/(sample_rate*speed);
        const double measured=nominal/elapsed;
        if(startup) {
            // Estimate the sustainable speed before draining the initial
            // reserve. Small start-up jitter needn't detune a full-speed group.
            ratio=measured>.97?1.:measured;
        } else {
            // Average overlapping cycles. Before the first complete cycle
            // the only available measurement spans the whole session.
            if(n>=cycle) {
                // The first field may already have exceeded the station's
                // 250 ms catch-up allowance. Its pre-search peak would
                // delay slowing down until too late for the next 6× field.
                if(!trend&&elapsed-nominal>.25)ratio=std::min(ratio,measured);
                trend=trend?std::lerp(trend,measured,.16):measured;
            }
            const double target=trend?trend:measured;
            const double lead=peak_queue/ratio;
            // Allow one extra 50 ms pull before raising the rate.
            // During a recoverable stall the high point stays in range.
            if(lead<reserve*.78&&measured<ratio)ratio=std::min(ratio,target);
            if(lead>reserve+.05&&measured>ratio)ratio=std::max(ratio,target);
            // When audio builds up beyond the reserve, follow a faster
            // source without waiting for the average.
            if(peak_queue>.56)ratio=std::max(ratio,measured);
            if(ratio>.995&&lead>=reserve)ratio=1.;
        }
        ratio=std::clamp(ratio,.25/speed,1.);
        peak_queue=0.;
        window=now;
    }
    double rate(double queued) {
        peak_queue=std::max(peak_queue,queued);
        return ratio;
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
        unsigned bandwidth_hz;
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
    Speaker::Stats playback_stats;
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
            playback_stats={};
            speed=factor;
            ready.notify_one();
        }
        if(factor!=1&&factor!=2&&factor!=6)return;
        pacing.push(factor,radio&&radio->rx_mode==Mode::if12,radio&&radio->tunnel_norad);
        if(queue.size()==pacing.queue_limit()*factor) {
            queue.pop_front();
            ++playback_stats.dropped;
        }
        const bool ssb=radio&&(radio->rx_mode==Mode::usb||radio->rx_mode==Mode::lsb);
        queue.push_back({input,!radio,radio&&radio->rx_mode==Mode::if12,
                         ssb?radio->bandwidth_hz:0});
        ready.notify_one();
    }
    void reset() {
        std::lock_guard lock(mutex);
        queue.clear();++generation;pacing={};
        playback_stats={};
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
        unsigned bandwidth_hz=0;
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
                    // A skip can queue a full device pull before this
                    // callback sees the new epoch. Tunnel still needs its
                    // search reserve. Keep preloaded sidetones immediate.
                    priming=pacing.tunnel||queue.size()*(block_size/speed)<out.size();
                    demodulator.reset();decimator.reset();
                    rx={};tx={};
                }
                if(!step) {
                    if(priming) {
                        // Don't drain each short burst as soon as it arrives.
                        // Return silence until the first reserve is ready.
                        if(!pacing.primed(queue.size(),speed)) {
                            ready.wait_until(lock,stop,deadline,[&]{return active_generation!=generation;});
                            if(stop.stop_requested())return 0;
                            if(active_generation!=generation)continue;
                            std::ranges::fill(out,0.f);
                            return out.size();
                        }
                        priming=false;
                    }
                    const auto available=end-cursor+queue.size()*(block_size/speed);
                    step=pacing.rate(double(available)/sample_rate);
                }
                if(cursor<end) {
                    playback_stats.started=true;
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
                        if(playback_stats.started)++playback_stats.underruns;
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
                if(transmitting!=block.transmit||wide_if!=block.wide_if||
                   bandwidth_hz!=block.bandwidth_hz) {
                    transmitting=block.transmit;wide_if=block.wide_if;
                    bandwidth_hz=block.bandwidth_hz;
                    demodulator.reset();decimator.reset();
                    previous=0;fraction=0;
                }
                if(wide_if)block.samples=demodulator.process(block.samples);
                decimator.configure(factor,block.transmit?0:bandwidth_hz);
                cursor=end=0;
                for(std::size_t i=0;i<block_size;i+=factor) {
                    for(unsigned n=0;n<factor;++n)decimator.push(block.samples[i+n]);
                    current[end++]=decimator.sample();
                }
                (transmitting?tx:rx).apply(std::span(current).first(end));
            }
            if(hooks.playback_ratio)hooks.playback_ratio(step);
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

    Speaker::Stats stats() {
        std::lock_guard lock(mutex);
        auto result=playback_stats;
        result.queued=static_cast<unsigned>(queue.size());
        return result;
    }
};

Speaker::Speaker(std::string device,Hooks hooks):impl_(std::make_unique<Impl>(std::move(device),std::move(hooks))){}
Speaker::~Speaker()=default;
void Speaker::push(const Samples& samples,const Radio& radio,unsigned speed){impl_->enqueue(samples,&radio,speed);}
void Speaker::push_transmit(const Samples& samples,unsigned speed){impl_->enqueue(samples,nullptr,speed);}
void Speaker::reset() noexcept {try{impl_->reset();}catch(...){}}
bool Speaker::failed() const noexcept{return impl_->failed.load(std::memory_order_relaxed);}
Speaker::Stats Speaker::stats() const{return impl_->stats();}

} // namespace datapump::virtual_radio
