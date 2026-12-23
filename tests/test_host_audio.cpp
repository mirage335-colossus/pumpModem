#include "datapump/host/audio.hpp"
#include "datapump/audio_entropy.hpp"
#include <atomic>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <future>
#include <filesystem>
#include <iostream>
#include <limits>
#include <mutex>
#include <numbers>
#include <thread>

namespace {
using namespace datapump;using namespace datapump::host;using namespace std::chrono_literals;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Function>void fails(Function function){bool failed=false;try{function();}catch(const std::exception&){failed=true;}require(failed,"invalid operation was accepted");}
template<class Predicate>void until(AudioEndpoint& endpoint,Predicate consume) {
    const auto deadline=std::chrono::steady_clock::now()+2s;
    while(std::chrono::steady_clock::now()<deadline) {
        for(const auto& e:endpoint.take_events())if(consume(e))return;
        std::this_thread::sleep_for(1ms);
    }
    throw std::runtime_error("audio event deadline expired");
}
double upper_band_periodogram(std::span<const float> samples,std::uint32_t rate) {
    const auto count=samples.size();
    long double power=0;std::size_t bins=0;
    // Use separated exact DFT bins well beyond the 8-kHz logical source
    // passband. Noise added before rate conversion is removed by its filter.
    const auto first=static_cast<std::size_t>(std::ceil(14000.0*count/rate));
    const auto last=static_cast<std::size_t>(std::floor(22000.0*count/rate));
    for(std::size_t bin=first;bin<=last;bin+=512) {
        const double step=2*std::numbers::pi*static_cast<double>(bin)/count;
        const double cs=std::cos(step),ss=std::sin(step);
        double phase_c=1,phase_s=0;long double real=0,imag=0;
        for(float sample:samples) {
            real+=sample*phase_c;imag-=sample*phase_s;
            const auto next_c=phase_c*cs-phase_s*ss;
            phase_s=phase_s*cs+phase_c*ss;phase_c=next_c;
        }
        power+=(real*real+imag*imag)/count;++bins;
    }
    return bins?static_cast<double>(power/bins):0;
}
void playback(std::uint32_t output_rate,bool composed=false) {
    AudioEndpoint endpoint;endpoint.configure(1,output_rate);std::atomic<unsigned> calls=0;std::size_t source=0;
    audio::Options options;options.transmit_gain=1.5;
    if(composed)options.minimum_hardware_rate=output_rate;
    std::uint64_t transformed=0;bool formatted=false;
    if(composed) {
        options.playback_output_gain=[](long double){return 0.;};
        options.playback_output_transform=[&](float payload,long double seconds,std::uint32_t rate) {
            require(formatted,"host output composition preceded format notification");
            require(payload==0,"host output composition preceded the payload safety gain");
            require(rate==output_rate && std::abs(seconds-static_cast<long double>(transformed)/output_rate)<1e-15L,
                "host output composition used the wrong rate or source coordinate");
            ++transformed;return .375f;
        };
    }
    auto task=std::async(std::launch::async,[&]{endpoint.playback(8000,[&](std::span<float> out){++calls;const auto n=std::min<std::size_t>(out.size(),1001-source);std::fill_n(out.begin(),n,.125f);source+=n;return n;},{},[&](const auto&){formatted=true;},audio::ChannelMode::right_mono,options);});
    std::uint64_t stream=0,frames=0;bool started=false;
    until(endpoint,[&](const AudioEndpoint::Event& e){
        if(e.kind==AudioEndpoint::Kind::playback_start){stream=e.stream;require(calls==0,"callback ran before device readiness");require(e.channels==audio::ChannelMode::right_mono&&e.gain==1.5,"output routing/gain lost");endpoint.playback_ready(1,stream);}
        if(e.kind==AudioEndpoint::Kind::playback_pcm){require(e.position==frames,"output PCM discontinuity");if(!started){require(e.presentation_epoch>0,"first output lacks presentation time");started=true;}if(composed)require(std::all_of(e.samples.begin(),e.samples.end(),[](float sample){return sample==.375f;}),"host lost or scaled the composed output before final volume");frames+=e.samples.size();endpoint.playback_progress(1,stream,frames,false);}
        if(e.kind==AudioEndpoint::Kind::playback_end){require(e.position==frames,"wrong final output count");return true;}return false;
    });
    require(frames==(1001ULL*output_rate+7999)/8000,"resampling changed finite-stream duration");
    require(task.wait_for(10ms)==std::future_status::timeout,"playback returned before device drain");
    fails([&]{endpoint.playback_progress(1,stream,frames+1,true);});
    endpoint.playback_progress(1,stream,frames,true);require(task.wait_for(2s)==std::future_status::ready,"playback did not finish after drain");task.get();
    require(!composed || transformed==frames,"host composition did not run once per hardware frame");
}
void interactive_feedback(std::uint32_t rate) {
    AudioEndpoint endpoint;endpoint.configure(1,rate);
    std::stop_source stop;std::atomic<bool> wrong_size=false;
    audio::Options options;options.interactive_playback=true;
    auto task=std::async(std::launch::async,[&] {
        fails([&]{endpoint.playback(8000,[&](std::span<float> out) {
            if(out.size()!=40)wrong_size=true;
            std::fill(out.begin(),out.end(),.125f);return out.size();
        },stop.get_token(),{},audio::ChannelMode::left_mono,options);});
    });
    std::uint64_t stream=0,frames=0;
    const auto bound=std::max(256u,rate/50);
    auto packet=[&](const auto& event) {
        require(event.kind==AudioEndpoint::Kind::playback_pcm&&event.stream==stream&&
            event.position==frames&&event.presentation_epoch==0,"interactive PCM used a scheduled start or lost its order");
        require(event.samples.size()<=rate/200,"local feedback exceeded its block duration");
        frames+=event.samples.size();
    };
    until(endpoint,[&](const auto& event) {
        if(event.kind==AudioEndpoint::Kind::playback_start) {
            require(event.presentation_epoch==-1,"local feedback needs an explicit unscheduled start");
            stream=event.stream;
            fails([&]{endpoint.schedule_output(1e12,{});});
            endpoint.playback_ready(1,stream);
        } else packet(event);
        return frames+rate/200>bound;
    });
    std::this_thread::sleep_for(15ms);
    for(const auto& event:endpoint.take_events())packet(event);
    require(!wrong_size&&frames<=bound,"interactive output exceeded the credit or callback bound");
    endpoint.playback_progress(1,stream,frames,false);
    until(endpoint,[&](const auto& event) {packet(event);return true;});
    stop.request_stop();
    require(task.wait_for(1s)==std::future_status::ready,"synchronous key release blocked delivery of the flush");
    task.get();
    until(endpoint,[&](const auto& event) {return event.kind==AudioEndpoint::Kind::playback_cancel&&event.stream==stream;});
    fails([&]{endpoint.configure(2,rate);});
    endpoint.playback_cancelled(1,stream);endpoint.configure(2,rate);
}
void full_rate_background_noise() {
    const auto run=[] {
        constexpr std::size_t frames=8192;
        constexpr std::size_t output_frames=(frames*48000+8000-1)/8000;
        AudioEndpoint endpoint;endpoint.configure(1,48000);std::size_t source=0;
        audio::Options options;options.transmit_gain=.25;
        options.background_noise.mode=background_noise::Mode::EffectiveBits;
        options.background_noise.value=5;
        audio::BackgroundNoiseReport report;bool reported=false;
        options.background_noise_report=[&](const auto& value){report=value;reported=true;};
        auto task=std::async(std::launch::async,[&]{endpoint.playback(8000,[&](std::span<float> out) {
            const auto n=std::min(out.size(),frames-source);std::fill_n(out.begin(),n,0.f);source+=n;return n;
        },{},{},audio::ChannelMode::left_mono,options);});
        std::vector<float> received;std::uint64_t stream=0;bool started=false;
        until(endpoint,[&](const AudioEndpoint::Event& e) {
            if(e.kind==AudioEndpoint::Kind::playback_start) {
                stream=e.stream;require(e.gain==1,"noise-enabled float output left a second gain for the provider");
                endpoint.playback_ready(1,stream);
            }
            if(e.kind==AudioEndpoint::Kind::playback_pcm) {
                require(e.gain==1,"noise-enabled float PCM gain metadata is not unity");
                started=true;received.insert(received.end(),e.samples.begin(),e.samples.end());
                endpoint.playback_progress(1,stream,received.size(),false);
            }
            if(e.kind==AudioEndpoint::Kind::playback_end) {
                require(e.gain==1 && e.position==received.size(),"float output end metadata mismatch");return true;
            }
            return false;
        });
        require(started && received.size()==output_frames,"full-rate host output lost or miscounted resampled samples");
        require(std::any_of(received.begin(),received.end(),[](float x){return x!=0;}),
            "full-rate audio stage did not add noise to silence");
        require(task.wait_for(10ms)==std::future_status::timeout,"noise report preceded host drain");
        endpoint.playback_progress(1,stream,received.size(),true);
        require(task.wait_for(2s)==std::future_status::ready,"noise-enabled host playback did not drain");task.get();
        require(reported && report.enabled && report.sample_rate_hz==48000 && report.active_samples==output_frames,
            "host noise report omitted final-rate output accounting");
        require(report.measured_variance>0 && report.measured_mean<.02 && report.measured_mean>-.02,
            "host noise report did not measure its generated stream");
        require(upper_band_periodogram(received,48000)>report.expected_variance*.2,
            "host output lacks broadband noise above the upsampled logical passband");
        return received;
    };
    const auto first=run(),second=run();
    require(first!=second,"separate host transmissions reused the same background-noise stream");
}
void gap_and_close() {
    AudioEndpoint endpoint;endpoint.configure(1,48000);std::atomic<std::size_t> frames=0;
    auto capture=std::async(std::launch::async,[&]{fails([&]{endpoint.capture(48000,[&](std::span<const float> in){frames+=in.size();return true;},{},{});});});
    std::uint64_t stream=0;until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;stream=e.stream;return true;});
    std::vector<float> pcm(128,.5f);endpoint.capture_samples(1,stream,0,pcm);
    const auto deadline=std::chrono::steady_clock::now()+2s;while(!frames&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(1ms);
    require(frames==128,"accepted PCM was not delivered promptly");
    fails([&]{endpoint.capture_samples(1,stream,129,pcm);});
    require(capture.wait_for(2s)==std::future_status::ready,"capture gap failed to unblock receiver");capture.get();
    require(frames==128,"capture gap manufactured silence or accepted a broken timeline");
    endpoint.configure(2,44100);fails([&]{endpoint.capture_samples(1,stream,0,pcm);});pcm[0]=std::numeric_limits<float>::quiet_NaN();endpoint.capture_samples(2,stream,0,pcm);
    AudioEndpoint waiting;auto blocked=std::async(std::launch::async,[&]{fails([&]{waiting.capture(8000,[](auto){return true;},{},{});});});waiting.close();require(blocked.wait_for(2s)==std::future_status::ready,"close failed to wake unconfigured capture");blocked.get();
}
void minimum_hardware_rate() {
    AudioEndpoint endpoint;endpoint.configure(1,8000);
    audio::Options options;options.minimum_hardware_rate=12000;
    unsigned callbacks=0,formats=0;
    fails([&]{endpoint.playback(6000,[&](auto){++callbacks;return std::size_t{0};},{},[&](const auto&){++formats;},audio::ChannelMode::left_mono,options);});
    require(!callbacks && !formats && endpoint.take_events().empty(),"insufficient browser output started a stream or requested PCM");
    auto& shared=audio_endpoint();shared.configure(1,8000);
    unsigned monitors=0;options.capture_monitor=[&](auto,auto){++monitors;};
    fails([&]{audio::capture(6000,"default",[&](auto){++callbacks;return false;},{},[&](const auto&){++formats;},options);});
    require(!callbacks && !formats && !monitors,"insufficient browser capture delivered PCM or published a format");
    const auto events=shared.take_events();
    require(events.size()==2 && events.front().kind==AudioEndpoint::Kind::capture_start && events.back().kind==AudioEndpoint::Kind::capture_stop,
        "failed browser capture left an active subscription");
    for(const auto invalid:{63u,120000001u}) {
        options.minimum_hardware_rate=invalid;
        fails([&]{endpoint.playback(6000,[](auto){return std::size_t{0};},{},{},audio::ChannelMode::left_mono,options);});
        require(endpoint.take_events().empty(),"invalid browser hardware floor started a stream");
    }
}
void capture_monitor_pair() {
    constexpr std::uint32_t hardware=8000,logical=1000;
    std::vector<float> pcm(3200);
    for(std::size_t i=0;i<pcm.size();++i)pcm[i]=i%4==1?.5f:i%4==3?-.5f:0.f;
    struct Result {std::vector<float> logical,raw;std::vector<std::size_t> chunks;};
    const auto run=[&](bool observed) {
        AudioEndpoint endpoint;endpoint.configure(1,hardware);Result result;bool formatted=false;
        audio::CaptureMonitor monitor;
        if(observed)monitor=[&](std::span<const float> input,std::uint32_t rate) {
            require(formatted && rate==hardware,"host monitor lost physical format ordering");
            require(result.raw.size()+input.size()<=pcm.size(),"host monitor duplicated PCM");
            result.raw.insert(result.raw.end(),input.begin(),input.end());
        };
        auto task=std::async(std::launch::async,[&] {
            endpoint.capture(logical,[&](std::span<const float> input) {
                result.chunks.push_back(input.size());result.logical.insert(result.logical.end(),input.begin(),input.end());
                return result.logical.size()<256;
            },{},[&](const auto&){formatted=true;},monitor);
        });
        std::uint64_t stream=0;
        until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;stream=e.stream;return true;});
        for(std::size_t offset=0;offset<pcm.size();offset+=400)
            endpoint.capture_samples(1,stream,offset,std::span<const float>(pcm).subspan(offset,400));
        if(task.wait_for(2s)!=std::future_status::ready) {endpoint.close();task.wait();throw std::runtime_error("host monitored capture stalled");}
        task.get();return result;
    };
    const auto plain=run(false),observed=run(true);
    require(plain.logical==observed.logical && plain.chunks==observed.chunks,"host monitor changed decoder PCM or chunk boundaries");
    require(observed.raw.size()>=2048 && observed.raw.size()<=pcm.size() &&
            std::equal(observed.raw.begin(),observed.raw.end(),pcm.begin()),"host monitor changed or repeated raw out-of-band input");
}
// The entropy subscriber is gated at host-packet ingress, not at the later
// resampler drain. Keep the receiver blocked while old input is queued, then
// subscribe and deliver new input; draining the old queue must not feed it.
void fresh_ingress_excludes_queued_input() {
    AudioEndpoint endpoint;endpoint.configure(1,8000);
    std::promise<void> entered,release;
    auto released=release.get_future().share();
    std::atomic<bool> subscribed=false,first=true;
    std::vector<float> normal,received,fresh;
    auto task=std::async(std::launch::async,[&]{
        endpoint.capture(8000,[&](std::span<const float> input){
            received.insert(received.end(),input.begin(),input.end());
            if(first.exchange(false)){entered.set_value();released.wait();}
            return received.size()<640;
        },{},{},[&](std::span<const float> input,std::uint32_t rate){
            require(rate==8000,"host ordinary monitor received a changed rate");
            normal.insert(normal.end(),input.begin(),input.end());
        },[&](std::span<const float> input,std::uint32_t rate){
            require(rate==8000,"fresh ingress monitor received a changed rate");
            if(subscribed.load())fresh.insert(fresh.end(),input.begin(),input.end());
        });
    });
    struct Cleanup { AudioEndpoint& endpoint;std::promise<void>& release;
        ~Cleanup(){try{release.set_value();}catch(const std::future_error&){}endpoint.close();}
    } cleanup{endpoint,release};
    std::uint64_t stream=0;
    until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;stream=e.stream;return true;});
    const std::vector<float> first_packet(128,.125f),old_a(128,.25f),old_b(128,-.25f),new_a(128,.5f),new_b(128,-.5f);
    endpoint.capture_samples(1,stream,0,first_packet);
    const bool entered_in_time=entered.get_future().wait_for(2s)==std::future_status::ready;
    if(!entered_in_time){release.set_value();endpoint.close();task.wait();throw std::runtime_error("host receiver did not reach queue gate");}
    endpoint.capture_samples(1,stream,128,old_a);
    endpoint.capture_samples(1,stream,256,old_b);
    subscribed=true;
    endpoint.capture_samples(1,stream,384,new_a);
    endpoint.capture_samples(1,stream,512,new_b);
    const auto expected_fresh=[&]{std::vector<float> result=new_a;result.insert(result.end(),new_b.begin(),new_b.end());return result;}();
    const bool fresh_before_drain=fresh==expected_fresh;
    release.set_value();
    if(task.wait_for(2s)!=std::future_status::ready){endpoint.close();task.wait();throw std::runtime_error("host receiver did not drain queued samples");}
    task.get();
    std::vector<float> expected=first_packet;
    for(const auto* block:{&old_a,&old_b,&new_a,&new_b})expected.insert(expected.end(),block->begin(),block->end());
    require(fresh_before_drain && fresh==expected_fresh,"fresh ingress monitor consumed queued, duplicate, or missing input");
    require(normal==expected && received==expected,"fresh ingress monitor changed normal capture or its packet order");
    // A stale packet after capture ends is not delivered to the retired tap.
    endpoint.capture_samples(1,stream,640,new_a);
    require(fresh==expected_fresh,"retired ingress monitor received a stale packet");
}

void fresh_ingress_rejects_invalid_and_discontinuous_packets() {
    for(unsigned kind=0;kind<4;++kind) {
        AudioEndpoint endpoint;endpoint.configure(1,8000);
        std::atomic<std::size_t> observed=0,delivered=0;
        auto task=std::async(std::launch::async,[&]{
            fails([&]{endpoint.capture(8000,[&](std::span<const float> input){delivered+=input.size();return true;},{},{},{},
                [&](std::span<const float> input,std::uint32_t rate){require(rate==8000,"fresh ingress rate changed");observed+=input.size();});});
        });
        struct Cleanup {AudioEndpoint& endpoint;~Cleanup(){endpoint.close();}} cleanup{endpoint};
        std::uint64_t stream=0;
        until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;stream=e.stream;return true;});
        std::vector<float> valid(128,.25f),invalid=valid;invalid[0]=std::numeric_limits<float>::quiet_NaN();
        if(kind) {
            endpoint.capture_samples(1,stream,0,valid);
            const auto deadline=std::chrono::steady_clock::now()+2s;
            while(delivered<valid.size() && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(1ms);
            require(delivered==valid.size(),"valid host input was not delivered");
        }
        if(kind==2)fails([&]{endpoint.capture_samples(1,stream,129,valid);});
        else if(kind==3)fails([&]{endpoint.capture_samples(1,stream,128,valid,std::numeric_limits<double>::infinity());});
        else fails([&]{endpoint.capture_samples(1,stream,kind?128:0,invalid);});
        fails([&]{endpoint.capture_samples(1,stream,kind?128:0,valid);});
        if(task.wait_for(2s)!=std::future_status::ready)throw std::runtime_error("bad input did not stop the receiver");
        task.get();
        require(observed==(kind?valid.size():0),"invalid or discontinuous input reached the fresh entropy tap");
    }
}

std::vector<float> dated_capture_resampling(bool requested) {
    constexpr std::uint32_t native_rate=44100,logical_rate=8000;
    constexpr double epoch=1'700'000'000,stepped_epoch=epoch-3;
    AudioEndpoint endpoint;endpoint.configure(1,native_rate);
    audio::Options options;options.request_host_capture_timing=requested;
    options.capture_channels=audio::ChannelMode::right_mono;
    std::optional<audio::TimePrediction> timing;
    std::vector<float> delivered;
    bool saw_old_date=false,saw_new_date=false;
    options.capture_timing=[&](const auto& stamp) {
        require(!timing,"host emitted more than one date per PCM callback");
        timing=stamp;
    };
    options.capture_discontinuity=[&] {
        require(false,"a UTC-only clock step interrupted contiguous PCM");
    };
    auto task=std::async(std::launch::async,[&] {
        endpoint.capture(logical_rate,[&](auto in) {
            require(bool(timing)==requested,"host changed timing behavior for a capture that did not opt in");
            if(timing) {
                const bool new_date=timing->utc_seconds<epoch-1;
                require(new_date || !saw_new_date,"host mixed clock references after a UTC step");
                saw_old_date=saw_old_date || !new_date;saw_new_date=saw_new_date || new_date;
                const long double origin=new_date?stepped_epoch-.04L:epoch;
                const long double expected=origin+static_cast<long double>(delivered.size())/logical_rate;
                require(std::abs(timing->utc_seconds-expected)<1e-6L,"host dated capture at relay delivery or filter completion");
                require(timing->quality==audio::TimingQuality::estimated && timing->seconds_per_frame==1./logical_rate,
                        "host misreported capture timing quality or logical rate");
            }
            timing.reset();delivered.insert(delivered.end(),in.begin(),in.end());return delivered.size()<450;
        },{},{},{},{},options);
    });
    struct Cleanup {AudioEndpoint& endpoint;~Cleanup(){endpoint.close();}} cleanup{endpoint};
    std::uint64_t stream=0;
    until(endpoint,[&](const auto& e){
        if(e.kind!=AudioEndpoint::Kind::capture_start)return false;
        require(e.request_capture_utc==requested,"host advertised the wrong capture UTC capability");
        require(e.channels==audio::ChannelMode::right_mono,"host lost explicit capture channel");
        stream=e.stream;return true;
    });
    std::vector<float> pcm(native_rate/50,.25f);
    const std::vector<double> dates{epoch,epoch+.02,stepped_epoch,stepped_epoch+.02};
    std::uint64_t position=1234567;
    for(double date:dates) {endpoint.capture_samples(1,stream,position,pcm,date);position+=pcm.size();}
    require(task.wait_for(2s)==std::future_status::ready,"dated capture did not deliver bounded resampled PCM");
    task.get();
    require(saw_old_date==requested && saw_new_date==requested,"host failed to update the UTC prior after a clock step");
    return delivered;
}

void dated_capture_expires() {
    constexpr std::uint32_t rate=8000;
    constexpr double epoch=1'700'000'000;
    AudioEndpoint endpoint;endpoint.configure(1,rate);
    audio::Options options;options.request_host_capture_timing=true;
    std::optional<audio::TimePrediction> timing;
    std::size_t frames=0;
    options.capture_timing=[&](const auto& stamp){timing=stamp;};
    options.capture_discontinuity=[&]{require(false,"a capture clock update interrupted contiguous PCM");};
    auto task=std::async(std::launch::async,[&] {
        endpoint.capture(rate,[&](auto in) {
            const bool expect_date=frames<rate || (frames>=12'000 && frames<20'000) || frames>=20'800;
            require(bool(timing)==expect_date,"host did not expire or recover missing or frozen capture timing");
            if(timing) {
                require(std::abs(timing->utc_seconds-(epoch+static_cast<long double>(frames)/rate))<1e-6L,
                        "host lost capture-time position through a missing or frozen date");
            }
            timing.reset();frames+=in.size();return frames<=20'800;
        },{},{},{},{},options);
    });
    struct Cleanup {AudioEndpoint& endpoint;~Cleanup(){endpoint.close();}} cleanup{endpoint};
    std::uint64_t stream=0;
    until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;stream=e.stream;return true;});
    std::vector<float> pcm(4000,.25f);
    endpoint.capture_samples(1,stream,1000,pcm,epoch);
    endpoint.capture_samples(1,stream,5000,pcm);
    endpoint.capture_samples(1,stream,9000,pcm);
    const auto short_pcm=std::span<const float>(pcm).first(400);
    for(std::uint64_t position=13'000;position<21'800;position+=short_pcm.size())
        endpoint.capture_samples(1,stream,position,short_pcm,epoch+1.5);
    endpoint.capture_samples(1,stream,21'800,short_pcm,epoch+2.6);
    require(task.wait_for(4s)==std::future_status::ready,"recovered capture stopped delivering dated PCM");
    task.get();
}
void fresh_ingress_rejects_overrun() {
    AudioEndpoint endpoint;endpoint.configure(1,8000);
    std::promise<void> entered,release;auto released=release.get_future().share();
    std::atomic<std::size_t> observed=0;
    auto task=std::async(std::launch::async,[&]{
        fails([&]{endpoint.capture(8000,[&](auto){entered.set_value();released.wait();return true;},{},{},{},
            [&](auto input,auto){observed+=input.size();});});
    });
    struct Cleanup {AudioEndpoint& endpoint;std::promise<void>& release;
        ~Cleanup(){try{release.set_value();}catch(const std::future_error&){}endpoint.close();}
    } cleanup{endpoint,release};
    std::uint64_t stream=0;
    until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;stream=e.stream;return true;});
    const std::vector<float> block(4000,.25f);
    endpoint.capture_samples(1,stream,0,block);
    require(entered.get_future().wait_for(2s)==std::future_status::ready,"host overrun gate did not start");
    for(unsigned i=1;i<=48;++i)endpoint.capture_samples(1,stream,4000ULL*i,block);
    const auto before=observed.load();
    fails([&]{endpoint.capture_samples(1,stream,4000ULL*49,block);});
    require(observed==before,"overrun packet reached the fresh entropy tap");
    release.set_value();
    require(task.wait_for(2s)==std::future_status::ready,"overrun did not stop the receiver");task.get();
}
void capture_restart() {
    AudioEndpoint endpoint;endpoint.configure(1,48000);std::vector<float> pcm(128,.25f);
    std::uint64_t retired=0;
    for(unsigned round=0;round<3;++round) {
        std::atomic<std::size_t> frames=0;
        auto task=std::async(std::launch::async,[&]{endpoint.capture(48000,[&](auto in){frames+=in.size();return false;},{},{});});
        std::uint64_t stream=0;until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;stream=e.stream;return true;});
        require(stream>retired,"capture subscription was reused");
        if(retired) {
            auto invalid=pcm;invalid[0]=std::numeric_limits<float>::quiet_NaN();
            endpoint.capture_samples(1,retired,128,invalid);
        }
        endpoint.capture_samples(1,stream,10000ULL*round,pcm);
        require(task.wait_for(2s)==std::future_status::ready,"restarted capture did not accept its own timeline");task.get();
        require(frames==128,"retired capture crossed subscription boundary");
        until(endpoint,[&](const auto& e){return e.kind==AudioEndpoint::Kind::capture_stop&&e.stream==stream;});
        endpoint.capture_samples(1,stream,10000ULL*round+128,pcm);
        retired=stream;
    }
}
void stopped_capture() {
    AudioEndpoint endpoint;endpoint.configure(1,8000);
    auto task=std::async(std::launch::async,[&]{fails([&]{endpoint.capture(8000,[](auto){return true;},{},{});});});
    until(endpoint,[](const auto& e){return e.kind==AudioEndpoint::Kind::capture_start;});
    endpoint.interrupted(1,"browser closed input");
    until(endpoint,[](const auto& e){return e.kind==AudioEndpoint::Kind::stopped;});
    require(task.wait_for(2s)==std::future_status::ready,"idle acknowledgment preceded capture shutdown");task.get();
    endpoint.configure(2,8000);
}
void cancellation() {
    AudioEndpoint endpoint;endpoint.configure(1,8000);std::stop_source stop;
    auto task=std::async(std::launch::async,[&]{fails([&]{endpoint.playback(8000,[](std::span<float> out){std::fill(out.begin(),out.end(),.25f);return out.size();},stop.get_token(),{},audio::ChannelMode::left_mono,{});});});
    std::uint64_t stream=0;
    until(endpoint,[&](const auto& e){if(e.kind==AudioEndpoint::Kind::playback_start){stream=e.stream;endpoint.playback_ready(1,stream);}if(e.kind==AudioEndpoint::Kind::playback_pcm){stop.request_stop();endpoint.interrupted(1,"browser stopped");return true;}return false;});
    until(endpoint,[](const auto& e){return e.kind==AudioEndpoint::Kind::playback_cancel;});
    require(task.wait_for(10ms)==std::future_status::timeout,"cancel returned before old samples were flushed");
    fails([&]{endpoint.configure(2,8000);});fails([&]{endpoint.playback_cancelled(1,stream+1);});
    endpoint.playback_cancelled(1,stream);require(task.wait_for(2s)==std::future_status::ready,"flush acknowledgment failed to release cancellation");task.get();until(endpoint,[](const auto& e){return e.kind==AudioEndpoint::Kind::stopped;});endpoint.configure(2,8000);
}
void failed_output_keeps_capture() {
    AudioEndpoint endpoint;endpoint.configure(1,48000);
    std::atomic<std::size_t> captured=0;std::atomic<bool> done=false;
    auto input=std::async(std::launch::async,[&]{endpoint.capture(48000,[&](auto samples){captured+=samples.size();return !done;},{},{});});
    std::uint64_t capture=0;
    until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;capture=e.stream;return true;});
    const std::vector<float> pcm(128,.25f);
    endpoint.capture_samples(1,capture,0,pcm);
    auto output=std::async(std::launch::async,[&]{fails([&]{endpoint.playback(48000,[](auto samples){std::fill(samples.begin(),samples.end(),.25f);return samples.size();},{},{},audio::ChannelMode::left_mono,{});});});
    std::uint64_t playback=0;
    until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::playback_start)return false;playback=e.stream;endpoint.playback_failed(1,playback,"output clock unavailable");return true;});
    until(endpoint,[&](const auto& e){return e.kind==AudioEndpoint::Kind::playback_cancel&&e.stream==playback;});
    require(output.wait_for(10ms)==std::future_status::timeout,"failed output returned before device flush");
    endpoint.capture_samples(1,capture,128,pcm);
    endpoint.playback_cancelled(1,playback);
    require(output.wait_for(2s)==std::future_status::ready,"failed output did not finish after flush");output.get();
    // A fresh output in the same audio generation must succeed, while input
    // retains its exact original stream and contiguous sample positions.
    auto retry=std::async(std::launch::async,[&]{endpoint.playback(48000,[](auto){return std::size_t(0);},{},{},audio::ChannelMode::left_mono,{});});
    until(endpoint,[&](const auto& e){
        if(e.kind==AudioEndpoint::Kind::playback_start){require(e.stream>playback,"output stream reused");endpoint.playback_ready(1,e.stream);}
        if(e.kind==AudioEndpoint::Kind::playback_end){endpoint.playback_progress(1,e.stream,e.position,true);return true;}
        return false;
    });
    require(retry.wait_for(2s)==std::future_status::ready,"output retry failed");retry.get();
    const auto deadline=std::chrono::steady_clock::now()+2s;
    while(captured<256&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(1ms);
    require(captured==256,"continuous capture stalled after output failure");
    done=true;endpoint.capture_samples(1,capture,256,pcm);
    require(input.wait_for(2s)==std::future_status::ready,"output failure interrupted capture");input.get();
    require(captured==384,"output failure lost or manufactured input samples");
}
void paced_capture_stops() {
    for(bool interrupted:{false,true}) {
        AudioEndpoint endpoint;endpoint.configure(1,8000);std::stop_source stop;
        std::atomic<std::size_t> frames=0;std::string error;
        auto task=std::async(std::launch::async,[&]{
            try {endpoint.capture(8000,[&](auto samples){frames+=samples.size();return true;},stop.get_token(),{});}
            catch(const std::exception& e){error=e.what();}
        });
        std::uint64_t stream=0;
        until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;stream=e.stream;return true;});
        const std::vector<float> pcm(400,.25f);
        for(std::uint64_t position=0;position<8000;position+=pcm.size())endpoint.capture_samples(1,stream,position,pcm);
        const auto deadline=std::chrono::steady_clock::now()+2s;
        while(frames<1200&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(1ms);
        const auto before=frames.load();
        if(interrupted)endpoint.interrupted(1,"fixture input interrupted");else stop.request_stop();
        require(task.wait_for(2s)==std::future_status::ready,"paced capture did not wake on cancellation/interruption");task.get();
        require(before>=1200&&before<8000,"host forwarded the entire delayed capture burst immediately");
        require(error==(interrupted?"fixture input interrupted":"audio operation cancelled"),"paced capture reported the wrong stop reason");
    }
}
// Exercise the actual host wrapper and broker with the receiver held behind a
// queue gate. Old samples cannot satisfy the broker while fresh ingress can;
// afterwards the regular receiver and raw monitor still get their input.
void keyfile_entropy_with_host_capture() {
    auto& endpoint=audio_endpoint(); // minimum_hardware_rate configured generation 1 at 8 kHz.
    const auto path=std::filesystem::temp_directory_path()/
        ("datapump-host-entropy-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(std::filesystem::create_directory(path),"could not create entropy test directory");
    struct DirectoryCleanup {std::filesystem::path path;~DirectoryCleanup(){std::error_code error;std::filesystem::remove_all(path,error);}} directory{path};
    const testing::KeyfilePolicy policy{4096,8193};
    std::promise<void> entered,release;auto released=release.get_future().share();
    std::stop_source capture_stop,key_stop;
    std::vector<float> received,monitored,expected;
    std::atomic<bool> first=true;
    audio::Options capture_options;
    capture_options.capture_monitor=[&](std::span<const float> input,std::uint32_t rate){
        require(rate==8000,"physical monitor rate changed");monitored.insert(monitored.end(),input.begin(),input.end());
    };
    auto capture=std::async(std::launch::async,[&]{
        audio::capture(8000,"default",[&](std::span<const float> input){
            received.insert(received.end(),input.begin(),input.end());
            if(first.exchange(false)){entered.set_value();released.wait();}
            return received.size()<16400;
        },capture_stop.get_token(),{},capture_options);
    });
    struct Cleanup {AudioEndpoint& endpoint;std::promise<void>& release;std::stop_source& capture;std::stop_source& key;
        ~Cleanup(){key.request_stop();capture.request_stop();try{release.set_value();}catch(const std::future_error&){}endpoint.close();}
    } cleanup{endpoint,release,capture_stop,key_stop};
    std::uint64_t stream=0;
    until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;stream=e.stream;return true;});
    std::uint64_t position=0;const std::vector<float> old(400,.25f);
    auto send=[&](const std::vector<float>& packet){endpoint.capture_samples(1,stream,position,packet);position+=packet.size();expected.insert(expected.end(),packet.begin(),packet.end());};
    send(old);
    require(entered.get_future().wait_for(2s)==std::future_status::ready,"host receiver did not enter entropy test gate");
    for(unsigned i=1;i<40;++i)send(old);

    // Cancellation is never silently converted to OS-only generation.
    std::promise<void> cancel_started;
    KeyfileGenerationOptions cancelled;cancelled.allow_audio_fallback=true;cancelled.stop=key_stop.get_token();
    auto source=audio::keyfile_audio_source("default");
    cancelled.audio=[&](AudioEntropySink& sink,std::stop_token stop){cancel_started.set_value();source(sink,stop);};
    auto cancelled_task=std::async(std::launch::async,[&]{fails([&]{(void)testing::create_keyring(path/"cancelled",{"test"},policy,std::nullopt,cancelled);});});
    require(cancel_started.get_future().wait_for(2s)==std::future_status::ready,"cancelled collection did not start");
    std::this_thread::sleep_for(100ms);
    key_stop.request_stop();
    require(cancelled_task.wait_for(2s)==std::future_status::ready,"cancelled collection failed to detach");cancelled_task.get();

    std::promise<void> started;
    KeyfileGenerationOptions generation;generation.audio=[&](AudioEntropySink& sink,std::stop_token stop){started.set_value();source(sink,stop);};
    generation.stop=capture_stop.get_token();
    auto key=std::async(std::launch::async,[&]{return testing::create_keyring(path/"fresh",{"test"},policy,std::nullopt,generation);});
    require(started.get_future().wait_for(2s)==std::future_status::ready,"keyfile collection did not start");
    std::uint32_t rng=0x9e3779b9u;
    const auto start=std::chrono::steady_clock::now();
    for(unsigned packet=0;packet<180 && key.wait_for(0ms)!=std::future_status::ready;++packet) {
        std::vector<float> fresh(400);
        for(auto& value:fresh){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;value=static_cast<float>(rng%100000)/100000.f-.5f;}
        std::this_thread::sleep_until(start+50ms*packet);send(fresh);
    }
    require(key.wait_for(2s)==std::future_status::ready,"fresh host entropy collection stalled");
    const auto result=key.get();require(result.audio_used && result.warning.empty(),"fresh host audio was not used for the keyfile");
    release.set_value();
    require(capture.wait_for(5s)==std::future_status::ready,"receiver failed to drain after keyfile collection");capture.get();
    require(received.size()==16400 && monitored.size()>=received.size(),"host capture lost queued frames");
    require(std::equal(received.begin(),received.end(),expected.begin()) &&
            std::equal(monitored.begin(),monitored.end(),expected.begin()),"host keyfile tap changed receiver or monitor data");

    // An invalid active packet must terminate a borrowed collection, and the
    // user's OS-only fallback must report that audio was not used.
    auto broken_capture=std::async(std::launch::async,[&]{
        fails([&]{audio::capture(8000,"default",[](auto){return true;},capture_stop.get_token(),{},{});});
    });
    std::uint64_t broken_stream=0;
    until(endpoint,[&](const auto& e){if(e.kind!=AudioEndpoint::Kind::capture_start)return false;broken_stream=e.stream;return true;});
    std::promise<void> broken_started;
    KeyfileGenerationOptions fallback;fallback.allow_audio_fallback=true;fallback.stop=capture_stop.get_token();
    fallback.audio=[&](AudioEntropySink& sink,std::stop_token stop){broken_started.set_value();source(sink,stop);};
    auto fallback_key=std::async(std::launch::async,[&]{return testing::create_keyring(path/"fallback",{"test"},policy,std::nullopt,fallback);});
    require(broken_started.get_future().wait_for(2s)==std::future_status::ready,"fallback collection did not start");
    std::this_thread::sleep_for(100ms);
    auto invalid=old;invalid.front()=std::numeric_limits<float>::quiet_NaN();
    fails([&]{endpoint.capture_samples(1,broken_stream,0,invalid);});
    require(broken_capture.wait_for(2s)==std::future_status::ready,"malformed capture did not end");broken_capture.get();
    require(fallback_key.wait_for(3s)==std::future_status::ready,"malformed capture did not unblock key generation");
    const auto fallback_result=fallback_key.get();
    require(!fallback_result.audio_used && fallback_result.warning.find("operating-system entropy only")!=std::string::npos,
        "audio fallback did not report OS-only entropy after the malformed source");
}
}
int main(){try{for(auto rate:{8000u,44100u,48000u,192000u})interactive_feedback(rate);playback(8000);playback(44100);playback(48000);playback(8000,true);playback(44100,true);playback(48000,true);full_rate_background_noise();minimum_hardware_rate();gap_and_close();capture_monitor_pair();fresh_ingress_excludes_queued_input();fresh_ingress_rejects_invalid_and_discontinuous_packets();require(dated_capture_resampling(true)==dated_capture_resampling(false),"dated capture changed resampled PCM");dated_capture_expires();fresh_ingress_rejects_overrun();capture_restart();stopped_capture();cancellation();failed_output_keeps_capture();paced_capture_stops();keyfile_entropy_with_host_capture();std::cout<<"Host audio bounds, continuity, resampling, readiness, drain, cancellation and output recovery passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
