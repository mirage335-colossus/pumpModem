#include "datapump/satellite/monitor.hpp"
#include "dial_history.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <limits>
#include <mutex>
#include <utility>
#if !defined(__EMSCRIPTEN__) && !defined(DATAPUMP_EXECUTION_FIBERS)
#include <thread>
#define DATAPUMP_SATELLITE_THREADS
#endif

namespace datapump::satellite {
#ifdef DATAPUMP_SATELLITE_THREADS
namespace {
using Steady = std::chrono::steady_clock;
double utc_now() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
bool valid(RigPlan p) {
    const auto hz=[](double f){return std::isfinite(f)&&f>=1000&&f<=100000000000.;};
    return hz(p.rx_dial_hz)&&(p.receive_only||hz(p.tx_dial_hz));
}
bool same(RigPlan a,RigPlan b) {
    return std::round(a.rx_dial_hz)==std::round(b.rx_dial_hz)&&
        a.receive_only==b.receive_only&&(a.receive_only||
        (std::round(a.tx_dial_hz)==std::round(b.tx_dial_hz)&&a.tx_lsb==b.tx_lsb&&a.tx_power_watts==b.tx_power_watts));
}
// Small tuning corrections within a receive window do not discard a partially
// accumulated FT frame. A change of window starts a new observation.
bool same_window(RigPlan a,RigPlan b) {
    return a.receive_only==b.receive_only&&std::abs(a.rx_dial_hz-b.rx_dial_hz)<1000.;
}
constexpr std::size_t block_samples=4096, block_count=64, max_results=128;
struct Block {
    std::array<float,block_samples> samples{};
    std::size_t size=0;
    std::uint32_t rate=0;
    double end_utc=0;
    std::uint64_t generation=0;
};
using detail::Dial;
struct SpectrumSnapshot {
    std::uint64_t display_epoch;
    std::vector<SpectrumRow> rows;
};
}

struct Monitor::Impl {
    mutable std::mutex mutex;
    // Serial handoff waits with mutex unlocked. A concurrent tune must not
    // withdraw that stop request while the worker still owns the port.
    std::mutex control;
    std::condition_variable wake;
    std::atomic<bool> dropped{false};
    bool closing=false, requested=false, automatic=false, ready=false, radio_busy=false, transmitting=false;
    bool detector_failed=false, radio_failed=false, radio_owned=false, restore_on_stop=true;
    std::size_t mode=0;
    RigPlan desired{}, applied{};
    double slope=0, dial_slope=0;
    std::uint64_t generation=0, display_epoch=0, request=0, window=0, verify_request=0, verify_done=0;
    std::array<Block,block_count> queue{};
    std::size_t head=0, count=0;
    std::deque<Dial> dials;
    std::vector<Reception> results;
    std::shared_ptr<const SpectrumSnapshot> spectrum_snapshot;
    double listen_after=0;
    std::string device;
    std::string state="Satellite listening is off";
    std::thread dsp, radio;
    std::function<std::unique_ptr<CivTransport>()> transport_factory;

    explicit Impl(std::function<std::unique_ptr<CivTransport>()> factory={}) : transport_factory(std::move(factory)) {
        dsp=std::thread([this]{dsp_loop();});
        try {radio=std::thread([this]{radio_loop();});}
        catch(...) {
            {std::lock_guard lock(mutex);closing=true;}
            wake.notify_all();
            dsp.join();
            throw;
        }
    }
    ~Impl() {
        {std::lock_guard lock(mutex);closing=true;}
        wake.notify_all();
        if(dsp.joinable())dsp.join();
        if(radio.joinable())radio.join();
    }
    void clear_audio(bool keep_display=false) {
        ++generation;
        if(!keep_display)++display_epoch;
        head=count=0;
        results.clear();
    }
    void boundary(bool keep_display=false) {
        ++window;
        clear_audio(keep_display);
        dials.clear();
        ready=false;
        listen_after=0;
    }
    void accept(RigPlan p,bool controlled,double rate) {
        const double now=utc_now();
        double virtual_hz=p.rx_dial_hz;
        if(!dials.empty()) {
            virtual_hz=virtual_at(dials.back(),now);
            // A clock step, stale trajectory or very large correction cannot
            // be safely represented in the existing audio window.
            if(now<dials.back().utc||std::abs(virtual_hz-p.rx_dial_hz)>1500.) {
                clear_audio(now>=dials.back().utc);dials.clear();virtual_hz=p.rx_dial_hz;
                listen_after=now+(controlled?0.35:0.);
            }
        }
        if(!ready)listen_after=now+(controlled?0.35:0.);
        applied=p;
        ready=true;
        if(dials.empty()||dials.back().hz!=p.rx_dial_hz||dials.back().virtual_rate!=rate) {
            dials.push_back({now,p.rx_dial_hz,virtual_hz,rate});
            while(dials.size()>4096||(!dials.empty()&&dials.front().utc<now-180.))
                dials.pop_front();
        }
        state=controlled?"IC-7100 USB · CI-V acknowledged":"Listening with the operator's dial";
    }
    void radio_loop() noexcept {
        try {
            std::unique_ptr<Rig> rig;
            std::string open_device;
            auto next_check=Steady::time_point::max();
            std::unique_lock lock(mutex);
            while(!closing) {
                if(rig&&(!requested||!automatic||device!=open_device)) {
                    const bool restore=requested||restore_on_stop;
                    lock.unlock();
                    const auto error=rig->release(restore);
                    rig.reset();
                    lock.lock();
                    radio_owned=false;
                    if(!requested&&!error.empty())state="Satellite listening is off · "+error;
                    wake.notify_all();
                }
                if(closing)break;
                if(!requested||!automatic||detector_failed) {
                    wake.wait(lock,[&]{return closing||
                        (requested&&automatic&&!detector_failed)||
                        (rig&&(!requested||!automatic||device!=open_device));});
                    continue;
                }
                if(rig&&device!=open_device)continue;
                const auto verification=verify_request;
                const bool arming=verification>verify_done;
                const bool unchanged=rig&&ready&&same(desired,applied);
                if(unchanged&&!arming&&Steady::now()<next_check) {
                    wake.wait_until(lock,next_check,[&]{return closing||!requested||!automatic||
                        detector_failed||device!=open_device||!ready||verify_request>verify_done||!same(desired,applied);});
                    continue;
                }
                // Even a stationary GEO dial needs periodic readback. A
                // silent serial failure or front-panel change invalidates
                // audio association until the radio is reconciled.
                // Rig performs periodic dial readback on its own timer.
                // Checking split TX power requires exchanging VFOs. Reserve
                // this interruption for setup, changes, arming and handoff.
                open_device=device;
                const auto plan=desired;
                const auto rate=dial_slope;
                const auto this_window=window;
                const auto keyed=transmitting;
                radio_owned=true;radio_busy=true;
                lock.unlock();
                if(!rig)rig=transport_factory?std::make_unique<Rig>(transport_factory()):std::make_unique<Rig>(open_device);
                auto error=rig->tune(plan,arming,keyed);
                lock.lock();
                radio_busy=false;
                if(arming) {
                    verify_done=verification;
                    // Fresh verification and the TX latch share this mutex.
                    // No later power transaction may intervene before output.
                    if(error.empty()&&requested&&automatic&&!detector_failed&&!radio_failed&&!closing&&window==this_window)
                        transmitting=true;
                }
                wake.notify_all();
                if(closing)break;
                if(!requested||!automatic||window!=this_window)continue;
                if(error.empty()) {
                    next_check=Steady::now()+std::chrono::seconds(5);
                    if(!ready||!same(plan,applied))accept(plan,true,rate);
                }
                else {
                    if(ready) {
                        clear_audio();
                        dials.clear();
                    }
                    ready=false;
                    state="Radio control failed: "+error;
                    // Do not retry an unavailable controller in a tight loop.
                    const auto before=window;
                    wake.wait_for(lock,std::chrono::seconds(2),[&]{
                        return closing||!requested||!automatic||window!=before;
                    });
                }
            }
        } catch(const std::exception& e) {
            std::lock_guard lock(mutex);
            radio_failed=true;ready=false;clear_audio();state=std::string("Radio worker stopped: ")+e.what();
            wake.notify_all();
        } catch(...) {
            std::lock_guard lock(mutex);
            radio_failed=true;ready=false;clear_audio();state="Radio worker stopped";
            wake.notify_all();
        }
    }
    void dsp_loop() noexcept {
        try {
            Detector detector;
            std::uint64_t previous_generation=std::numeric_limits<std::uint64_t>::max();
            std::uint64_t previous_epoch=0;
            std::uint32_t previous_rate=0;
            double next_utc=0;
            // Owned exclusively by the DSP worker. Capture never copies rows.
            std::vector<SpectrumRow> history;
            history.reserve(spectrum_history_rows);
            Block block;
            for(;;) {
                std::unique_lock lock(mutex);
                wake.wait(lock,[&]{return closing||count;});
                if(closing)break;
                block=queue[head];
                head=(head+1)%block_count;
                --count;
                const auto current_mode=mode;
                const auto current_slope=slope;
                const auto current_epoch=display_epoch;
                double first=block.end_utc-static_cast<double>(block.size)/block.rate;
                const bool retune=previous_generation!=block.generation&&
                    previous_epoch==current_epoch&&previous_rate==block.rate;
                const bool gap=previous_generation!=block.generation||previous_rate!=block.rate||
                    std::abs(first-next_utc)>0.25;
                // A clock discontinuity can occur without a generation change.
                std::shared_ptr<const SpectrumSnapshot> stale;
                if(gap&&!retune)
                    stale.swap(spectrum_snapshot);
                if(!gap)first=next_utc;
                // Copy only the dial changes that intersect this capture block.
                std::vector<Dial> pieces;
                auto start=std::find_if(dials.rbegin(),dials.rend(),[&](const Dial& d){return d.utc<=first;});
                if(start!=dials.rend()) {
                    pieces.push_back(*start);
                    for(auto it=start.base();it!=dials.end()&&it->utc<first+double(block.size)/block.rate;++it)
                        pieces.push_back(*it);
                }
                lock.unlock();
                stale.reset();
                if(dropped.load(std::memory_order_acquire))continue;
                if(gap) {
                    detector.reset();
                    if(!retune)history.clear();
                    else if(!history.empty()) {
                        SpectrumRow marker;
                        marker.fill(160);
                        if(history.back()!=marker)history.push_back(marker);
                    }
                }
                next_utc=first+static_cast<double>(block.size)/block.rate;
                previous_generation=block.generation;
                previous_epoch=current_epoch;
                previous_rate=block.rate;
                // A block straddling a retune has no valid starting dial.
                // Drop its audio, retaining the last complete display.
                if(pieces.empty()) {detector.reset();continue;}
                std::vector<Detection> events;
                bool reset_spectrum=false;
                std::size_t offset=0;
                for(std::size_t i=0;i<pieces.size()&&offset<block.size;++i) {
                    const auto& d=pieces[i];
                    std::size_t end=block.size;
                    if(i+1<pieces.size())
                        end=std::min(block.size,static_cast<std::size_t>(std::max(0.,std::ceil((pieces[i+1].utc-first)*block.rate))));
                    if(end<=offset)continue;
                    const double at=first+double(offset)/block.rate;
                    const double shift=d.hz-virtual_at(d,at);
                    if(std::abs(shift)>1500.) {detector.reset();history.clear();reset_spectrum=true;offset=end;continue;}
                    auto found=detector.push({block.samples.data()+offset,end-offset},
                        static_cast<int>(block.rate),at,current_slope,shift,-d.virtual_rate);
                    events.insert(events.end(),found.begin(),found.end());
                    offset=end;
                }
                auto rows=detector.take_spectrum();
                std::shared_ptr<const SpectrumSnapshot> snapshot;
                if(!rows.empty()) {
                    const auto total=history.size()+rows.size();
                    if(total>spectrum_history_rows)
                        history.erase(history.begin(),history.begin()+static_cast<std::ptrdiff_t>(total-spectrum_history_rows));
                    history.insert(history.end(),rows.begin(),rows.end());
                    snapshot=std::make_shared<SpectrumSnapshot>(SpectrumSnapshot{current_epoch,history});
                }
                lock.lock();
                if(!ready||block.generation!=generation||dropped.load(std::memory_order_acquire)) {
                    lock.unlock();continue;
                }
                if(snapshot)snapshot.swap(spectrum_snapshot);
                else if(reset_spectrum)stale.swap(spectrum_snapshot);
                for(const auto& event:events) {
                    if(!std::isfinite(event.utc)||event.utc<listen_after||!std::isfinite(event.audio_hz))continue;
                    auto mapped=detail::associate(dials,current_mode,event,next_utc,automatic);
                    if(!mapped)continue;
                    if(results.size()==max_results)results.erase(results.begin());
                    results.push_back(std::move(*mapped));
                }
                lock.unlock(); // Release the previous snapshot outside the capture lock.
            }
        } catch(const std::exception& e) {
            std::lock_guard lock(mutex);
            detector_failed=true;ready=false;clear_audio();state=std::string("Passive detector stopped: ")+e.what();
        } catch(...) {
            std::lock_guard lock(mutex);
            detector_failed=true;ready=false;clear_audio();state="Passive detector stopped";
        }
    }
};

Monitor::Monitor():impl_(std::make_unique<Impl>()) {}
Monitor::Monitor(std::function<std::unique_ptr<CivTransport>()> factory):impl_(std::make_unique<Impl>(std::move(factory))) {}
Monitor::~Monitor()=default;
void Monitor::tune(std::size_t mode,RigPlan p,double slope,bool automatic,double dial_slope,const std::string& device) {
    auto& s=*impl_;
    std::lock_guard control(s.control);
    std::lock_guard lock(s.mutex);
    if(s.detector_failed||(automatic&&s.radio_failed))return;
    if(!valid(p)||!std::isfinite(slope)||std::abs(slope)>1000.||
       !std::isfinite(dial_slope)||std::abs(dial_slope)>2000.) {
        s.requested=false;s.boundary();s.state="Invalid satellite tuning plan";
        s.wake.notify_all();return;
    }
    const bool new_window=device!=s.device||!s.requested||mode!=s.mode||automatic!=s.automatic||
        std::abs(slope-s.slope)>0.01||!same_window(p,s.desired);
    if(new_window)s.boundary(s.requested&&device==s.device&&automatic==s.automatic);
    const bool changed=new_window||!same(p,s.desired);
    s.restore_on_stop=true;
    s.device=device;s.requested=true;s.mode=mode;s.automatic=automatic;s.desired=p;s.slope=slope;s.dial_slope=dial_slope;
    if(changed)++s.request;
    if(!automatic&&(!s.ready||!same(p,s.applied)||s.dials.empty()||s.dials.back().virtual_rate!=dial_slope))
        s.accept(p,false,dial_slope);
    else if(automatic&&s.ready&&same(p,s.applied)&&!s.dials.empty()&&s.dials.back().virtual_rate!=dial_slope)
        s.accept(p,true,dial_slope);
    else if(automatic&&!s.ready&&new_window)s.state="Waiting for IC-7100 CI-V";
    s.wake.notify_all();
}
void Monitor::stop(bool restore_radio) {
    auto& s=*impl_;
    std::lock_guard control(s.control);
    std::unique_lock lock(s.mutex);
    s.restore_on_stop=restore_radio;
    s.requested=false;s.transmitting=false;++s.request;s.boundary();
    s.state="Satellite listening is off";
    s.wake.notify_all();
    // The GUI can give control back to another page as soon as we return.
    // The serial worker owns all in-flight exchanges and the bounded restore.
    s.wake.wait(lock,[&]{return !s.radio_owned||s.radio_failed||s.closing;});
}
bool Monitor::begin_transmit(std::size_t mode,double watts) {
    auto& s=*impl_;
    std::lock_guard control(s.control);
    std::unique_lock lock(s.mutex);
    if(s.transmitting||!std::isfinite(watts)||watts<=0||!s.requested||!s.automatic||
       s.radio_failed||s.detector_failed||s.closing||s.mode!=mode||s.desired.receive_only||
       !s.desired.tx_power_watts||*s.desired.tx_power_watts>watts)return false;
    const auto ticket=++s.verify_request;
    s.wake.notify_all();
    s.wake.wait(lock,[&]{return s.verify_done>=ticket||s.radio_failed||s.detector_failed||s.closing;});
    const bool verified=s.transmitting&&std::isfinite(watts)&&watts>0&&s.requested&&s.automatic&&s.ready&&
        !s.radio_failed&&!s.detector_failed&&s.mode==mode&&!s.applied.receive_only&&
        s.applied.tx_power_watts&&same(s.desired,s.applied)&&*s.applied.tx_power_watts<=watts;
    if(!verified)s.transmitting=false;
    return verified;
}
void Monitor::transmitting(bool active) {
    auto& s=*impl_;
    std::lock_guard control(s.control);
    std::unique_lock lock(s.mutex);
    s.transmitting=active;
    // Stop a pre-TX configuration exchange before allowing physical output.
    s.wake.notify_all();
    s.wake.wait(lock,[&]{return !s.radio_busy||s.radio_failed||s.closing;});
}
bool Monitor::power_ready(std::size_t mode,double watts) const {
    const auto& s=*impl_;
    std::lock_guard lock(s.mutex);
    return std::isfinite(watts)&&watts>0&&s.requested&&s.automatic&&s.ready&&
        !s.radio_busy&&!s.radio_failed&&!s.detector_failed&&s.mode==mode&&
        !s.applied.receive_only&&s.applied.tx_power_watts&&same(s.desired,s.applied)&&
        *s.applied.tx_power_watts<=watts;
}
void Monitor::audio(std::span<const float> samples,std::uint32_t rate) noexcept {
    auto& s=*impl_;
    std::unique_lock lock(s.mutex,std::try_to_lock);
    if(!lock.owns_lock()) {s.dropped.store(true,std::memory_order_release);return;}
    if(samples.empty()||rate<8000||rate>192000) {
        s.clear_audio();s.dropped.store(false,std::memory_order_release);return;
    }
    if(!s.requested||!s.ready||s.closing)return;
    const auto blocks=(samples.size()+block_samples-1)/block_samples;
    if(s.dropped.exchange(false,std::memory_order_acq_rel)||blocks>block_count-s.count) {
        s.clear_audio();
        if(blocks>block_count)return;
    }
    const double end=utc_now();
    for(std::size_t i=0;i<blocks;++i) {
        auto& block=s.queue[(s.head+s.count)%block_count];
        const auto offset=i*block_samples;
        block.size=std::min(block_samples,samples.size()-offset);
        std::copy_n(samples.data()+offset,block.size,block.samples.data());
        block.rate=rate;block.generation=s.generation;
        block.end_utc=end-static_cast<double>(samples.size()-offset-block.size)/rate;
        ++s.count;
    }
    s.wake.notify_all();
}
std::vector<Reception> Monitor::take() {
    std::lock_guard lock(impl_->mutex);
    std::vector<Reception> result;
    result.swap(impl_->results);
    return result;
}
std::vector<SpectrumRow> Monitor::spectrum() const {
    std::shared_ptr<const SpectrumSnapshot> snapshot;
    {
        std::lock_guard lock(impl_->mutex);
        if(!impl_->dropped.load(std::memory_order_acquire)&&impl_->spectrum_snapshot&&
           impl_->spectrum_snapshot->display_epoch==impl_->display_epoch)
            snapshot=impl_->spectrum_snapshot;
    }
    return snapshot?snapshot->rows:std::vector<SpectrumRow>{};
}
std::string Monitor::status() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->state;
}
#else
struct Monitor::Impl {};
Monitor::Monitor():impl_(std::make_unique<Impl>()) {}
Monitor::Monitor(std::function<std::unique_ptr<CivTransport>()>):Monitor() {}
Monitor::~Monitor()=default;
void Monitor::tune(std::size_t,RigPlan,double,bool,double,const std::string&) {}
void Monitor::stop(bool) {}
bool Monitor::begin_transmit(std::size_t,double) {return false;}
void Monitor::transmitting(bool) {}
bool Monitor::power_ready(std::size_t,double) const {return false;}
void Monitor::audio(std::span<const float>,std::uint32_t) noexcept {}
std::vector<Reception> Monitor::take() {return {};}
std::vector<SpectrumRow> Monitor::spectrum() const {return {};}
std::string Monitor::status() const {return "Live satellite listening is unavailable in this build";}
#endif
}
