#include "datapump/legacy/monitor.hpp"
#include "datapump/legacy/time_admission.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/ftx.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <iostream>
#include <limits>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <thread>

namespace {
using namespace datapump::legacy;
// Continuous nine-element prosign with independent timing, away from the
// default carrier. Only PCM enters the monitor. Never use an audio device.
std::vector<float> distress_pcm(unsigned rate) {
    const auto dot=rate*60/1000;
    std::vector<float> pcm(rate/2);
    for(unsigned mark:{1,1,1,3,3,3,1,1,1}) {
        for(unsigned i=0;i<mark*dot;++i)
            pcm.push_back(static_cast<float>(.35*std::sin(2*std::numbers::pi*983.25*pcm.size()/rate)));
        pcm.resize(pcm.size()+dot);
    }
    pcm.resize(3*rate);
    return pcm;
}
void historical_sos(unsigned rate) {
    using namespace std::chrono_literals;
    Monitor monitor;
    monitor.configure(true,2,false);
    const auto input=monitor.timed_observer();
    const auto origin=std::chrono::steady_clock::now()-1h;
    const auto utc=std::chrono::system_clock::now()-1h;
    unsigned elapsed=0;
    const auto observe=[&](std::span<const float> block,unsigned hz) {
        if(!block.empty())++elapsed;
        input(block,hz,origin+std::chrono::seconds(elapsed));
    };
    observe({},rate);
    const auto segment=monitor.poll().segment;
    const auto pcm=distress_pcm(rate);
    std::vector<SosMatch> hits;
    const auto wait=[&](auto done) {
        const auto deadline=std::chrono::steady_clock::now()+5s;
        for(;;) {
            const auto status=monitor.poll();
            if(status.loss)throw std::runtime_error("SOS capture loss - "+status.status);
            for(const auto& d:status.detections)if(d.sos) {
                if(status.segment!=segment||d.observation||status.time||d.text!="SOS"||
                   d.config.mode!=Mode::morse||d.config.carrier_hz!=d.sos->carrier_hz||
                   d.sample_end!=d.sos->sample_end||std::abs(d.config.carrier_hz-983.25)>12)
                    throw std::runtime_error("SOS lost its source segment, carrier or classification");
                hits.push_back(*d.sos);
            }
            if(done(status))return;
            if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error("SOS history timeout - "+status.status);
            std::this_thread::sleep_for(1ms);
        }
    };
    const auto feed=[&](unsigned prior) {
        for(unsigned i=0;i<3;++i) {
            observe(std::span(pcm).subspan(i*rate,rate),rate);
            wait([&](const auto& status) {
                if(status.segment!=segment)throw std::runtime_error("SOS toggle changed capture continuity");
                return status.sample_end+128>=(prior+i+1)*sample_rate;
            });
        }
    };
    feed(0);
    if(!hits.empty())throw std::runtime_error("SOS search was enabled by default");
    monitor.sos_search(true);
    // No additional PCM to wake the worker, and the last mark is already
    // outside the display snapshot. Its timestamp must remain historical.
    wait([&](const auto&){return !hits.empty();});
    monitor.sos_search(false);
    feed(3);
    if(hits.size()!=1)throw std::runtime_error("Disabled SOS search emitted a result");
    monitor.discard_detections();
    monitor.sos_search(true);
    feed(6);
    observe({},0);
    wait([&](const auto& status){return status.segment>segment&&!status.active;});
    if(hits.size()!=2)throw std::runtime_error("SOS search replayed cleared audio or missed a later call");
    for(unsigned i=0;i<2;++i) {
        const double start=(6*i+.5)*sample_rate;
        if(!hits[i].received_at||std::chrono::abs(*hits[i].received_at-
           (utc+std::chrono::seconds(6*i)+500ms))>80ms)
            throw std::runtime_error("SOS was dated at delivery instead of its first captured mark");
        if(std::abs(hits[i].sample_begin-start)>.06*sample_rate||
           std::abs(hits[i].sample_end-(start+23*.06*sample_rate))>.06*sample_rate)
            throw std::runtime_error("SOS search reset or shifted the original 8 kHz sample clock");
    }
}
}

#ifndef DATAPUMP_LEGACY_MONITOR_NATIVE
#include "legacy_wwv_fixture.hpp"
// Substitute the chat and FT receivers only. The radio observation bank,
// conversion, capture queue and asynchronous handoff run their native code.
namespace fixture {
std::mutex mutex;
std::condition_variable changed;
bool hold=false,entered=false,release=false,emit=true,large=false,fail=false;
std::atomic<bool> scripted_ft=false;
std::atomic<bool> ordinary_ft=false;
std::atomic<bool> shifted_history_test=false;
std::atomic<unsigned> history_gpu_starts=0,history_gpu_switches=0;
std::atomic<std::size_t> shifted_history_pcm=0;
std::atomic<int> ft_start=0;
std::atomic<unsigned> browsers=0,fts=0,pushes=0,ft_pushes=0;
std::atomic<unsigned> gpu_switches=0;
std::atomic<std::size_t> live_ft_pcm=0,history_ft_pcm=0;
std::atomic<std::size_t> samples=0;
std::thread::id dsp_thread;
std::vector<float> received;
const char* stage="initial";
void check(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
void reset() {
    std::lock_guard lock(mutex);hold=entered=release=large=fail=scripted_ft=false;emit=true;
    pushes=ft_pushes=gpu_switches=history_gpu_starts=history_gpu_switches=0;
    shifted_history_test=false;shifted_history_pcm=0;
    ordinary_ft=false;ft_start=0;samples=live_ft_pcm=history_ft_pcm=0;received.clear();dsp_thread={};
}
}
namespace datapump::legacy {
struct SignalBrowser::Impl {Callback callback;TimedCallback timed;std::uint64_t samples=0;};
SignalBrowser::SignalBrowser(unsigned,Callback callback,TimedCallback timed)
    :impl_(std::make_unique<Impl>(Impl{std::move(callback),std::move(timed)})) {++fixture::browsers;}
SignalBrowser::~SignalBrowser() {--fixture::browsers;}
void SignalBrowser::push(std::span<const float> input) {
    {
        std::unique_lock lock(fixture::mutex);fixture::dsp_thread=std::this_thread::get_id();
        if(fixture::hold) {fixture::entered=true;fixture::changed.notify_all();fixture::changed.wait(lock,[]{return fixture::release;});}
        if(fixture::fail)throw std::runtime_error("scripted decoder failure");
        fixture::received.insert(fixture::received.end(),input.begin(),input.end());
        impl_->samples+=input.size();
        if(fixture::emit) {
            const auto text=fixture::large?std::string(Monitor::text_queue_limit+1,'x'):"DPF1.literal\n";
            if(impl_->callback)impl_->callback({Mode::bpsk125,1234},text);
            if(impl_->timed)impl_->timed({Mode::bpsk125,1234},text,impl_->samples);
        }
    }
    fixture::samples+=input.size();++fixture::pushes;
}
void SignalBrowser::flush() {}
void SignalBrowser::reset() {}
std::size_t SignalBrowser::track_count() const {return 1;}
bool SignalBrowser::overloaded() const {return false;}
struct FtxBrowser::Impl {Callback callback;bool historical=false;GridCallback grid{};bool gpu=false,reported=false;};
FtxBrowser::FtxBrowser(bool,Callback callback):impl_(std::make_unique<Impl>(Impl{std::move(callback)})) {++fixture::fts;}
FtxBrowser::FtxBrowser(bool historical,GridCallback grid,bool refine,bool gpu):impl_(std::make_unique<Impl>()) {
    // Non-satellite monitors also use this callback to distinguish encoded
    // grid fields from grid-like free text. Only the scripted satellite
    // stream requires the additional live refinement bank.
    if(fixture::scripted_ft&&!fixture::ordinary_ft)fixture::check(historical||refine,"Satellite live search lost fine refinement");
    impl_->historical=historical;impl_->grid=std::move(grid);impl_->gpu=gpu;
    if(historical&&gpu)++fixture::history_gpu_starts;
    ++fixture::fts;
}
FtxBrowser::FtxBrowser(bool historical,CalibrationCallback callback,bool refine,bool gpu)
    :FtxBrowser(historical,GridCallback([cb=std::move(callback)](Config cfg,std::string_view text,std::int64_t start,bool grid){
        cb(cfg,text,start,grid,{});
    }),refine,gpu) {}
void FtxBrowser::calibration_enabled(bool) {}
void FtxBrowser::gpu_enabled(bool gpu) {
    if(impl_->historical)++fixture::history_gpu_switches;
    impl_->gpu=gpu;++fixture::gpu_switches;
}
FtxBrowser::~FtxBrowser() {--fixture::fts;}
void FtxBrowser::push(std::span<const float> pcm) {
    if(fixture::shifted_history_test&&impl_->historical&&!pcm.empty()&&pcm.front()>.4f) {
        if(!impl_->reported&&impl_->grid) {
            impl_->reported=true;
            impl_->grid({Mode::ft4,1300},pcm.front()>.7f?"CQ W9XYZ EN37":"CQ K1ABC FN42",0,true);
        }
        fixture::shifted_history_pcm+=pcm.size();
    }
    if(fixture::scripted_ft&&impl_->grid)
        impl_->grid({fixture::ordinary_ft?Mode::ft8:Mode::ft4,1200+100.*pcm.front()},"CQ K1ABC FN42",fixture::ft_start.load(),true);
    (impl_->historical?fixture::history_ft_pcm:fixture::live_ft_pcm)+=pcm.size();
    ++fixture::ft_pushes;
}
void FtxBrowser::reset() {}
FtxStatistics FtxBrowser::statistics() const {return {};}
}
namespace {
using namespace datapump::legacy;
using namespace std::chrono_literals;
using fixture::check;
template<class Predicate> void until(Predicate done) {
    const auto deadline=std::chrono::steady_clock::now()+5s;
    while(!done()) {
        if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error(std::string("Legacy monitor worker timeout during ")+fixture::stage);
        std::this_thread::sleep_for(1ms);
    }
}
void close(Monitor& monitor) {monitor.close();until([&]{return monitor.ready_to_close();});}
void satellite_corrected_boundaries() {
    fixture::reset();fixture::emit=false;fixture::scripted_ft=true;
    Monitor monitor;
    monitor.configure(true,1,false,Monitor::Scope::satellite);
    const auto observe=monitor.timed_observer([step=0](std::span<const float>,double,std::span<float> output) mutable {
        if(++step==2)return false;
        std::fill(output.begin(),output.end(),step==1?.25f:step==3?.5f:.9f);
        return true;
    });
    const auto origin=std::chrono::steady_clock::now();
    const auto utc=std::chrono::system_clock::now();
    const std::vector<float> pcm(400);
    observe({},sample_rate,origin);
    const auto segment=monitor.poll().segment;
    const auto send=[&](unsigned i){observe(pcm,sample_rate,origin+i*50ms);};
    send(1);monitor.poll();until([]{return fixture::ft_pushes==2;});
    const auto same=monitor.poll();
    check(same.detections.size()==1&&!same.detections.front().ft_corrected,
          "Corrected copy 25 Hz from raw duplicated an FT message");
    send(2);
    until([]{return fixture::ft_pushes==3&&fixture::fts==1;});
    send(3);until([]{return fixture::ft_pushes==5;});
    const auto separate=monitor.poll();
    check(separate.segment==segment&&separate.detections.size()==1&&separate.detections.front().ft_corrected&&
          separate.detections.front().config.carrier_hz==1250&&separate.detections.front().sample_end==40320+800&&
          separate.detections.front().ft_start_utc&&
          std::chrono::abs(*separate.detections.front().ft_start_utc-(utc+100ms))<30ms,
          "Correction gap lost a distinct carrier or the original sample position");
    send(4);until([]{return fixture::ft_pushes==7;});
    monitor.retune();
    check(monitor.poll().detections.empty(),"An old virtual-dial hit escaped after retuning");
    close(monitor);
}
void satellite_ft_timestamps() {
    fixture::reset();fixture::emit=false;fixture::scripted_ft=true;fixture::ft_start=-100;
    Monitor monitor;monitor.configure(true,1,false,Monitor::Scope::satellite);
    const auto observe=monitor.timed_observer();
    const auto origin=std::chrono::steady_clock::now()-1h;
    const auto utc=std::chrono::system_clock::now()-1h;
    observe({},sample_rate,origin);
    std::vector<float> block(400);
    const auto send=[&](int n,float level,auto timestamp) {
        std::fill(block.begin(),block.end(),level);
        observe(block,sample_rate,timestamp);
        if(n==1)monitor.poll(); // The application poll starts the DSP worker.
        until([&]{return fixture::ft_pushes==static_cast<unsigned>(n);});
        return monitor.poll();
    };
    auto early=send(1,0.f,origin+50ms);
    check(early.detections.size()==1&&!early.detections.front().ft_start_utc,
          "An FT start before capture was assigned a UTC time");
    fixture::ft_start=200;
    auto raw=send(2,.5f,origin+100ms);
    check(raw.detections.size()==1&&raw.detections.front().sample_end==40320+200&&
          raw.detections.front().ft_start_utc&&
          std::chrono::abs(*raw.detections.front().ft_start_utc-(utc+25ms))<30ms,
          "Raw FT start was not mapped to the first ramp sample");
    fixture::ft_start=600;
    auto jump=send(3,1.f,origin+2s);
    check(jump.detections.size()==1&&!jump.detections.front().ft_start_utc,
          "A capture clock jump retained a trusted UTC mapping");
    close(monitor);

    fixture::reset();fixture::emit=false;
    Monitor history;history.configure(true,1,false,Monitor::Scope::satellite);
    const auto receive=history.timed_observer();receive({},sample_rate,origin);
    receive(block,sample_rate,origin+50ms);
    history.poll();
    until([]{return fixture::ft_pushes==1;});
    fixture::scripted_ft=true;history.configure(true,1,true,Monitor::Scope::satellite);
    until([]{return fixture::history_ft_pcm>=400;});
    const auto replay=history.poll();
    check(replay.detections.size()==1&&replay.detections.front().config.historical_search&&
          replay.detections.front().ft_start_utc&&
          std::chrono::abs(*replay.detections.front().ft_start_utc-utc)<30ms,
          "Historical FT was dated at replay instead of capture");
    close(history);
}
void ordinary_ft_timestamps() {
    fixture::reset();fixture::emit=false;fixture::scripted_ft=true;fixture::ordinary_ft=true;
    Monitor monitor;monitor.configure(true,1,false);
    const auto observe=monitor.timed_observer();
    const auto origin=std::chrono::steady_clock::now()-1h;
    const auto utc=std::chrono::system_clock::now()-1h;
    observe({},sample_rate,origin);
    monitor.poll();
    std::vector<float> block(400);
    const auto send=[&](unsigned n,auto timestamp) {
        observe(block,sample_rate,timestamp);
        if(n==1)monitor.poll(); // Start the lazy DSP worker after admitting audio.
        until([&]{return fixture::ft_pushes>=n;});
        return monitor.poll();
    };
    fixture::ft_start=-100;
    const auto early=send(1,origin+50ms);
    check(early.detections.size()==1&&!early.detections.front().ft_start_utc,
          "Ordinary FT before capture was assigned a UTC start");
    fixture::ft_start=200;
    const auto live=send(2,origin+100ms);
    check(live.detections.size()==1&&live.detections.front().config.mode==Mode::ft8&&
          live.detections.front().sample_end==101120+200&&
          live.detections.front().ft_start_utc&&
          std::chrono::abs(*live.detections.front().ft_start_utc-(utc+25ms))<30ms,
          "Ordinary FT8 lost its original sample clock or message");
    fixture::ft_start=600;
    const auto jump=send(3,origin+2s);
    check(jump.detections.size()==1&&!jump.detections.front().ft_start_utc,
          "Ordinary FT retained a UTC reference across a clock jump");
    fixture::ft_start=1000;
    const auto later=send(4,origin+200ms);
    check(later.detections.size()==1&&!later.detections.front().ft_start_utc,
          "Ordinary FT restored a discontinuous UTC reference");
    close(monitor);
}
void satellite_shifted_history() {
    fixture::reset();fixture::emit=false;
    Monitor monitor;
    monitor.configure(true,1,false,Monitor::Scope::satellite);
    const auto origin=std::chrono::steady_clock::now()-1h;
    const auto utc=std::chrono::system_clock::now()-1h;
    auto input=monitor.timed_observer([step=0](std::span<const float>,double,std::span<float> output) mutable {
        ++step;
        if(step==2)return false; // Missing dial history must split the corrected replay.
        std::fill(output.begin(),output.end(),step==1?.75f:.6f);
        return true;
    });
    input({},sample_rate,origin);
    const auto segment=monitor.poll().segment;
    const std::vector<float> pcm(400,.1f);
    for(unsigned i=1;i<=3;++i) {
        input(pcm,sample_rate,origin+i*50ms);
        until([&]{return monitor.poll().sample_end==i*400;});
    }
    fixture::shifted_history_test=true;
    monitor.configure(true,1,true,Monitor::Scope::satellite,true);
    until([]{return fixture::shifted_history_pcm==800&&fixture::history_ft_pcm==2000;});
    const auto state=monitor.poll();
    check(state.segment==segment&&state.detections.size()==2&&fixture::history_gpu_starts==3,
          "Corrected history did not split at the missing dial or request GPU");
    const auto& a=state.detections[0];
    const auto& b=state.detections[1];
    check(a.ft_corrected&&b.ft_corrected&&a.config.historical_search&&b.config.historical_search&&
          a.ft_start_utc&&b.ft_start_utc&&std::chrono::abs(*a.ft_start_utc-utc)<30ms&&
          std::chrono::abs(*b.ft_start_utc-(utc+100ms))<30ms,
          "Corrected history did not retain its original capture coordinates");
    monitor.configure(true,1,true,Monitor::Scope::satellite,false);
    // Only the final corrected run remains open alongside raw history.
    until([]{return fixture::history_gpu_switches>=2;});
    monitor.retune();
    check(monitor.poll().detections.empty(),"Retuning retained a corrected history result");
    close(monitor);
}
void satellite_history_boundaries() {
    fixture::reset();fixture::emit=false;
    Monitor monitor;const auto observe=monitor.observer();
    constexpr auto scope=Monitor::Scope::satellite;
    monitor.configure(true,1,false,scope);
    observe({},sample_rate);
    const auto segment=monitor.poll().segment;
    const std::vector<float> block(sample_rate);
    for(unsigned i=0;i<61;++i) {
        observe(block,sample_rate);
        until([&]{return monitor.poll().sample_end==(i+1)*sample_rate;});
    }
    check(!fixture::history_ft_pcm,"Disabled history processed captured PCM");
    monitor.configure(true,1,true,scope,true);
    until([&]{return fixture::history_ft_pcm>=60*sample_rate;});
    check(fixture::history_ft_pcm==60*sample_rate&&fixture::live_ft_pcm==61*sample_rate&&
          fixture::gpu_switches==1&&monitor.poll().segment==segment,
          "History retention or GPU toggle interrupted live satellite decoding");
    monitor.configure(true,1,false,scope);
    until([&]{return fixture::fts==1;});
    monitor.discard_detections();
    monitor.configure(true,1,true,scope);
    observe(block,sample_rate);
    until([&]{return fixture::history_ft_pcm>=61*sample_rate;});
    check(fixture::history_ft_pcm==61*sample_rate&&monitor.poll().sample_end==62*sample_rate,
          "Clearing satellite history replayed stale PCM or reset the sample clock");
    monitor.retune();
    observe(block,sample_rate);
    until([&]{return fixture::history_ft_pcm>=62*sample_rate;});
    const auto fresh=monitor.poll();
    check(fixture::history_ft_pcm==62*sample_rate&&fresh.segment>segment&&fresh.sample_end==sample_rate,
          "Retune spliced two satellite tracks into one FT search");
    close(monitor);
}
void configured_without_audio_closes_immediately() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);monitor.poll();
    monitor.observer()({},8000);monitor.poll();monitor.close();
    check(monitor.ready_to_close(),"An idle configured monitor spawned work before receiving PCM");
    check(fixture::browsers==0&&fixture::fts==0,"Idle monitor created decoder state");
}
void lifecycle_and_drain() {
    fixture::reset();Monitor monitor;const auto observer=monitor.observer();std::vector<float> block(400,.1f);
    observer(block,8000);check(fixture::browsers==0&&monitor.poll().detections.empty(),"Disabled monitor started DSP or retained audio");
    monitor.configure(true,1,false);check(fixture::browsers==0,"Monitor allocated decoders before receiving audio");
    observer({},8000);const auto first_segment=monitor.poll().segment;
    const auto origin=std::chrono::steady_clock::now();
    monitor.timed_observer()(block,8000,origin+50ms);
    // A decoder callback may precede the bank finishing this block. Keep
    // incremental text while waiting for publication of the actual PCM.
    MonitorSnapshot state;
    std::vector<Detection> decoded;
    until([&] {
        state=monitor.poll();
        for(auto& event:state.detections)decoded.push_back(std::move(event));
        return state.active;
    });
    check(state.active&&state.recent_samples.size()==400&&state.recent_samples[0]==.1f,"Monitor lost or changed native-rate PCM");
    check(fixture::ft_pushes==1&&decoded.size()==1&&decoded[0].text=="DPF1.literal\n"&&decoded[0].config.carrier_hz==1234,"Monitor lost text framing or decoder configuration");
    check(state.sample_end==400&&decoded[0].sample_end==400,"Monitor sample coordinates do not share the capture origin");
    check(state.sample_origin==origin,"Monitor lost the microphone time of sample zero");
    check(state.segment==first_segment&&fixture::dsp_thread!=std::this_thread::get_id(),"Monitor decoded on capture caller or changed a continuous segment");
    check(monitor.poll().detections.empty(),"Polling replayed consumed text events");
    observer({},0);MonitorSnapshot ended;
    until([&]{ended=monitor.poll();return ended.segment>state.segment&&!ended.active;});
    check(ended.recent_samples.empty()&&ended.sample_end==0&&!ended.sample_origin,"Capture end retained live PCM state");
    monitor.configure(false,1,false);observer(block,8000);
    until([]{return fixture::browsers.load()==0&&fixture::fts.load()==0;});
    check(monitor.poll().detections.empty(),"Disabled monitor accepted input");
    monitor.configure(true,1,false);observer(block,8000);until([&]{monitor.poll();return fixture::ft_pushes.load()>=2;});
    close(monitor);check(fixture::browsers==0&&fixture::fts==0,"Closing left decoder owners alive");
}
void published_text_survives_gap() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);const auto observer=monitor.observer();
    std::vector<float> block(400);observer(block,8000);monitor.poll();until([]{return fixture::ft_pushes.load()>0;});
    observer({},0);
    const auto before_gap=monitor.poll();
    check(before_gap.detections.size()==1&&before_gap.detections.front().text=="DPF1.literal\n", "Capture change discarded previously decoded complete text before the UI could poll");
    MonitorSnapshot after_gap;
    until([&]{after_gap=monitor.poll();return after_gap.segment>before_gap.segment&&!after_gap.active;});
    check(after_gap.detections.empty(),"Old decoded text crossed into the new capture segment");
    close(monitor);
}
void clear_deliveries() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);const auto observer=monitor.observer();
    const std::vector<float> block(400,.1f);
    observer(block,8000);monitor.poll();
    until([]{return fixture::ft_pushes.load()==1;});
    // Leave one event pending across a change of input, plus one in the
    // current delivery. Clear both, with the new decoder still running.
    observer({},0);observer({},8000);observer(block,8000);
    until([]{return fixture::ft_pushes.load()==2;});
    monitor.discard_detections();
    const auto cleared=monitor.poll();
    check(cleared.detections.empty()&&monitor.poll().detections.empty(),"Clear replayed a pending decoder event");
    observer(block,8000);
    until([]{return fixture::ft_pushes.load()==3;});
    const auto resumed=monitor.poll();
    check(resumed.detections.size()==1&&resumed.segment==cleared.segment&&!resumed.loss,
          "Clear interrupted monitor reception or replayed a cleared segment");
    close(monitor);
}
void sos_delivery_boundaries() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);
    const auto observe=monitor.observer();
    const auto pcm=distress_pcm(sample_rate);
    const auto first=std::span(pcm).first(pcm.size()/2),last=std::span(pcm).last(pcm.size()/2);
    // Start a new physical segment between the long marks. A detector
    // retaining the first half across this boundary would see a complete call.
    observe(first,sample_rate);monitor.poll();
    until([&]{return monitor.poll().sample_end==first.size();});
    monitor.retune();monitor.sos_search(true);
    observe(last,sample_rate);observe({},0);
    until([&]{return fixture::samples==pcm.size()&&!fixture::browsers;});
    for(const auto& d:monitor.poll().detections)
        check(!d.sos,"SOS history joined marks across a retune");
    // Drain a complete call before polling. Turning search off must revoke
    // the queued SOS alone, retaining ordinary text from the same segment.
    observe(first,sample_rate);
    until([&]{return fixture::samples==pcm.size()+first.size();});
    observe(last,sample_rate);observe({},0);
    until([&]{return fixture::samples==2*pcm.size()&&!fixture::browsers;});
    monitor.sos_search(false);
    bool chat=false;
    for(const auto& d:monitor.poll().detections) {
        check(!d.sos,"Disabled SOS search delivered a pending result");
        chat|=d.text=="DPF1.literal\n";
    }
    check(chat,"Disabling SOS search discarded unrelated messages");
    close(monitor);
}
void clean_end_drains_admitted_pcm() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);const auto observer=monitor.observer();
    std::vector<float> block(400,.2f);observer({},8000);observer(block,8000);observer({},0);
    // Another capture can begin before the UI has ever polled the old one.
    observer({},8000);observer(block,8000);observer({},0);
    std::string text;std::uint64_t last_segment=0;
    until([&] {
        const auto state=monitor.poll();
        check(state.segment>=last_segment,"Clean capture handoff delivered text out of segment order");last_segment=state.segment;
        for(const auto& event:state.detections)text+=event.text;
        return fixture::samples.load()==800&&text=="DPF1.literal\nDPF1.literal\n"&&!state.active;
    });
    check(fixture::ft_pushes==2,"Clean end lost admitted PCM before lazy worker startup");
    close(monitor);
}
void resampled_audio() {
    fixture::reset();{std::lock_guard lock(fixture::mutex);fixture::emit=false;}
    Monitor monitor;monitor.configure(true,0,true);const auto observer=monitor.observer();
    std::vector<float> tone(16000);
    for(std::size_t i=0;i<tone.size();++i)tone[i]=static_cast<float>(.2*std::sin(2*std::numbers::pi*1000*i/16000.));
    observer({},16000);observer(tone,16000);monitor.poll();
    until([]{return fixture::samples.load()>7800;});
    const auto before=monitor.poll();check(before.recent_samples.size()<=4096&&before.audio_revision>1,"Resampled display history is unbounded or missing");
    {
        std::lock_guard lock(fixture::mutex);check(fixture::received.size()<=8000,"Resampler duplicated input duration");
        double sine=0,cosine=0;
        for(std::size_t i=100;i<fixture::received.size()-100;++i) {sine+=fixture::received[i]*std::sin(2*std::numbers::pi*1000*i/8000.);cosine+=fixture::received[i]*std::cos(2*std::numbers::pi*1000*i/8000.);}
        check(2*std::hypot(sine,cosine)/(fixture::received.size()-200)>.19,"Native-rate conversion lost the observed 1 kHz signal");
    }
    std::vector<float> native(400,.3f);observer(native,8000);until([&]{return monitor.poll().segment>before.segment;});
    close(monitor);
}
void broadcast_time(unsigned rate,std::size_t chunk,std::chrono::milliseconds delay) {
    using namespace std::chrono;
    using namespace wwv_fixture;
    fixture::reset();fixture::emit=false;
    const bool test_gap=rate==sample_rate;
    std::vector<Bits> frames;
    for(unsigned i=0;i<(test_gap?6:3);++i)frames.push_back(frame(26,352,6,30+i));
    auto pcm=audio(frames,Sound{.skip=58.5,.other_tones=true},rate);
    pcm.resize(pcm.size()+rate); // Drain detector lookahead before reading results.
    Monitor monitor;monitor.configure(true,1,false);
    monitor.retune(TimePreset::wwv);
    const auto send=monitor.capture_observer();
    const auto observe=[&](std::span<const float> block,unsigned hz,steady_clock::time_point end) {
        send(block,hz,end,{CaptureTiming::Source::provider,125000});
    };
    const auto epoch=steady_clock::now()-15min;
    constexpr std::int64_t calendar=1797575400000; // 2026-12-18 06:30 UTC
    const auto end_at=[&](std::size_t n) {
        return epoch+58500ms+duration_cast<steady_clock::duration>(duration<double>(double(n)/rate))+delay;
    };
    observe({},rate,end_at(0));
    std::size_t at=0;
    const auto converted=[&]{return std::uint64_t(at)*sample_rate/rate;};
    const auto feed=[&](std::size_t limit) {
        // Pace only by the queue bound. Seconds of synthetic input pass in
        // milliseconds, well separated from the artificial capture epoch.
        while(at<limit) {
            const auto n=std::min(chunk,limit-at);
            observe(std::span(pcm).subspan(at,n),rate,end_at(at+n));
            if(!at)monitor.poll();
            at+=n;
            until([&]{return fixture::samples.load()+sample_rate>=converted();});
        }
        until([&]{return fixture::samples.load()+256>=converted();});
    };
    feed(test_gap?rate*243/2:pcm.size());
    const auto first=monitor.poll();
    check(!first.loss,"Radio signal bank overran the monitor queue");
    unsigned fixes=0;
    for(const auto& event:first.time_log.entries())if(const auto* label=std::get_if<TimeOfDay>(&event.evidence)) {
        check(event.hz==100&&label->source==TimeSource::wwv&&label->seconds==6*3600+32*60+59,
              "Wrong time of day in display-only bank");
        ++fixes;
    }
    for(const auto& event:first.detections)
        check(!event.text.starts_with("WWV/WWVH"),"Clock data escaped into the text queue");
    check(first.time.has_value(),"No numeric reference in shared signal bank");
    check(first.time->timing.source==CaptureTiming::Source::provider&&
          first.time->timing.callback_lag_us==125000&&first.time_phase&&
          first.time_phase->timing.source==CaptureTiming::Source::provider&&
          first.time_phase->timing.callback_lag_us==125000,
          "Lost audio timestamp provenance for full or partial time");
    {
        const auto& fix=*first.time;
        check(fix.source==TimeSource::wwv&&fix.utc_ms==calendar+179000&&fix.live,
              "Wrong source, calendar or cadence in the shared signal bank");
        check(abs(fix.observed-(epoch+179s+delay))<=15ms,
              "UTC anchor changed with device rate, callback size or processing delay");
        ClockReview clock({[]{return calendar+370000-75;},[&]{return epoch+370s;},
                           [](std::int64_t){throw std::runtime_error("Clock write during preview");}});
        clock.receive(fix);clock.hold();
        check(std::abs(std::stoi(clock.preview())-(75-delay.count()))<=15,
              "Held correction did not account for elapsed time or capture bias");
    }
    check(fixes==1,"Lost or competing time references from a single WWV broadcast");
    if(test_gap) {
        // A fresh stream lacks the marker just before 06:33. No new pair
        // can be complete until 06:35:59. End it before fetching the result.
        observe({},rate,end_at(at));
        feed(pcm.size());
        observe({},0,end_at(at));
        const auto ended=monitor.poll();
        unsigned labels=0;
        check(!ended.time,"An old segment retained an actionable time after capture ended");
        for(const auto& event:ended.time_log.entries()) {
            if(const auto* label=std::get_if<TimeOfDay>(&event.evidence)) {
                check(label->source==TimeSource::wwv&&label->seconds==6*3600+35*60+59,
                      "Time before the gap corroborated a later frame");
                ++labels;
            }
        }
        check(ended.segment>first.segment&&ended.loss&&labels==1,
              "Capture gap lost the fresh time label or joined frames across a discontinuity");
    }
    close(monitor);
}
void broadcast_times() {
    broadcast_time(8000,1793,0ms);
    broadcast_time(44100,7339,120ms);
    broadcast_time(48000,22117,0ms);
}
void time_requires_preset() {
    fixture::reset();fixture::emit=false;
    Monitor monitor;monitor.configure(true,1,false);
    std::vector<float> pcm(2*sample_rate);
    for(std::size_t i=0;i<pcm.size();++i) {
        const double t=double(i)/sample_rate;
        pcm[i]=static_cast<float>((std::fmod(t,1.)<.2?.3:.09)*
                                  std::sin(2*std::numbers::pi*100*t));
    }
    for(const auto preset:{TimePreset::automatic,TimePreset::ambiguous_dcf,static_cast<TimePreset>(999),
                           TimePreset::wwv,TimePreset::automatic}) {
        monitor.retune(preset);
        const auto observe=monitor.observer();
        observe({},sample_rate);
        const auto segment=monitor.poll().capture_segment;
        observe(pcm,sample_rate);
        MonitorSnapshot state;
        bool time_evidence=false,progress=false;
        until([&]{
            state=monitor.poll();
            time_evidence|=state.time.has_value()||state.time_status.has_value()||
                           !state.time_log.entries().empty();
            progress|=state.time_status.has_value();
            return state.capture_segment==segment&&state.sample_end>=pcm.size();
        });
        const bool audio=std::ranges::any_of(state.recent_samples,[](float x){return std::abs(x)>1e-4f;});
        if(state.segment!=segment||state.loss||!audio||
           (preset==TimePreset::wwv?!progress:time_evidence))
            throw std::runtime_error("Unselected time decoder state: segment "+
                std::to_string(segment)+"/"+std::to_string(state.segment)+"/"+
                std::to_string(state.capture_segment)+" loss="+std::to_string(state.loss)+
                " evidence="+std::to_string(time_evidence)+" audio="+std::to_string(audio));
    }
    close(monitor);
}
void numeric_time_boundary() {
    using S=TimeSource;
    using P=TimePreset;
    using Clock=std::chrono::steady_clock;
    constexpr std::int64_t minute=1800000000000LL;
    constexpr auto end=Clock::time_point(180s);
    constexpr auto samples=std::uint64_t(180)*sample_rate;
    detail::TimeCapture capture{end,180.,samples,true};
    constexpr auto edge=std::uint64_t(120)*sample_rate;
    const auto accept=[&](P preset,S source,std::int64_t utc,std::uint64_t sample=std::uint64_t(120)*sample_rate) {
        return capture.accept(preset,source,utc,sample).has_value();
    };
    for(unsigned id=0;id<=static_cast<unsigned>(S::pcsk);++id) {
        const auto source=static_cast<S>(id);
        const auto utc=minute+(source==S::wwv?59000:0);
        check(!accept(P::automatic,source,utc)&&!accept(P::ambiguous_dcf,source,utc)&&
              !accept(static_cast<P>(999),source,utc),
              "Unselected time decoding admitted a numeric reference");
    }
    check(!detail::time_preset_enabled(P::automatic)&&!detail::time_preset_enabled(P::ambiguous_dcf)&&
          !detail::time_preset_enabled(static_cast<P>(999))&&detail::time_preset_enabled(P::wwv),
          "Time decoding was enabled without an explicit preset");
    for(const auto& [preset,source]:std::array{
        std::pair{P::wwv,S::wwv},std::pair{P::wwv_usb,S::wwv},
        std::pair{P::lf60,S::wwvb_am},std::pair{P::lf60,S::wwvb_pm},
        std::pair{P::lf60,S::msf},std::pair{P::lf60,S::jjy},std::pair{P::jjy,S::jjy},
        std::pair{P::mikes,S::mikes},std::pair{P::dcf,S::dcf_am},std::pair{P::dcf,S::dcf_pm},
        std::pair{P::bpc,S::bpc},std::pair{P::als,S::als},std::pair{P::rbu,S::rbu},
        std::pair{P::pcsk,S::pcsk}}) {
        const auto utc=minute+(source==S::wwv?59000:0);
        const auto fix=capture.accept(preset,source,utc,edge);
        check(fix&&fix->source==source&&fix->utc_ms==utc&&fix->observed==end-60s&&fix->live,
              "Valid time reference changed at the numeric boundary");
        check(!accept(preset,source,utc+1)&&!accept(preset,source,utc+1000)&&
              !accept(preset,source,std::numeric_limits<std::int64_t>::max())&&
              !accept(preset,source,std::numeric_limits<std::int64_t>::min())&&
              !accept(P::hla,source,utc)&&!accept(P::bpl,source,utc),
              "Time source accepted an impossible frame or a candidate-only preset");
    }
    for(unsigned id=static_cast<unsigned>(S::pcsk)+1;id<=255;++id)
        check(!accept(P::automatic,static_cast<S>(id),minute),"Unknown time source accepted");
    check(!accept(P::automatic,S::unknown,minute)&&!accept(P::ambiguous_dcf,S::dcf_am,minute)&&
          !accept(P::lf60,S::dcf_am,minute)&&!accept(P::jjy,S::wwvb_am,minute)&&
          !accept(P::automatic,S::mikes,minute)&&!accept(static_cast<P>(999),S::msf,minute),
          "Time source did not match the preset");
    check(accept(P::pcsk,S::pcsk,minute+3000)&&accept(P::bpc,S::bpc,minute+20000),
          "Valid sub-minute boundary rejected");
    check(!accept(P::lf60,S::msf,minute,samples+1)&&
          !accept(P::lf60,S::msf,minute,std::numeric_limits<std::uint64_t>::max()),
          "Unobserved sample position produced a time reference");
    capture.seconds=119.;
    check(!accept(P::lf60,S::msf,minute),"Time reference ahead of native capture accepted");
    capture.seconds=3721.;
    check(!accept(P::lf60,S::msf,minute),"Stale time reference accepted");
    capture.seconds=std::numeric_limits<double>::quiet_NaN();
    check(!accept(P::lf60,S::msf,minute),"Invalid input duration accepted");
    capture={Clock::time_point::min(),180.,samples,true};
    check(!accept(P::lf60,S::msf,minute),"Steady clock projection underflow");
    TimeLog log;
    for(unsigned i=0;i<10000;++i)log.push({1000,TimeOfDay{S::msf,i}});
    check(log.entries().size()==TimeLog::capacity&&
          std::get<TimeOfDay>(log.entries().front().evidence).seconds==10000-TimeLog::capacity&&
          std::get<TimeOfDay>(log.entries().back().evidence).seconds==9999,
          "Time diagnostics failed to retain only the newest bounded observations");
    log.clear();check(log.entries().empty(),"Clear left stale time diagnostics");
}
void gaps_and_bounds() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);const auto observer=monitor.observer();
    {std::lock_guard lock(fixture::mutex);fixture::hold=true;}
    std::vector<float> block(400,.1f);observer(block,8000);monitor.poll();
    until([]{std::lock_guard lock(fixture::mutex);return fixture::entered;});
    const auto before=monitor.poll().segment;
    const std::vector<float> oversized(Monitor::sample_queue_limit+1);
    observer(oversized,8000);
    const auto lost=monitor.poll();check(lost.segment>before&&lost.loss&&lost.status.find("overrun")!=std::string::npos,"Oversized capture block did not report a continuity gap");
    {std::lock_guard lock(fixture::mutex);fixture::hold=false;fixture::release=true;}fixture::changed.notify_all();
    until([]{return fixture::pushes.load()>0;});
    check(monitor.poll().detections.empty(),"A decode from a revoked capture segment escaped after overrun");
    observer(block,8000);until([]{return fixture::ft_pushes.load()>0;});
    const auto recovered=monitor.poll();
    check(recovered.detections.size()==1&&recovered.loss&&recovered.status.find("overrun")!=std::string::npos,"Monitor hid loss after resuming input");
    observer({},0);observer({},8000);
    until([&]{return !monitor.poll().loss;});
    observer(block,1);const auto unsupported=monitor.poll();check(!unsupported.active&&unsupported.status.find("rate unavailable")!=std::string::npos,"Unsupported input rate was silently decoded");
    close(monitor);
}
void in_stream_gap_latches_loss() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);const auto observer=monitor.observer();
    std::vector<float> block(400);observer({},8000);observer(block,8000);monitor.poll();
    until([]{return fixture::ft_pushes.load()>0;});monitor.poll();
    observer({},8000); // A repeated nonzero format while capture is open is loss.
    auto gap=monitor.poll();check(gap.loss&&gap.status.find("overrun")!=std::string::npos,"Real capture discontinuity cleared the loss warning");
    observer(block,8000);until([]{return fixture::ft_pushes.load()>1;});
    check(monitor.poll().loss,"A successful post-gap decode erased the loss warning");
    observer({},0);observer({},8000);
    until([&]{return !monitor.poll().loss;});
    close(monitor);
}
void producer_consumer_contention() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);const auto observer=monitor.observer();
    observer({},8000);const auto segment=monitor.poll().segment;
    constexpr std::size_t blocks=2000,block_size=32;
    std::atomic<bool> producer_done=false;
    std::jthread producer([&](std::stop_token stop) {
        std::vector<float> block(block_size,.125f);
        for(std::size_t i=0;i<blocks&&!stop.stop_requested();++i) {
            // Bound real outstanding work below both queue limits while the
            // producer, consumer and UI repeatedly race their metadata paths.
            while(i*block_size>fixture::samples.load()+16*block_size&&!stop.stop_requested())std::this_thread::yield();
            observer(block,8000);
        }
        producer_done=true;
    });
    std::size_t events=0;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!producer_done.load()||fixture::samples.load()!=blocks*block_size) {
        const auto state=monitor.poll();events+=state.detections.size();
        if(state.segment!=segment)throw std::runtime_error("Capture data lost during harmless producer/consumer contention");
        monitor.configure(true,1,false);
        if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error("Producer/consumer contention test timeout");
        std::this_thread::yield();
    }
    producer.join();events+=monitor.poll().detections.size();
    check(events==blocks&&fixture::ft_pushes==blocks,"Concurrent queue handoff lost or duplicated admitted blocks");
    close(monitor);
}
void result_overflow_and_failure() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);const auto observer=monitor.observer();
    {std::lock_guard lock(fixture::mutex);fixture::large=true;}
    std::vector<float> block(400,.1f);const auto before=monitor.poll().segment;observer(block,8000);
    until([&]{return monitor.poll().segment>before+1;});
    const auto overflow=monitor.poll();check(overflow.detections.empty()&&overflow.status.find("text backlog")!=std::string::npos,"Unbounded decoder output was retained");
    {std::lock_guard lock(fixture::mutex);fixture::large=false;fixture::fail=true;}
    observer(block,8000);until([&]{return monitor.poll().status.find("scripted decoder failure")!=std::string::npos;});
    const auto calls=fixture::pushes.load();observer(block,8000);monitor.poll();
    check(fixture::pushes.load()==calls,"Faulted monitor silently restarted without operator reconfiguration");
    close(monitor);
}
void close_during_decode() {
    fixture::reset();Monitor monitor;monitor.configure(true,1,false);const auto observer=monitor.observer();
    {std::lock_guard lock(fixture::mutex);fixture::hold=true;}
    std::vector<float> block(400);observer(block,8000);monitor.poll();
    until([]{std::lock_guard lock(fixture::mutex);return fixture::entered;});
    monitor.close();check(!monitor.ready_to_close(),"Closing acknowledged an executing decoder as finished");
    observer(block,8000);
    {std::lock_guard lock(fixture::mutex);fixture::hold=false;fixture::release=true;}fixture::changed.notify_all();
    until([&]{return monitor.ready_to_close();});
    check(monitor.poll().detections.empty(),"Closing published a result from cancelled work");
}
void weak_observer_lifetime() {
    datapump::audio::CaptureMonitor retained;
    {Monitor monitor;retained=monitor.observer();monitor.configure(true,1,false);close(monitor);}
    std::vector<float> block(400);retained(block,8000);retained({},0);
    check(fixture::browsers==0&&fixture::fts==0,"Expired capture observer retained decoders");
}
}
int main() {
    try {
        const auto run=[](const char* stage,auto test){fixture::stage=stage;test();};
        run("idle close",configured_without_audio_closes_immediately);
        run("lifecycle",lifecycle_and_drain);
        run("satellite FT history",satellite_history_boundaries);
        run("satellite corrected FT boundaries",satellite_corrected_boundaries);
        run("satellite FT timestamps",satellite_ft_timestamps);
        run("ordinary FT timestamps",ordinary_ft_timestamps);
        run("satellite corrected FT history",satellite_shifted_history);
        run("gap deliveries",published_text_survives_gap);
        run("clear deliveries",clear_deliveries);
        run("SOS history",[]{fixture::reset();historical_sos(sample_rate);});
        run("SOS boundaries",sos_delivery_boundaries);
        run("clean end drain",clean_end_drains_admitted_pcm);
        run("resampling",resampled_audio);
        run("time boundary",numeric_time_boundary);
        run("time preset gating",time_requires_preset);
        run("broadcast time",broadcast_times);
        run("input bounds",gaps_and_bounds);
        run("capture discontinuity",in_stream_gap_latches_loss);
        run("queue contention",producer_consumer_contention);
        run("result bounds",result_overflow_and_failure);
        run("close during decode",close_during_decode);
        run("observer lifetime",weak_observer_lifetime);
        std::cout<<"Legacy monitor ownership, queue, conversion and continuity checks passed\n";
    }
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}

#else
#include "legacy_practice_sos.hpp"
#include <map>
#include <random>
using namespace datapump::legacy;

void satellite_ft_correction() {
    using namespace std::chrono;
    // Real input at 3.1 kHz drifts down by 50 Hz/s. Translate the received
    // samples to a virtual 1.25 kHz dial on a second FT path only.
    const auto wave=ftx_baseband(Mode::ft4,"CQ K1ABC FN42");
    const auto phase=[](double carrier,double seconds) {
        return 2*std::numbers::pi*seconds*(carrier-25*seconds);
    };
    std::vector<float> pcm(10*sample_rate);
    constexpr std::size_t offset=2*sample_rate+5600;
    for(std::size_t n=0;n<wave.size();++n) {
        const auto angle=phase(3100,double(n)/sample_rate);
        pcm[offset+n]=.5f*std::imag(wave[n]*std::polar(1.f,float(angle)));
    }
    const auto origin=steady_clock::now()-1h;
    const auto expected=duration<double>((system_clock::now()-1h).time_since_epoch()).count();
    const auto producer=std::this_thread::get_id();
    std::atomic<bool> clock_ok=true;
    Monitor monitor;
    monitor.configure(true,1,false,Monitor::Scope::satellite);
    const auto observe=monitor.timed_observer([&,n=std::size_t{},anchor=0.](std::span<const float> input,
            double utc,std::span<float> output) mutable {
        if(!n)anchor=utc;
        if(std::abs(anchor-expected)>.1||std::abs(utc-anchor-double(n)/sample_rate)>1e-6||
           std::this_thread::get_id()==producer||input.size()!=output.size())clock_ok=false;
        if(n<2*sample_rate) {n+=input.size();return false;}
        for(std::size_t i=0;i<input.size();++i,++n) {
            const auto t=utc-anchor+(double(i)-offset)/sample_rate;
            output[i]=float(2*std::cos(phase(1850,t))*input[i]);
        }
        return true;
    });
    observe({},sample_rate,origin);
    const auto segment=monitor.poll().segment;
    unsigned hits=0;
    for(unsigned second=0;second<10;++second) {
        // Buffer delivery jitters after the initial captured timestamp.
        observe(std::span(pcm).subspan(second*sample_rate,sample_rate),sample_rate,
                origin+seconds(second+1)+(second%2?150ms:0ms));
        const auto deadline=steady_clock::now()+5s;
        for(;;) {
            const auto state=monitor.poll();
            if(state.loss||state.segment!=segment)throw std::runtime_error("Corrected FT capture lost continuity");
            for(const auto& hit:state.detections)if(is_ft(hit.config.mode)) {
                if(hit.config.mode!=Mode::ft4||!hit.ft_corrected||hit.config.historical_search||
                   !hit.standard_grid||hit.text!="CQ K1ABC FN42"||std::abs(hit.config.carrier_hz-1250)>12||
                   std::abs(double(hit.sample_end)-offset-wave.size())>500)
                    throw std::runtime_error("Incorrect corrected FT4 carrier, message or capture timestamp");
                ++hits;
            }
            if(state.sample_end==(second+1)*sample_rate)break;
            if(steady_clock::now()>deadline)throw std::runtime_error("FT correction monitor timed out");
            std::this_thread::sleep_for(1ms);
        }
    }
    if(hits!=1||!clock_ok)throw std::runtime_error("Failed to recover one drifting FT4 from the captured sample clock");
}

void satellite_ft_search() {
    using namespace std::chrono_literals;
    // Deliberately bury the second FT4 CQ 5 Hz from the first. Revisit
    // recorded PCM only after the whole FT8 transmission has finished.
    const auto wave=[](Mode mode,double hz,std::string text) {
        auto tx=detail::ftx_transmitter({mode,hz},std::move(text),{});
        std::vector<float> samples(15*sample_rate);
        samples.resize(tx->read(samples));
        return samples;
    };
    const auto loud=wave(Mode::ft4,1234.5,"CQ K1ABC FN42");
    const auto faint=wave(Mode::ft4,1239.5,"CQ W9XYZ EN37");
    const auto eight=wave(Mode::ft8,2291,"CQ K1ABC FN42");
    std::vector<float> pcm(24*sample_rate);
    constexpr std::size_t offset=5600;
    std::mt19937 random(1976);std::normal_distribution<float> noise(0,.02f);
    for(std::size_t n=0;n<loud.size();++n)pcm[offset+n]=loud[n]+.08f*faint[n]+noise(random);
    std::copy(eight.begin(),eight.end(),pcm.begin()+offset+8*sample_rate);
    Monitor monitor;
    monitor.configure(true,1,false,Monitor::Scope::satellite);
    const auto observe=monitor.timed_observer();
    const auto origin=std::chrono::steady_clock::now()-std::chrono::hours(1);
    const auto utc=std::chrono::system_clock::now()-std::chrono::hours(1);
    observe({},sample_rate,origin);
    const auto segment=monitor.poll().segment;
    unsigned live4=0,live8=0,recovered=0;
    const auto wait=[&](auto done) {
        const auto deadline=std::chrono::steady_clock::now()+10s;
        for(;;) {
            const auto state=monitor.poll();
            if(state.loss||state.segment!=segment)throw std::runtime_error("Satellite FT lost its input segment");
            for(const auto& hit:state.detections)if(is_ft(hit.config.mode)) {
                const bool ft8=hit.config.mode==Mode::ft8;
                const auto end=offset+(ft8?8*sample_rate+eight.size():loud.size());
                const auto start=offset+(ft8?8*sample_rate:0);
                const auto expected=utc+std::chrono::duration_cast<std::chrono::system_clock::duration>(
                    std::chrono::duration<double>(double(start)/sample_rate));
                if(!hit.standard_grid||std::abs(double(hit.sample_end)-end)>1500||
                   !hit.ft_start_utc||std::chrono::abs(*hit.ft_start_utc-expected)>std::chrono::milliseconds(120))
                    throw std::runtime_error("Satellite FT lost standard grid or original sample clock");
                if(hit.text=="CQ K1ABC FN42"&&!hit.config.historical_search)
                    ++(ft8?live8:live4);
                else if(hit.text=="CQ W9XYZ EN37"&&!ft8&&hit.config.historical_search)
                    ++recovered;
                else throw std::runtime_error("Unexpected live or duplicate retrospective FT result - "+hit.text);
            }
            if(done(state))return;
            if(std::chrono::steady_clock::now()>deadline)
                throw std::runtime_error("Satellite FT monitor timeout - "+state.ft_status);
            std::this_thread::sleep_for(1ms);
        }
    };
    for(std::size_t at=0;at<pcm.size();at+=sample_rate) {
        observe(std::span(pcm).subspan(at,sample_rate),sample_rate,
                origin+std::chrono::seconds(at/sample_rate+1));
        wait([&](const auto& state){return state.sample_end==at+sample_rate;});
    }
    if(live4!=1||live8!=1||recovered)throw std::runtime_error("Satellite live search missed FT4 or FT8");
    monitor.configure(true,1,true,Monitor::Scope::satellite);
    wait([](const auto& state){
        return state.ft_status.find(" deep")!=std::string::npos&&state.ft_status.find("pending")==std::string::npos;
    });
    if(live4!=1||live8!=1||recovered!=1)throw std::runtime_error("Satellite history failed to add exactly one weak CQ");
}

void practice_session(const std::vector<morse_fixture::PracticeCall>& calls,double hz,
                      double tolerance,bool historical) {
    using namespace std::chrono_literals;
    using Clock=std::chrono::steady_clock;
    std::vector<float> pcm;
    for(const auto& call:calls)pcm.insert(pcm.end(),call.pcm.begin(),call.pcm.end());
    Monitor monitor;
    monitor.configure(true,2,false);
    if(!historical)monitor.sos_search(true);
    const auto observe=monitor.observer();
    observe({},sample_rate);
    auto state=monitor.poll();
    const auto segment=state.segment;
    std::vector<SosMatch> hits;
    const auto collect=[&] {
        state=monitor.poll();
        if(state.loss||state.segment!=segment)throw std::runtime_error("Practice SOS lost capture continuity");
        for(const auto& d:state.detections)if(d.sos) {
            if(d.text!="SOS"||d.observation||state.time||d.config.mode!=Mode::morse||
               d.config.carrier_hz!=d.sos->carrier_hz||d.sample_end!=d.sos->sample_end)
                throw std::runtime_error("Practice SOS lost its classification");
            hits.push_back(*d.sos);
        }
    };
    for(std::size_t offset=0;offset<pcm.size();offset+=400) {
        const auto revision=state.audio_revision;
        observe(std::span(pcm).subspan(offset,std::min<std::size_t>(400,pcm.size()-offset)),sample_rate);
        const auto deadline=Clock::now()+5s;
        do {
            collect();
            if(state.audio_revision>revision)break;
            if(Clock::now()>deadline)throw std::runtime_error("Practice SOS capture timeout");
            std::this_thread::sleep_for(1ms);
        }while(true);
    }
    if(historical) {
        if(!hits.empty())throw std::runtime_error("Practice SOS search was enabled by default");
        monitor.sos_search(true);
    }
    const auto deadline=Clock::now()+5s;
    while(hits.size()<calls.size()&&Clock::now()<deadline) {
        collect();
        if(hits.size()<calls.size())std::this_thread::sleep_for(1ms);
    }
    monitor.close();
    while(!monitor.ready_to_close())std::this_thread::sleep_for(1ms);
    if(hits.size()!=calls.size())
        throw std::runtime_error("Expected "+std::to_string(calls.size())+" practice SOS alerts, got "+
                                 std::to_string(hits.size()));
    std::uint64_t base=0;
    for(std::size_t i=0;i<calls.size();++i) {
        if(std::abs(hits[i].carrier_hz-hz)>8||
           std::abs(double(hits[i].sample_begin)-(base+calls[i].begin))>tolerance||
           std::abs(double(hits[i].sample_end)-(base+calls[i].end))>tolerance)
            throw std::runtime_error("Misplaced practice SOS "+std::to_string(i+1));
        base+=calls[i].pcm.size();
    }
}

void practice_sos(morse_fixture::PracticeTiming timing,bool historical) {
    const double dot=1.2*sample_rate/(timing.wpm?timing.wpm:15);
    practice_session({morse_fixture::practice_sos(983.25,timing)},983.25,.6*dot,historical);
}

void consecutive_calls() {
    // A second instance receives only sidetone. One held dash, two
    // almost equal letter pauses, then a steady 320 ms button rhythm
    // with just one long hesitation. Reuse the carrier without a reset.
    const auto held=morse_fixture::held_dash(700.);
    const auto buttons=morse_fixture::practice_taps(700.,0,{140,163,255,111,168,234,173,135});
    const auto steady=morse_fixture::practice_taps(700.,0,{240,240,560,80,80,80,240,240});
    auto quieter=held;
    for(auto& sample:quieter.pcm)sample*=.15f;
    for(bool historical:{false,true})
        practice_session({held,buttons,steady,quieter},700.,.04*sample_rate,historical);
}

int main() {
    try {
        satellite_ft_correction();
        satellite_ft_search();
        historical_sos(16000);
        practice_sos({},false);
        practice_sos({.first=7,.second=7,.inner=2},true);
        practice_sos({.first=5,.second=5,.straight=true,.inner=1.75},false);
        practice_sos({.wpm=30,.first=1,.second=7},true);
        consecutive_calls();
        const Config first{Mode::bpsk31,737.25},second{Mode::bpsk125,2813.6};
        const std::string alpha="CQ monitor alpha 123\n",beta="CQ monitor beta 456\n";
        const auto make=[](Config config,const std::string& text) {
            std::vector<float> pcm,block(400);Transmitter tx(config,text);
            while(auto n=tx.read(block))pcm.insert(pcm.end(),block.begin(),block.begin()+static_cast<std::ptrdiff_t>(n));
            return pcm;
        };
        auto input=make(first,alpha);const auto other=make(second,beta);
        input.resize(std::max(input.size(),other.size())+sample_rate);
        for(std::size_t i=0;i<other.size();++i)input[i]+=.6f*other[i];
        Monitor monitor;monitor.configure(true,1,false);const auto observer=monitor.observer();observer({},sample_rate);
        std::map<Mode,std::string> text;auto state=monitor.poll();const auto segment=state.segment;
        for(std::size_t at=0;at<input.size();at+=400) {
            const auto revision=state.audio_revision;
            observer(std::span<const float>(input).subspan(at,std::min<std::size_t>(400,input.size()-at)),sample_rate);
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
            do {
                state=monitor.poll();
                if(state.segment!=segment)throw std::runtime_error("Native monitor lost continuity - "+state.status);
                for(const auto& detection:state.detections) {
                    if(detection.config.mode==first.mode||detection.config.mode==second.mode)text[detection.config.mode]+=detection.text;
                }
                if(state.audio_revision>revision)break;
                if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error("Native monitor block timeout - "+state.status);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }while(true);
        }
        monitor.close();while(!monitor.ready_to_close())std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if(text[first.mode]!=alpha||text[second.mode]!=beta)throw std::runtime_error("Native monitor lost or duplicated mixed-signal text");
        std::cout<<"Legacy monitor native mixed-signal integration passed\n";
    }catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
#endif
