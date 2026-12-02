// Canonical Session/Cable integration with a bounded, native-rate mock provider.
// This is functional software coverage, not device, noise, or real-time capacity
// qualification. Session owns XZ, StreamEncoder, Transmitter and Receiver. Only
// the hardware provider is replaced; playback conversion uses audio::Resampler.
#include "datapump/audio.hpp"
#include "datapump/execution.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/session.hpp"
#include "datapump/resampler.hpp"
#include "fast/cable_loopback.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/receive_pcm_queue.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

using namespace datapump;
using namespace std::chrono_literals;
namespace {
using Clock=std::chrono::steady_clock;
unsigned assertions=0;
void check(bool value,const char* message) {
    ++assertions;
    if(!value)throw Error(message);
}
template<class Predicate> void await(Predicate ready,Clock::time_point deadline,const char* message) {
    while(!ready()) {
        if(Clock::now()>=deadline)throw Error(message);
        std::this_thread::sleep_for(1ms);
    }
}
std::uint64_t hash_bytes(std::span<const std::uint8_t> bytes) {
    std::uint64_t hash=14695981039346656037ULL;
    for(auto byte:bytes){hash^=byte;hash*=1099511628211ULL;}
    return hash;
}
fast::Profile wire_profile() {
    auto p=fast::capacity_profile(fast::Channel::acoustic_short);
    fast::apply_fsk_mode(p,fast::fsk_modes()[1].id);
    p.sample_rate=48000;p.amplitude=.001;
    fast::validate(p);fast::validate_receiver_assumptions(p,fast::ChannelAssumptions{});
    return p;
}
}

namespace provider {
enum class Mode { duplex, nonce_erasure, prefix_eof, prefix_hold, units, no_format_eof, no_format_wait, repeat_format, hold };
struct State {
    std::mutex mutex;
    std::condition_variable_any ready;
    std::vector<float> ring;
    std::size_t head=0,size=0,peak=0;
    std::uint32_t rate=48000;
    Mode mode=Mode::duplex;
    std::uint64_t frame_cap=0,unit_count=0;
    std::optional<std::uint64_t> stop_at;
    std::atomic<unsigned> active=0,capture_entries=0,format_calls=0,provider_starts=0,playback_starts=0;
    std::atomic<std::uint64_t> delivered=0,acknowledged=0,playback_wire_frames=0,converted_frames=0;
    std::atomic<bool> format_returned=false,native_requested=false,identity_samples=true,prefix_reached=false;
    std::atomic<std::uint32_t> requested_wire_rate=0,minimum_rate=0,maximum_rate=0;
    bool playback_ended=false;

    void reset(std::uint32_t new_rate,Mode new_mode,std::uint64_t units=0) {
        if(active.load())throw Error("Mock provider reset while audio is active");
        std::lock_guard lock(mutex);
        rate=new_rate;mode=new_mode;frame_cap=900ULL*rate;unit_count=units;
        ring.assign(std::max<std::uint32_t>(4096,rate/4),0.f);
        head=size=peak=0;stop_at.reset();playback_ended=false;
        capture_entries=0;format_calls=0;provider_starts=0;playback_starts=0;
        delivered=0;acknowledged=0;playback_wire_frames=0;converted_frames=0;
        format_returned=false;native_requested=false;identity_samples=true;prefix_reached=false;
        requested_wire_rate=0;minimum_rate=0;maximum_rate=0;
    }
    bool put(std::span<const float> pcm,std::stop_token stop) {
        std::size_t offset=0;
        std::unique_lock lock(mutex);
        while(offset<pcm.size()) {
            if(!ready.wait(lock,stop,[&]{return size<ring.size();}))return false;
            const auto count=std::min(pcm.size()-offset,ring.size()-size);
            for(std::size_t i=0;i<count;++i)ring[(head+size+i)%ring.size()]=pcm[offset+i];
            size+=count;offset+=count;peak=std::max(peak,size);ready.notify_all();
        }
        return !stop.stop_requested();
    }
    std::size_t take(std::span<float> pcm,std::stop_token stop) {
        std::unique_lock lock(mutex);
        if(!ready.wait(lock,stop,[&]{return size||playback_ended;}))return 0;
        const auto count=std::min(pcm.size(),size);
        for(std::size_t i=0;i<count;++i)pcm[i]=ring[(head+i)%ring.size()];
        head=(head+count)%ring.size();size-=count;ready.notify_all();return count;
    }
    std::uint64_t endpoint() {
        std::lock_guard lock(mutex);
        const auto end=stop_at.value_or(frame_cap);
        return mode==Mode::prefix_eof||mode==Mode::prefix_hold?std::min(end,unit_count):end;
    }
} state;
struct Active {
    Active(){++state.active;}
    ~Active(){--state.active;state.ready.notify_all();}
};
struct CaptureLease {bool active=true,preparing=true;};
struct CloseCaptureLease {
    std::shared_ptr<CaptureLease> lease;
    ~CloseCaptureLease(){std::lock_guard lock(state.mutex);lease->active=false;lease->preparing=false;}
};
float unit_sample(std::uint64_t index) {
    return static_cast<float>(static_cast<int>(index%31)-15)*.00001f;
}
}

namespace datapump::audio {
void capture(std::uint32_t wire_rate,const std::string&,const CaptureCallback& consume,
             std::stop_token stop,StreamFormatCallback format,Options options) {
    auto& s=provider::state;provider::Active active;++s.capture_entries;
    s.requested_wire_rate=wire_rate;s.native_requested=options.capture_rate_mode==CaptureRateMode::native;
    s.minimum_rate=options.minimum_hardware_rate;s.maximum_rate=options.maximum_hardware_rate;
    if(s.mode==provider::Mode::no_format_eof)return;
    if(s.mode==provider::Mode::no_format_wait) {
        std::unique_lock lock(s.mutex);s.ready.wait(lock,stop,[]{return false;});return;
    }
    if(!s.native_requested||s.rate<options.minimum_hardware_rate||
       (options.maximum_hardware_rate&&s.rate>options.maximum_hardware_rate))
        throw Error("Native mock capture mode/rate preflight rejected");
    StreamFormat actual;
    actual.logical_rate=actual.hardware_rate=s.rate;actual.usable_passband_hz=s.rate*.49;
    actual.workspace_bytes=s.ring.capacity()*sizeof(float)+2*1024*sizeof(float);
    actual.capture_transport={CaptureTransportKind::fixed_nominal_audio,s.rate,s.rate,0,0};
    actual.hardware_channels=actual.logical_channels=1;actual.selected_capture_channel=0;
    // This bounded software provider can stop producing while its callback
    // waits. Physical-device providers must not claim this capability.
    actual.capture_callback_may_block=true;
    auto lease=std::make_shared<provider::CaptureLease>();
    provider::CloseCaptureLease close_lease{lease};
    actual.capture_stop_at=[&s,lease,stop](std::uint64_t end,std::stop_token token) {
        std::lock_guard lock(s.mutex);
        // This fixture supports one finite endpoint fixed during preparation,
        // not a dynamic deadline racing an in-flight block. A retained format
        // callback can never configure a subsequent capture invocation.
        if(!lease->active||!lease->preparing||stop.stop_requested()||token.stop_requested()||end>s.frame_cap)
            throw Error("Mock finite capture endpoint refused");
        s.stop_at=end;s.ready.notify_all();
    };
    ++s.format_calls;if(format)format(actual);
    if(s.mode==provider::Mode::repeat_format){++s.format_calls;if(format)format(actual);}
    {std::lock_guard lock(s.mutex);lease->preparing=false;}
    s.format_returned=true;
    if(stop.stop_requested())return;
    ++s.provider_starts;
    if(s.mode==provider::Mode::hold) {
        std::unique_lock lock(s.mutex);s.ready.wait(lock,stop,[]{return false;});return;
    }
    std::array<float,1024> block{};
    const auto preroll=fast::detail::cable_capture_preroll(s.rate);
    while(!stop.stop_requested()) {
        const auto first=s.delivered.load(),end=s.endpoint();
        if(first>=end) {
            if(s.mode==provider::Mode::prefix_eof||s.mode==provider::Mode::prefix_hold)s.prefix_reached=true;
            if(s.mode==provider::Mode::prefix_hold) {
                std::unique_lock lock(s.mutex);s.ready.wait(lock,stop,[]{return false;});
            }
            return;
        }
        auto count=static_cast<std::size_t>(std::min<std::uint64_t>(block.size(),end-first));
        if(s.mode==provider::Mode::units) {
            if(first>=s.unit_count)return;
            count=static_cast<std::size_t>(std::min<std::uint64_t>(count,s.unit_count-first));
            for(std::size_t i=0;i<count;++i)block[i]=provider::unit_sample(first+i);
        } else if(first<preroll) {
            count=static_cast<std::size_t>(std::min<std::uint64_t>(count,preroll-first));
            std::fill_n(block.begin(),count,0.f);
        } else count=s.take(std::span(block).first(count),stop);
        if(!count)return;
        const auto samples=std::span<const float>(block).first(count);
        // The selected-mono samples are passed unchanged. A capture converter
        // is deliberately absent; only playback below uses the native converter.
        const auto before=block;
        if(options.capture_monitor)options.capture_monitor(samples,s.rate);
        const bool keep=consume(samples);
        s.identity_samples=s.identity_samples.load()&&std::equal(before.begin(),before.end(),block.begin());
        s.delivered.fetch_add(count);
        if(!keep)return;
        if(s.mode==provider::Mode::units) {
            // Deterministic control-only delivery gate; no receiver evidence is
            // consulted. Session waveform cases use the declared queue contract.
            std::unique_lock lock(s.mutex);
            if(!s.ready.wait(lock,stop,[&]{return s.acknowledged.load()>=first+count;}))return;
        }
    }
}
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,
             std::stop_token stop,StreamFormatCallback format) {
    capture(rate,device,consume,stop,std::move(format),Options{});
}
void playback(std::uint32_t wire_rate,const std::string&,const PlaybackCallback& source,
              std::stop_token stop,StreamFormatCallback format,ChannelMode channels,Options options) {
    auto& s=provider::state;provider::Active active;
    if(!s.format_returned.load())throw Error("Playback started before capture preparation returned");
    if(channels!=ChannelMode::left_mono||options.transmit_gain!=1.)
        throw Error("Native Session fixture requires unchanged left-mono unity-gain playback");
    Resampler converter(wire_rate,s.rate);
    StreamFormat actual;
    actual.logical_rate=wire_rate;actual.hardware_rate=s.rate;
    actual.usable_passband_hz=converter.passband_hz();actual.workspace_bytes=converter.workspace_bytes();
    if(format)format(actual);
    ++s.playback_starts;
    struct End {~End(){auto& state=provider::state;{std::lock_guard lock(state.mutex);state.playback_ended=true;}state.ready.notify_all();}} ended;
    if(s.mode!=provider::Mode::duplex&&s.mode!=provider::Mode::nonce_erasure&&
       s.mode!=provider::Mode::prefix_eof&&s.mode!=provider::Mode::prefix_hold) {
        std::unique_lock lock(s.mutex);s.ready.wait(lock,stop,[]{return false;});return;
    }
    std::array<float,4096> input{},output{};
    std::size_t offset=0,count=0;bool end=false;
    const fast::fsk::Schedule schedule(wire_profile());
    const auto training_first=schedule.initial_settling_symbols()+schedule.preamble_symbols();
    const auto symbol_samples=fast::fsk::symbol_samples_rounded(wire_rate);
    while(!stop.stop_requested()) {
        if(offset==count&&!end) {
            count=source(input);offset=0;end=count==0;
            const auto first=s.playback_wire_frames.fetch_add(count);
            if(count>input.size())throw Error("Playback source exceeded its span");
            // Erase only the nonce symbols. Preserve all timing words and
            // every input sample position through the failure.
            if(s.mode==provider::Mode::nonce_erasure)for(std::size_t i=0;i<count;++i) {
                const auto symbol=(first+i)/symbol_samples;
                if(symbol>=training_first&&symbol<schedule.startup_symbols()&&
                   schedule.training_position(symbol-training_first).kind==fast::fsk::Schedule::Kind::nonce)
                    input[i]=0.f;
            }
        }
        const auto converted=converter.process(std::span<const float>(input).subspan(offset,count-offset),output,end);
        offset+=converted.consumed;s.converted_frames.fetch_add(converted.produced);
        if(converted.produced&&!s.put(std::span<const float>(output).first(converted.produced),stop))return;
        if(converter.finished())return;
        if(!converted.consumed&&!converted.produced&&offset<count)
            throw Error("Native playback converter made no progress");
    }
}
void playback(std::uint32_t rate,const std::string& device,const PlaybackCallback& source,
              std::stop_token stop,StreamFormatCallback format,ChannelMode channels) {
    playback(rate,device,source,stop,std::move(format),channels,Options{});
}
}

namespace {
fast::detail::CableOptions cable_options() {
    fast::detail::CableOptions options;
    options.profile=wire_profile();options.capture_device=options.playback_device="native-rate-fixture";
    options.audio_limit_samples=10ULL*options.profile.sample_rate;
    options.deadline=Clock::now()+5s;options.capture_start_timeout=2s;
    options.required_upper_hz=fast::occupied_upper_hz(options.profile);
    return options;
}
fast::detail::CableCallbacks inert_callbacks() {
    fast::detail::CableCallbacks callbacks;
    callbacks.produce=[](std::span<float> out) {std::fill(out.begin(),out.end(),0.f);return fast::detail::CableProduced{out.size(),true};};
    callbacks.consume=[](std::span<const float> in,bool) {return fast::detail::CableConsumed{in.size(),false};};
    return callbacks;
}
void partial_callback_terminal_order() {
    using namespace fast::detail;
    // Native capture task TLS is destroyed after its enclosing Cable capture
    // function has closed the queue. Waiting for this witness while consume()
    // is still active forces pending EOF, without a scheduler-dependent sleep.
    struct CaptureExited {
        std::shared_ptr<std::atomic<bool>> observed;
        ~CaptureExited(){if(observed)observed->store(true,std::memory_order_release);}
    };
    constexpr std::string_view rejected="receiver rejected the observed prefix";
    struct Case {bool cancel,terminal,failure;};
    constexpr std::array cases{Case{false,true,false},Case{true,false,false},Case{true,true,false},
        Case{false,false,true},Case{true,false,true}};
    for(const auto test:cases) {
        constexpr std::uint64_t supplied=1024,prefix=317;
        provider::state.reset(48000,provider::Mode::units,supplied);
        auto capture_exited=std::make_shared<std::atomic<bool>>(false);
        auto callbacks=inert_callbacks();std::stop_source stop;unsigned calls=0;
        callbacks.capture_ready=[&](const auto&) {
            thread_local CaptureExited proof;
            proof.observed=capture_exited;
        };
        callbacks.consume=[&](std::span<const float> pcm,bool) {
            ++calls;check(pcm.size()==supplied,"Partial-prefix control did not receive its single declared block");
            // Release the provider's delivery gate, then hold this consumer
            // until capture EOF has actually closed the production queue.
            provider::state.acknowledged=supplied;provider::state.ready.notify_all();
            await([&]{return capture_exited->load(std::memory_order_acquire);},Clock::now()+2s,
                  "Capture task did not close while the partial consumer was held");
            if(test.cancel)stop.request_stop();
            return CableConsumed{prefix,test.terminal,test.failure?rejected:std::string_view{}};
        };
        const auto result=run_cable_loopback(cable_options(),callbacks,stop);
        const auto expected=test.cancel?CableEnd::cancelled:test.failure?CableEnd::receiver_failure:CableEnd::receiver;
        const auto error=test.failure&&!test.cancel?rejected:std::string_view{};
        check(result.end==expected&&result.error==error,
              "Pending capture EOF or unexplained short read overrode the explicit outcome");
        check(calls==1&&result.consumed_samples==prefix&&result.captured_samples==supplied&&
              provider::state.delivered==supplied&&result.pending_samples==0,
              "Partial callback terminal changed exact consumed/captured sample counts");
        check(provider::state.active==0&&provider::state.playback_starts==0&&
              capture_exited->load(std::memory_order_acquire),
              "Partial callback terminal leaked capture or opened playback before preroll");
    }
}
void session_nonce_failure() {
    fast::Settings settings;
    settings.device="native-rate-fixture";
    settings.profile=wire_profile();
    settings.receiver_assumptions=fast::ChannelAssumptions{.delay_ms=11.,.doppler_hz=55.};
    provider::state.reset(settings.profile.sample_rate,provider::Mode::nonce_erasure);
    fast::Session session;
    session.configure(settings);
    session.test_loopback_text({},"FSK");
    await([&]{return !session.active();},Clock::now()+20s,"Nonce rejection did not stop duplex audio");
    const auto result=session.poll();
    std::cout<<"nonce_failure captured="<<result.captured_samples<<" status="<<std::quoted(result.status)
             <<" error="<<std::quoted(result.error)<<'\n';
    check(result.status.find("could not verify the protected start nonce")!=std::string::npos&&
          result.status==result.error&&!result.complete&&!result.physical_complete&&
          !result.physical_completion_input_tick&&!result.file&&!result.intervals,
          "Native loopback misclassified the protected nonce failure or published incomplete content");
    check(result.captured_samples>60ULL*settings.profile.sample_rate&&
          result.captured_samples==provider::state.delivered&&provider::state.identity_samples&&provider::state.active==0,
          "Nonce rejection lost the native input counter or leaked an audio worker");
}
void controls() {
    using namespace fast::detail;
    check(cable_capture_preroll(44101)==11026,"Capture preroll must round up in actual-rate frames");
    check(cable_rescale_samples_floor(1,48000,44100)==0&&
          cable_rescale_samples_ceil(1,48000,44100)==1,"Capture quota and support rounding were conflated");
    check(cable_rescale_samples_floor(48001,48000,96000)==96002&&
          cable_rescale_samples_ceil(48001,48000,96000)==96002,"Exact sample-rate scale changed");
    bool overflow=false;try{(void)cable_rescale_samples_ceil(std::numeric_limits<std::uint64_t>::max(),1,192000);}catch(const Error&){overflow=true;}
    check(overflow,"Sample-unit overflow was not rejected");

    for(const auto rate:{48000U,44100U,96000U}) {
        const auto count=cable_capture_preroll(rate)+4099;
        provider::state.reset(rate,provider::Mode::units,count);
        auto callbacks=inert_callbacks();std::stop_source stop;
        unsigned ready=0;std::uint64_t consumed=0;
        std::function<void(std::uint64_t,std::stop_token)> endpoint;
        callbacks.capture_ready=[&](const audio::StreamFormat& format) {
            ++ready;check(provider::state.provider_starts==0&&provider::state.delivered==0,
                          "Capture began before preparation callback");
            check(format.logical_rate==rate&&format.hardware_rate==rate&&
                  format.capture_transport==audio::CaptureTransportRecipe{audio::CaptureTransportKind::fixed_nominal_audio,rate,rate,0,0},
                  "Cable preparation lost native format identity");
            endpoint=format.capture_stop_at;
            std::stop_source cancelled;cancelled.request_stop();bool refused=false;
            try{endpoint(count,cancelled.get_token());}catch(const Error&){refused=true;}
            check(refused,"Cancelled pre-start endpoint request was accepted");
        };
        callbacks.consume=[&](std::span<const float> pcm,bool) {
            check(ready==1,"PCM arrived without exactly one completed preparation");
            if(!consumed) {
                bool refused=false;try{endpoint(count,{});}catch(const Error&){refused=true;}
                check(refused,"Late endpoint request was accepted after provider start");
            }
            for(std::size_t i=0;i<pcm.size();++i)
                if(pcm[i]!=provider::unit_sample(consumed+i))throw Error("Capture altered selected native PCM");
            consumed+=pcm.size();provider::state.acknowledged=consumed;provider::state.ready.notify_all();
            return CableConsumed{pcm.size(),consumed==count};
        };
        const auto result=run_cable_loopback(cable_options(),callbacks,stop);
        const bool counters_match=result.end==CableEnd::receiver&&result.consumed_samples==count&&
            result.captured_samples==count&&provider::state.delivered==count&&result.capture_sample_rate==rate;
        if(!counters_match)
            std::cerr<<"native_controls_end="<<static_cast<int>(result.end)<<" actual_rate="<<result.capture_sample_rate
                <<" requested_rate="<<rate<<" expected="<<count<<" consumed="<<result.consumed_samples
                <<" captured="<<result.captured_samples<<" delivered="<<provider::state.delivered
                <<" error="<<std::quoted(result.error)<<'\n';
        check(counters_match,
              "Cable counters did not retain actual capture units");
        auto actual_profile=wire_profile();actual_profile.sample_rate=rate;
        check(result.capacity_samples==receive_pcm_capacity(actual_profile)&&result.peak_samples<=result.capacity_samples,
              "Cable FIFO was not bounded in actual-rate samples");
        check(provider::state.active==0&&provider::state.format_calls==1&&provider::state.identity_samples,
              "Native provider lifetime, format-once or PCM identity failed");
        check(provider::state.native_requested&&provider::state.requested_wire_rate==48000&&
              provider::state.minimum_rate>=44100&&provider::state.maximum_rate==192000,
              "Cable did not request the native FSK capture envelope");
        bool stale_refused=false;try{endpoint(count,{});}catch(const Error&){stale_refused=true;}
        check(stale_refused,"Retained capture endpoint changed a closed stream");
    }
    // Exercise the transport's floor quota at a genuinely fractional mapping,
    // not just its arithmetic helper. No playback/receiver DSP is involved.
    {
        provider::state.reset(44100,provider::Mode::units,5000);
        auto options=cable_options();options.audio_limit_samples=1001;
        constexpr std::uint64_t expected=919; // floor(1001*44100/48000)
        auto callbacks=inert_callbacks();std::stop_source stop;std::uint64_t consumed=0;
        callbacks.consume=[&](std::span<const float> pcm,bool) {
            consumed+=pcm.size();provider::state.acknowledged=consumed;provider::state.ready.notify_all();
            return CableConsumed{pcm.size(),false};
        };
        const auto result=run_cable_loopback(options,callbacks,stop);
        check((result.end==CableEnd::audio_limit||result.end==CableEnd::capture_eof)&&
              result.consumed_samples==expected&&result.captured_samples==expected&&
              provider::state.delivered==expected&&provider::state.stop_at==expected,
              "Fractional native capture quota did not stop at its exact floor endpoint");
        check(provider::state.playback_starts==0,"Sub-preroll quota unexpectedly opened playback");
    }
    for(const auto mode:{provider::Mode::no_format_eof,provider::Mode::repeat_format}) {
        provider::state.reset(44100,mode);auto callbacks=inert_callbacks();std::stop_source stop;unsigned ready=0;
        callbacks.capture_ready=[&](const auto&){++ready;};
        const auto result=run_cable_loopback(cable_options(),callbacks,stop);
        check(result.end==CableEnd::audio_error&&!result.error.empty(),"Missing/repeated format was accepted");
        check(ready==(mode==provider::Mode::repeat_format?1U:0U)&&provider::state.delivered==0&&provider::state.playback_starts==0,
              "Invalid capture format reached PCM/playback or repeated preparation");
    }
    for(const bool cancel:{false,true}) {
        provider::state.reset(96000,provider::Mode::hold);auto callbacks=inert_callbacks();std::stop_source stop;
        callbacks.capture_ready=[&](const auto& format) {
            if(!cancel)throw Error("fixture preparation refused");
            stop.request_stop();bool refused=false;
            try{format.capture_stop_at(1,{});}catch(const Error&){refused=true;}
            check(refused,"Cancelled capture accepted an endpoint with an uncancelled caller token");
        };
        const auto result=run_cable_loopback(cable_options(),callbacks,stop);
        check(result.end==(cancel?CableEnd::cancelled:CableEnd::audio_error),"Preparation failure/cancellation lost its outcome");
        check(provider::state.provider_starts==0&&provider::state.delivered==0&&provider::state.playback_starts==0,
              "Preparation failure/cancellation started sample delivery");
    }
    provider::state.reset(44100,provider::Mode::no_format_wait);std::stop_source stop;auto callbacks=inert_callbacks();
    std::optional<CableResult> result;std::exception_ptr error;
    auto options=cable_options();options.capture_start_timeout=4s;
    execution::Task task([&]{try{result=run_cable_loopback(options,callbacks,stop);}catch(...){error=std::current_exception();}});
    await([]{return provider::state.capture_entries>0;},Clock::now()+2s,"No-format capture never entered");
    const auto cancelled_at=Clock::now();
    stop.request_stop();task.join();if(error)std::rethrow_exception(error);
    check(result&&result->end==CableEnd::cancelled&&provider::state.active==0&&provider::state.delivered==0,
          "Cancellation while awaiting format did not join without PCM");
    check(Clock::now()-cancelled_at<1s,"No-format cancellation waited for the four-second startup timeout");
    {
        provider::state.reset(44100,provider::Mode::hold);
        std::stop_source preparation_stop;auto blocked=inert_callbacks();
        bool entered=false,released=false;std::mutex mutex;std::condition_variable_any condition;
        blocked.capture_ready=[&](const auto&) {
            std::unique_lock lock(mutex);entered=true;
            condition.wait(lock,preparation_stop.get_token(),[]{return false;});released=true;
        };
        auto limited=cable_options();limited.capture_start_timeout=100ms;limited.deadline=Clock::now()+2s;
        const auto started=Clock::now();
        const auto timed=run_cable_loopback(limited,blocked,preparation_stop);
        check(timed.end==CableEnd::capture_timeout&&entered&&released&&preparation_stop.stop_requested(),
              "Blocked preparation timeout did not cancel before joining its capture task");
        check(Clock::now()-started<1s&&provider::state.provider_starts==0&&provider::state.delivered==0&&
              provider::state.playback_starts==0&&provider::state.active==0,
              "Blocked preparation leaked PCM or waited for the wall watchdog");
    }
    partial_callback_terminal_order();
    session_nonce_failure();
    std::cout<<"controls assertions="<<assertions<<" scope=transport_only\n";
}

fast::Settings session_settings() {
    fast::Settings s;s.device="native-rate-fixture";s.profile=wire_profile();
    s.receiver_assumptions=fast::ChannelAssumptions{};s.quota_bytes=1024*1024;return s;
}
void session_termination(bool cancel) {
    const auto settings=session_settings();
    const auto prepared=fast::prepare_xz_source(fast::byte_source(Bytes{'F','S','K'}),settings.quota_bytes);
    const auto estimate=fast::estimate_transmission(settings.profile,false,prepared.encoded.size());
    fast::SimulationSettings effects;effects.seed=431;
    const auto canonical_budget=fast::loopback_budget(settings.profile,effects,estimate);
    check(canonical_budget.audio_limit_samples<=900ULL*48000,"Termination control source exceeds its audio budget");
    constexpr auto prefix=8ULL*48000;
    provider::state.reset(48000,cancel?provider::Mode::prefix_hold:provider::Mode::prefix_eof,prefix);
    const auto deadline=Clock::now()+180s;
    const fast::LoopbackBudget budget{900ULL*48000,180.,estimate.seconds,deadline};
    fast::Session session;session.configure(settings);session.test_loopback_text(effects,"FSK",budget);
    if(cancel) {
        await([&]{return provider::state.prefix_reached||!session.active();},deadline,"Session waveform prefix timed out");
        check(session.active()&&provider::state.prefix_reached,"Session failed before the declared cancellation prefix");
        session.cancel();
    }
    await([&]{return !session.active();},deadline,"Session termination did not join");
    const auto result=session.poll();
    check(!result.complete&&!result.physical_complete&&!result.physical_completion_input_tick&&!result.file,
          "Provider EOF/cancellation manufactured modem completion");
    check(result.simulation&&!result.simulation->data_end_sample&&!result.simulation->quiet_start_sample,
          "The truncated prefix claimed to have emitted through its DATA or appended quiet boundary");
    check(provider::state.active==0&&provider::state.prefix_reached&&provider::state.delivered==prefix&&
          provider::state.playback_wire_frames>0,"Termination control did not observe its bounded canonical waveform prefix");
    check(result.capture_sample_rate==48000&&result.captured_samples==prefix&&provider::state.format_calls==1,
          "Termination control lost actual-rate input counters or format-once ordering");
    if(cancel)check(result.cancelled,"Session cancellation lost its status");
    // Snapshot does not expose acquired state. These counters report actual
    // PCM work, not an inferred acquisition or an integrity-valid interval.
    std::cout<<"session_termination="<<(cancel?"cancel":"eof")<<" assertions="<<assertions
             <<" delivered_frames="<<provider::state.delivered<<" actual_rate=48000 prefix_seconds=8"
             <<" preroll_frames="<<fast::detail::cable_capture_preroll(48000)
             <<" transmitted_frames="<<result.transmitted_samples<<" reported_intervals="<<result.intervals
             <<" acquired=unobserved status="<<std::quoted(result.status)<<'\n';
}
void session_rate(std::uint32_t rate) {
    check(rate==48000||rate==44100||rate==96000,"Undeclared Session capture rate");
    const auto settings=session_settings();const auto wire_id=fast::profile_id(settings.profile);
    const Bytes source{'F','S','K'};
    const auto prepared=fast::prepare_xz_source(fast::byte_source(source),settings.quota_bytes);
    const auto estimate=fast::estimate_transmission(settings.profile,false,prepared.encoded.size());
    // Count the actual canonical XZ encoder's public intervals before opening
    // audio. Salt is random in Session: equal source/profile does not assert
    // bit-identical transmitted salt or PCM across these separate rate cases.
    fast::StreamEncoder encoder(settings.profile,{},fast::byte_source(prepared.encoded),fast::SourceEncoding::xz);
    std::array<std::uint8_t,fast::physical_interval_bits> bits{};std::uint64_t intervals=0;
    while(encoder.next_interval(bits))++intervals;
    check(intervals==estimate.intervals&&intervals==2,"Canonical Session XZ interval estimate changed");
    const auto data_wire=fast::fsk::data_transmission_samples(settings.profile,estimate.intervals);
    const auto waveform_wire=fast::transmission_samples(settings.profile,estimate.intervals);
    check(fast::fsk::uses_active_training(settings.profile)&&data_wire<waveform_wire,
          "Native Session rate fixture lost its acoustic FSK terminal segment");
    fast::SimulationSettings effects;effects.seed=431;
    const auto canonical_budget=fast::loopback_budget(settings.profile,effects,estimate);
    check(estimate.samples<=900ULL*48000&&canonical_budget.audio_limit_samples<=900ULL*48000,
          "Canonical Session source exceeds the predeclared 900-second audio cap");
    provider::state.reset(rate,provider::Mode::duplex);
    const auto begin=Clock::now();
    fast::LoopbackBudget budget{900ULL*48000,180.,estimate.seconds,begin+180s};
    std::cout<<std::setprecision(12)<<"session_preflight wire_rate=48000 actual_rate="<<rate
             <<" source_bytes="<<source.size()<<" xz_bytes="<<prepared.encoded.size()<<" intervals="<<intervals
             <<" estimated_audio_seconds="<<estimate.seconds<<" canonical_audio_cap_seconds="
             <<static_cast<double>(canonical_budget.audio_limit_samples)/48000
             <<" declared_audio_cap_seconds=900 wall_cap_seconds=180 wire_id_fnv1a="<<hash_bytes(wire_id)
             <<" source_fnv1a="<<hash_bytes(source)<<" xz_fnv1a="<<hash_bytes(prepared.encoded)<<std::endl;
    fast::Session session;session.configure(settings);
    session.test_loopback_text(effects,"FSK",budget);
    await([&]{return !session.active();},begin+181s,"Session exceeded its internal wall deadline");
    const auto result=session.poll();
    std::cout<<"session_result actual_rate="<<rate<<" complete="<<result.complete<<" physical_complete="<<result.physical_complete
             <<" captured_samples="<<result.captured_samples<<" transmitted_samples="<<result.transmitted_samples
             <<" completion_tick="<<result.physical_completion_input_tick.value_or(0)
             <<" peak_backlog="<<result.peak_capture_backlog_samples<<" fifo_capacity="<<result.capture_queue_capacity_samples
             <<" provider_peak="<<provider::state.peak<<" provider_capacity="<<provider::state.ring.size()
             <<" wall_seconds="<<std::chrono::duration<double>(Clock::now()-begin).count()
             <<" status="<<std::quoted(result.status)<<" error="<<std::quoted(result.error)<<std::endl;
    check(result.complete&&result.physical_complete&&result.physical_completion_input_tick&&result.file,
          "Actual Session did not finish from scored physical quiet");
    check(!result.encrypted&&!result.authenticated&&result.checksum_groups>0&&result.source_bytes==source.size()&&
          std::ranges::equal(result.file->bytes(),source),"Actual Session source/checksum result changed");
    check(result.loopback_test&&!result.simulated&&result.simulation&&!result.simulation->link_budget_applied,
          "Session did not use actual duplex PCM plus canonical physical quiet");
    const auto& simulation=*result.simulation;
    check(simulation.sample_clock_error_ppm==0.&&simulation.propagation_tail_samples==0&&
          simulation.data_end_sample==data_wire&&
          simulation.source_samples>=data_wire&&simulation.source_samples<=waveform_wire&&
          simulation.output_samples<=result.transmitted_samples,
          "Native provider lost the exact wire DATA and propagation geometry");
    if(simulation.quiet_start_sample)
        check(*simulation.quiet_start_sample==waveform_wire,
              "The appended post-waveform quiet marker changed its exact wire boundary");
    else
        check(simulation.output_samples<=waveform_wire,
              "Playback reported no appended quiet marker after entering appended quiet");
    const auto preroll=fast::detail::cable_capture_preroll(rate);
    const auto data_input=preroll+fast::detail::cable_rescale_samples_floor(data_wire,48000,rate);
    const auto waveform_input=preroll+fast::detail::cable_rescale_samples_floor(waveform_wire,48000,rate);
    const auto playback_support=static_cast<std::uint64_t>(std::ceil(
        audio::Resampler::source_support_seconds(48000,rate,false)*rate));
    // The symmetric playback FIR can move the final tone's boundary by
    // its support. Only observations after that boundary count as quiet.
    const auto earliest_quiet=waveform_input>playback_support?waveform_input-playback_support:0;
    const auto minimum_completion=earliest_quiet+6ULL*rate;
    std::cout<<"quiet_bound wire_data_end="<<data_wire<<" wire_waveform_end="<<waveform_wire
             <<" mapped_capture_data_end="<<data_input<<" mapped_capture_waveform_end="<<waveform_input
             <<" appended_quiet_sent="<<simulation.quiet_start_sample.has_value()
             <<" playback_support_allowance="<<playback_support<<" minimum_completion_tick="<<minimum_completion
             <<" actual_completion_tick="<<*result.physical_completion_input_tick<<std::endl;
    check(*result.physical_completion_input_tick>=minimum_completion&&*result.physical_completion_input_tick<=result.captured_samples,
          "Physical completion lacks six actual seconds of observed post-terminal absence");
    check(result.capture_sample_rate==rate&&provider::state.requested_wire_rate==48000&&
          fast::profile_id(settings.profile)==wire_id,"Native capture changed wire profile or sample units");
    check(result.captured_samples==provider::state.delivered&&
          result.transmitted_samples==provider::state.playback_wire_frames,
          "Session/provider counters disagree in native capture or wire playback sample units");
    check(provider::state.format_calls==1&&provider::state.provider_starts==1&&provider::state.playback_starts==1&&
          provider::state.identity_samples&&provider::state.active==0,"Session provider ordering, identity or cleanup failed");
    check(result.peak_capture_backlog_samples<=result.capture_queue_capacity_samples&&
          provider::state.peak<=provider::state.ring.size()&&result.captured_samples<=900ULL*rate,
          "Session capture exceeded a declared memory/audio bound");
    std::cout<<"session_pass actual_rate="<<rate<<" assertions="<<assertions
             <<" scope=bounded_mock_provider_session_not_hardware_capacity\n";
}
}

int main(int argc,char** argv) {
    try {
        if(argc==1||(argc==2&&std::string_view(argv[1])=="--controls"))controls();
        else if(argc==2&&std::string_view(argv[1])=="--session-eof")session_termination(false);
        else if(argc==2&&std::string_view(argv[1])=="--session-cancel")session_termination(true);
        else if(argc==3&&std::string_view(argv[1])=="--rate")session_rate(static_cast<std::uint32_t>(std::stoul(argv[2])));
        else {std::cerr<<"usage: --controls | --session-eof | --session-cancel | --rate {48000,44100,96000}\n";return 2;}
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"FAIL after "<<assertions<<" assertions: "<<error.what()<<'\n';return 1;
    }
}
