#include "datapump/legacy/session.hpp"
#include "datapump/legacy/ftx.hpp"
#include "datapump/audio.hpp"
#include "legacy_if_projection.hpp"
#include "../src/legacy/satellite_if_capture.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <condition_variable>
#include <iostream>
#include <iterator>
#include <mutex>
#include <numbers>
#include <ranges>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

// End-to-end regression for the Legacy IC-7100 wide-IF route. The audio stub
// publishes the same 48 kHz real IF contract as the USB capture backend; the
// production Session performs IF channelization, then the satellite Monitor
// runs its ordinary FT4/FT8 decoders on the aligned 8 kHz channels.
namespace fixture {
std::mutex mutex;
std::vector<float> input;
std::atomic<bool> narrow{false};
std::atomic<unsigned> captures{0};
std::atomic<unsigned> consumed_blocks{0};
}

namespace datapump::audio {
void playback(std::uint32_t,const std::string&,const PlaybackCallback&,
              std::stop_token,StreamFormatCallback,ChannelMode,Options) {
    throw std::runtime_error("Unexpected playback in receive-only Legacy IF test");
}
void capture(std::uint32_t rate,const std::string&,const CaptureCallback& consume,
             std::stop_token stop,StreamFormatCallback format) {
    ++fixture::captures;
    struct Release {~Release(){--fixture::captures;}} release;
    const auto passband=fixture::narrow.load()?3900.0:22000.0;
    if(format)format({rate,rate,passband,2400});
    std::vector<float> block(2400);
    std::size_t position=0;
    for(;;) {
        if(stop.stop_requested())return;
        {
            std::lock_guard lock(fixture::mutex);
            if(position<fixture::input.size()) {
                const auto count=std::min(block.size(),fixture::input.size()-position);
                std::copy_n(fixture::input.begin()+static_cast<std::ptrdiff_t>(position),count,block.begin());
                std::fill(block.begin()+static_cast<std::ptrdiff_t>(count),block.end(),0.f);
                position+=count;
            } else std::fill(block.begin(),block.end(),0.f);
        }
        ++fixture::consumed_blocks;
        if(!consume(block))return;
        // Exercise the actual bounded real-time capture queue, not a batch
        // injection that would turn a normal stream into an input overrun.
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}
void capture(std::uint32_t rate,const std::string& device,const CaptureCallback& consume,
             std::stop_token stop,StreamFormatCallback format,Options) {
    capture(rate,device,consume,stop,std::move(format));
}
}

namespace {
using namespace std::chrono_literals;
using namespace datapump::legacy;

void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}

void capture_boundaries() {
    using Clock=std::chrono::steady_clock;
    using Segment=datapump::audio::TuningSegment;
    Settings settings;
    settings.if_offsets={0,-3000,3000};
    bool valid=true;
    std::uint64_t generation=1;
    settings.satellite_if=[&](double utc)->std::optional<Segment> {
        if(!valid)return {};
        return Segment{-2200.,0.,utc+1.,generation,0,true,{}};
    };
    detail::SatelliteIfCapture capture(settings);
    std::vector<float> block(2400);
    const auto origin=Clock::now();
    unsigned gaps=0;
    const auto push=[&](auto elapsed,unsigned expected_gaps) {
        const auto end=origin+elapsed;
        unsigned deliveries=0;
        const auto deliver=[&](std::span<const float> primary,std::span<const Monitor::IfSlice> adjacent,
                               Clock::time_point dated,CaptureTiming) {
            ++deliveries;
            check(gaps==expected_gaps,"Legacy IF delivered across a discontinuity before signaling the gap");
            check(primary.size()==400&&adjacent.size()==2&&
                  adjacent[0].offset_hz==-3000&&adjacent[1].offset_hz==3000&&
                  adjacent[0].pcm.size()==primary.size()&&adjacent[1].pcm.size()==primary.size(),
                  "Legacy IF adjacent channels lost their common 8 kHz clock");
            check(std::chrono::abs(dated-(end-5ms))<1us,
                  "Legacy IF timestamp lost the 240-frame FIR delay");
            if(block.back()==0.f) {
                const auto silent=[](float v){return v==0.f;};
                check(std::ranges::all_of(primary,silent)&&std::ranges::all_of(adjacent[0].pcm,silent)&&
                      std::ranges::all_of(adjacent[1].pcm,silent),"Legacy IF leaked filter state across a gap");
            }
            return true;
        };
        check(capture.push(block,end,{CaptureTiming::Source::provider},deliver,[&]{++gaps;}),
              "Legacy IF capture stopped unexpectedly");
        check(gaps==expected_gaps&&deliveries==unsigned(valid),
              "Legacy IF dropped a dated channel block or delivered unowned samples");
    };
    push(50ms,0);
    block.back()=1.f;
    push(100ms,0);
    block.back()=0.f;
    push(250ms,1); // 100 ms of missing ADC input
    block.back()=1.f;
    push(300ms,1);
    ++generation;
    block.back()=0.f;
    push(350ms,2);
    valid=false;
    push(400ms,3);
    push(450ms,3);
    valid=true;
    push(500ms,3);
}

std::vector<float> make_if(Mode mode,int displacement_hz) {
    constexpr unsigned rate=48000;
    constexpr double dial_offset=-2200.0;
    constexpr double carrier=1500.0;
    constexpr std::size_t prefix=2*rate,suffix=3*rate;
    const std::string message=mode==Mode::ft4?"CQ K1ABC FN42":"CQ W9XYZ EN37";
    const auto base=ftx_baseband(mode,message);
    constexpr unsigned ratio=rate/sample_rate;
    std::vector<float> result(prefix+base.size()*ratio+suffix);
    const double rf=12000.0+dial_offset+carrier+displacement_hz;
    for(std::size_t n=0;n+ratio<base.size()*ratio;++n) {
        const auto i=n/ratio;
        const auto z=base[i]+(base[i+1]-base[i])*(float(n%ratio)/ratio);
        const auto phase=2.0*std::numbers::pi*rf*(prefix+n)/rate;
        result[prefix+n]=float(.48*(z.real()*std::sin(phase)+z.imag()*std::cos(phase)));
    }
    // A weak fixed tone belongs to the primary dial and is intentionally not
    // valid FT. Its presence must not duplicate the displaced sideband decode.
    for(std::size_t n=0;n<result.size();++n)
        result[n]+=.008f*std::sin(float(2.0*std::numbers::pi*10450.0*n/rate));
    return result;
}

void wait_for(const std::function<bool()>& condition,std::chrono::seconds timeout=30s) {
    const auto until=std::chrono::steady_clock::now()+timeout;
    while(!condition()) {
        if(std::chrono::steady_clock::now()>=until)throw std::runtime_error("Legacy satellite IF decode timed out");
        std::this_thread::sleep_for(20ms);
    }
}

void decode_edge(Mode mode,int displacement) {
    const auto expected=mode==Mode::ft4?"CQ K1ABC FN42":"CQ W9XYZ EN37";
    {
        std::lock_guard lock(fixture::mutex);
        fixture::input=make_if(mode,displacement);
    }
    fixture::narrow=false;

    Monitor monitor;
    monitor.configure(true,1,false,Monitor::Scope::satellite);
    Settings settings;
    settings.config={Mode::morse,1500};
    settings.device="fixture-wide-if";
    settings.observer=monitor.observer();
    settings.capture_observer=monitor.capture_observer();
    settings.if_observer=monitor.if_observer();
    settings.if_offsets={0,-6000,-3000,3000,6000};
    settings.satellite_if=[](double utc)->std::optional<datapump::audio::TuningSegment> {
        return datapump::audio::TuningSegment{-2200.0,0.0,utc+120.0,1,0,true,{}};
    };
    Session session;
    session.configure(settings);
    session.listen();

    std::vector<Detection> detections;
    wait_for([&] {
        auto snapshot=monitor.poll();
        for(auto& event:snapshot.detections)detections.push_back(std::move(event));
        return std::ranges::any_of(detections,[&](const Detection& d){return d.text==expected;});
    });
    // Give any duplicate primary/adjacent-channel result a chance to publish.
    std::this_thread::sleep_for(250ms);
    auto final=monitor.poll();
    detections.insert(detections.end(),std::make_move_iterator(final.detections.begin()),
                      std::make_move_iterator(final.detections.end()));
    session.cancel();
    wait_for([&]{return !session.active();},5s);

    const auto decoded=std::ranges::count_if(detections,[&](const Detection& d){return d.text==expected;});
    if(decoded!=1)for(const auto& d:detections)if(d.text==expected)
        std::cerr<<"FT channel "<<d.if_offset_hz<<" Hz, pitch "<<d.config.carrier_hz
                 <<" Hz, ending at "<<d.sample_end<<'\n';
    check(decoded==1,"Legacy satellite IF emitted a duplicate FT detection");
    const auto found=std::ranges::find_if(detections,[&](const Detection& d){return d.text==expected;});
    check(found!=detections.end()&&found->if_offset_hz==displacement,
          "Legacy satellite IF did not retain the displaced channel offset");
    check(std::abs(found->config.carrier_hz-1500.0)<6.0,
          "Legacy satellite IF decode carrier is not near the generated audio carrier");
    monitor.close();
    session.close();
}

void reject_narrow_host_format() {
    {
        std::lock_guard lock(fixture::mutex);
        fixture::input.assign(48000,0.f);
    }
    fixture::narrow=true;
    fixture::consumed_blocks=0;
    Monitor monitor;
    monitor.configure(true,1,false,Monitor::Scope::satellite);
    Settings settings;
    settings.config={Mode::morse,1500};
    settings.device="fixture-narrow-if";
    settings.observer=monitor.observer();
    settings.capture_observer=monitor.capture_observer();
    settings.if_observer=monitor.if_observer();
    settings.if_offsets={0,-6000,-3000,3000,6000};
    settings.satellite_if=[](double utc)->std::optional<datapump::audio::TuningSegment> {
        return datapump::audio::TuningSegment{-2200.0,0.0,utc+120.0,1,0,true,{}};
    };
    Session session;
    session.configure(settings);
    session.listen();
    wait_for([&]{return !session.poll().error.empty();},5s);
    const auto result=session.poll();
    check(result.error.find("19.5 kHz")!=std::string::npos,
          "Legacy narrow host format rejection did not identify the required IF bandwidth");
    check(fixture::consumed_blocks==0,"Legacy consumed raw IF samples before rejecting narrow host format");
    session.cancel();
    wait_for([&]{return !session.active();},5s);
    monitor.close();
    session.close();
    fixture::narrow=false;
}
}

int main() {
    try {
        test_legacy_if_projection();
        capture_boundaries();
        decode_edge(Mode::ft4,6000);
        decode_edge(Mode::ft8,-6000);
        reject_narrow_host_format();
        std::cout<<"Legacy satellite wide-IF FT4/FT8 acquisition checks passed\n";
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
