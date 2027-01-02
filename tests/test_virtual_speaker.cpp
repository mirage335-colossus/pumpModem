#include "datapump/virtual_radio/speaker.hpp"
#include "datapump/virtual_radio/device.hpp"
#include "datapump/audio.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <complex>
#include <future>
#include <iostream>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace datapump::virtual_radio;
using namespace std::chrono_literals;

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
    Mode mode=Mode::usb;
    unsigned bandwidth_hz=3000;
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
using MonoClock=std::chrono::steady_clock;
struct PacedPull {MonoClock::time_point at;unsigned silent,cycles;};
struct PacedCapture {
    std::vector<PacedPull> pulls;
    std::promise<void> started;
    Speaker::Hooks sink() {
        return {[this](const auto& next,std::stop_token stop) {
            std::array<float,sample_rate/20> pcm{};
            auto deadline=MonoClock::now();
            while(!stop.stop_requested()&&next(pcm)==pcm.size()) {
                unsigned silent=0,cycles=0;
                for(std::size_t i=1;i<pcm.size();++i) {
                    cycles+=pcm[i-1]<=0&&pcm[i]>0;
                    silent+=pcm[i]==0&&pcm[i-1]==0;
                }
                pulls.push_back({MonoClock::now(),silent,cycles});
                if(pulls.size()==1)started.set_value();
                deadline+=50ms;
                std::this_thread::sleep_until(deadline);
            }
        }};
    }
    MonoClock::time_point start() {
        if(started.get_future().wait_for(2s)!=std::future_status::ready)
            throw std::runtime_error("Monitor did not start paced pitch check");
        return MonoClock::now()+100ms;
    }
};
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
        radio.rx_mode=event.mode;
        radio.bandwidth_hz=event.bandwidth_hz;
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
Samples test_spectrum(double low_hz,double high_hz) {
    Samples samples{};
    for(std::size_t i=0;i<samples.size();++i) {
        const double t=double(i)/sample_rate;
        samples[i]=static_cast<float>(.05*std::sin(2*std::numbers::pi*low_hz*t)+
                                      .05*std::sin(2*std::numbers::pi*high_hz*t));
    }
    return samples;
}
double component_rms(const std::vector<Samples>& blocks,std::size_t first,double hz) {
    std::complex<double> projection{};
    std::size_t count=0;
    for(std::size_t b=first;b<blocks.size();++b) {
        for(std::size_t i=0;i<blocks[b].size();++i,++count)
            projection+=double(blocks[b][i])*std::polar(1.,-2*std::numbers::pi*hz*count/sample_rate);
    }
    return std::numbers::sqrt2*std::abs(projection)/count;
}
void check_receive_bandwidth_monitoring() {
    const auto source=test_spectrum(700.,4500.);
    const auto capture=[&](Mode mode,unsigned bandwidth) {
        std::vector<MonitorEvent> events;
        for(unsigned i=0;i<12;++i)
            events.push_back({source,false,false,mode,bandwidth});
        return monitor_sequence(events);
    };
    const auto narrow=capture(Mode::usb,3000);
    const auto wide=capture(Mode::usb,6000);
    const auto lower=capture(Mode::lsb,3000);
    const auto narrow_low=component_rms(narrow,3,700.);
    const auto narrow_high=component_rms(narrow,3,4500.);
    const auto wide_high=component_rms(wide,3,4500.);
    const auto lower_high=component_rms(lower,3,4500.);
    std::cout<<"speaker RX passband low tone "<<narrow_low<<", 4.5 kHz narrow USB "
             <<narrow_high<<" wide USB "<<wide_high
             <<" LSB "<<lower_high<<'\n';
    if(narrow_low<.04||wide_high<.04||narrow_high>wide_high*.08||
       lower_high>wide_high*.08)
        throw std::runtime_error("speaker monitor ignored USB/LSB receiver bandwidth");
    for(std::size_t i=4;i<narrow.size();++i) {
        const auto level=component_rms({narrow[i]},0,700.);
        if(level<narrow_low*.9||level>narrow_low*1.1)
            throw std::runtime_error("speaker receiver filter is discontinuous across blocks");
    }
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

// Tunnel epoch reset can leave three 20 ms blocks waiting before the first
// 50 ms device pull. Keep the playback callback gated until those blocks are
// present, then start it before the 520 ms reserve has elapsed.
void check_tunnel_epoch_startup() {
    PacedCapture capture;
    std::promise<void> queued;
    auto queued_ready=queued.get_future();
    auto hooks=capture.sink();
    auto playback=std::move(hooks.playback);
    hooks.playback=[&](const auto& next,std::stop_token stop) {
        if(queued_ready.wait_for(2s)==std::future_status::ready)
            playback(next,stop);
    };
    MonoClock::time_point start;
    {
        Speaker speaker("default",std::move(hooks));
        Radio radio;
        radio.tunnel_norad=59112;
        radio.rx_mode=Mode::if12;
        const auto packet=tone(.2,12700.);
        speaker.reset();
        start=MonoClock::now();
        for(unsigned i=0;i<3;++i)speaker.push(packet,radio,1);
        queued.set_value();
        for(unsigned i=3;i<70;++i) {
            // Wall time alone reaches 520 ms during this search, with
            // just 400 ms of audio available. Then deliver the backlog.
            if(i==20)std::this_thread::sleep_until(start+660ms);
            std::this_thread::sleep_until(start+i*20ms);
            speaker.push(packet,radio,1);
        }
    }
    if(capture.pulls.empty())
        throw std::runtime_error("Tunnel speaker did not handle its prequeued first pull");
    unsigned stable=0;
    for(const auto& pull:capture.pulls) {
        if(pull.at<start+650ms&&(pull.silent!=sample_rate/20-1||pull.cycles))
            throw std::runtime_error("Tunnel monitor drained epoch audio before its startup reserve");
        if(pull.at<start+800ms)continue;
        ++stable;
        if(pull.silent||pull.cycles<33||pull.cycles>37)
            throw std::runtime_error("Tunnel monitor did not play steady audio after priming");
    }
    if(stable<8)throw std::runtime_error("Too few post-prime Tunnel speaker pulls");
    std::cout<<"Tunnel epoch startup held its reserve and resumed "<<stable
             <<" steady speaker pulls\n";
}

void check_playback_stats() {
    struct Gate {
        std::mutex mutex;
        std::condition_variable_any ready;
        std::promise<void> entered;
        unsigned requested=0,completed=0;
        std::array<bool,3> silent{};
    } gate;
    Speaker::Hooks hooks;
    hooks.playback=[&](const auto& next,std::stop_token stop) {
        gate.entered.set_value();
        for(unsigned i=0;i<gate.silent.size();++i) {
            {
                std::unique_lock lock(gate.mutex);
                if(!gate.ready.wait(lock,stop,[&]{return gate.requested>i;}))return;
            }
            std::vector<float> output(i==1?sample_rate:sample_rate/20);
            if(next(output)!=output.size())return;
            const bool silent=std::ranges::all_of(output,[](float value){return value==0;});
            {
                std::lock_guard lock(gate.mutex);
                gate.silent[i]=silent;
                ++gate.completed;
            }
            gate.ready.notify_all();
        }
        wait_for_close(stop);
    };
    Speaker speaker("default",std::move(hooks));
    if(gate.entered.get_future().wait_for(2s)!=std::future_status::ready)
        throw std::runtime_error("Speaker statistics callback did not start");
    const auto request=[&](unsigned completed) {
        std::unique_lock lock(gate.mutex);
        gate.requested=completed;
        gate.ready.notify_all();
        if(!gate.ready.wait_for(lock,2s,[&]{return gate.completed>=completed;}))
            throw std::runtime_error("Speaker statistics callback did not complete");
    };

    request(1);
    const auto cold=speaker.stats();
    if(!gate.silent[0]||cold.started||cold.underruns)
        throw std::runtime_error("Initial startup padding counted as an underrun");

    Radio radio;
    const auto packet=tone(.2);
    for(unsigned i=0;i<8;++i)speaker.push(packet,radio,1);
    std::this_thread::sleep_for(180ms);
    request(2);
    const auto starved=speaker.stats();
    if(starved.underruns!=1||!starved.started)
        throw std::runtime_error("Post-start device starvation was not counted");

    for(unsigned i=0;i<8;++i)speaker.push(packet,radio,1);
    std::this_thread::sleep_for(180ms);
    request(3);
    const auto recovered=speaker.stats();
    if(recovered.underruns!=1||!recovered.started||gate.silent[2])
        throw std::runtime_error("Speaker recovery lost its underrun history or audio");

    // Ordinary-monitor capacity is 32 packets. Every evicted packet is
    // counted once, and a speed change resets the epoch's statistics.
    for(unsigned i=0;i<40;++i)speaker.push(packet,radio,1);
    const auto full=speaker.stats();
    if(full.queued!=32||full.dropped!=13||full.underruns!=1)
        throw std::runtime_error("Speaker queue/drop statistics are inaccurate");
    speaker.push(packet,radio,2);
    const auto accelerated=speaker.stats();
    if(accelerated.queued!=1||accelerated.dropped||accelerated.underruns||accelerated.started)
        throw std::runtime_error("Speed change did not start a fresh statistics epoch");
    speaker.reset();
    const auto reset=speaker.stats();
    if(reset.queued||reset.dropped||reset.underruns||reset.started)
        throw std::runtime_error("Explicit time reset retained speaker statistics");
    std::cout<<"Speaker underrun, queue and drop statistics passed\n";
}

// Feed continuous 700 Hz (14 cycles per packet) to a 50 ms device.
// A whole packet burst may be delayed while an Auto search completes.
void check_paced_monitor(unsigned requested,unsigned achieved) {
    using Clock=std::chrono::steady_clock;
    PacedCapture capture;
    const auto start=Clock::now()+100ms;
    const auto resume=start+1600ms;
    {
        Speaker speaker("default",capture.sink());
        Radio radio;
        const auto block=tone(.2,700.);
        const auto supply=[&](auto from,int bursts) {
            for(int i=0;i<bursts;++i) {
                std::this_thread::sleep_until(from+i*80ms);
                // One three-buffer delay models a cold scheduled IF
                // search. Keep exactly the same PCM and elapsed interval.
                if(requested>1&&(i==7||i==8))continue;
                const auto blocks=4*achieved*(requested>1&&i==9?3:1);
                for(unsigned n=0;n<blocks;++n)speaker.push(block,radio,requested);
            }
        };
        supply(start,17);
        std::this_thread::sleep_until(start+1360ms);
        speaker.reset();
        supply(resume,10);
        std::this_thread::sleep_until(resume+800ms);
    }
    unsigned played=0,cleared=0,recovered=0,cycles=0,missing=0,bad=0;
    for(auto p:capture.pulls) {
        if(p.at>start+500ms&&p.at<start+1260ms) {
            ++played;cycles+=p.cycles;missing+=p.silent;
            if(p.cycles<35*achieved-2||p.cycles>35*achieved+2||p.silent)++bad;
        }
        if(p.at>start+1440ms&&p.at<resume-20ms&&p.silent>2300)++cleared;
        if(p.at>resume+400ms&&p.at<resume+760ms&&p.silent<50)++recovered;
    }
    const double hz=20.*cycles/std::max(1u,played);
    std::cout<<"monitor requested "<<requested<<"x supplied "<<achieved<<"x, "
             <<hz<<" Hz, silent samples "<<missing<<", recovered pulls "<<recovered<<'\n';
    if(played<12||missing>50||!cleared||recovered<4||bad||std::abs(hz-700.*achieved)>120.*achieved)
        throw std::runtime_error("Monitor lost paced tone, pitch, reset silence or restart");
}

// A constant-frequency source is delivered at its nominal station rate,
// with periodic decoder stalls followed by the virtual clock's faster
// deadline recovery. Inspect each 50 ms pull, not only the whole-run mean.
void check_paced_pitch_stability(unsigned speed,bool wide_if) {
    using Clock=std::chrono::steady_clock;
    PacedCapture capture;
    Clock::time_point origin;
    {
        Speaker speaker("default",capture.sink());
        Radio radio;
        radio.rx_mode=wide_if?Mode::if12:Mode::fm;
        origin=capture.start();
        const auto source=tone(.2,wide_if?12700.:700.);
        const auto supply=[&](Clock::time_point start,unsigned blocks,
                              std::chrono::milliseconds interval) {
            for(unsigned i=0;i<blocks;++i) {
                std::this_thread::sleep_until(start+i*interval);
                speaker.push(source,radio,speed);
            }
        };
        for(unsigned cycle=0;cycle<4;++cycle) {
            const auto start=origin+cycle*900ms;
            supply(start,30*speed,std::chrono::milliseconds(20/speed));
            supply(start+750ms,15*speed,std::chrono::milliseconds(10/speed));
        }
    }
    unsigned checked=0,min_cycles=1000,max_cycles=0,silent=0,bad=0;
    const unsigned expected=35*speed;
    for(const auto& pull:capture.pulls) {
        if(pull.at>=origin+500ms&&pull.at<origin+4*900ms-250ms) {
            ++checked;
            min_cycles=std::min(min_cycles,pull.cycles);
            max_cycles=std::max(max_cycles,pull.cycles);
            silent+=pull.silent;
            if(pull.cycles<expected-2||pull.cycles>expected+2||pull.silent>0)++bad;
        }
    }
    std::cout<<speed<<"x "<<(wide_if?"IF ":"")<<"monitor pitch over "<<checked
             <<" steady pulls: "<<min_cycles<<"–"<<max_cycles
             <<" cycles per 50 ms, "<<bad<<" off-pitch pulls, silent pairs "<<silent<<'\n';
    if(checked<50||bad)
        throw std::runtime_error("speaker pitch drifted or dropped during periodic receiver delays");
}

// Beyond the station's catch-up allowance the whole group really slows.
// Each field contains four simulated seconds plus a search pause.
// Check for one stable lower pitch through each pause, even at 6×
// where a second search follows very soon after the first.
void check_tunnel_search_pacing(unsigned speed,std::chrono::milliseconds search) {
    PacedCapture capture;
    MonoClock::time_point start;
    const auto field_time=4'000'000us/speed+search;
    {
        Speaker speaker("default",capture.sink());
        Radio radio;
        radio.tunnel_norad=59112;
        radio.rx_mode=Mode::if12;
        const auto packet=tone(.2,12700.);
        start=capture.start();
        for(unsigned field=0;field<3;++field) {
            for(unsigned i=0;i<200;++i) {
                std::this_thread::sleep_until(start+field*field_time+i*20'000us/speed);
                speaker.push(packet,radio,speed);
            }
        }
        // A longer search in the GUI delayed the next field by ~420 ms.
        // Keep feeding after the pause so a re-prime cannot hide in drain.
        const auto resume=start+3*field_time-search+420ms;
        for(unsigned i=0;i<30*speed;++i) {
            std::this_thread::sleep_until(resume+i*20'000us/speed);
            speaker.push(packet,radio,speed);
        }
    }
    unsigned steady=0;
    const double expected=700.*4./std::chrono::duration<double>(field_time).count()*.050;
    for(const auto& p:capture.pulls) {
        if(p.at<start+650ms)continue;
        if(p.silent)throw std::runtime_error("Buffered Tunnel search interrupted the speaker");
        if(p.at<start+field_time+800ms||p.at>=start+3*field_time)continue;
        ++steady;
        if(std::abs(p.cycles-expected)>2.)
            throw std::runtime_error("Tunnel monitor did not settle at the sustained station rate");
    }
    if(steady*50ms<2*field_time-1100ms)throw std::runtime_error("Too few sustained Tunnel speaker pulls");
    std::cout<<"Tunnel "<<speed<<"x, "<<search.count()<<" ms searches, "<<steady
             <<" steady pulls at "<<expected<<" cycles per 50 ms\n";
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

        check_receive_bandwidth_monitoring();
        check_monitor_agc();
        check_accelerated_buffer();
        check_playback_stats();
        check_tunnel_epoch_startup();
        check_paced_pitch_stability(2,false);
        check_paced_pitch_stability(1,true);
        check_tunnel_search_pacing(2,300ms);
        check_tunnel_search_pacing(6,420ms);
        check_paced_monitor(1,1);
        check_paced_monitor(6,2);
        std::cout << "virtual speaker RX/TX AGC, reset and endpoint checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "virtual speaker check failed: " << error.what() << '\n';
        return 1;
    }
}
