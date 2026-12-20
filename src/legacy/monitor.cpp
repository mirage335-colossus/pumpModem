#include "datapump/legacy/monitor.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/tones.hpp"
#include "datapump/legacy/lowfer.hpp"
#include "datapump/legacy/ticks.hpp"
#include "datapump/legacy/wwv.hpp"
#include "datapump/legacy/lf_time.hpp"
#include "datapump/legacy/bpc.hpp"
#include "datapump/legacy/als.hpp"
#include "datapump/legacy/rbu.hpp"
#include "datapump/legacy/pcsk.hpp"
#include "datapump/execution.hpp"
#include "datapump/resampler.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace datapump::legacy {
namespace {
constexpr std::size_t block_limit=65536,block_queue_limit=128,display_limit=4096;
constexpr std::uint32_t maximum_rate=768000;
enum class Reason { disabled,waiting,stream_start,stream_end,input_loss,text_loss,unsupported_rate,decode_error,closing };
const char* reason_text(Reason reason) {
    switch(reason) {
    case Reason::disabled:return "Legacy monitor disabled";
    case Reason::waiting:return "Legacy monitor waiting for input audio";
    case Reason::stream_start:return "Legacy monitor input changed; waiting for audio";
    case Reason::stream_end:return "Legacy monitor paused; input audio closed";
    case Reason::input_loss:return "Legacy monitor input interrupted or overrun; incomplete messages discarded";
    case Reason::text_loss:return "Legacy monitor text backlog exceeded; incomplete messages discarded";
    case Reason::unsupported_rate:return "Legacy monitor input rate unavailable (64 to 768000 Hz supported)";
    case Reason::decode_error:return "Legacy monitor decoding failed";
    case Reason::closing:return "Legacy monitor closed";
    }
    return "Legacy monitor waiting for input audio";
}
struct Input {
    std::vector<float> samples;
    std::uint32_t rate=0;
    std::uint64_t segment=0;
    std::chrono::steady_clock::time_point captured{};
    // A block admitted before Clear received must not repopulate SOS history
    // when the worker catches up. Other decoders still consume its audio.
    std::uint64_t sos_clear=0;
    std::chrono::system_clock::time_point utc_end{};
    auto start() const {
        using namespace std::chrono;
        return captured-duration_cast<steady_clock::duration>(duration<double>(double(samples.size())/rate));
    }
};
// Relate the decoders' common sample clock to capture, never to the time
// at which the worker or GUI happens to consume a completed frame.
struct RadioSignals {
    using Steady=std::chrono::steady_clock;
    using Report=std::function<void(double,std::string_view,std::optional<TimeFix>)>;
    Report report;
    std::uint64_t native_samples=0;
    Steady::time_point end{},start{};
    double elapsed=0;
    bool live=true;
    TimePreset preset;
    double last_hla_tick=-1000;
    ToneDecoder tones;
    LowferDecoder lowfer;
    TickDecoder ticks;
    WwvDecoder wwv;
    LfTimeDecoder lf;
    BpcDecoder bpc;
    AlsDecoder als;
    RbuDecoder rbu;
    PcskDecoder pcsk;
    auto observation() {
        return [this](double hz,std::string_view label){report(hz,label,{});};
    }
    auto reference() {
        return [this](double hz,std::string_view label,std::int64_t utc,std::uint64_t index) {
            using namespace std::chrono;
            // A 100 Hz BCD signal with HLA tick evidence cannot safely
            // inherit WWV UTC semantics. Its calendar scale is unresolved.
            if(hz==100.&&(preset==TimePreset::hla||elapsed-last_hla_tick<70.)) {
                report(hz,"100 Hz code - UTC source ambiguous",{});return;
            }
            if(preset==TimePreset::ambiguous_dcf&&label=="DCF77 AM") {
                report(hz,"DCF-like code - select MIKES to confirm UTC",{});return;
            }
            const double delay=elapsed-static_cast<double>(index)/sample_rate;
            if(delay<-.001||delay>3600.)return;
            const auto observed=end-duration_cast<Steady::duration>(duration<double>(std::max(0.,delay)));
            const auto seconds=static_cast<unsigned>(utc/1000%86400);
            char suffix[24];
            std::snprintf(suffix,sizeof suffix," %02uh%02um%02us UTC",seconds/3600,seconds/60%60,seconds%60);
            report(hz,std::string(label)+suffix,TimeFix{std::string(label),utc,observed,live});
        };
    }
    explicit RadioSignals(Report send,TimePreset selection)
        :report(std::move(send)),preset(selection),tones(observation()),lowfer(observation()),
         ticks([this](double hz,std::string_view label) {
             if(hz==1800.)last_hla_tick=elapsed;
             report(hz,label,{});
         }),
         wwv(reference()),lf(reference(),1000.,selection==TimePreset::mikes),bpc(reference()),als(reference()),rbu(reference()),pcsk(reference()) {}
    void capture(const Input& block) {
        using namespace std::chrono;
        end=block.captured;
        if(!native_samples)start=block.start();
        native_samples+=block.samples.size();
        elapsed=double(native_samples)/block.rate;
        // Timestamp jitter and buffering remain uncalibrated. A discontinuous
        // or accelerated source must never qualify as a live clock reference.
        if(std::abs(duration<double>(end-start).count()-elapsed)>.5)live=false;
    }
    void push(std::span<const float> pcm) {
        tones.push(pcm);ticks.push(pcm);lowfer.push(pcm);
        wwv.push(pcm);lf.push(pcm);bpc.push(pcm);als.push(pcm);rbu.push(pcm);pcsk.push(pcm);
    }
};
struct Delivery {
    std::uint64_t segment=0;
    std::vector<Detection> detections;
};
struct State {
    execution::Mutex wait_mutex,output_mutex;
    execution::StopCondition changed;
    // One physical capture owner produces, one monitor worker consumes.
    // Slot storage changes hands only through release/acquire cursors.
    std::array<Input,block_queue_limit> input;
    std::atomic<std::uint64_t> head=0,tail=0;
    std::atomic<std::size_t> queued_samples=0;
    std::atomic_flag producer_busy=ATOMIC_FLAG_INIT;
    std::size_t retained_text=0,retained_events=0;
    std::deque<Delivery> pending;
    std::uint32_t input_rate=0; // Solely producer-owned while enabled.
    std::uint64_t producer_configuration=0;
    std::atomic<std::uint64_t> configuration=1;
    std::atomic<unsigned> squelch=1;
    std::atomic<bool> historical=false;
    std::atomic<Monitor::Scope> scope=Monitor::Scope::browser;
    // Odd requests enable the search. Unlike FT settings, these revisions
    // leave the capture segment and the other decoders untouched.
    std::atomic<std::uint64_t> sos_request=0,sos_clear=0;
    std::atomic<TimePreset> time_preset=TimePreset::automatic;
    std::atomic<bool> enabled=false,closing=false,running=false,input_lost=false,faulted=false;
    std::atomic<std::uint64_t> segment=1,minimum_valid_segment=1;
    std::atomic<Reason> reason=Reason::disabled,loss_reason=Reason::input_loss;
    std::atomic<bool> loss=false;
    MonitorSnapshot output;
    std::string error;

    std::uint64_t invalidate(Reason why) noexcept {
        reason.store(why,std::memory_order_relaxed);
        const auto next=segment.fetch_add(1,std::memory_order_acq_rel)+1;
        if(why!=Reason::stream_start&&why!=Reason::stream_end) {
            auto floor=minimum_valid_segment.load(std::memory_order_relaxed);
            while(floor<next&&!minimum_valid_segment.compare_exchange_weak(floor,next,std::memory_order_release,std::memory_order_relaxed)) {}
        }
        if(why==Reason::input_loss||why==Reason::text_loss||why==Reason::unsupported_rate||why==Reason::decode_error) {
            loss_reason.store(why,std::memory_order_relaxed);loss.store(true,std::memory_order_release);
        }
        return next;
    }
    bool valid(std::uint64_t epoch) const {return epoch>=minimum_valid_segment.load(std::memory_order_acquire);}
    bool pop(Input& next) {
        const auto current=head.load(std::memory_order_relaxed);
        if(current==tail.load(std::memory_order_acquire))return false;
        next=std::move(input[current%input.size()]);
        queued_samples.fetch_sub(next.samples.size(),std::memory_order_relaxed);
        head.store(current+1,std::memory_order_release);return true;
    }
    void sync_output(std::uint64_t epoch) {
        if(output.segment==epoch)return;
        // Preserve already decoded characters in order across an audio gap.
        // Each poll delivers one segment, allowing the application to finish
        // old complete lines before revoking any incomplete assembly.
        if(!output.detections.empty())pending.push_back({output.segment,std::move(output.detections)});
        output.segment=epoch;output.detections.clear();
        output.recent_samples.clear();output.sample_end=0;output.sample_origin.reset();++output.audio_revision;output.active=false;
        output.status=reason_text(reason.load(std::memory_order_relaxed));
        if(reason.load(std::memory_order_relaxed)==Reason::decode_error&&!error.empty())output.status+=" - "+error;
    }
    void observe(std::span<const float> pcm,std::uint32_t rate,std::chrono::steady_clock::time_point captured) noexcept {
        if(!enabled.load(std::memory_order_acquire)||closing.load(std::memory_order_relaxed)||faulted.load(std::memory_order_relaxed))return;
        const auto clear=sos_clear.load(std::memory_order_acquire);
        // Ordinary observer callbacks are serial under the single audio-owner
        // contract. Fail visibly if a provider violates that contract.
        if(producer_busy.test_and_set(std::memory_order_acquire)) {
            if(enabled.load(std::memory_order_acquire)&&!closing.load()&&!faulted.load()) {
                input_lost.store(true,std::memory_order_release);invalidate(Reason::input_loss);changed.notify_all();
            }
            return;
        }
        struct Release {std::atomic_flag& flag;~Release(){flag.clear(std::memory_order_release);}} release{producer_busy};
        try {
            if(!enabled.load(std::memory_order_acquire)||closing.load(std::memory_order_relaxed)||faulted.load(std::memory_order_relaxed))return;
            const auto current_configuration=configuration.load(std::memory_order_acquire);
            if(producer_configuration!=current_configuration) {
                producer_configuration=current_configuration;input_rate=0;input_lost.store(false,std::memory_order_release);
            }
            if(input_lost.exchange(false,std::memory_order_acq_rel))invalidate(Reason::input_loss);
            if(pcm.empty()) {
                const bool gap=rate&&input_rate!=0;
                input_rate=rate;
                if(rate&&!gap)loss.store(false,std::memory_order_release);
                const auto epoch=invalidate(gap?Reason::input_loss:rate?Reason::stream_start:Reason::stream_end);
                // Without observed PCM there is no DSP work to drain. A format
                // notification alone must not create an idle worker.
                if(running.load(std::memory_order_acquire)||queued_samples.load(std::memory_order_acquire)) {
                    const auto write=tail.load(std::memory_order_relaxed);
                    if(write-head.load(std::memory_order_acquire)>=input.size())invalidate(Reason::input_loss);
                    else {input[write%input.size()]={{},rate,epoch};tail.store(write+1,std::memory_order_release);}
                }
                changed.notify_all();return;
            }
            if(rate<64||rate>maximum_rate) {
                input_rate=0;invalidate(Reason::unsupported_rate);changed.notify_all();return;
            }
            if(input_rate!=rate) {
                const auto why=input_rate?Reason::input_loss:Reason::stream_start;
                input_rate=rate;invalidate(why);
            }
            const auto capacity=std::min<std::size_t>(Monitor::sample_queue_limit,static_cast<std::size_t>(rate)*2);
            const auto write=tail.load(std::memory_order_relaxed);
            if(pcm.size()>block_limit||pcm.size()>capacity||
               queued_samples.load(std::memory_order_acquire)>capacity-pcm.size()||
               write-head.load(std::memory_order_acquire)>=input.size()) {
                invalidate(Reason::input_loss);changed.notify_all();return;
            }
            Input next{std::vector<float>(pcm.begin(),pcm.end()),rate,segment.load(std::memory_order_acquire),captured,clear};
            // Date the capture here. A later history request, queue delay or
            // system clock correction must not redate this segment.
            using namespace std::chrono;
            next.utc_end=system_clock::now()+duration_cast<system_clock::duration>(captured-steady_clock::now());
            input[write%input.size()]=std::move(next);
            queued_samples.fetch_add(pcm.size(),std::memory_order_relaxed);
            tail.store(write+1,std::memory_order_release);changed.notify_all();
        }catch(...) {
            invalidate(Reason::input_loss);changed.notify_all();
        }
    }
    void detection(std::uint64_t epoch,Config config,std::string_view text,bool observation=false,
                   std::optional<TimeFix> time={},std::uint64_t sample_end=0,
                   std::optional<SosMatch> sos={},std::uint64_t request=0,std::uint64_t clear=0) {
        if(text.empty()||!valid(epoch))return;
        std::lock_guard lock(output_mutex);
        if(!enabled.load(std::memory_order_acquire)||closing.load(std::memory_order_relaxed)||!valid(epoch))return;
        if(sos&&clear!=sos_clear.load())return;
        if(sos&&scope.load()==Monitor::Scope::browser&&(request!=sos_request.load()||!(request&1)))return;
        sync_output(epoch);
        if(text.size()>Monitor::text_queue_limit-retained_text||retained_events>=4096) {
            pending.clear();output.detections.clear();retained_text=retained_events=0;
            invalidate(Reason::text_loss);changed.notify_all();return;
        }
        output.detections.push_back({config,std::string(text),observation,std::move(time),sample_end,sos});
        retained_text+=text.size();++retained_events;
    }
    // Publish the sample clock before processing this block. A decoder can
    // produce a detection before the corresponding audio display is updated.
    void origin(std::uint64_t epoch,std::chrono::steady_clock::time_point start) {
        if(!valid(epoch))return;
        std::lock_guard lock(output_mutex);
        if(!valid(epoch))return;
        sync_output(epoch);
        output.sample_origin=start;
    }
    void audio(std::uint64_t epoch,std::span<const float> pcm,bool overloaded) {
        if(!valid(epoch))return;
        std::lock_guard lock(output_mutex);
        if(!valid(epoch))return;
        sync_output(epoch);output.active=true;output.sample_end+=pcm.size();
        output.status=overloaded?"Legacy monitor listening; signal search capacity reached":"Legacy monitor listening";
        if(pcm.size()>=display_limit)output.recent_samples.assign(pcm.end()-display_limit,pcm.end());
        else {
            const auto remove=output.recent_samples.size()+pcm.size()>display_limit?output.recent_samples.size()+pcm.size()-display_limit:0;
            output.recent_samples.erase(output.recent_samples.begin(),output.recent_samples.begin()+static_cast<std::ptrdiff_t>(remove));
            output.recent_samples.insert(output.recent_samples.end(),pcm.begin(),pcm.end());
        }
        ++output.audio_revision;
    }
};

// Worker-owned, scoped to a single continuous segment. Each search quantum
// returns to the input queue before looking further back in history.
struct SosHistory {
    State& state;
    std::uint64_t request=0,clear=0;
    bool more=false;
    const bool live;
    SosSearch search;
    SosHistory(State& owner,const Input& first,unsigned level,bool listen)
        :state(owner),live(listen),search([this,epoch=first.segment,level,
            origin=first.utc_end-std::chrono::duration_cast<std::chrono::system_clock::duration>(first.captured-first.start())](SosMatch match) {
            using namespace std::chrono;
            match.received_at=origin+duration_cast<system_clock::duration>(duration<double>(double(match.sample_begin)/sample_rate));
            state.detection(epoch,{Mode::morse,match.carrier_hz,level},"SOS",false,{},
                            match.sample_end,match,request,clear);
        }) {search.live(live);}
    bool changed() const {
        return request!=state.sos_request.load()||clear!=state.sos_clear.load();
    }
    void push(std::span<const float> pcm,std::uint64_t admitted) {
        // Pre-clear blocks advance the sample clock, then step() drops
        // their audio before searching. Never drop a post-clear block.
        if(admitted!=clear) {search.clear();clear=admitted;}
        search.push(pcm);more=true;
    }
    bool step() {
        if(!more&&!changed())return false;
        const auto revision=state.sos_clear.load();
        if(revision!=clear) {search.clear();clear=revision;}
        const auto desired=state.sos_request.load();
        if(desired!=request) {
            if(request&1)search.enable(false);
            request=desired;
            if(request&1)search.enable(true);
        }
        more=(live||(request&1))&&search.step();
        return more;
    }
};
}
struct Monitor::Impl {
    std::shared_ptr<State> state=std::make_shared<State>();
    FilterFactory make_filter=nullptr;
    execution::Task worker;
    ~Impl() {close();if(worker.joinable())worker.join();}
    void close() {
        auto& s=*state;
        if(s.closing.exchange(true))return;
        s.enabled.store(false,std::memory_order_release);
        s.invalidate(Reason::closing);
        worker.request_stop();s.changed.notify_all();
    }
    void start() {
        auto s=state;
        if(s->running.load(std::memory_order_acquire))return;
        if(worker.joinable()) {worker.join();worker=execution::Task{};}
        if(!s->enabled.load(std::memory_order_acquire)||s->closing.load()||s->faulted.load(std::memory_order_acquire)) {
            // Only after the DSP owner has joined, and while capture admission
            // is disabled, the UI owner can release any unconsumed storage.
            if(!s->producer_busy.test_and_set(std::memory_order_acquire)) {
                Input discarded;while(s->pop(discarded))discarded.samples.clear();
                s->producer_busy.clear(std::memory_order_release);
            }
            return;
        }
        if(s->queued_samples.load(std::memory_order_acquire)==0)return;
        s->running.store(true,std::memory_order_release);
        try {
            worker=execution::Task([s,make_filter=make_filter](std::stop_token stop) {
                struct Finished {std::shared_ptr<State> s;~Finished(){s->running.store(false,std::memory_order_release);}} finished{s};
                std::unique_ptr<SignalBrowser> browser;
                std::unique_ptr<FtxBrowser> ftx;
                std::unique_ptr<RadioSignals> radio;
                std::unique_ptr<SosHistory> sos;
                std::unique_ptr<audio::Resampler> resampler;
                Filter filter;
                std::uint64_t local_segment=0;
                std::uint32_t local_rate=0;
                try {
                    std::array<float,1024> converted{};
                    while(!stop.stop_requested()) {
                        execution::checkpoint();
                        Input next;
                        if(!s->pop(next)) {
                            if(!s->valid(local_segment)) {
                                local_segment=s->minimum_valid_segment.load(std::memory_order_acquire);
                                browser.reset();ftx.reset();radio.reset();sos.reset();resampler.reset();local_rate=0;
                            }
                            if(sos&&sos->step())continue;
                            std::unique_lock lock(s->wait_mutex);
                            // Producer notification needs no mutex. The short
                            // timed wait also closes its check/wait wake race.
                            s->changed.wait_for(lock,stop,std::chrono::milliseconds(10),[&] {
                                return !s->enabled.load()||s->closing.load()||
                                    s->head.load(std::memory_order_acquire)!=s->tail.load(std::memory_order_acquire)||
                                    !s->valid(local_segment)||(sos&&sos->changed());
                            });
                            if(!s->enabled.load()||s->closing.load())break;
                            continue;
                        }
                        const auto level=s->squelch.load(std::memory_order_acquire);
                        const auto historical=s->historical.load(std::memory_order_acquire);
                        const auto scope=s->scope.load(std::memory_order_acquire);
                        if(!s->valid(next.segment))continue;
                        if(next.samples.empty()) {
                            if(!next.rate&&sos) {
                                if(browser)browser->flush();
                                while(!stop.stop_requested()&&s->valid(local_segment)&&sos->step())execution::checkpoint();
                            }
                            browser.reset();ftx.reset();radio.reset();sos.reset();resampler.reset();local_rate=next.rate;local_segment=next.segment;
                            std::lock_guard lock(s->output_mutex);
                            s->sync_output(local_segment);s->output.active=false;
                            s->output.status=reason_text(next.rate?Reason::stream_start:Reason::stream_end);
                            continue;
                        }
                        if(next.segment!=local_segment||next.rate!=local_rate) {
                            browser.reset();ftx.reset();radio.reset();sos.reset();resampler.reset();local_rate=next.rate;local_segment=next.segment;
                        }
                        if(std::any_of(next.samples.begin(),next.samples.end(),[](float sample){return !std::isfinite(sample);})) {
                            s->invalidate(Reason::input_loss);continue;
                        }
                        if(!sos) {
                            if(make_filter)filter=make_filter();
                            sos=std::make_unique<SosHistory>(*s,next,level,scope!=Scope::browser);
                            if(local_rate!=sample_rate)resampler=std::make_unique<audio::Resampler>(local_rate,sample_rate);
                            s->origin(local_segment,next.start());
                        }
                        if(!browser&&scope!=Scope::sos_only) {
                            const auto epoch=local_segment;
                            const auto decoded=[s,epoch](Config config,std::string_view text) {s->detection(epoch,config,text);};
                            const auto timed=[s,epoch](Config config,std::string_view text,std::uint64_t sample_end) {
                                s->detection(epoch,config,text,false,{},sample_end);
                            };
                            browser=std::make_unique<SignalBrowser>(level,SignalBrowser::Callback{},timed);
                            ftx=std::make_unique<FtxBrowser>(historical,decoded);
                            radio=std::make_unique<RadioSignals>([s,epoch](double hz,std::string_view label,std::optional<TimeFix> time){
                                Config location;location.carrier_hz=hz;
                                s->detection(epoch,location,label,true,std::move(time));
                            },s->time_preset.load());
                        }
                        if(radio)radio->capture(next);
                        auto publish=[&](std::span<const float> pcm) {
                            while(!pcm.empty()&&!stop.stop_requested()&&s->valid(local_segment)) {
                                execution::checkpoint();
                                const auto part=pcm.first(std::min<std::size_t>(pcm.size(),converted.size()));
                                if(browser) {
                                    browser->push(part);
                                    if(stop.stop_requested()||!s->valid(local_segment))break;
                                    ftx->push(part);
                                    radio->push(part);
                                }
                                sos->push(part,next.sos_clear);
                                s->audio(local_segment,part,browser&&browser->overloaded());pcm=pcm.subspan(part.size());
                            }
                        };
                        auto feed=[&](std::span<const float> pcm) {
                            if(!filter) {publish(pcm);return;}
                            while(!pcm.empty()&&!stop.stop_requested()&&s->valid(local_segment)) {
                                const auto part=pcm.first(std::min(pcm.size(),converted.size()));
                                filter(part,publish);
                                pcm=pcm.subspan(part.size());
                            }
                        };
                        if(!resampler)feed(next.samples);
                        else {
                            std::span<const float> source=next.samples;
                            for(;;) {
                                if(stop.stop_requested()||!s->valid(local_segment))break;
                                const auto progress=resampler->process(source,converted);
                                source=source.subspan(progress.consumed);
                                feed(std::span<const float>(converted).first(progress.produced));
                                if(!progress.consumed&&!progress.produced)break;
                                // Empty input can still release already observed
                                // samples held in a multistage converter. Never
                                // end/zero-extend it across a capture gap.
                                if(source.empty()&&progress.produced<converted.size())break;
                            }
                        }
                        if(!stop.stop_requested()&&s->valid(local_segment))sos->step();
                    }
                }catch(const std::exception& e) {
                    {std::lock_guard lock(s->output_mutex);s->error=e.what();}
                    s->invalidate(Reason::decode_error);
                    s->faulted.store(true,std::memory_order_release);
                }catch(...) {
                    s->invalidate(Reason::decode_error);s->faulted.store(true,std::memory_order_release);
                }
            });
        }catch(...) {s->running.store(false,std::memory_order_release);throw;}
    }
};
Monitor::Monitor():impl_(std::make_unique<Impl>()) {}
Monitor::Monitor(FilterFactory factory):Monitor() {impl_->make_filter=factory;}
Monitor::~Monitor()=default;
audio::CaptureMonitor Monitor::observer() const {
    return [send=timed_observer()](std::span<const float> pcm,std::uint32_t rate) {
        send(pcm,rate,std::chrono::steady_clock::now());
    };
}
Monitor::TimedObserver Monitor::timed_observer() const {
    std::weak_ptr<State> weak=impl_->state;
    return [weak](std::span<const float> pcm,std::uint32_t rate,std::chrono::steady_clock::time_point end) {
        if(auto state=weak.lock())state->observe(pcm,rate,end);
    };
}
void Monitor::sos_search(bool enabled) {
    auto& s=*impl_->state;
    std::lock_guard lock(s.output_mutex);
    if(s.closing.load()||bool(s.sos_request.load()&1)==enabled)return;
    ++s.sos_request;
    if(!enabled&&s.scope.load()==Scope::browser) {
        // Serialize with publication, including the pending old segments.
        // The revision check also rejects a result still in flight.
        const auto remove=[&](const Detection& event) {
            if(!event.sos)return false;
            s.retained_text-=event.text.size();--s.retained_events;
            return true;
        };
        std::erase_if(s.output.detections,remove);
        for(auto& delivery:s.pending)std::erase_if(delivery.detections,remove);
        std::erase_if(s.pending,[](const Delivery& delivery){return delivery.detections.empty();});
    }
    s.changed.notify_all();
}
void Monitor::discard_detections() {
    auto& s=*impl_->state;
    std::lock_guard lock(s.output_mutex);
    s.pending.clear();
    s.output.detections.clear();
    s.retained_text=s.retained_events=0;
    ++s.sos_clear;
    s.changed.notify_all();
}
void Monitor::retune(TimePreset preset) {
    auto& s=*impl_->state;
    s.time_preset.store(preset);
    s.configuration.fetch_add(1,std::memory_order_release);
    s.invalidate(Reason::waiting);
    s.changed.notify_all();
}
void Monitor::configure(bool enabled,unsigned squelch,bool historical_search,Scope scope) {
    if(squelch>2)throw std::invalid_argument("Unknown Legacy monitor squelch");
    auto& p=*impl_;auto& s=*p.state;
    if(s.closing.load())return;
    if(s.enabled.load()!=enabled||s.squelch.load()!=squelch||s.historical.load()!=historical_search||s.scope.load()!=scope) {
        s.scope.store(scope,std::memory_order_relaxed);
        s.squelch.store(squelch,std::memory_order_relaxed);s.historical.store(historical_search,std::memory_order_relaxed);
        s.enabled.store(enabled,std::memory_order_release);s.faulted.store(false,std::memory_order_release);
        s.loss.store(false,std::memory_order_release);s.configuration.fetch_add(1,std::memory_order_release);
        s.invalidate(enabled?Reason::waiting:Reason::disabled);
    }
    if(!enabled)p.worker.request_stop();
    s.changed.notify_all();
}
MonitorSnapshot Monitor::poll() {
    auto& p=*impl_;auto& s=*p.state;
    MonitorSnapshot result;
    {
        std::lock_guard lock(s.output_mutex);
        const auto floor=s.minimum_valid_segment.load(std::memory_order_acquire);
        if(s.output.segment<floor)s.sync_output(floor);
        if(!s.running.load(std::memory_order_acquire)&&s.queued_samples.load(std::memory_order_acquire)==0)
            s.sync_output(s.segment.load(std::memory_order_acquire));
        result.audio_revision=s.output.audio_revision;result.segment=s.output.segment;result.sample_end=s.output.sample_end;
        result.sample_origin=s.output.sample_origin;
        result.active=s.output.active;result.status=s.output.status;result.recent_samples=s.output.recent_samples;
        if(!s.pending.empty()) {
            result.segment=s.pending.front().segment;result.detections=std::move(s.pending.front().detections);s.pending.pop_front();
            result.active=false;result.recent_samples.clear();result.sample_end=0;
            result.sample_origin.reset();
            result.status="Legacy monitor received before input changed";
        }else {result.detections=std::move(s.output.detections);s.output.detections.clear();}
        for(const auto& detection:result.detections)s.retained_text-=detection.text.size();
        s.retained_events-=result.detections.size();
        result.capture_segment=s.segment.load(std::memory_order_acquire);
        if(result.segment!=result.capture_segment)
            for(auto& detection:result.detections)detection.time.reset();
        result.loss=s.loss.load(std::memory_order_acquire);
        if(result.loss) {
            const auto* warning=reason_text(s.loss_reason.load(std::memory_order_acquire));
            if(result.status.find(warning)==std::string::npos)result.status+=" - "+std::string(warning);
        }
    }
    // Thread creation belongs to the application poll, after actual PCM has
    // arrived. Merely selecting Legacy or opening a window stays synchronous.
    p.start();return result;
}
void Monitor::close() {impl_->close();}
bool Monitor::ready_to_close() const {return impl_->state->closing.load()&&!impl_->state->running.load(std::memory_order_acquire);}
}
