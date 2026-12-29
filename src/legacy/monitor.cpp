#include "datapump/legacy/monitor.hpp"
#include "datapump/legacy/clock_pair.hpp"
#include "datapump/legacy/time_admission.hpp"
#include "datapump/legacy/time_carrier.hpp"
#include "datapump/legacy/time_rf_support.hpp"
#include "datapump/legacy/time_activity.hpp"
#include "datapump/legacy/time_scale.hpp"
#include "datapump/legacy/wwv_spacing.hpp"
#include "datapump/legacy/wwv_wide.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/legacy/tones.hpp"
#include "datapump/legacy/lowfer.hpp"
#include "datapump/legacy/ticks.hpp"
#include "datapump/legacy/wwv.hpp"
#include "datapump/legacy/lf_time.hpp"
#include "datapump/legacy/wwvb_phase.hpp"
#include "datapump/legacy/dcf_phase.hpp"
#include "datapump/legacy/bpl.hpp"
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
constexpr std::size_t dsp_block=1024;
constexpr std::uint32_t maximum_rate=768000;
constexpr int ft_frame_samples(Mode mode) {
    return mode==Mode::ft8?1280*79:384*105;
}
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
// The decoder's positive pitch increases toward lower RF on LSB. Keep
// the display/tuning coordinate separate from the overlap coordinate.
struct IfChannel {
    int rf_hz=0,pitch_hz=0;
    bool operator==(const IfChannel&) const=default;
};
IfChannel channel_of(const audio::IfSlice& slice) {
    return {slice.offset_hz,slice.audio_offset_hz()};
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
    std::shared_ptr<Monitor::FtCorrection> correction{};
    CaptureTiming timing{};
    struct IfAudio { int offset_hz=0; std::vector<float> pcm; bool lsb=false; };
    std::vector<IfAudio> if_slices{};
    std::size_t admitted_samples() const {
        std::size_t total=samples.size();
        for(const auto& slice:if_slices)total+=slice.pcm.size();
        return total;
    }
    auto start() const {
        using namespace std::chrono;
        return captured-duration_cast<steady_clock::duration>(duration<double>(double(samples.size())/rate));
    }
};
// Relate the decoders' common sample clock to capture, never to the time
// at which the worker or GUI happens to consume a completed frame.
struct TimeTuning {
    TimePreset preset=TimePreset::automatic;
    unsigned wide_wwv_rf_hz=0;
};
struct RadioSignals {
    using Steady=std::chrono::steady_clock;
    using Report=std::function<void(TimeNotice,std::optional<TimeFix>)>;
    Report report;
    std::uint64_t native_samples=0,processed=0;
    Steady::time_point end{},start{};
    std::chrono::system_clock::time_point utc_end{};
    CaptureTiming timing{};
    double elapsed=0;
    bool live=true,time_only=false;
    TimePreset preset;
    double last_hla_tick=-1000;
    double next_status=0,activity_until=0,last_audio=-1000;
    unsigned activity_priority=0;
    TimeNotice activity;
    ToneDecoder tones;
    LowferDecoder lowfer;
    std::unique_ptr<detail::TimeCarrier> calibration;
    std::unique_ptr<detail::TimeRfSupport> rf_support;
    std::unique_ptr<detail::TimeScale> scale;
    std::unique_ptr<detail::WwvSpacing> spacing;
    std::unique_ptr<detail::WwvWide> wide;
    bool wwv_cue=false;
    std::unique_ptr<detail::TimeActivity> screen;
    detail::TimeAlignment alignment;
    std::optional<TimePhase> phase;
    std::optional<TickDecoder> ticks,raw_hla;
    std::optional<WwvDecoder> wwv;
    std::optional<LfTimeDecoder> lf;
    std::optional<BpcDecoder> bpc;
    std::optional<AlsDecoder> als;
    std::optional<RbuDecoder> rbu;
    std::optional<PcskDecoder> pcsk;
    std::optional<WwvbPhaseDecoder> wwvb_phase;
    std::optional<DcfPhaseDecoder> dcf_phase;
    std::optional<BplDecoder> bpl;
    static LfTimeDecoder::Channel channel(TimePreset selection) {
        using C=LfTimeDecoder::Channel;
        switch(selection) {
        case TimePreset::lf60:return C::shared60;
        case TimePreset::jjy:return C::jjy40;
        case TimePreset::dcf:return C::dcf77;
        case TimePreset::mikes:return C::mikes;
        default:return C::discover;
        }
    }
    bool envelope() const {return channel(preset)!=LfTimeDecoder::Channel::discover;}
    void evidence(TimeNotice notice,double duration=35.,unsigned priority=0) {
        if(elapsed<activity_until&&priority<activity_priority)return;
        activity=notice;
        activity_until=elapsed+duration;
        activity_priority=priority;
    }
    auto reference() {
        return [this](double hz,TimeSource source,std::int64_t utc,std::uint64_t index) {
            const std::uint16_t carrier=source==TimeSource::wwv?100:1000;
            if(hz!=carrier||!valid_radio_frame(source,utc))return;
            // With incompatible calendars on the same carrier, even a valid
            // sequence of pulses may lack an unambiguous UTC interpretation.
            if(source==TimeSource::wwv&&(preset==TimePreset::hla||elapsed-last_hla_tick<70.)) {
                report({carrier,TimeIndicator::ambiguous_wwv},{});return;
            }
            if(wide)index+=wide->skipped();
            const detail::TimeCapture capture{end,elapsed,processed,live&&timing.source!=CaptureTiming::Source::uncertain};
            if(auto fix=capture.accept(preset,source,utc,index)) {
                fix->timing=timing;
                const auto seconds=static_cast<std::uint32_t>(utc/1000%86400);
                report({carrier,TimeOfDay{source,seconds}},alignment.refine(*fix));
            }
        };
    }
    using Observation=std::function<void(double,std::string_view)>;
    RadioSignals(Observation observation,Report send,TimeTuning tuning,bool clock_only)
        :report(std::move(send)),time_only(clock_only),preset(tuning.preset),tones(observation),lowfer(observation) {
        const auto selection=preset;
        if(detail::time_preset_enabled(preset)) {
            const auto hz=preset==TimePreset::wwv||preset==TimePreset::hla?100:1000;
            calibration=std::make_unique<detail::TimeCarrier>(hz);
            screen=std::make_unique<detail::TimeActivity>(hz);
        }
        if(preset==TimePreset::wwv_usb) {
            if(detail::wwv_search_limit(tuning.wide_wwv_rf_hz)) {
                wide=std::make_unique<detail::WwvWide>(tuning.wide_wwv_rf_hz);
                // Keep the original HLA veto even when the selected USB
                // translation would move a raw 1800 Hz tick out of band.
                raw_hla.emplace([this](double hz,TickObservation tick) {
                    if(hz==1800.&&tick.hz==1800)last_hla_tick=elapsed;
                });
            }
            rf_support=std::make_unique<detail::TimeRfSupport>();
            spacing=std::make_unique<detail::WwvSpacing>();
        }
        if(preset==TimePreset::wwv||preset==TimePreset::wwv_usb)
            scale=std::make_unique<detail::TimeScale>(preset==TimePreset::wwv_usb);
        // WWV and HLA can share a frequency. Keep the 1800 Hz HLA tick
        // veto active for an explicitly selected WWV preset as well.
        if(preset==TimePreset::wwv||preset==TimePreset::wwv_usb||preset==TimePreset::hla||
           preset==TimePreset::lol||preset==TimePreset::bpm||
           preset==TimePreset::rwm||preset==TimePreset::vlf)ticks.emplace([this](double hz,TickObservation tick) {
             if(hz!=tick.hz)return;
             const TimeNotice notice{tick.hz,tick};
             if(hz==1800.)last_hla_tick=elapsed;
             if((preset==TimePreset::hla&&hz==1800.)||
                ((preset==TimePreset::lol||preset==TimePreset::bpm||
                  preset==TimePreset::rwm||preset==TimePreset::vlf)&&hz==1000.)) {
                 evidence(notice,tick.correction()?65.:35.,tick.correction()?2:0);
                 report(notice,{});
             }
         });
        if(preset==TimePreset::wwv||preset==TimePreset::wwv_usb||preset==TimePreset::hla)
            wwv.emplace(reference(),[this](double hz,std::uint64_t) {
             if(hz==100||hz==900||hz==1100)
                 evidence({static_cast<std::uint16_t>(hz),TimeIndicator::code_markers},15.,1);
         },selection==TimePreset::wwv_usb,selection==TimePreset::hla?
             WwvDecoder::HlaTime{[this](double hz,unsigned day,unsigned hour,unsigned minute,std::uint64_t) {
                 if(hz!=100||day<1||day>366||hour>23||minute>59)return;
                 const TimeNotice notice{100,HlaObservation{static_cast<std::uint16_t>(day),
                     static_cast<std::uint8_t>(hour),static_cast<std::uint8_t>(minute)}};
                 evidence(notice,65.,3);report(notice,{});
             }}:WwvDecoder::HlaTime{},[this](unsigned period,unsigned second,std::uint64_t index) {
                 if(wide)index+=wide->skipped();
                 if(!live||timing.source==CaptureTiming::Source::uncertain||
                    preset==TimePreset::hla||elapsed-last_hla_tick<70.||index>processed||
                    (period!=1&&period!=60&&period!=3600)||second>=period)return;
                 const auto delay=elapsed-double(index)/sample_rate;
                 if(!std::isfinite(delay)||delay<0||delay>4.)return;
                 using namespace std::chrono;
                 const auto width=std::int64_t(period)*1000000;
                 const auto wall=duration_cast<microseconds>(utc_end.time_since_epoch()).count();
                 const auto delta=std::int64_t(second)*1000000-wall%width+std::llround(delay*1e6);
                 const auto offset=std::llround(std::remainder(double(delta),double(width)));
                 if(std::abs(offset)*2>=width)return;
                 phase=TimePhase{static_cast<std::int32_t>(offset),static_cast<std::uint16_t>(period),end,wall,timing};
                 wwv_cue=true;
             });
        if(envelope())lf.emplace(reference(),1000.,channel(selection));
        if(preset==TimePreset::bpc)bpc.emplace(reference());
        if(preset==TimePreset::als)als.emplace(reference());
        if(preset==TimePreset::rbu)rbu.emplace(reference());
        if(preset==TimePreset::pcsk)pcsk.emplace(reference());
        if(preset==TimePreset::lf60)wwvb_phase.emplace(reference(),1000.,[this](double,WwvbExtendedObservation value) {
            const TimeNotice notice{1000,value};
            evidence(notice,60.);report(notice,{});
        });
        if(preset==TimePreset::dcf)dcf_phase.emplace(reference());
        if(preset==TimePreset::bpl)bpl.emplace([this](double,BplObservation value) {
            const TimeNotice notice{1000,value};
            evidence(notice,35.,value.has_time()?1:0);report(notice,{});
        });
    }
    void capture(const Input& block) {
        using namespace std::chrono;
        end=block.captured;utc_end=block.utc_end;timing=block.timing;
        if(!native_samples)start=block.start();
        native_samples+=block.samples.size();
        elapsed=double(native_samples)/block.rate;
        // Timestamp jitter and buffering remain uncalibrated. A discontinuous
        // or accelerated source must never qualify as a live clock reference.
        if(std::abs(duration<double>(end-start).count()-elapsed)>.5)live=false;
    }
    void push(std::span<const float> pcm) {
        processed+=pcm.size();
        if(!time_only){tones.push(pcm);lowfer.push(pcm);}
        if(detail::time_preset_enabled(preset)&&
           std::any_of(pcm.begin(),pcm.end(),[](float x){return std::abs(x)>1e-6f;}))last_audio=elapsed;
        if(raw_hla)raw_hla->push(pcm);
        if(wide)wide->push(pcm,[this](std::span<const float> shifted){push_time(shifted);});
        else push_time(pcm);
    }
    void push_time(std::span<const float> pcm) {
        if(screen&&!screen->active().has_value())screen->push(pcm);
        if(calibration)calibration->push(pcm);
        if(rf_support)rf_support->push(pcm);
        if(scale)scale->push(pcm);
        if(spacing)spacing->push(pcm);
        if(ticks)ticks->push(pcm);
        if(wwv)wwv->push(pcm);
        if(lf)lf->push(pcm);
        if(bpc)bpc->push(pcm);
        if(als)als->push(pcm);
        if(rbu)rbu->push(pcm);
        if(pcsk)pcsk->push(pcm);
        if(wwvb_phase)wwvb_phase->push(pcm);
        if(dcf_phase)dcf_phase->push(pcm);
        if(bpl)bpl->push(pcm);
    }
    std::optional<TimeProgress> progress() {
        if(!detail::time_preset_enabled(preset)||elapsed<next_status)return {};
        next_status=elapsed+.5;
        TimeProgress value{static_cast<std::uint64_t>(elapsed),{}};
        if(calibration)value.carrier=calibration->reading().value_or(detail::CarrierReading{});
        value.live=live;
        if(screen)value.activity=screen->active();
        if(wide) {
            value.coarse_hz=wide->coarse_hz().value_or(0);
            if(!wide->coarse_hz()&&wide->skipped()>=2*sample_rate)value.activity=false;
        }
        if(rf_support&&elapsed-last_hla_tick>=70.) {
            if(const auto line=rf_support->reading();line&&std::abs(double(line->offset_microhz))<=25e6&&
               line->uncertainty_microhz>0&&line->uncertainty_microhz<=500000) {
                value.line_millihz=std::lround(line->offset_microhz*.001);
                value.line_error_millihz=(line->uncertainty_microhz+999)/1000;
                value.line_seconds=line->seconds;
                value.line_variable=line->variable;
            }
        }
        if(scale&&elapsed-last_hla_tick>=70.) {
            value.modulation=scale->pulses();
            value.sample_ppb=scale->sample_ppb();
            value.sample_uncertainty_ppb=scale->uncertainty_ppb();
            if(spacing&&wwv_cue&&live) {
                value.spacing_variable=spacing->variable();
                if(spacing->sample_ppb()&&(!value.sample_ppb||value.sample_uncertainty_ppb>10000)) {
                    value.sample_ppb=spacing->sample_ppb();
                    value.sample_uncertainty_ppb=spacing->uncertainty_ppb();
                    value.tone_scale=true;
                }
            }
        }
        if(elapsed-last_audio>1.)value.notice.evidence=TimeIndicator::silent;
        else if(elapsed<activity_until)value.notice=activity;
        else if(wwvb_phase&&wwvb_phase->awaiting_confirmation())value.notice.evidence=TimeIndicator::wwvb_pending;
        else if(lf)value.notice.evidence=lf->status();
        return value;
    }
};
struct Delivery {
    std::uint64_t segment=0;
    std::vector<Detection> detections;
};
struct State {
    struct BrowserHit {
        Mode mode=Mode::bpsk31;
        double absolute_hz=0;
        std::uint64_t sample_end=0;
        std::string text;
        int if_offset_hz=0;
    };
    execution::Mutex wait_mutex,output_mutex;
    execution::StopCondition changed;
    // One physical capture owner produces, one monitor worker consumes.
    // Slot storage changes hands only through release/acquire cursors.
    std::array<Input,block_queue_limit> input;
    std::atomic<std::uint64_t> head=0,tail=0;
    std::atomic<std::size_t> queued_samples=0;
    std::atomic_flag producer_busy=ATOMIC_FLAG_INIT;
    std::size_t retained_text=0,retained_events=0;
    std::deque<BrowserHit> browser_hits;
    std::deque<Delivery> pending;
    std::uint32_t input_rate=0; // Solely producer-owned while enabled.
    std::uint64_t producer_configuration=0;
    std::atomic<std::uint64_t> configuration=1;
    std::atomic<unsigned> squelch=1;
    // Odd revisions enable retrospective decoding. Cancel an old
    // retrospective job even after a quick off/on toggle.
    std::atomic<std::uint64_t> ft_request=0;
    std::atomic<bool> ft_gpu=false;
    std::atomic<bool> ft_calibration=false;
    std::atomic<Monitor::Scope> scope=Monitor::Scope::browser;
    // Odd requests enable the SOS search.
    std::atomic<std::uint64_t> sos_request=0,sos_clear=0;
    std::atomic<TimeTuning> time_tuning{TimeTuning{}};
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
        queued_samples.fetch_sub(next.admitted_samples(),std::memory_order_relaxed);
        head.store(current+1,std::memory_order_release);return true;
    }
    void sync_output(std::uint64_t epoch) {
        if(output.segment==epoch)return;
        // Preserve already decoded characters in order across an audio gap.
        // Each poll delivers one segment, allowing the application to finish
        // old complete lines before revoking any incomplete assembly.
        if(!output.detections.empty())pending.push_back({output.segment,std::move(output.detections)});
        output.segment=epoch;output.detections.clear();
        browser_hits.clear();
        output.ft_status.clear();output.time_status.reset();output.time.reset();output.time_phase.reset();
        output.recent_samples.clear();output.sample_end=0;output.sample_origin.reset();++output.audio_revision;output.active=false;
        output.status=reason_text(reason.load(std::memory_order_relaxed));
        if(reason.load(std::memory_order_relaxed)==Reason::decode_error&&!error.empty())output.status+=" - "+error;
    }
    void observe(std::span<const float> pcm,std::uint32_t rate,std::chrono::steady_clock::time_point captured,
                 const std::shared_ptr<Monitor::FtCorrection>& correction,CaptureTiming timing,
                 std::span<const Monitor::IfSlice> if_slices={}) noexcept {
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
            constexpr int min_offset=-12000,max_offset=15000,spacing=Monitor::IfSlice::browser_step;
            if(if_slices.size()>Monitor::IfSlice::max_browser)throw std::invalid_argument("Too many Legacy satellite IF slices");
            if(!if_slices.empty()&&scope.load(std::memory_order_acquire)!=Monitor::Scope::satellite)
                throw std::invalid_argument("Legacy IF sidebands require satellite receive scope");
            std::array<int,Monitor::IfSlice::max_browser> offsets{};
            for(std::size_t i=0;i<if_slices.size();++i) {
                const auto& slice=if_slices[i];
                const auto begin=offsets.begin(),end=begin+static_cast<std::ptrdiff_t>(i);
                if(slice.offset_hz<min_offset||slice.offset_hz>max_offset||!slice.offset_hz||
                   slice.offset_hz%spacing||slice.pcm.size()!=pcm.size()||
                   std::find(begin,end,slice.offset_hz)!=end||
                   std::any_of(slice.pcm.begin(),slice.pcm.end(),[](float v){return !std::isfinite(v);}))
                    throw std::invalid_argument("Invalid Legacy satellite IF slice");
                offsets[i]=slice.offset_hz;
            }
            if(!enabled.load(std::memory_order_acquire)||closing.load(std::memory_order_relaxed)||faulted.load(std::memory_order_relaxed))return;
            const auto current_configuration=configuration.load(std::memory_order_acquire);
            if(producer_configuration!=current_configuration) {
                producer_configuration=current_configuration;input_rate=0;input_lost.store(false,std::memory_order_release);
            }
            if(input_lost.exchange(false,std::memory_order_acq_rel))invalidate(Reason::input_loss);
            if(pcm.empty()) {
                if(!if_slices.empty())throw std::invalid_argument("Legacy IF samples require a primary channel");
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
            if(!if_slices.empty()&&rate!=sample_rate)
                throw std::invalid_argument("Legacy satellite IF slices require 8 kHz audio");
            if(input_rate!=rate) {
                const auto why=input_rate?Reason::input_loss:Reason::stream_start;
                input_rate=rate;invalidate(why);
            }
            const auto capacity=std::min<std::size_t>(Monitor::sample_queue_limit,static_cast<std::size_t>(rate)*2);
            const auto admitted=pcm.size()*(1+if_slices.size());
            // Preserve the primary-channel queue limit. Sidebands consume
            // the same per-channel allowance rather than silently shrinking
            // primary audio's headroom or making ordinary capture deeper.
            const auto queued_limit=capacity*(1+if_slices.size());
            const auto write=tail.load(std::memory_order_relaxed);
            if(pcm.size()>block_limit||pcm.size()>capacity||admitted>queued_limit||
               queued_samples.load(std::memory_order_acquire)>queued_limit-admitted||
               write-head.load(std::memory_order_acquire)>=input.size()) {
                invalidate(Reason::input_loss);changed.notify_all();return;
            }
            Input next{std::vector<float>(pcm.begin(),pcm.end()),rate,segment.load(std::memory_order_acquire),captured,clear};
            next.if_slices.reserve(if_slices.size());
            for(const auto& slice:if_slices)
                next.if_slices.push_back({slice.offset_hz,std::vector<float>(slice.pcm.begin(),slice.pcm.end()),slice.lsb});
            // Date the capture here. A later history request, queue delay or
            // system clock correction must not redate this segment.
            using namespace std::chrono;
            const auto pair=detail::clock_pair();
            next.utc_end=pair.wall+duration_cast<system_clock::duration>(captured-pair.steady);
            next.timing=pair.reliable?timing:CaptureTiming{CaptureTiming::Source::uncertain};
            next.correction=correction;
            input[write%input.size()]=std::move(next);
            queued_samples.fetch_add(admitted,std::memory_order_relaxed);
            tail.store(write+1,std::memory_order_release);changed.notify_all();
        }catch(...) {
            invalidate(Reason::input_loss);changed.notify_all();
        }
    }
    void timing(std::uint64_t epoch,TimeNotice notice,std::optional<TimeFix> fix) {
        std::lock_guard lock(output_mutex);
        if(!enabled.load(std::memory_order_acquire)||closing.load(std::memory_order_relaxed)||!valid(epoch))return;
        sync_output(epoch);
        output.time_log.push(notice);
        if(fix)output.time=fix;
    }
    void detection(std::uint64_t epoch,Config config,std::string_view text,bool observation=false,
                   std::uint64_t sample_end=0,
                   std::optional<SosMatch> sos={},std::uint64_t request=0,std::uint64_t clear=0,
                   bool standard_grid=false,bool ft_corrected=false,
                   std::optional<std::chrono::system_clock::time_point> ft_start_utc={},
                   std::optional<FtxCalibration> ft_calibration={},IfChannel channel={},bool wide_primary=false) {
        if(text.empty()||!valid(epoch))return;
        if(!is_ft(config.mode)||config.historical_search||!ft_start_utc||
           !ft_calibration||!this->ft_calibration.load(std::memory_order_acquire))ft_calibration.reset();
        if(ft_calibration) {
            const auto& fit=*ft_calibration;
            const bool bounded=std::isfinite(fit.start_samples)&&fit.start_samples>=0&&
                fit.start_samples<=static_cast<double>(sample_end)&&
                std::isfinite(fit.timing_error_samples)&&fit.timing_error_samples>=0&&
                fit.timing_error_samples<=static_cast<double>(sample_rate)&&
                std::isfinite(fit.sample_ppm)&&std::abs(fit.sample_ppm)<=10000&&
                std::isfinite(fit.sample_error_ppm)&&fit.sample_error_ppm>=0&&fit.sample_error_ppm<=10000&&
                std::isfinite(fit.carrier_hz)&&std::abs(fit.carrier_hz)<=ftx_search_high_hz&&
                std::isfinite(fit.drift_hz_s)&&std::abs(fit.drift_hz_s)<=1000&&
                std::isfinite(fit.carrier_error_hz)&&fit.carrier_error_hz>=0&&
                fit.carrier_error_hz<=100;
            if(!bounded)ft_calibration.reset();
        }
        std::lock_guard lock(output_mutex);
        if(!enabled.load(std::memory_order_acquire)||closing.load(std::memory_order_relaxed)||!valid(epoch))return;
        if(sos&&clear!=sos_clear.load())return;
        if(sos&&scope.load()==Monitor::Scope::browser&&(request!=sos_request.load()||!(request&1)))return;
        if(is_ft(config.mode)&&scope.load()==Monitor::Scope::satellite&&
           (clear!=sos_clear.load()||(config.historical_search&&request!=ft_request.load())))return;
        sync_output(epoch);
        if((wide_primary||channel.rf_hz)&&text.size()<=256&&
           (is_psk(config.mode)||is_mfsk(config.mode)||config.mode==Mode::morse)) {
            const double absolute_hz=config.carrier_hz+channel.pitch_hz;
            const double radius=config.mode==Mode::morse?12.0:
                is_mfsk(config.mode)?std::max(2.0,static_cast<double>(mfsk_bandwidth(config.mode)) /
                                                        mfsk_tones(config.mode)*.5):8.0;
            const auto duplicate=std::find_if(browser_hits.begin(),browser_hits.end(),[&](const BrowserHit& hit) {
                const auto delta=hit.sample_end>sample_end?hit.sample_end-sample_end:sample_end-hit.sample_end;
                return hit.if_offset_hz!=channel.rf_hz&&hit.mode==config.mode&&hit.text==text&&
                       std::abs(hit.absolute_hz-absolute_hz)<radius&&
                       delta<sample_rate;
            });
            if(duplicate!=browser_hits.end())return;
            browser_hits.push_back({config.mode,absolute_hz,sample_end,std::string(text),channel.rf_hz});
            if(browser_hits.size()>512)browser_hits.pop_front();
        }
        if(text.size()>Monitor::text_queue_limit-retained_text||retained_events>=4096) {
            pending.clear();output.detections.clear();retained_text=retained_events=0;
            invalidate(Reason::text_loss);changed.notify_all();return;
        }
        output.detections.push_back({config,std::string(text),observation,sample_end,sos,standard_grid,ft_corrected,
                                     ft_start_utc,std::move(ft_calibration),channel.rf_hz});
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
    void audio(std::uint64_t epoch,std::span<const float> pcm,bool overloaded,std::optional<TimeProgress> progress,
               std::optional<TimePhase> phase) {
        if(!valid(epoch))return;
        std::lock_guard lock(output_mutex);
        if(!valid(epoch))return;
        sync_output(epoch);output.active=true;output.sample_end+=pcm.size();
        if(progress)output.time_status=progress;
        if(phase)output.time_phase=phase;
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

// A single DSP owner keeps live reception ahead of retrospective work.
// The retained input is the actual demodulator PCM after resampling. Never
// replay the chat, clock or SOS decoders, nor feed history back to capture.
struct SatelliteFt {
    static constexpr std::size_t capacity=60*sample_rate;
    struct Hit {
        Mode mode;
        double absolute_hz;
        std::int64_t start;
        std::string text;
        bool corrected;
    };
    State& state;
    const std::uint64_t segment;
    const double origin_utc;
    const std::chrono::system_clock::time_point utc_origin;
    std::uint64_t native_samples=0;
    bool utc_valid=true;
    std::uint64_t clear,request=0,end=0,first=0,cursor=0;
    bool gpu,skipped=false;
    std::vector<float> pcm;
    bool calibration_enabled=false;
    // Only valid corrected samples are stored. Runs retain the original
    // capture coordinates, so an unavailable dial history cannot be bridged
    // by the retrospective decoder.
    struct Run {std::uint64_t begin,end;};
    std::vector<float> shifted_pcm;
    std::deque<Run> runs;
    std::uint64_t shifted_cursor=0,shifted_run=0;
    bool contiguous=false,shifted_turn=false,reset_sidebands=false;
    std::deque<Hit> hits;
    std::uint64_t ordinary=0,extra=0;
    std::uint64_t sideband_live=0;
    FtxBrowser live;
    struct Sideband {
        IfChannel channel;
        std::unique_ptr<FtxBrowser> live;
        std::unique_ptr<SignalBrowser> browser;
    };
    std::vector<Sideband> sidebands;
    std::unique_ptr<FtxBrowser> replay,corrected,shifted_replay;
    std::shared_ptr<Monitor::FtCorrection> correction;
    bool correction_failed=false;

    SatelliteFt(State& s,const Input& input,bool calibration)
        :state(s),segment(input.segment),
         origin_utc(std::chrono::duration<double>(input.utc_end.time_since_epoch()).count()-
                    double(input.samples.size())/input.rate),
         utc_origin(input.utc_end-std::chrono::duration_cast<std::chrono::system_clock::duration>(
             std::chrono::duration<double>(double(input.samples.size())/input.rate))),
         clear(input.sos_clear),gpu(s.ft_gpu.load()),pcm(capacity),calibration_enabled(calibration),
         live(false,[this](Config config,std::string_view text,std::int64_t start,bool grid,
                           std::optional<FtxCalibration> fit) {
             publish(config,text,start,grid,false,std::move(fit));
         },true,gpu) {live.calibration_enabled(calibration);utc_valid=input.timing.source!=CaptureTiming::Source::uncertain;}

    // Check once per captured block, before any decoder can publish from it.
    // Capture timestamps can jump on clock adjustment or a missing block even
    // when the PCM producer did not signal a new segment. Keep the sample
    // clock for decoding, but stop attaching UTC to this segment in that case.
    void capture(const Input& input) {
        native_samples+=input.samples.size();
        if(input.timing.source==CaptureTiming::Source::uncertain)utc_valid=false;
        const auto expected=utc_origin+std::chrono::duration_cast<std::chrono::system_clock::duration>(
            std::chrono::duration<double>(double(native_samples)/input.rate));
        if(std::chrono::abs(input.utc_end-expected)>std::chrono::milliseconds(50))utc_valid=false;
    }

    void publish(Config config,std::string_view text,std::int64_t start,bool grid,bool shifted=false,
                 std::optional<FtxCalibration> calibration={},IfChannel channel={}) {
        const auto mode=config.mode;
        // Preserve native raw/history separation. Allow for the two dial
        // references only when comparing raw and corrected decodes.
        const int symbol=mode==Mode::ft8?1280:384;
        const auto duration=ft_frame_samples(mode);
        if(start+duration<=0||clear!=state.sos_clear.load())return;
        if(config.historical_search&&state.ft_request.load()!=request)return;
        const double absolute_hz=config.carrier_hz+channel.pitch_hz;
        if(std::any_of(hits.begin(),hits.end(),[&](const Hit& hit) {
            const auto delta=std::abs(hit.absolute_hz-absolute_hz);
            return hit.mode==mode&&std::abs(hit.start-start)<sample_rate&&
                   (hit.corrected!=shifted?delta<=30:delta<.8*sample_rate/symbol)&&hit.text==text;
        }))return;
        hits.push_back({mode,absolute_hz,start,std::string(text),shifted});
        if(hits.size()>2048)hits.pop_front();
        if(config.historical_search)++extra;else ++ordinary;
        if(channel.rf_hz&&!config.historical_search)++sideband_live;
        std::optional<std::chrono::system_clock::time_point> utc;
        if(utc_valid&&start>=0)utc=utc_origin+std::chrono::duration_cast<std::chrono::system_clock::duration>(
            std::chrono::duration<double>(double(start)/sample_rate));
        if(config.historical_search||!calibration_enabled||!utc)calibration.reset();
        state.detection(segment,config,text,false,static_cast<std::uint64_t>(start+duration),
                        {},request,clear,grid,shifted,utc,std::move(calibration),channel);
    }
    void status() const {
        std::string route="CPU";
        if(gpu) {
            route=live.statistics().gpu_status;
            if(route.empty())route="GPU requested";
            if(corrected) {
                const auto shifted=corrected->statistics().gpu_status;
                if(!shifted.empty()&&shifted!=route)route+=" · corrected "+shifted;
            }
            if(replay) {
                // A history-only toggle can finish many GPU windows before
                // another live packet arrives. Surface its route and any
                // distinct fallback rather than claiming both ran on GPU.
                const auto deep=replay->statistics().gpu_status;
                if(!deep.empty()&&deep!=route)route="history "+deep+" · live "+route;
            }
            if(shifted_replay) {
                const auto deep=shifted_replay->statistics().gpu_status;
                if(!deep.empty())route+=" · corrected history "+deep;
            }
            for(const auto& slice:sidebands) {
                const auto actual=slice.live->statistics().gpu_status;
                if(!actual.empty()&&actual!=route)route+=" · IF "+actual;
            }
        }
        auto message="FT4 + FT8 · "+route+" · "+std::to_string(ordinary)+" live";
        if(sideband_live)message+=" · "+std::to_string(sideband_live)+" IF";
        if(corrected)message+=" · Doppler";
        if(correction_failed)message+=" · correction failed";
        if(request&1) {
            message+=" · "+std::to_string(extra)+" deep";
            const auto pending=end-std::min(cursor,shifted_cursor);
            if(pending)message+=" · "+std::to_string((pending+sample_rate-1)/sample_rate)+" s pending";
            if(skipped)message+=" · history overrun";
        }
        std::lock_guard lock(state.output_mutex);
        if(state.valid(segment)&&state.output.segment==segment)state.output.ft_status=std::move(message);
    }
    bool changed() const {
        return state.ft_request.load()!=request||state.ft_gpu.load()!=gpu||state.sos_clear.load()!=clear;
    }
    void settings() {
        const auto revision=state.sos_clear.load();
        if(clear!=revision) {
            clear=revision;first=cursor=shifted_cursor=end;replay.reset();shifted_replay.reset();
            runs.clear();contiguous=false;hits.clear();ordinary=extra=sideband_live=0;skipped=false;
            reset_sidebands=true;
        }
        const auto desired=state.ft_request.load();
        if(request!=desired) {
            request=desired;replay.reset();shifted_replay.reset();cursor=shifted_cursor=first;skipped=false;
        }
        const auto accelerate=state.ft_gpu.load();
        if(gpu!=accelerate) {
            gpu=accelerate;live.gpu_enabled(gpu);
            for(auto& slice:sidebands)slice.live->gpu_enabled(gpu);
            if(corrected)corrected->gpu_enabled(gpu);
            if(replay)replay->gpu_enabled(gpu);
            if(shifted_replay)shifted_replay->gpu_enabled(gpu);
        }
    }
    void correct(std::span<const float> samples,const Input& source) {
        if(correction!=source.correction) {
            corrected.reset();correction=source.correction;correction_failed=false;contiguous=false;
        }
        if(!correction||!state.valid(segment))return;
        // Anchor once to the captured start of this segment. Neither the
        // worker's latency nor jitter in later callbacks steers the mixer.
        std::array<float,dsp_block> buffer{};
        const auto output=std::span(buffer).first(samples.size());
        bool ready=false;
        try {
            ready=(*correction)(samples,origin_utc+double(end)/sample_rate,output);
            correction_failed=ready&&!std::all_of(output.begin(),output.end(),[](float x){return std::isfinite(x);});
        }catch(...) {correction_failed=true;}
        if(!ready||correction_failed||!state.valid(segment)) {
            corrected.reset();contiguous=false;
            return;
        }
        if(!corrected) {
            corrected=std::make_unique<FtxBrowser>(false,[this,base=static_cast<std::int64_t>(end)](
                    Config config,std::string_view text,std::int64_t start,bool grid,
                    std::optional<FtxCalibration> fit) {
                if(fit)fit->start_samples+=base;
                publish(config,text,base+start,grid,true,std::move(fit));
            },true,gpu);
            corrected->calibration_enabled(calibration_enabled);
        }
        corrected->push(output);
        if(shifted_pcm.empty())shifted_pcm.resize(capacity);
        const auto pos=end%capacity;
        const auto n=std::min<std::size_t>(output.size(),capacity-pos);
        std::copy_n(output.begin(),n,shifted_pcm.begin()+pos);
        std::copy(output.begin()+n,output.end(),shifted_pcm.begin());
        if(contiguous&&!runs.empty()&&runs.back().end==end)runs.back().end=end+output.size();
        else {
            // Bound metadata even for a correction alternating on every
            // block. Discarding an old run can reduce historical coverage.
            if(runs.size()==4096) {
                runs.pop_front();
                if(request&1)skipped=true;
            }
            runs.push_back({end,end+output.size()});
        }
        contiguous=true;
    }
    void push(std::span<const float> samples,const Input& source,
              std::span<const Monitor::IfSlice> if_slices={}) {
        const bool update=changed()||end==0;
        if(update)settings();
        const auto before=end;
        live.push(samples);
        correct(samples,source);
        const bool same_layout=!reset_sidebands&&sidebands.size()==if_slices.size()&&
            std::equal(sidebands.begin(),sidebands.end(),if_slices.begin(),
                [](const Sideband& a,const Monitor::IfSlice& b){return a.channel==channel_of(b);});
        if(!same_layout) {
            sidebands.clear();
            sidebands.reserve(if_slices.size());
            for(const auto& slice:if_slices) {
                if(slice.offset_hz==0||slice.pcm.size()!=samples.size())
                    throw std::invalid_argument("Invalid queued Legacy satellite IF slice");
                const auto base=static_cast<std::int64_t>(end);
                const auto offset=channel_of(slice);
                auto decode=[this,base,offset](Config config,std::string_view text,std::int64_t start,
                                               bool grid,std::optional<FtxCalibration> fit) {
                    if(fit)fit->start_samples+=base;
                    publish(config,text,base+start,grid,false,std::move(fit),offset);
                };
                auto decoder=std::make_unique<FtxBrowser>(false,FtxBrowser::CalibrationCallback(decode),true,gpu);
                decoder->calibration_enabled(calibration_enabled);
                auto ordinary=[this,base,offset](Config config,std::string_view text,std::uint64_t sample_end) {
                    state.detection(segment,config,text,false,static_cast<std::uint64_t>(base)+sample_end,
                                    {},0,clear,false,false,{}, {},offset);
                };
                auto browser_decoder=std::make_unique<SignalBrowser>(state.squelch.load(std::memory_order_acquire),
                    SignalBrowser::Callback{},SignalBrowser::TimedCallback(ordinary));
                sidebands.push_back({offset,std::move(decoder),std::move(browser_decoder)});
            }
            reset_sidebands=false;
        }
        for(std::size_t i=0;i<if_slices.size();++i) {
            const auto& slice=if_slices[i];
            if(slice.pcm.size()!=samples.size())
                throw std::invalid_argument("Legacy satellite IF slice changed length");
            sidebands[i].live->push(slice.pcm);
            sidebands[i].browser->push(slice.pcm);
        }
        const auto pos=end%capacity;
        const auto n=std::min<std::size_t>(samples.size(),capacity-pos);
        std::copy_n(samples.begin(),n,pcm.begin()+pos);
        std::copy(samples.begin()+n,samples.end(),pcm.begin());
        end+=samples.size();
        if(source.sos_clear!=clear) {
            // Pre-clear input still advances the live sample clock.
            first=cursor=shifted_cursor=end;replay.reset();shifted_replay.reset();runs.clear();contiguous=false;
        }
        if(end-first>capacity)first=end-capacity;
        while(!runs.empty()&&runs.front().end<=first)runs.pop_front();
        if(update||before/sample_rate!=end/sample_rate)status();
    }
    bool raw_step() {
        const bool update=changed();
        if(update)settings();
        if(!(request&1)||cursor==end) {
            if(update)status();
            return false;
        }
        if(cursor<first) {
            // If active replay fell behind, resume at a complete recent
            // FT8 window. Restarting at the oldest sample would continually
            // lose the window to overwrite while receiving live input.
            if(replay) {skipped=true;cursor=end-16*sample_rate;}
            else cursor=first;
            replay.reset();
        }
        if(!replay) {
            replay=std::make_unique<FtxBrowser>(true,[this,base=static_cast<std::int64_t>(cursor)](
                    Config config,std::string_view text,std::int64_t start,bool grid) {
                config.historical_search=true;
                publish(config,text,base+start,grid);
            },false,gpu);
        }
        const auto pos=cursor%capacity;
        const auto n=std::min<std::uint64_t>({end-cursor,capacity-pos,384});
        const auto before=cursor;
        replay->push(std::span<const float>(pcm).subspan(pos,n));
        cursor+=n;
        if(update||before/sample_rate!=cursor/sample_rate||cursor==end)status();
        return cursor<end;
    }
    bool shifted_step() {
        if(!(request&1))return false;
        const auto before=shifted_cursor;
        if(shifted_cursor<first) {
            if(shifted_replay)skipped=true;
            shifted_cursor=shifted_replay?std::max(first,end-std::min<std::uint64_t>(end,16*sample_rate)):first;
            shifted_replay.reset();
        }
        const auto run=std::find_if(runs.begin(),runs.end(),[&](const Run& r){return r.end>shifted_cursor;});
        if(run==runs.end()) {
            shifted_cursor=end;
            if(before!=end&&cursor==end)status();
            return false;
        }
        if(!shifted_replay||shifted_run!=run->begin||shifted_cursor<run->begin) {
            shifted_cursor=std::max({shifted_cursor,run->begin,first});
            shifted_run=run->begin;
            shifted_replay=std::make_unique<FtxBrowser>(true,
                [this,base=static_cast<std::int64_t>(shifted_cursor)](
                        Config config,std::string_view text,std::int64_t start,bool grid) {
                    config.historical_search=true;
                    publish(config,text,base+start,grid,true);
                },false,gpu);
        }
        const auto pos=shifted_cursor%capacity;
        const auto n=std::min<std::uint64_t>({run->end-shifted_cursor,capacity-pos,384});
        shifted_replay->push(std::span<const float>(shifted_pcm).subspan(pos,n));
        shifted_cursor+=n;
        if(before/sample_rate!=shifted_cursor/sample_rate||shifted_cursor==end)status();
        return true;
    }
    bool step() {
        const bool update=changed();
        if(update){settings();status();}
        // Each call performs at most one search quantum. Alternate raw and
        // corrected history when both are available, returning to capture
        // admission between calls in the worker loop.
        shifted_turn=!shifted_turn;
        if(shifted_turn) {
            if(shifted_step())return true;
            return raw_step();
        }
        if(raw_step())return true;
        return shifted_step();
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
            state.detection(epoch,{Mode::morse,match.carrier_hz,level},"SOS",false,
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
                // Map the ordinary FT receiver's original 8 kHz sample
                // positions to capture UTC. A clock step invalidates the
                // mapping for the rest of the segment, even during replay.
                struct FtCapture {
                    std::chrono::system_clock::time_point origin;
                    std::uint64_t samples=0;
                    bool valid=true;
                    explicit FtCapture(const Input& input)
                        :origin(input.utc_end-std::chrono::duration_cast<std::chrono::system_clock::duration>(
                            std::chrono::duration<double>(double(input.samples.size())/input.rate))),
                         valid(input.timing.source!=CaptureTiming::Source::uncertain) {}
                    void capture(const Input& input) {
                        if(input.timing.source==CaptureTiming::Source::uncertain)valid=false;
                        samples+=input.samples.size();
                        const auto expected=origin+std::chrono::duration_cast<std::chrono::system_clock::duration>(
                            std::chrono::duration<double>(double(samples)/input.rate));
                        if(std::chrono::abs(input.utc_end-expected)>std::chrono::milliseconds(50))valid=false;
                    }
                    std::optional<std::chrono::system_clock::time_point> time(std::int64_t start) const {
                        if(!valid||start<0)return {};
                        return origin+std::chrono::duration_cast<std::chrono::system_clock::duration>(
                            std::chrono::duration<double>(double(start)/sample_rate));
                    }
                };
                std::shared_ptr<FtCapture> ft_capture;
                std::unique_ptr<SignalBrowser> browser;
                std::unique_ptr<FtxBrowser> ftx;
                std::unique_ptr<SatelliteFt> satellite_ft;
                std::unique_ptr<RadioSignals> radio;
                std::unique_ptr<SosHistory> sos;
                std::unique_ptr<audio::Resampler> resampler;
                Filter filter;
                std::uint64_t local_segment=0;
                std::uint32_t local_rate=0;
                try {
                    std::array<float,dsp_block> converted{};
                    while(!stop.stop_requested()) {
                        execution::checkpoint();
                        Input next;
                        if(!s->pop(next)) {
                            if(!s->valid(local_segment)) {
                                local_segment=s->minimum_valid_segment.load(std::memory_order_acquire);
                                browser.reset();ftx.reset();satellite_ft.reset();radio.reset();sos.reset();resampler.reset();local_rate=0;
                            }
                            if(sos&&sos->step())continue;
                            if(satellite_ft&&satellite_ft->step())continue;
                            std::unique_lock lock(s->wait_mutex);
                            // Producer notification needs no mutex. The short
                            // timed wait also closes its check/wait wake race.
                            s->changed.wait_for(lock,stop,std::chrono::milliseconds(10),[&] {
                                return !s->enabled.load()||s->closing.load()||
                                    s->head.load(std::memory_order_acquire)!=s->tail.load(std::memory_order_acquire)||
                                    !s->valid(local_segment)||(sos&&sos->changed())||(satellite_ft&&satellite_ft->changed());
                            });
                            if(!s->enabled.load()||s->closing.load())break;
                            continue;
                        }
                        const auto level=s->squelch.load(std::memory_order_acquire);
                        const bool historical=s->ft_request.load(std::memory_order_acquire)&1;
                        const auto scope=s->scope.load(std::memory_order_acquire);
                        if(!s->valid(next.segment))continue;
                        if(next.samples.empty()) {
                            if(!next.rate&&sos) {
                                if(browser)browser->flush();
                                while(!stop.stop_requested()&&s->valid(local_segment)&&sos->step())execution::checkpoint();
                                while(satellite_ft&&!stop.stop_requested()&&s->valid(local_segment)&&
                                      !s->queued_samples.load()&&satellite_ft->step())execution::checkpoint();
                            }
                            browser.reset();ftx.reset();satellite_ft.reset();radio.reset();sos.reset();resampler.reset();local_rate=next.rate;local_segment=next.segment;
                            std::lock_guard lock(s->output_mutex);
                            s->sync_output(local_segment);s->output.active=false;
                            s->output.status=reason_text(next.rate?Reason::stream_start:Reason::stream_end);
                            continue;
                        }
                        if(next.segment!=local_segment||next.rate!=local_rate) {
                            browser.reset();ftx.reset();satellite_ft.reset();radio.reset();sos.reset();resampler.reset();local_rate=next.rate;local_segment=next.segment;
                        }
                        if(std::any_of(next.samples.begin(),next.samples.end(),[](float sample){return !std::isfinite(sample);})) {
                            s->invalidate(Reason::input_loss);continue;
                        }
                        if(!sos&&scope!=Scope::time_only) {
                            if(make_filter)filter=make_filter();
                            sos=std::make_unique<SosHistory>(*s,next,level,scope!=Scope::browser);
                            if(local_rate!=sample_rate)resampler=std::make_unique<audio::Resampler>(local_rate,sample_rate);
                            s->origin(local_segment,next.start());
                        }
                        if(scope==Scope::time_only&&!radio) {
                            if(local_rate!=sample_rate)resampler=std::make_unique<audio::Resampler>(local_rate,sample_rate);
                            s->origin(local_segment,next.start());
                        }
                        if(!radio&&scope!=Scope::sos_only) {
                            const auto epoch=local_segment;
                            if(scope!=Scope::time_only) {
                                if(scope!=Scope::satellite)ft_capture=std::make_shared<FtCapture>(next);
                                const bool calibration=s->ft_calibration.load(std::memory_order_acquire);
                                const auto decoded=[s,epoch,capture=ft_capture](Config config,std::string_view text,
                                        std::int64_t start,bool grid,std::optional<FtxCalibration> fit) {
                                    const auto end=start+ft_frame_samples(config.mode);
                                    if(end>0) {
                                        const auto utc=capture->time(start);
                                        s->detection(epoch,config,text,false,static_cast<std::uint64_t>(end),
                                            {},0,0,grid,false,utc,std::move(fit));
                                    }
                                };
                                const auto timed=[s,epoch,wide=!next.if_slices.empty()]
                                    (Config config,std::string_view text,std::uint64_t sample_end) {
                                    s->detection(epoch,config,text,false,sample_end,{},0,0,false,false,{},{},{},wide);
                                };
                                browser=std::make_unique<SignalBrowser>(level,SignalBrowser::Callback{},timed);
                                if(scope==Scope::satellite)satellite_ft=std::make_unique<SatelliteFt>(*s,next,calibration);
                                else if(calibration)ftx=std::make_unique<FtxBrowser>(historical,
                                    FtxBrowser::CalibrationCallback(decoded));
                                else {
                                    const auto ordinary=[s,epoch,capture=ft_capture](Config config,
                                            std::string_view text,std::int64_t start,bool grid) {
                                        const auto end=start+ft_frame_samples(config.mode);
                                        if(end>0)s->detection(epoch,config,text,false,static_cast<std::uint64_t>(end),
                                            {},0,0,grid,false,capture->time(start));
                                    };
                                    ftx=std::make_unique<FtxBrowser>(historical,
                                        FtxBrowser::GridCallback(ordinary));
                                }
                            }
                            radio=std::make_unique<RadioSignals>([s,epoch](double hz,std::string_view label){
                                Config location;location.carrier_hz=hz;
                                s->detection(epoch,location,label,true);
                            },[s,epoch](TimeNotice notice,std::optional<TimeFix> fix) {
                                s->timing(epoch,notice,fix);
                            },s->time_tuning.load(),scope==Scope::time_only);
                        }
                        if(radio)radio->capture(next);
                        if(satellite_ft)satellite_ft->capture(next);
                        else if(ftx&&ft_capture)ft_capture->capture(next);
                        auto publish=[&](std::span<const float> pcm) {
                            std::size_t sideband_offset=0;
                            while(!pcm.empty()&&!stop.stop_requested()&&s->valid(local_segment)) {
                                execution::checkpoint();
                                const auto part=pcm.first(std::min<std::size_t>(pcm.size(),converted.size()));
                                if(browser) {
                                    browser->push(part);
                                    if(stop.stop_requested()||!s->valid(local_segment))break;
                                    if(satellite_ft&&next.if_slices.empty())satellite_ft->push(part,next);
                                    else if(satellite_ft) {
                                        std::array<Monitor::IfSlice,Monitor::IfSlice::max_browser> aligned{};
                                        for(std::size_t i=0;i<next.if_slices.size();++i)
                                            aligned[i]={next.if_slices[i].offset_hz,
                                                std::span<const float>(next.if_slices[i].pcm).subspan(
                                                    sideband_offset,part.size()),next.if_slices[i].lsb};
                                        satellite_ft->push(part,next,
                                            std::span<const Monitor::IfSlice>(aligned).first(next.if_slices.size()));
                                    }
                                    else ftx->push(part);
                                }
                                if(radio)radio->push(part);
                                if(sos)sos->push(part,next.sos_clear);
                                s->audio(local_segment,part,browser&&browser->overloaded(),radio?radio->progress():std::nullopt,
                                         radio?std::exchange(radio->phase,{}):std::nullopt);
                                pcm=pcm.subspan(part.size());
                                sideband_offset+=part.size();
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
                        if(sos&&!stop.stop_requested()&&s->valid(local_segment))sos->step();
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
    return [send=capture_observer()](std::span<const float> pcm,std::uint32_t rate) {
        send(pcm,rate,std::chrono::steady_clock::now(),{CaptureTiming::Source::arrival});
    };
}
Monitor::TimedObserver Monitor::timed_observer(FtCorrection correction) const {
    return [send=capture_observer(std::move(correction))](auto pcm,auto rate,auto end) {
        send(pcm,rate,end,{});
    };
}
Monitor::CaptureObserver Monitor::capture_observer(FtCorrection correction) const {
    std::weak_ptr<State> weak=impl_->state;
    auto shared=correction?std::make_shared<FtCorrection>(std::move(correction)):nullptr;
    return [weak,shared](std::span<const float> pcm,std::uint32_t rate,std::chrono::steady_clock::time_point end,CaptureTiming timing) {
        if(auto state=weak.lock())state->observe(pcm,rate,end,shared,timing);
    };
}
Monitor::IfObserver Monitor::if_observer() const {
    std::weak_ptr<State> weak=impl_->state;
    return [weak](std::span<const float> pcm,std::span<const IfSlice> slices,
                  std::chrono::steady_clock::time_point end,CaptureTiming timing) {
        if(auto state=weak.lock())state->observe(pcm,sample_rate,end,nullptr,timing,slices);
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
    s.output.detections.clear();s.output.time_log.clear();s.output.time.reset();s.output.time_phase.reset();
    s.retained_text=s.retained_events=0;
    ++s.sos_clear;
    s.changed.notify_all();
}
void Monitor::retune(TimePreset preset,unsigned wide_wwv_rf_hz) {
    auto& s=*impl_->state;
    s.time_tuning.store({preset,wide_wwv_rf_hz});
    s.configuration.fetch_add(1,std::memory_order_release);
    s.invalidate(Reason::waiting);
    s.changed.notify_all();
}
void Monitor::configure(bool enabled,unsigned squelch,bool historical_search,Scope scope,bool ft_gpu,
                        bool ft_calibration) {
    if(squelch>2)throw std::invalid_argument("Unknown Legacy monitor squelch");
    auto& p=*impl_;auto& s=*p.state;
    if(s.closing.load())return;
    const bool history_changed=bool(s.ft_request.load()&1)!=historical_search;
    if(history_changed)++s.ft_request;
    s.ft_gpu.store(ft_gpu);
    const bool calibration_changed=s.ft_calibration.exchange(ft_calibration,std::memory_order_acq_rel)!=ft_calibration;
    if(s.enabled.load()!=enabled||s.squelch.load()!=squelch||s.scope.load()!=scope||
       calibration_changed||(scope!=Scope::satellite&&history_changed)) {
        s.scope.store(scope,std::memory_order_relaxed);
        s.squelch.store(squelch,std::memory_order_relaxed);
        s.enabled.store(enabled,std::memory_order_release);s.faulted.store(false,std::memory_order_release);
        s.loss.store(false,std::memory_order_release);s.configuration.fetch_add(1,std::memory_order_release);
        s.invalidate(enabled?Reason::waiting:Reason::disabled);
    }
    if(!enabled)p.worker.request_stop();
    s.changed.notify_all();
}
Monitor::Position Monitor::position() const {
    auto& s=*impl_->state;
    std::lock_guard lock(s.output_mutex);
    Position at{s.segment.load(std::memory_order_acquire),0};
    if(s.output.segment==at.segment) {
        at.sample_end=s.output.sample_end;
        for(const auto& d:s.output.detections)at.sample_end=std::max(at.sample_end,d.sample_end);
    }
    return at;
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
        }else {
            result.ft_status=s.output.ft_status;
            result.time_status=std::exchange(s.output.time_status,std::nullopt);
            result.time=std::exchange(s.output.time,std::nullopt);
            result.time_phase=std::exchange(s.output.time_phase,std::nullopt);
            result.time_log=s.output.time_log;s.output.time_log.clear();
            result.detections=std::move(s.output.detections);s.output.detections.clear();
        }
        for(const auto& detection:result.detections)s.retained_text-=detection.text.size();
        s.retained_events-=result.detections.size();
        // Ordinary text survives a retune, but a revoked virtual dial must
        // never supply a corrected frequency for the new track.
        if(!s.valid(result.segment))
            std::erase_if(result.detections,[](const Detection& event){return event.ft_corrected;});
        result.capture_segment=s.segment.load(std::memory_order_acquire);
        if(result.segment!=result.capture_segment) {
            result.time.reset();result.time_phase.reset();result.time_status.reset();
        }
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
