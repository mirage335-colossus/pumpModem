#include "datapump/legacy/practice.hpp"
#include "datapump/legacy/modem.hpp"
#include "morse_timing.hpp"
#include "paddle_keyer.hpp"
#include "sending_check.hpp"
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
#include <vector>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr std::uint32_t rate=8000;
constexpr std::size_t text_limit=4096,mark_limit=detail::morse_prosign.size();
constexpr auto watchdog=std::chrono::seconds(3);
std::int64_t audio_time(MorsePractice::Clock::time_point time) {
    // 8 kHz has an exact 125 microsecond sample period.
    return std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count()/125000;
}
MorsePractice::Clock::time_point sample_time(std::int64_t sample) {
    return MorsePractice::Clock::time_point{
        std::chrono::duration_cast<MorsePractice::Clock::duration>(std::chrono::nanoseconds(sample*125000))};
}
struct PlannedMark {std::uint64_t at,duration;};
struct PassagePlan {
    MorsePassage passage;
    std::vector<PlannedMark> marks;
    std::string notation;
};
// One clock and spacing rule for the preview, playback and passage analysis.
// Spaces, tabs and line breaks all separate words. Leading and trailing
// whitespace never changes the duration of the transmitted passage.
PassagePlan plan_passage(std::string_view text,std::uint64_t dot) {
    if(text.size()>MorsePractice::example_limit)throw std::invalid_argument("Morse example is too long");
    PassagePlan plan;
    bool space=false;
    std::uint64_t at=0;
    for(std::size_t i=0;i<text.size();++i) {
        const char c=text[i];
        if(c==' '||c=='\r'||c=='\n'||c=='\t') {space=true;continue;}
        const auto code=detail::morse_code(c);
        if(code.empty())throw std::invalid_argument("No Morse code for character "+std::to_string(i+1));
        if(!plan.passage.text.empty()) {
            const auto end=at+(space?7:3)*dot;
            if(space) {
                plan.passage.text+=' ';
                plan.passage.spans.push_back({at,end});
            }
            at=end;
            plan.notation+=space?" / ":" ";
        }
        const auto begin=at;
        for(std::size_t j=0;j<code.size();++j) {
            const auto duration=(code[j]=='-'?3:1)*dot;
            plan.marks.push_back({at,duration});
            plan.notation+=code[j];
            at+=duration;
            if(j+1<code.size())at+=dot;
        }
        plan.passage.text+=c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c;
        plan.passage.spans.push_back({begin,at});
        space=false;
    }
    if(space&&!plan.notation.empty())plan.notation+=" /";
    plan.passage.samples=at;
    plan.passage.dot_samples=at?dot:0;
    return plan;
}
}

struct MorsePractice::Impl {
    // Control state belongs to the UI thread. The playback callback consumes
    // timestamped edges from a bounded single-producer/single-consumer queue.
    enum class Edge { press, release, pulse, extend, paddle };
    struct Event {
        Edge edge{};
        std::int64_t at=0,duration=0,gap=0;
        std::uint64_t generation=0;
        MorseKeyer keyer=MorseKeyer::classic;
        unsigned contacts=0;
    };
    static constexpr std::size_t capacity=256;
    std::array<Event,capacity> events{};
    std::atomic<std::uint64_t> read{0},write{0},generation{0};
    MorseKeyer keyer=MorseKeyer::classic;
    unsigned contacts=0;
    bool paddle_session=false;
    // Reverse SPSC queue. Only completed marks and spacing decisions cross
    // back to the UI. Even 60 WPM produces at most 25 dots per second.
    std::optional<detail::SendingCheck> check;
    std::atomic<std::uint64_t> measuring{0},lost_feedback{0};
    struct Feedback {std::uint64_t generation,consumed;char token;std::uint64_t begin,end;};
    std::array<Feedback,capacity> feedback{};
    std::atomic<std::uint64_t> taken{0},published{0},paddle_tone{0};
    void publish(std::uint64_t id,char token,std::uint64_t begin=0,std::uint64_t end=0) {
        const auto w=published.load(std::memory_order_relaxed);
        if(w-taken.load(std::memory_order_acquire)>=capacity) {
            lost_feedback.store(id+1,std::memory_order_release);return;
        }
        feedback[w%capacity]={id,read.load(std::memory_order_relaxed),token,begin,end};
        published.store(w+1,std::memory_order_release);
    }
    bool checking() const {return check&&check->result.active;}
    void interrupt_check() {
        if(checking()) {
            check->result.active=false;
            check->result.interrupted=true;
        }
        measuring.store(0,std::memory_order_release);
    }
    void read_feedback() {
        auto r=taken.load(std::memory_order_relaxed);
        const auto w=published.load(std::memory_order_acquire);
        if(lost_feedback.load(std::memory_order_acquire)==generation.load()+1)interrupt_check();
        while(r<w) {
            const auto message=feedback[r++%capacity];
            if(message.generation!=generation.load(std::memory_order_relaxed))continue;
            if(message.token=='M'||message.token=='G') {
                if(!checking())continue;
                if(message.token=='M')check->mark(message.begin,message.end);
                else check->finish_letter();
                if(!checking())measuring.store(0,std::memory_order_release);
            }
            else if(message.token=='|')commit();
            else if(message.token==' ') {
                word_pending=!decoded.empty();
                // End ownership only if there is no newer gesture. A later
                // press and release can already be waiting behind this gap.
                if(message.consumed==write.load(std::memory_order_relaxed))paddle_session=false;
            }
            else add(message.token);
        }
        taken.store(r,std::memory_order_release);
    }
    // Only the UI owns the plan. The renderer receives ordinary timed pulses
    // and reports the queue position of each one as it finishes sounding.
    struct Example {
        std::vector<Event> marks;
        std::uint64_t first;
        std::size_t queued=0,shown=0;
        std::optional<Clock::time_point> finish{};
    };
    std::optional<Example> example;
    std::atomic<std::uint64_t> completed_pulse{0};
    unsigned wpm=20;
    bool automatic=false,straight_auto=false;
    double learned_wpm=0;
    double tone=700;
    bool held=false,inverted_mark=false,have_release=false,word_pending=false,overflow=false,clock_seen=false;
    bool pulse_scheduled=false;
    std::int64_t pulse_end=0;
    Clock::time_point released{},pressed{},renewed{},latest{};
    std::string decoded,sequence;
    detail::MorseKeyTiming timing{[this](std::string_view text) {
        if(text!=" ")begin_character();
        decoded.append(text);
        if(decoded.size()>text_limit)decoded.erase(0,decoded.size()-text_limit);
    }};
    std::atomic<double> frequency{700};
    std::atomic<bool> playing{false};
    enum class AlphabetState { idle, running, completed, stopped, failed };
    std::atomic<AlphabetState> alphabet_state{AlphabetState::idle};
    std::atomic<unsigned> alphabet_rate{0},alphabet_letter{0};
    std::atomic<std::int64_t> alphabet_elapsed{0},alphabet_total{0};
    std::atomic<std::int64_t> alphabet_start{0};
    struct AlphabetPlan {
        struct LetterAt {std::int64_t at;unsigned wpm;char letter;};
        std::vector<Event> pulses;
        std::vector<LetterAt> letters;
        std::vector<MorseAlphabetWindow> windows;
        std::int64_t samples=0;
    };
    static AlphabetPlan make_alphabet(unsigned wpm) {
        if(wpm&&std::ranges::find(morse_practice_rates,wpm)==morse_practice_rates.end())
            throw std::invalid_argument("Choose an available Morse practice speed");
        AlphabetPlan plan;
        std::int64_t at=rate; // One second of quiet before the first mark.
        constexpr std::string_view letters="ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        for(const unsigned speed:morse_practice_rates) {
            if(wpm&&speed!=wpm)continue;
            const auto dot=std::llround(1.2*rate/speed);
            MorseAlphabetWindow window{speed,static_cast<std::uint64_t>(at),0};
            for(char letter:letters) {
                plan.letters.push_back({at,speed,letter});
                const auto code=detail::morse_code(letter);
                for(std::size_t i=0;i<code.size();++i) {
                    const auto duration=dot*(code[i]=='-'?3:1);
                    plan.pulses.push_back({Edge::pulse,at,duration,dot,0});
                    at+=duration;
                    if(i+1<code.size())at+=dot;
                }
                window.end=static_cast<std::uint64_t>(at);
                if(letter!='Z')at+=3*dot;
            }
            plan.windows.push_back(window);
            // Match the live practice tail so the receiver can finish the
            // final character and acquire the next rate independently.
            at+=14*dot+rate*12/10;
        }
        plan.samples=at;
        return plan;
    }
    // Prepared on the UI thread and kept unchanged until playback joins.
    AlphabetPlan alphabet;
    mutable std::mutex error_mutex;
    std::string failure;
    execution::Task playback;

    double unit() const {return 1.2/(automatic?(learned_wpm>0?learned_wpm:15.):wpm);}
    void update_estimate() {
        const double estimate=timing.wpm();
        if(estimate>0)learned_wpm=estimate;
    }
    void reset_timing() {
        timing.reset();straight_auto=false;learned_wpm=0;
    }
    // Explicit elements have known lengths. Complete an outstanding straight
    // key character before switching input methods, then start a fresh clock.
    void finish_straight() {
        if(!straight_auto)return;
        timing.finish_character();
        update_estimate();
        timing.reset();straight_auto=false;
    }
    Clock::time_point ordered(Clock::time_point now) {
        if(clock_seen&&now<latest)return latest;
        clock_seen=true;latest=now;return now;
    }
    void begin_character() {
        if(word_pending&&!decoded.empty()&&decoded.back()!=' ')decoded+=' ';
        word_pending=false;
    }
    void add(char mark) {
        begin_character();
        if(sequence.size()<mark_limit)sequence+=mark;
        else overflow=true;
    }
    void commit() {
        if(sequence.empty()&&!overflow)return;
        if(!overflow&&sequence==detail::morse_prosign)decoded+="SOS";
        else decoded+=overflow?'?':detail::morse_letter(sequence);
        if(decoded.size()>text_limit)decoded.erase(0,decoded.size()-text_limit);
        sequence.clear();overflow=false;
    }
    std::int64_t dot_samples() const {return std::llround(unit()*rate);}
    void schedule_readout(Clock::time_point now,std::int64_t duration,std::int64_t gap) {
        // Match the pulse renderer's minimum element gap and its queueing
        // of rapid button presses. A dash is still sounding after the
        // button event has arrived, even when the UI has already ticked.
        const auto at=audio_time(now);
        const auto start=pulse_scheduled?std::max(at,pulse_end+gap):at;
        pulse_end=start+duration;
        pulse_scheduled=true;
        released=sample_time(pulse_end);
    }
    Observer observer;
    bool silent_open=false;
    void event(Edge edge,Clock::time_point now,std::int64_t duration=0) {
        if(!playing.load(std::memory_order_acquire)&&!observer&&edge!=Edge::paddle&&!checking())return;
        const auto w=write.load(std::memory_order_relaxed);
        if(w-read.load(std::memory_order_acquire)>=capacity) {
            // Revoke pending sound on overflow. The callback never waits for
            // the UI and will discard events from the preceding generation.
            silence();set_error("Practice sidetone queue overflow");return;
        }
        events[w%capacity]={edge,audio_time(now),duration,dot_samples(),generation.load(std::memory_order_relaxed),
                            keyer,contacts};
        write.store(w+1,std::memory_order_release);
    }
    void silence() {
        interrupt_check();
        pulse_scheduled=false;
        contacts=0;paddle_session=false;
        generation.fetch_add(1,std::memory_order_release);
        taken.store(published.load(std::memory_order_acquire),std::memory_order_release);
        if(example) {
            example.reset();
            sequence.clear();overflow=false;
            word_pending=!decoded.empty();
        }
    }
    void advance_example(Clock::time_point now) {
        auto& plan=*example;
        if(plan.finish) {
            if(now>=*plan.finish)example.reset();
            return;
        }
        const auto completed=completed_pulse.load(std::memory_order_acquire);
        while(plan.first+plan.shown<completed&&plan.shown<plan.queued) {
            const auto& mark=plan.marks[plan.shown++];
            add(mark.duration==mark.gap?'.':'-');
            if(plan.shown==plan.marks.size()) {
                commit();word_pending=true;
                // Leave a full word gap before another example can start.
                // A manual key can take over immediately, even in this gap.
                plan.finish=sample_time(audio_time(now)+7*mark.gap);
                return;
            }
            const auto gap=plan.marks[plan.shown].at-mark.at-mark.duration;
            if(gap>=3*mark.gap)commit();
            if(gap>=7*mark.gap)word_pending=true;
        }
        // Refill well ahead even at 60 WPM, leaving room for an immediate
        // manual interruption. Never wait for playback or queue the full draft.
        auto w=write.load(std::memory_order_relaxed);
        const auto r=read.load(std::memory_order_acquire);
        while(plan.queued<plan.marks.size()&&w-r<capacity/2) {
            events[w%capacity]=plan.marks[plan.queued++];
            ++w;
        }
        write.store(w,std::memory_order_release);
    }
    // Render into the backend's requested block. Interactive output responds
    // on the next block. Coarse output waits for short press/release pairs
    // that could otherwise be stretched to a whole block. Explicit elements
    // always leave at least one dot of space.
    struct Renderer {
        detail::PaddleKeyer paddles;
        // Observe actual key closures on the rendered sample clock. This
        // excludes UI scheduling, pre-key idle, the fade and trailing quiet.
        std::uint64_t onset=0,letter_end=0,check_dot=0;
        bool keyed=false;
        void measure(Impl& p,bool sounding) {
            // Use the renderer timeline, including time lost to a late
            // callback. Counting emitted frames alone can inflate speed.
            const auto frame=static_cast<std::uint64_t>(cursor-origin);
            if(letter_end&&frame>=letter_end) {
                p.publish(generation,'G');
                letter_end=0;
            }
            if(sounding!=keyed) {
                keyed=sounding;
                if(sounding) {onset=frame;letter_end=0;}
                else {
                    p.publish(generation,'M',onset,frame);
                    letter_end=frame+2*check_dot;
                }
            }
        }
        std::int64_t paddle_delay=0;
        std::int64_t cursor=0,start=0,end=0,original_start=0,last_end=0,original_end=0;
        std::int64_t origin=0;
        std::size_t plan_index=0;
        std::uint64_t ticket=0;
        std::uint64_t generation=0;
        bool initialized=false,active=false,waiting_release=false,previous=false,previous_pulse=false,pulse=false;
        double phase=0,envelope=0;
        void reset(std::uint64_t id) {
            active=waiting_release=previous=false;
            paddles={};paddle_delay=0;generation=id;
            keyed=false;check_dot=letter_end=0;
        }
        void render(Impl& p,std::span<float> out,Clock::time_point at,bool interactive=true,
                    const AlphabetPlan* plan=nullptr) {
            const auto now=audio_time(at);
            if(!initialized) {origin=cursor=now;initialized=true;}
            if(!plan&&cursor<now) {
                // A delayed device callback must not skip the unrendered
                // portion of a mark.
                const auto delay=now-cursor;
                if(check_dot&&delay>2*rate)
                    p.lost_feedback.store(generation+1,std::memory_order_release);
                if(active) {start+=delay;end+=delay;}
                if(paddle_delay)paddle_delay+=delay;
                cursor=now;
            }
            const double step=2*std::numbers::pi*p.frequency.load(std::memory_order_acquire)/rate;
            const auto block_end=cursor+static_cast<std::int64_t>(out.size());
            for(auto& sample:out) {
                const auto current=p.generation.load(std::memory_order_acquire);
                if(current!=generation)reset(current);
                for(;;) {
                    auto r=p.read.load(std::memory_order_relaxed);
                    const auto w=p.write.load(std::memory_order_acquire);
                    const bool available=plan?plan_index<plan->pulses.size():r!=w;
                    if(available) {
                        auto item=plan?plan->pulses[plan_index]:p.events[r%capacity];
                        if(plan) {item.at+=origin;item.generation=generation;}
                        const auto consume=[&] {
                            if(plan)++plan_index;
                            else {
                                if(item.generation==generation)
                                    check_dot=p.measuring.load(std::memory_order_acquire)==generation+1?
                                        static_cast<std::uint64_t>(item.gap):0;
                                p.read.store(r+1,std::memory_order_release);
                            }
                        };
                        if(item.generation!=generation) {
                            // A reset may have occurred after the generation
                            // load above. Reload before examining that new
                            // event, and leave it in the queue.
                            if(item.generation>generation) {
                                reset(p.generation.load(std::memory_order_acquire));
                                continue;
                            }
                            consume();continue;
                        }
                        if(item.edge==Edge::paddle) {
                            // Translate a late batch as a unit. Processing
                            // every overdue edge at once loses short squeezes.
                            // Discard the offset as soon as the queue drains
                            // so later live releases remain immediate.
                            if(item.at+paddle_delay>cursor)break;
                            if(!paddle_delay&&!paddles.held&&item.contacts)
                                paddle_delay=cursor-item.at;
                            paddles.contacts(item.contacts,item.keyer,item.gap,rate*watchdog.count());
                            if(r+1==w)paddle_delay=0;
                            consume();continue;
                        }
                        if(waiting_release&&item.edge==Edge::extend) {
                            // A renewed mark still expires if the UI stops
                            // servicing it. Keep device and input deadlines
                            // relative to the rendered mark's start.
                            if(item.at-original_start<end-start)
                                end=std::max(end,start+item.at-original_start+rate*3);
                            consume();
                        } else if(waiting_release&&item.edge==Edge::release) {
                            const auto duration=std::clamp(item.at-original_start,std::int64_t{0},
                                end-start);
                            // cursor and start shift together on a late
                            // callback. Once this mark has sounded, release
                            // the interactive key now, without replaying
                            // stalled device time. Preserve a still-queued
                            // tap and the original key-up time for gaps.
                            const bool live=interactive&&out.size()<=rate/100&&cursor>start&&item.at<=cursor;
                            end=live?cursor:start+duration;
                            original_end=item.at;
                            waiting_release=false;
                            consume();
                        } else if(!active) {
                            consume();
                            if(item.edge==Edge::release||item.edge==Edge::extend)continue;
                            pulse=item.edge==Edge::pulse;
                            ticket=r+1;
                            // Schedule generated elements on the input timeline
                            // first. A rapid tap can use up the remaining gap,
                            // but cannot push that same gap onto later taps.
                            const auto minimum=(pulse||previous_pulse)?item.gap:0;
                            const auto scheduled=previous?std::max(item.at,original_end+minimum):item.at;
                            start=std::max(cursor,item.at);
                            if(previous)start=std::max(start,last_end+(scheduled-original_end));
                            // Straight-key releases measure the physical hold.
                            original_start=pulse?scheduled:item.at;
                            waiting_release=!pulse;
                            end=start+(pulse?item.duration:rate*3);
                            active=true;
                            continue;
                        }
                    }
                    if(active&&cursor>=end) {
                        if(pulse&&!plan)p.completed_pulse.store(ticket,std::memory_order_release);
                        last_end=end;
                        if(pulse||waiting_release)original_end=original_start+(end-start);
                        previous=true;previous_pulse=pulse;
                        active=waiting_release=false;
                        continue;
                    }
                    // Keep timestamped gaps within a batch delivered late.
                    // Once both the mark and queue drain, any playback delay
                    // has already elapsed. Only the minimum gap still applies.
                    if(!active)original_end=last_end;
                    break;
                }
                // A large non-interactive request could otherwise stretch a
                // short mark to a full block. The 5 ms interactive path
                // starts immediately and needs no such holdback.
                if(interactive&&out.size()>rate/100&&active&&waiting_release&&
                   now-original_start<static_cast<std::int64_t>(out.size())&&start<block_end) {
                    const auto delay=block_end-start;
                    start+=delay;end+=delay;
                }
                const bool sounding=paddles.dot?paddles.sample([&](char mark){p.publish(generation,mark);}):
                    active&&cursor>=start&&cursor<end;
                if(check_dot)measure(p,sounding);
                envelope=std::clamp(envelope+(sounding?1.:-1.)/32.,0.,1.);
                sample=static_cast<float>(.10*envelope*std::sin(phase));
                phase+=step;if(phase>=2*std::numbers::pi)phase-=2*std::numbers::pi;
                ++cursor;
            }
            p.paddle_tone.store(paddles.sounding?generation+1:0,std::memory_order_release);
        }
    };
    Renderer silent_renderer;
    // Only the UI owner calls these methods. The playback worker owns the
    // queue reader and observer until it has joined.
    void end_silent() {
        if(silent_open) {
            if(observer)observer({},0,Clock::now());
            silent_open=false;
        }
        silent_renderer={};
    }
    void begin_silent(Clock::time_point now) {
        if((!observer&&!paddle_session&&!checking())||silent_open)return;
        silent_renderer={};
        silent_renderer.cursor=audio_time(now);
        silent_renderer.initialized=true;
        if(observer)observer({},rate,now);
        silent_open=true;
    }
    void observe_until(Clock::time_point now) {
        if(!observer&&!paddle_session&&!checking())return;
        if(playing.load(std::memory_order_acquire))return;
        if(playback.joinable()) {
            playback.join();
            silence();
            read.store(write.load(std::memory_order_acquire),std::memory_order_release);
            held=inverted_mark=false;have_release=false;sequence.clear();overflow=false;
        }
        begin_silent(now);
        const auto target=audio_time(now);
        if(target<=silent_renderer.cursor)return;
        // A stalled UI cannot replay arbitrary amounts of audio to the
        // monitor. Mark a discontinuity and discard obsolete key edges.
        if(target-silent_renderer.cursor>rate*2) {
            if(observer)observer({},0,now);
            // The renderer loses the original press at a discontinuity.
            // Do not renew an inverted mark that can no longer sound.
            if(inverted_mark)release(now,true);
            silence();
            read.store(write.load(std::memory_order_acquire),std::memory_order_release);
            silent_renderer={};
            silent_open=false;
            begin_silent(now);
            return;
        }
        std::array<float,400> samples{};
        while(silent_renderer.cursor<target) {
            const auto count=static_cast<std::size_t>(std::min<std::int64_t>(samples.size(),target-silent_renderer.cursor));
            auto block=std::span(samples).first(count);
            silent_renderer.render(*this,block,sample_time(silent_renderer.cursor),false);
            if(observer)observer(block,rate,sample_time(silent_renderer.cursor));
        }
    }
    void release(Clock::time_point now,bool timed_out=false) {
        if(!held)return;
        // A prolonged inverted idle mark is not a Morse dash.
        timed_out=timed_out||now-pressed>=watchdog;
        held=inverted_mark=false;event(Edge::release,now);
        const auto seconds=std::chrono::duration<double>(now-pressed).count();
        if(automatic&&straight_auto) {
            if(timed_out)reset_timing();
            else {timing.key(false,now);update_estimate();}
        } else if(!timed_out&&seconds>=unit()*.2)add(seconds<unit()*2?'.':'-');
        released=now;have_release=true;
    }
    void advance(Clock::time_point now) {
        if(example) {advance_example(now);return;}
        if(paddle_session||checking())read_feedback();
        if(paddle_session) {
            if(contacts&&now-renewed>=watchdog) {
                silence();sequence.clear();overflow=false;
            } else if(contacts&&now-renewed>=std::chrono::seconds(1)) {
                renewed=now;event(Edge::paddle,now);
            }
            return;
        }
        if(held&&now-renewed>=watchdog)release(now,true);
        else if(held&&inverted_mark&&now-renewed>=std::chrono::seconds(1)) {
            renewed=now;event(Edge::extend,now);
        }
        if(automatic&&straight_auto) {timing.tick(now);update_estimate();return;}
        if(held||!have_release)return;
        const auto seconds=std::chrono::duration<double>(now-released).count();
        if(seconds>=unit()*2.5)commit();
        if(seconds>=unit()*6&&!decoded.empty())word_pending=true;
    }
    void reset_input() {
        if(!playing.load(std::memory_order_acquire)) {
            if(playback.joinable())playback.join();
            end_silent();
            read.store(write.load(std::memory_order_acquire),std::memory_order_release);
        }
        held=inverted_mark=false;silence();sequence.clear();overflow=false;
        have_release=word_pending=clock_seen=false;
        reset_timing();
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
    if(!p.automatic&&p.wpm==wpm&&p.tone==tone_hz)return;
    p.reset_input();p.automatic=false;
    p.wpm=wpm;p.tone=tone_hz;p.frequency.store(tone_hz,std::memory_order_release);
}
void MorsePractice::configure_auto(double tone_hz) {
    if(!std::isfinite(tone_hz)||tone_hz<300||tone_hz>1200)
        throw std::invalid_argument("Practice tone must be 300–1200 Hz");
    auto& p=*impl_;
    if(p.automatic&&p.tone==tone_hz)return;
    p.reset_input();p.automatic=true;
    p.tone=tone_hz;p.frequency.store(tone_hz,std::memory_order_release);
}
double MorsePractice::estimated_wpm() const {return impl_->automatic?impl_->learned_wpm:0;}
void MorsePractice::select_keyer(MorseKeyer keyer) {
    if(impl_->keyer==keyer)return;
    cancel_key();
    impl_->keyer=keyer;
    impl_->word_pending=!impl_->decoded.empty();
}
bool MorsePractice::paddles_active() const {return impl_->paddle_session||impl_->contacts;}
void MorsePractice::paddle(bool dash,bool down,Clock::time_point now) {
    auto& p=*impl_;
    if(p.keyer==MorseKeyer::classic) {
        if(down)element(dash,now);
        return;
    }
    const auto bit=dash?detail::PaddleKeyer::dah:detail::PaddleKeyer::dit;
    if(bool(p.contacts&bit)==down)return;
    now=p.ordered(now);p.observe_until(now);p.advance(now);
    if(down)stop_example();
    if(p.keyer==MorseKeyer::sideswiper) {
        // Both mechanical contacts operate the same straight key.
        p.contacts=down?p.contacts|bit:p.contacts&~bit;
        key(p.contacts!=0,now);
        return;
    }
    if(p.held)return;
    if(!p.paddle_session) {
        if(!down)return;
        p.finish_straight();
        if(p.pulse_scheduled)p.silence();
        p.have_release=false;
        p.paddle_session=true;
        if(!p.playing.load(std::memory_order_acquire)) {
            if(!p.observer&&!p.checking())p.end_silent();
            p.begin_silent(now);
        }
    }
    p.contacts=down?p.contacts|bit:p.contacts&~bit;
    p.renewed=now;
    p.event(Impl::Edge::paddle,now);
}
void MorsePractice::key(bool down,Clock::time_point now) {
    auto& p=*impl_;now=p.ordered(now);p.observe_until(now);
    p.advance(now);
    if(down) {
        stop_example();
        if(p.paddle_session)p.silence();
    }
    if(down==p.held) {
        // Down takes over a sounding inverted mark without inserting a gap.
        // Give it one ordinary watchdog interval, then stop renewing.
        if(down&&p.inverted_mark) {
            p.inverted_mark=false;p.renewed=now;p.event(Impl::Edge::extend,now);
        }
        return;
    }
    if(down) {
        p.held=true;p.pressed=p.renewed=now;p.have_release=false;
        p.event(Impl::Edge::press,now);
        if(p.automatic) {
            // Finish generated elements before starting a manually timed key.
            if(!p.sequence.empty()||p.overflow)p.commit();
            p.pulse_scheduled=false;
            p.straight_auto=true;
            p.timing.key(true,now);
        }
    } else p.release(now);
}
void MorsePractice::begin_inverted_mark(Clock::time_point now) {
    auto& p=*impl_;
    if(p.held)return;
    key(true,now);
    p.inverted_mark=p.held;
}
void MorsePractice::tick(Clock::time_point now) {
    auto& p=*impl_;now=p.ordered(now);p.observe_until(now);p.advance(now);
}
void MorsePractice::element(bool dash,Clock::time_point now) {
    auto& p=*impl_;now=p.ordered(now);p.observe_until(now);p.advance(now);
    stop_example();
    if(p.paddle_session)p.silence();
    if(p.held)return;
    if(p.automatic&&p.straight_auto) {
        p.finish_straight();
        p.advance(now); // Account for the pause since the final manual release.
    }
    const auto dot=p.dot_samples(),duration=dot*(dash?3:1);
    p.add(dash?'-':'.');
    // Counting a dash itself as silence splits a correctly keyed C.
    p.schedule_readout(now,duration,dot);
    p.have_release=true;
    p.event(Impl::Edge::pulse,now,duration);
}
std::string MorsePractice::preview(std::string_view text) {
    return plan_passage(text,1).notation;
}
MorsePassage MorsePractice::passage(std::string_view text) const {
    return plan_passage(text,impl_->dot_samples()).passage;
}
MorsePassage MorsePractice::passage_at(std::string_view text,unsigned wpm) {
    if(wpm<5||wpm>60)throw std::invalid_argument("Practice speed must be 5–60 WPM");
    return plan_passage(text,std::llround(1.2*rate/wpm)).passage;
}
void MorsePractice::start_sending_check(std::string_view text,Clock::time_point now) {
    auto& p=*impl_;
    if(p.automatic||p.wpm<20)throw std::invalid_argument("Choose a fixed speed of at least 20 WPM");
    auto source=passage(text);
    if(source.samples<300*rate)throw std::invalid_argument("Add enough text for five minutes");
    clear();
    p.check.emplace(std::move(source),p.wpm>=40?40:20);
    p.measuring.store(p.generation.load()+1,std::memory_order_release);
    if(!p.playing.load(std::memory_order_acquire))p.begin_silent(now);
}
void MorsePractice::stop_sending_check() {
    auto& p=*impl_;
    if(p.checking()) {
        p.check->result.active=false;
        cancel_key();
    }
}
MorseSendingReport MorsePractice::sending_check() const {
    return impl_->check?impl_->check->result:MorseSendingReport{};
}
void MorsePractice::play_example(std::string_view text,Clock::time_point now) {
    auto& p=*impl_;
    if(p.checking())throw std::logic_error("End the sending check before playing an example");
    const auto dot=p.dot_samples();
    const auto passage=plan_passage(text,dot);
    if(passage.marks.empty())throw std::invalid_argument("Enter a Morse example");
    if(!p.observer&&!audio_active())throw std::logic_error("Open Morse practice before playing an example");
    now=p.ordered(now);p.observe_until(now);p.advance(now);
    if(p.held||p.example)throw std::logic_error("Release the practice key or stop the example first");
    p.finish_straight();
    p.commit();
    // Cancel pending manual taps, but leave an idle receiver running through
    // consecutive examples so a late final decode can still be delivered.
    if(p.have_release||p.paddle_session)p.silence();
    p.have_release=false;p.word_pending=!p.decoded.empty();
    const auto at=audio_time(now);
    Impl::Example plan{{},p.write.load(std::memory_order_relaxed)};
    plan.marks.reserve(passage.marks.size());
    for(const auto& mark:passage.marks)
        plan.marks.push_back({Impl::Edge::pulse,at+static_cast<std::int64_t>(mark.at),
            static_cast<std::int64_t>(mark.duration),dot,p.generation.load(std::memory_order_relaxed)});
    p.example=std::move(plan);
    p.advance_example(now);
}
bool MorsePractice::example_active() const {return impl_->example.has_value();}
void MorsePractice::stop_example() {if(impl_->example)impl_->silence();}
void MorsePractice::cancel_key() {
    const auto estimate=impl_->learned_wpm;
    impl_->reset_input();
    impl_->learned_wpm=estimate;
}
void MorsePractice::clear() {
    impl_->reset_input();
    impl_->check.reset();
    impl_->decoded.clear();
}
void MorsePractice::observe(Observer observer,Clock::time_point now) {
    auto& p=*impl_;
    if(p.playing.load(std::memory_order_acquire))throw std::logic_error("Stop practice playback before changing its observer");
    if(p.playback.joinable())p.playback.join();
    p.end_silent();
    p.silence();
    p.read.store(p.write.load(std::memory_order_acquire),std::memory_order_release);
    p.observer=std::move(observer);
    p.begin_silent(now);
}
std::string MorsePractice::text() const {return impl_->decoded;}
std::string MorsePractice::marks() const {
    if(impl_->automatic&&impl_->straight_auto)return impl_->timing.marks();
    return impl_->sequence+(impl_->overflow?"…":"");
}
bool MorsePractice::down() const {
    return impl_->held||(impl_->paddle_session&&impl_->paddle_tone.load(std::memory_order_acquire)==
                          impl_->generation.load(std::memory_order_relaxed)+1);
}
bool MorsePractice::audio_active() const {return impl_->playing.load(std::memory_order_acquire);}
std::string MorsePractice::error() const {
    std::lock_guard lock(impl_->error_mutex);return impl_->failure;
}
void MorsePractice::start_audio(std::string device,audio::ChannelMode channels) {
    start_playback(std::move(device),false,channels);
}
void MorsePractice::start_alphabet(std::string device,unsigned wpm,audio::ChannelMode channels) {
    auto& p=*impl_;
    if(p.playing.load(std::memory_order_acquire))return;
    if(p.playback.joinable())p.playback.join();
    auto plan=Impl::make_alphabet(wpm);
    p.reset_input();
    p.alphabet=std::move(plan);
    p.alphabet_start.store(0,std::memory_order_release);
    p.alphabet_rate.store(wpm?wpm:morse_practice_rates.front(),std::memory_order_relaxed);
    p.alphabet_letter.store(0,std::memory_order_relaxed);
    p.alphabet_elapsed.store(0,std::memory_order_relaxed);
    p.alphabet_total.store(p.alphabet.samples,std::memory_order_relaxed);
    start_playback(std::move(device),true,channels);
}
MorseAlphabet render_morse_alphabet(unsigned wpm,double tone_hz,std::stop_token stop) {
    if(!std::isfinite(tone_hz)||tone_hz<300||tone_hz>1200)
        throw std::invalid_argument("Practice tone must be 300–1200 Hz");
    if(stop.stop_requested())return {};
    auto plan=MorsePractice::Impl::make_alphabet(wpm);
    MorsePractice::Impl source;
    source.frequency.store(tone_hz,std::memory_order_release);
    MorsePractice::Impl::Renderer renderer;
    MorseAlphabet result;
    result.pcm.resize(static_cast<std::size_t>(plan.samples));
    for(std::size_t at=0;at<result.pcm.size();) {
        execution::checkpoint();
        if(stop.stop_requested())return {};
        const auto count=std::min<std::size_t>(1024,result.pcm.size()-at);
        renderer.render(source,std::span(result.pcm).subspan(at,count),
                        sample_time(static_cast<std::int64_t>(at)),false,&plan);
        at+=count;
    }
    if(stop.stop_requested())return {};
    result.windows=std::move(plan.windows);
    return result;
}
std::span<const MorseAlphabetWindow> MorsePractice::alphabet_windows() const {
    return impl_->alphabet.windows;
}
std::optional<MorsePractice::Clock::time_point> MorsePractice::alphabet_origin() const {
    const auto start=impl_->alphabet_start.load(std::memory_order_acquire);
    if(!start)return {};
    return sample_time(start);
}
std::string MorsePractice::alphabet_status() const {
    const auto& p=*impl_;
    using State=Impl::AlphabetState;
    switch(p.alphabet_state.load(std::memory_order_acquire)) {
        case State::idle:return "Ready";
        case State::completed:return "Completed";
        case State::stopped:return "Stopped";
        case State::failed:return "Error · "+error();
        case State::running:break;
    }
    const auto letter=p.alphabet_letter.load(std::memory_order_relaxed);
    const auto elapsed=p.alphabet_elapsed.load(std::memory_order_relaxed);
    const auto total=p.alphabet_total.load(std::memory_order_relaxed);
    return "Running · "+std::to_string(p.alphabet_rate.load(std::memory_order_relaxed))+
        " WPM · "+std::to_string(letter+1)+"/26 · "+char('A'+letter)+
        " · "+std::to_string(elapsed/rate)+"/"+std::to_string(total/rate)+" s";
}
void MorsePractice::start_playback(std::string device,bool alphabet,audio::ChannelMode channels) {
    auto& p=*impl_;
    using State=Impl::AlphabetState;
    if(p.playing.load(std::memory_order_acquire))return;
    if(p.playback.joinable())p.playback.join();
    p.alphabet_state.store(alphabet?State::running:State::idle,std::memory_order_release);
    p.set_error({});
    if(device.empty()) {
        p.set_error("Select a local practice audio output");
        if(alphabet)p.alphabet_state.store(State::failed,std::memory_order_release);
        return;
    }
    // Transfer the queue reader and observer to the playback worker.
    if(p.held)key(false);
    p.end_silent();p.silence();
    p.read.store(p.write.load(std::memory_order_acquire),std::memory_order_release);
    p.playing.store(true,std::memory_order_release);
    try {
        p.playback=execution::Task([&p,device=std::move(device),alphabet,channels](std::stop_token stop) {
            using State=Impl::AlphabetState;
            bool finished=false,failed=false;
            try {
                Impl::Renderer renderer;
                const auto observer=p.observer;
                bool opened=false;
                std::uint64_t observed_generation=0;
                struct End {
                    const Observer& observer;
                    bool& opened;
                    ~End() {if(observer&&opened)try {observer({},0,Clock::now());}catch(...) {}}
                } end{observer,opened};
                // Only real-time keying needs the low-latency buffer.
                // A prepared sequence can use normal dropout protection.
                audio::Options options;options.interactive_playback=!alphabet;
                audio::playback(rate,device,[&](std::span<float> out) {
                    if(stop.stop_requested())return std::size_t{};
                    if(alphabet) {
                        const auto elapsed=renderer.initialized?renderer.cursor-renderer.origin:0;
                        if(elapsed>=p.alphabet.samples) {finished=true;return std::size_t{};}
                        out=out.first(std::min(out.size(),static_cast<std::size_t>(p.alphabet.samples-elapsed)));
                    }
                    const auto now=Clock::now();
                    if(alphabet&&!renderer.initialized)
                        p.alphabet_start.store(audio_time(now),std::memory_order_release);
                    const auto generation=p.generation.load(std::memory_order_acquire);
                    if(observer&&(!opened||generation!=observed_generation)) {
                        if(opened)observer({},0,now);
                        observer({},rate,now);opened=true;observed_generation=generation;
                    }
                    renderer.render(p,out,now,!alphabet,alphabet?&p.alphabet:nullptr);
                    if(alphabet) {
                        const auto elapsed=renderer.cursor-renderer.origin;
                        finished=elapsed>=p.alphabet.samples;
                        p.alphabet_elapsed.store(elapsed,std::memory_order_relaxed);
                        const auto& letters=p.alphabet.letters;
                        const auto next=std::upper_bound(letters.begin(),letters.end(),elapsed,
                            [](std::int64_t at,const auto& letter){return at<letter.at;});
                        const auto& current=next==letters.begin()?letters.front():*(next-1);
                        p.alphabet_rate.store(current.wpm,std::memory_order_relaxed);
                        p.alphabet_letter.store(static_cast<unsigned>(current.letter-'A'),std::memory_order_relaxed);
                    }
                    if(observer&&generation==p.generation.load(std::memory_order_acquire))
                        observer(out,rate,sample_time(renderer.cursor));
                    return out.size();
                },stop,{},channels,options);
                if(!stop.stop_requested()&&(!alphabet||!finished)) {
                    failed=true;p.set_error("Practice audio output stopped");
                }
            }catch(const std::exception& e) {
                if(!stop.stop_requested()) {failed=true;p.set_error(e.what());}
            }catch(...) {
                if(!stop.stop_requested()) {failed=true;p.set_error("Practice audio output failed");}
            }
            if(alphabet)p.alphabet_state.store(failed?State::failed:stop.stop_requested()?State::stopped:
                finished?State::completed:State::failed,std::memory_order_release);
            p.playing.store(false,std::memory_order_release);
        });
    }catch(const std::exception& e) {
        p.playing.store(false,std::memory_order_release);p.set_error(e.what());
        if(alphabet)p.alphabet_state.store(State::failed,std::memory_order_release);
    }
}
void MorsePractice::stop_audio() {
    auto& p=*impl_;
    if(p.held)key(false);
    p.silence();
    if(p.playback.joinable()) {p.playback.request_stop();p.playback.join();}
    p.playing.store(false,std::memory_order_release);
    p.end_silent();
}
}
