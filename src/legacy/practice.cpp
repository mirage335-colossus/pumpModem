#include "datapump/legacy/practice.hpp"
#include "datapump/legacy/modem.hpp"
#include "datapump/audio.hpp"
#include "datapump/execution.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr std::uint32_t rate=8000;
constexpr std::size_t text_limit=4096,mark_limit=8;
constexpr auto watchdog=std::chrono::seconds(3);
std::int64_t audio_time(MorsePractice::Clock::time_point time) {
    // 8 kHz has an exact 125 microsecond sample period.
    return std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count()/125000;
}
}

struct MorsePractice::Impl {
    // Control state belongs to the UI thread. The playback callback consumes
    // timestamped edges from a bounded single-producer/single-consumer queue.
    enum class Edge { press, release, pulse };
    struct Event {
        Edge edge{};
        std::int64_t at=0,duration=0,gap=0;
        std::uint64_t generation=0;
    };
    static constexpr std::size_t capacity=256;
    std::array<Event,capacity> events{};
    std::atomic<std::uint64_t> read{0},write{0},generation{0};
    unsigned wpm=20;
    double tone=700;
    bool held=false,have_release=false,word_pending=false,overflow=false,clock_seen=false;
    Clock::time_point released{},pressed{},latest{};
    std::string decoded,sequence;
    std::atomic<double> frequency{700};
    std::atomic<bool> playing{false};
    mutable std::mutex error_mutex;
    std::string failure;
    execution::Task playback;

    double unit() const {return 1.2/wpm;}
    Clock::time_point ordered(Clock::time_point now) {
        if(clock_seen&&now<latest)return latest;
        clock_seen=true;latest=now;return now;
    }
    void add(char mark) {
        if(word_pending&&!decoded.empty()&&decoded.back()!=' ')decoded+=' ';
        word_pending=false;
        if(sequence.size()<mark_limit)sequence+=mark;
        else overflow=true;
    }
    void commit() {
        if(sequence.empty()&&!overflow)return;
        decoded+=overflow?'?':detail::morse_letter(sequence);
        if(decoded.size()>text_limit)decoded.erase(0,decoded.size()-text_limit);
        sequence.clear();overflow=false;
    }
    std::int64_t dot_samples() const {return std::llround(unit()*rate);}
    void event(Edge edge,std::int64_t duration=0) {
        if(!playing.load(std::memory_order_acquire))return;
        const auto w=write.load(std::memory_order_relaxed);
        if(w-read.load(std::memory_order_acquire)>=capacity) {
            // Revoke pending sound on overflow. The callback never waits for
            // the UI and will discard events from the preceding generation.
            silence();set_error("Practice sidetone queue overflow");return;
        }
        events[w%capacity]={edge,audio_time(Clock::now()),duration,dot_samples(),generation.load(std::memory_order_relaxed)};
        write.store(w+1,std::memory_order_release);
    }
    void silence() {generation.fetch_add(1,std::memory_order_release);}
    // Render into the backend's requested block. Interactive output responds
    // on the next block. Coarse output waits for short press/release pairs
    // that could otherwise be stretched to a whole block. Explicit elements
    // always leave at least one dot of space.
    struct Renderer {
        std::int64_t cursor=0,start=0,end=0,original_start=0,last_end=0,original_end=0;
        std::uint64_t generation=0;
        bool active=false,waiting_release=false,previous=false,previous_pulse=false,pulse=false;
        double phase=0,envelope=0;
        void render(Impl& p,std::span<float> out) {
            const auto now=audio_time(Clock::now());
            if(!cursor)cursor=now;
            if(cursor<now) {
                // A delayed device callback must not skip the unrendered
                // portion of a mark.
                const auto delay=now-cursor;
                if(active) {start+=delay;end+=delay;}
                cursor=now;
            }
            const double step=2*std::numbers::pi*p.frequency.load(std::memory_order_acquire)/rate;
            const auto block_end=cursor+static_cast<std::int64_t>(out.size());
            for(auto& sample:out) {
                const auto current=p.generation.load(std::memory_order_acquire);
                if(current!=generation) {
                    active=waiting_release=previous=false;
                    generation=current;
                }
                for(;;) {
                    auto r=p.read.load(std::memory_order_relaxed);
                    const auto w=p.write.load(std::memory_order_acquire);
                    const bool available=r!=w;
                    if(available) {
                        const auto item=p.events[r%capacity];
                        if(item.generation!=generation) {
                            // A reset may have occurred after the generation
                            // load above. Reload before examining that new
                            // event, and leave it in the queue.
                            if(item.generation>generation) {
                                generation=p.generation.load(std::memory_order_acquire);
                                active=waiting_release=previous=false;
                                continue;
                            }
                            p.read.store(r+1,std::memory_order_release);continue;
                        }
                        if(waiting_release&&item.edge==Edge::release) {
                            const auto duration=std::clamp(item.at-original_start,std::int64_t{0},
                                std::int64_t{rate*3});
                            end=start+duration;waiting_release=false;
                            p.read.store(r+1,std::memory_order_release);
                        } else if(!active) {
                            p.read.store(r+1,std::memory_order_release);
                            if(item.edge==Edge::release)continue;
                            pulse=item.edge==Edge::pulse;
                            const auto gap=previous?std::max({std::int64_t{0},item.at-original_end,
                                (pulse||previous_pulse)?item.gap:std::int64_t{0}}):std::int64_t{0};
                            start=std::max(cursor,item.at);
                            if(previous)start=std::max(start,last_end+gap);
                            original_start=item.at;
                            waiting_release=!pulse;
                            end=start+(pulse?item.duration:rate*3);
                            active=true;
                            continue;
                        }
                    }
                    if(active&&cursor>=end) {
                        last_end=end;
                        original_end=original_start+(end-start);
                        previous=true;previous_pulse=pulse;
                        active=waiting_release=false;
                        continue;
                    }
                    break;
                }
                // A large non-interactive request could otherwise stretch a
                // short mark to a full block. The 5 ms interactive path
                // starts immediately and needs no such holdback.
                if(out.size()>rate/100&&active&&waiting_release&&
                   now-original_start<static_cast<std::int64_t>(out.size())&&start<block_end) {
                    const auto delay=block_end-start;
                    start+=delay;end+=delay;
                }
                const bool sounding=active&&cursor>=start&&cursor<end;
                envelope=std::clamp(envelope+(sounding?1.:-1.)/32.,0.,1.);
                sample=static_cast<float>(.10*envelope*std::sin(phase));
                phase+=step;if(phase>=2*std::numbers::pi)phase-=2*std::numbers::pi;
                ++cursor;
            }
        }
    };
    void release(Clock::time_point now,bool timed_out=false) {
        if(!held)return;
        held=false;event(Edge::release);
        const auto seconds=std::chrono::duration<double>(now-pressed).count();
        if(!timed_out&&seconds>=unit()*.2)add(seconds<unit()*2?'.':'-');
        released=now;have_release=true;
    }
    void advance(Clock::time_point now) {
        if(held&&now-pressed>=watchdog)release(now,true);
        if(held||!have_release)return;
        const auto seconds=std::chrono::duration<double>(now-released).count();
        if(seconds>=unit()*2.5)commit();
        if(seconds>=unit()*6&&!decoded.empty())word_pending=true;
    }
    void set_error(std::string value) {
        std::lock_guard lock(error_mutex);failure=std::move(value);
    }
};

MorsePractice::MorsePractice():impl_(std::make_unique<Impl>()) {}
MorsePractice::~MorsePractice() {stop_audio();}
void MorsePractice::configure(unsigned wpm,double tone_hz) {
    if(wpm<5||wpm>60||!std::isfinite(tone_hz)||tone_hz<300||tone_hz>1200)
        throw std::invalid_argument("Practice speed must be 5–60 WPM and tone 300–1200 Hz");
    auto& p=*impl_;
    if(p.wpm==wpm&&p.tone==tone_hz)return;
    p.held=false;p.silence();p.sequence.clear();p.overflow=false;
    p.have_release=false;p.word_pending=false;p.clock_seen=false;
    p.wpm=wpm;p.tone=tone_hz;p.frequency.store(tone_hz,std::memory_order_release);
}
void MorsePractice::key(bool down,Clock::time_point now) {
    auto& p=*impl_;now=p.ordered(now);
    p.advance(now);
    if(down==p.held)return;
    if(down) {
        p.held=true;p.pressed=now;p.have_release=false;
        p.event(Impl::Edge::press);
    } else p.release(now);
}
void MorsePractice::tick(Clock::time_point now) {
    auto& p=*impl_;now=p.ordered(now);p.advance(now);
}
void MorsePractice::element(bool dash,Clock::time_point now) {
    auto& p=*impl_;now=p.ordered(now);p.advance(now);
    if(p.held)return;
    p.add(dash?'-':'.');p.released=now;p.have_release=true;
    p.event(Impl::Edge::pulse,p.dot_samples()*(dash?3:1));
}
void MorsePractice::clear() {
    auto& p=*impl_;p.held=false;p.silence();p.sequence.clear();p.decoded.clear();
    p.overflow=p.have_release=p.word_pending=p.clock_seen=false;
}
std::string MorsePractice::text() const {return impl_->decoded;}
std::string MorsePractice::marks() const {return impl_->sequence+(impl_->overflow?"…":"");}
bool MorsePractice::down() const {return impl_->held;}
bool MorsePractice::audio_active() const {return impl_->playing.load(std::memory_order_acquire);}
std::string MorsePractice::error() const {
    std::lock_guard lock(impl_->error_mutex);return impl_->failure;
}
void MorsePractice::start_audio(std::string device) {
    auto& p=*impl_;
    if(p.playing.load(std::memory_order_acquire))return;
    if(p.playback.joinable())p.playback.join();
    p.set_error({});
    if(device.empty()) {p.set_error("Select a local practice audio output");return;}
    p.playing.store(true,std::memory_order_release);
    try {
        p.playback=execution::Task([&p,device=std::move(device)](std::stop_token stop) {
            try {
                Impl::Renderer renderer;
                audio::Options options;options.interactive_playback=true;
                audio::playback(rate,device,[&](std::span<float> out) {
                    if(stop.stop_requested())return std::size_t{};
                    renderer.render(p,out);
                    return out.size();
                },stop,{},audio::ChannelMode::left_mono,options);
                if(!stop.stop_requested())p.set_error("Practice audio output stopped");
            }catch(const std::exception& e) {
                if(!stop.stop_requested())p.set_error(e.what());
            }catch(...) {
                if(!stop.stop_requested())p.set_error("Practice audio output failed");
            }
            p.playing.store(false,std::memory_order_release);
        });
    }catch(const std::exception& e) {
        p.playing.store(false,std::memory_order_release);p.set_error(e.what());
    }
}
void MorsePractice::stop_audio() {
    auto& p=*impl_;
    if(p.held)key(false);
    p.silence();
    if(p.playback.joinable()) {p.playback.request_stop();p.playback.join();}
    p.playing.store(false,std::memory_order_release);
}
}
