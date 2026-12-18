#include "datapump/legacy/monitor.hpp"
#include "datapump/legacy/browser.hpp"
#include "datapump/legacy/ftx.hpp"
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <thread>

#ifndef DATAPUMP_LEGACY_MONITOR_NATIVE
// Decoder substitutes keep this test focused on the actual asynchronous
// monitor, ownership, rate conversion and continuity contract. Codec and
// simultaneous-signal correctness have their own sampled-audio tests.
namespace fixture {
std::mutex mutex;
std::condition_variable changed;
bool hold=false,entered=false,release=false,emit=true,large=false,fail=false;
std::atomic<unsigned> browsers=0,fts=0,pushes=0,ft_pushes=0;
std::atomic<std::size_t> samples=0;
std::thread::id dsp_thread;
std::vector<float> received;
const char* stage="initial";
void check(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
void reset() {
    std::lock_guard lock(mutex);hold=entered=release=large=fail=false;emit=true;
    pushes=ft_pushes=0;samples=0;received.clear();dsp_thread={};
}
}
namespace datapump::legacy {
struct SignalBrowser::Impl {Callback callback;};
SignalBrowser::SignalBrowser(unsigned,Callback callback):impl_(std::make_unique<Impl>(Impl{std::move(callback)})) {++fixture::browsers;}
SignalBrowser::~SignalBrowser() {--fixture::browsers;}
void SignalBrowser::push(std::span<const float> input) {
    {
        std::unique_lock lock(fixture::mutex);fixture::dsp_thread=std::this_thread::get_id();
        if(fixture::hold) {fixture::entered=true;fixture::changed.notify_all();fixture::changed.wait(lock,[]{return fixture::release;});}
        if(fixture::fail)throw std::runtime_error("scripted decoder failure");
        fixture::received.insert(fixture::received.end(),input.begin(),input.end());
        if(fixture::emit)impl_->callback({Mode::bpsk125,1234},fixture::large?std::string(Monitor::text_queue_limit+1,'x'):"DPF1.literal\n");
    }
    fixture::samples+=input.size();++fixture::pushes;
}
void SignalBrowser::flush() {}
void SignalBrowser::reset() {}
std::size_t SignalBrowser::track_count() const {return 1;}
bool SignalBrowser::overloaded() const {return false;}
struct FtxBrowser::Impl {Callback callback;};
FtxBrowser::FtxBrowser(bool,Callback callback):impl_(std::make_unique<Impl>(Impl{std::move(callback)})) {++fixture::fts;}
FtxBrowser::~FtxBrowser() {--fixture::fts;}
void FtxBrowser::push(std::span<const float>) {++fixture::ft_pushes;}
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
    observer(block,8000);monitor.poll();until([]{return fixture::ft_pushes.load()==1;});
    const auto state=monitor.poll();
    check(state.active&&state.recent_samples.size()==400&&state.recent_samples[0]==.1f,"Monitor lost or changed native-rate PCM");
    check(state.detections.size()==1&&state.detections[0].text=="DPF1.literal\n"&&state.detections[0].config.carrier_hz==1234,"Monitor lost text framing or decoder configuration");
    check(state.segment==first_segment&&fixture::dsp_thread!=std::this_thread::get_id(),"Monitor decoded on capture caller or changed a continuous segment");
    check(monitor.poll().detections.empty(),"Polling replayed consumed text events");
    observer({},0);MonitorSnapshot ended;
    until([&]{ended=monitor.poll();return ended.segment>state.segment&&!ended.active;});
    check(ended.recent_samples.empty(),"Capture end retained live PCM state");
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
        run("gap deliveries",published_text_survives_gap);
        run("clean end drain",clean_end_drains_admitted_pcm);
        run("resampling",resampled_audio);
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
#include <map>
using namespace datapump::legacy;
int main() {
    try {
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
