#include "datapump/audio.hpp"
#include "datapump/crypto.hpp"
#include "datapump/matrix/session.hpp"
#include "datapump/matrix/link_plan.hpp"
#include "datapump/matrix/recorded_capture.hpp"
#include "../src/matrix/satellite_if.hpp"
#include "../src/search_fft.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <iomanip>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

// Fail closed if an offline replay ever reaches a physical audio entry point.
namespace datapump::audio {
double minimum_lead_seconds() {throw std::logic_error("Replay queried live audio");}
void schedule_output(double,std::stop_token) {throw std::logic_error("Replay scheduled output");}
void capture(std::uint32_t,const std::string& device,const CaptureCallback&,std::stop_token stop,
             StreamFormatCallback configured,Options) {
    if(device!="fake-provider-stop" && device!="fake-provider-error" && device!="fake-provider-overrun")
        throw std::logic_error("Replay opened capture");
    configured({.logical_rate=48000,.hardware_rate=48000,.usable_passband_hz=24000});
    if(device=="fake-provider-error")throw Error("audio capture stalled");
    if(device=="fake-provider-overrun")throw Error("audio capture overrun");
    if(stop.stop_requested())throw Error("audio operation cancelled");
    throw std::logic_error("Provider stop was never requested");
}
void playback(std::uint32_t,const std::string&,const PlaybackCallback&,std::stop_token,
              StreamFormatCallback,double,ChannelMode) {throw std::logic_error("Replay opened playback");}
}
namespace {
using namespace datapump;
using namespace datapump::matrix;

void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

Profile profile() {
    Profile p{.copies=1, .waveform=Waveform::mid_15_62, .coded_mfsk=true, .mfsk_looks=1};
    p.validate();
    return p;
}

Search search() {
    Search s;
    s.compute=Compute::cpu;
    s.workers=1;
    s.keep_detector=false;
    return s;
}

CaptureReplay replay_source() {
    CaptureReplay replay;
    replay.format.logical_rate=48000;
    replay.format.hardware_rate=48000;
    replay.format.usable_passband_hz=24000;
    return replay;
}

void exact_capture() {
    auto replay=replay_source();
    std::vector<float> first(2400), second(2400);
    for (std::size_t i=0;i<first.size();++i) {
        first[i]=float(std::sin(double(i)*.17)*.001);
        second[i]=float(std::sin(double(i)*.11)*.001);
    }
    replay.read=[&](const RecordCapture& put,std::stop_token) {
        put({.pcm=first,.first_frame=200,.utc_seconds=1800000000.,
             .utc_source=CaptureUtcSource::ingress_estimate});
        // An ingress review changes the UTC estimate without changing PCM.
        put({.pcm=second,.first_frame=2600,.utc_seconds=1800000000.15,
             .utc_source=CaptureUtcSource::ingress_estimate,
             .timing_revision=true,.ingress_adjustment_seconds=.1});
        put({.first_frame=5000,.ended=true});
    };
    unsigned ready=0, completions=0;
    std::vector<float> saved;
    std::vector<std::uint64_t> frames;
    auto stage=ReceiveStage::unknown;
    listen(profile(),Crypto::amateur(),search(),"replay-must-never-open-an-audio-device",
        [&](const SessionUpdate& update) {
            for (const auto& receipt:update.receipts)
                completions+=receipt.decision==Decision::complete;
        },[&] {++ready;},{},{},{},false,{},audio::ChannelMode::left_mono,{}, {}, {},
        [&](const RecordedCapture& block) {
            if (block.pcm.empty()) return;
            frames.push_back(block.first_frame);
            saved.insert(saved.end(),block.pcm.begin(),block.pcm.end());
        },&replay,&stage);
    require(stage==ReceiveStage::finished,"Replay lost the successful terminal stage");
    std::vector<float> expected=first;
    expected.insert(expected.end(),second.begin(),second.end());
    require(ready==1,"Replay configured capture more than once");
    require(saved==expected,"Replay changed, inserted or lost recorded PCM");
    require(frames==std::vector<std::uint64_t>{200,2600},"Replay lost original source frame coordinates");
    require(completions==0,"Finite capture EOF manufactured quiet completion");
}

void invalid_capture() {
    for (unsigned scenario=0;scenario<5;++scenario) {
        auto replay=replay_source();
        replay.read=[scenario](const RecordCapture& put,std::stop_token) {
            std::vector<float> pcm(2400);
            RecordedCapture block{.pcm=pcm,.first_frame=1,.utc_seconds=1800000000.,
                                  .utc_source=CaptureUtcSource::ingress_estimate};
            if (scenario==0) pcm[100]=std::numeric_limits<float>::quiet_NaN();
            if (scenario==1) block.seconds_per_frame=0;
            if (scenario==2) block.utc_source=CaptureUtcSource::unavailable;
            if (scenario<3) {put(block);return;}
            put(block);
            if (scenario==3) {
                block.first_frame=2402; // One lost sample needs a gap marker.
                put(block);
            } else {
                put({.first_frame=2401,.ended=true});
                put(block);
            }
        };
        auto stage=ReceiveStage::unknown;
        bool rejected=false;
        try {
            listen(profile(),Crypto::amateur(),search(),"no-audio-device",{}, {}, {}, {}, {},
                   false,{},audio::ChannelMode::left_mono,{}, {}, {}, {}, &replay,&stage);
        } catch (const Error&) {rejected=true;}
        require(rejected,"Invalid replay metadata was silently accepted");
        require(stage==ReceiveStage::input,"Bad source metadata was attributed to the wrong stage");
    }
}

void receive_failure_stages() {
    for(const auto expected:{ReceiveStage::setup, ReceiveStage::input, ReceiveStage::conversion,
                             ReceiveStage::scoring, ReceiveStage::stopped}) {
        std::stop_source stop;
        auto replay=replay_source();
        replay.tuned=expected==ReceiveStage::conversion;
        replay.format.usable_passband_hz=12000;
        if(expected!=ReceiveStage::setup)replay.read=[&](const RecordCapture& put,std::stop_token) {
            if(expected==ReceiveStage::input || expected==ReceiveStage::stopped) {
                stop.request_stop();
                if(expected==ReceiveStage::input)throw Error("provider failed during stop");
                return;
            }
            // Acknowledged IF needs a wider passband than the simulated device.
            const std::vector<float> pcm(2400);
            put({.pcm=pcm,.utc_seconds=1800000000.,.utc_source=CaptureUtcSource::provider_timestamp,
                 .tuning=audio::TuningSegment{.until_utc=1800000010.,.satellite_if=true}});
        };
        auto stage=ReceiveStage::unknown;
        bool rejected=false;
        try {
            listen(profile(),Crypto::amateur(),search(),"no-audio-device",[&](SessionUpdate) {
                if(expected==ReceiveStage::scoring)throw Error("receiver update failed");
            },{},stop.get_token(),{}, {},false,{},audio::ChannelMode::left_mono,
                {}, {}, {}, {}, &replay,&stage);
        } catch(const Error&) {rejected=true;}
        require(rejected && stage==expected,"Receive end stage lost the propagated error or operator stop");
    }
}

void live_provider_stop() {
    for(const std::string_view device:{"fake-provider-stop","fake-provider-error","fake-provider-overrun"}) {
        std::stop_source stop;
        auto stage=ReceiveStage::unknown;
        bool failed=false,overflow=false;
        try {
            listen(profile(),Crypto::amateur(),search(),device,{},[&]{stop.request_stop();},
                stop.get_token(),{}, {},false,{},audio::ChannelMode::left_mono,
                {}, {}, {}, {}, nullptr,&stage);
        } catch(const CaptureOverflow&) {failed=overflow=true;}
          catch(const Error&) {failed=true;}
        require(failed&&stop.stop_requested()&&overflow==(device=="fake-provider-overrun")&&
            stage==(device=="fake-provider-stop"?ReceiveStage::stopped:ReceiveStage::input),
            "Cooperative audio cancellation masked a provider error or was logged as a failure");
    }
}

void full_recording_row() {
    auto replay=replay_source();
    replay.tuned=true;
    const std::vector<float> pcm(48'000,.001f);
    replay.read=[&](const RecordCapture& put,std::stop_token) {
        put({.pcm=pcm,.first_frame=100,.utc_seconds=1800000000.,
             .utc_source=CaptureUtcSource::provider_timestamp,
             .tuning=audio::TuningSegment{.offset_hz=1.,.rate_hz_s=4.,.until_utc=1800000002.,.generation=7},
             .timing_revision=true});
    };
    std::size_t count=0;
    bool intact=true;
    listen(profile(),Crypto::amateur(),search(),"no-audio-device",{}, {}, {}, {}, {},false,{},
        audio::ChannelMode::left_mono,{}, {}, {},[&](const RecordedCapture& row) {
            if(row.pcm.empty())return;
            const double elapsed=count/48000.;
            intact&=row.first_frame==100+count && row.utc_seconds &&
                std::abs(*row.utc_seconds-(1800000000.+elapsed))<1.e-6 &&
                row.timing_revision==(count==0) && row.tuning && row.tuning->generation==7 &&
                std::abs(row.tuning->offset_hz-(1.+4.*elapsed))<1.e-8;
            count+=row.pcm.size();
        },&replay);
    require(intact&&count==pcm.size(),"A full recording row lost UTC, tuning or sample continuity");
}

void scoring_stop() {
    // Hold the input open until the scorer publishes from its worker, so
    // this tests worker shutdown and precedence, not the final caller update.
    for(const auto expected:{ReceiveStage::stopped,ReceiveStage::input,ReceiveStage::scoring}) {
        auto replay=replay_source();
        std::stop_source stop;
        replay.read=[&](const RecordCapture& put,std::stop_token token) {
            const std::vector<float> pcm(48'000);
            put({.pcm=pcm});
            const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(5);
            while(!token.stop_requested()&&std::chrono::steady_clock::now()<limit)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            require(token.stop_requested(),"Scorer never reached the cancellation point");
            if(expected==ReceiveStage::input)throw Error("provider failure during scoring shutdown");
        };
        auto stage=ReceiveStage::unknown;
        bool failed=false;
        try {
            listen(profile(),Crypto::amateur(),search(),"no-audio-device",[&](SessionUpdate) {
                stop.request_stop();
                if(expected==ReceiveStage::scoring)throw Error("FFT cancelled");
                // Exercise a real stop check also used by the IF converter.
                (void)modem::detail::search_fft::FloatPlan(8192,stop.get_token());
                throw std::logic_error("FFT ignored cooperative cancellation");
            },{},stop.get_token(),{}, {},false,{},audio::ChannelMode::left_mono,
                {}, {}, {}, {}, &replay,&stage);
        } catch(const Error&) {failed=true;}
        require(failed&&stage==expected,"A cooperative scorer stop masked a real receive error");
    }
}

void dated_capture_origin() {
    auto p=profile();
    p.address_mode=AddressMode::utc;
    const auto key=Crypto::amateur();
    const auto opening=utc_data_start_at_or_after(UtcTime(std::chrono::seconds(1800000000)),p);
    constexpr std::size_t lead=12000;
    const auto origin=opening-std::chrono::milliseconds(250);
    const auto schedule=make_utc_opening_schedule(p,key,utc_opening_address(opening,p));
    const auto data=modulate_audio(p,schedule,713,.1f);
    std::vector<float> pcm(lead,0.f);
    pcm.insert(pcm.end(),data.begin(),data.end());
    pcm.resize(pcm.size()+p.audio_samples(p.max_word_samples()*p.receive_quiet_span(2))+48000);
    auto replay=replay_source();
    constexpr std::uint64_t absolute_origin=4'800'007;
    replay.read=[&](const RecordCapture& put,std::stop_token stop) {
        for(std::size_t first=0;first<pcm.size()&&!stop.stop_requested();first+=2400) {
            const auto count=std::min<std::size_t>(2400,pcm.size()-first);
            put({.pcm=std::span(pcm).subspan(first,count),.first_frame=absolute_origin+first,
                .utc_seconds=std::chrono::duration<double>(origin.time_since_epoch()).count()+first/48000.,
                .utc_source=CaptureUtcSource::provider_timestamp,.uncertainty_seconds=.0005});
        }
    };
    unsigned words=0,complete=0;
    listen(p,key,search(),"no-audio-device",[&](SessionUpdate update) {
        for (const auto& receipt:update.receipts) {
            if(receipt.decision==Decision::data) {
                require(receipt.payload==713&&receipt.ordinal==utc_transmit_word_address(p,opening,0),
                        "Replay shifted the UTC address of a mid-capture recording");
                ++words;
            } else if(receipt.decision==Decision::complete)++complete;
        }
    },{}, {}, {}, {},false,{},audio::ChannelMode::left_mono,{}, {}, {}, {}, &replay);
    require(words==1&&complete==1,"Mid-capture replay failed to decode and physically close");
}

void clock_loss() {
    auto replay=replay_source();
    const std::vector<float> pcm(2400,.001f);
    replay.read=[&](const RecordCapture& put,std::stop_token) {
        put({.pcm=pcm,.first_frame=0,.utc_seconds=1800000000.,
             .utc_source=CaptureUtcSource::provider_timestamp});
        put({.pcm=pcm,.first_frame=2400});
    };
    bool undated=false;
    listen(profile(),Crypto::amateur(),search(),"no-audio-device",{}, {}, {}, {}, {},false,{},
        audio::ChannelMode::left_mono,{}, {}, {},[&](const RecordedCapture& block) {
            if(block.first_frame==2400&&!block.pcm.empty())undated=!block.utc_seconds;
        },&replay);
    require(undated,"An undated replay interval inherited a stale capture clock");
}

void held_carrier_controls() {
    using Tracker=detail::SatelliteIf;
    require(std::abs(Tracker::held_slew_limit_hz_s-6.866455078125)<1.e-10,
            "Held-tone recurrence limit no longer matches its fine FFT and disjoint history");
    require(Tracker::held_slew_supported(1.163635f)&&!Tracker::held_slew_supported(7.f)&&
            !Tracker::held_slew_supported({}),
            "Held-tone IF filtered a faster or unbounded legitimate carrier declaration");
    for (const bool mixed:{false,true}) {
        auto scout=std::make_unique<Tracker>(1.,Tracker::Tracking::general,2.56,mixed);
        std::array<float,1024> re,im;
        std::uint64_t sample=0;
        double target_phase=0,line_phase=0;
        std::mt19937 noise(49161);
        for (const double target:{-2120.,-1204.}) {
            const auto first=sample;
            // A mixed public bank must retain the 0.16 s calendar even
            // while its primary profile has a 2.56 s held position.
            const double hold=mixed?.16:2.56;
            const int frames=mixed?768:1920;
            for(int frame=0;frame<frames;++frame) {
                for(std::size_t i=0;i<re.size();++i,++sample) {
                    const auto time=double(sample)/48000.;
                    const auto relative=double(sample-first)/48000.;
                    const auto tone=-1000.+(std::uint64_t(relative/hold)*7%32)*62.5;
                    target_phase=std::remainder(target_phase+2*std::numbers::pi*(target+tone)/48000.,
                                                2*std::numbers::pi);
                    line_phase=std::remainder(line_phase+2*std::numbers::pi*(-3800.+40.*time)/48000.,
                                              2*std::numbers::pi);
                    const auto z=std::polar(.08,target_phase)+std::polar(.2,line_phase)+
                        std::polar(.001,2*std::numbers::pi*noise()/noise.max());
                    re[i]=z.real();im[i]=z.imag();
                }
                scout->process(re,im,{-6000,6000,0});
            }
            require(std::abs(scout->offset_hz()-target)<291.,
                    "Coarse IF lost a held or mixed-calendar train to a moving line");
        }
        if(!mixed) {
            for(unsigned frame=0;frame<144;++frame) {
                re.fill(0);im.fill(0);
                scout->process(re,im,{-6000,6000,0});
            }
            require(!scout->supported(),"Long-tone scout extended its support timeout when views became slower");
        }
    }
    auto no_train=std::make_unique<Tracker>(1.,Tracker::Tracking::general,2.56,true);
    std::array<float,1024> re,im;
    for(unsigned frame=0;frame<1152;++frame) {
        for(unsigned i=0;i<re.size();++i) {
            const double time=(std::uint64_t(frame)*re.size()+i)/48000.;
            const auto z=std::polar(.2,2*std::numbers::pi*(-3800.*time+20.*time*time));
            re[i]=z.real();im[i]=z.imag();
        }
        no_train->process(re,im,{-6000,6000,0});
    }
    require(no_train->offset_hz()==0.,"A sweeping carrier alone became a Matrix train");
}

void rs44_capture(const std::string& directory, double shift, double date_shift, bool automatic,
                  double noise_rms, std::string_view expectation) {
    require(std::isfinite(shift) && std::abs(shift)<=7500.,"Invalid replay mixer shift");
    require(std::isfinite(date_shift)&&std::abs(date_shift)<=120.,"Invalid replay UTC shift");
    require(std::isfinite(noise_rms)&&noise_rms>=0.&&noise_rms<=1.,"Invalid added noise RMS");
    require(expectation.empty()||expectation=="word"||expectation=="none","Invalid replay expectation");
    Profile p{.copies=6,.address_mode=AddressMode::utc,.waveform=Waveform::mid_15_62,
              .audio_carrier_hz=1650.,.rf_shift_hz=145967350.,.coded_mfsk=true,.mfsk_looks=160,
              .mfsk_blind_limit=7};
    p.fec_channel=FecChannel::parse("0");
    p.satellite_channel=SatelliteChannel::scheduled(44909);
    p.validate();
    LinkInputs link{.shift_hz=145967350.,.shift_oscillator="ic-7100",.spread="hf-best",
        .carrier_hz=145969000.,.nominal_rf_shift_hz=145967350.,
        .rf_reference_hz=.5*(145969000.+435636000.)};
    auto s=plan_search_for_profile(link,p);
    s.compute=Compute::cpu;s.workers=2;s.keep_detector=false;
    s.quiet_slots=satellite_quiet_slots;
    s.reserve_satellite_calendars();
    s.satellite_carrier_tracking=true;
    std::vector<ReceiveAlternative> alternatives;
    if(automatic)for(const auto [looks,limit]:std::array<std::pair<unsigned,unsigned>,4>{{{80,7},{40,8},{20,7},{10,14}}}) {
        auto other=p;
        other.mfsk_looks=looks;
        other.mfsk_blind_limit=limit;
        other.validate();
        auto search=plan_search_for_profile(link,other);
        search.compute=Compute::cpu;search.workers=2;search.keep_detector=false;
        search.quiet_slots=satellite_quiet_slots;
        search.reserve_satellite_calendars();search.satellite_carrier_tracking=true;
        alternatives.push_back({other,search});
    }
    std::cout<<"calendars="<<1+alternatives.size()<<" looks="<<p.mfsk_looks;
    for(const auto& alt:alternatives)std::cout<<','<<alt.profile.mfsk_looks;
    std::cout<<'\n';
    auto source=recorded_capture_source(directory);
    const auto read=source.read;
    source.read=[read,shift,date_shift,noise_rms](const RecordCapture& put,std::stop_token stop) {
        // Pair exactly the same added noise across displacement trials.
        // Apply it to the input, before any IF conversion or peak selection.
        std::mt19937 engine(44909);
        std::normal_distribution<float> gaussian;
        std::vector<float> samples;
        read([&](const RecordedCapture& input) {
            auto block=input;
            if(noise_rms>0.) {
                samples.assign(input.pcm.begin(),input.pcm.end());
                for(auto& x:samples)x+=float(noise_rms)*gaussian(engine);
                block.pcm=samples;
            }
            if(block.utc_seconds)*block.utc_seconds+=date_shift;
            if (block.tuning) {
                block.tuning->offset_hz+=shift;
                block.tuning->until_utc+=date_shift;
                if(block.tuning->satellite_pass_end_utc)*block.tuning->satellite_pass_end_utc+=date_shift;
            }
            put(block);
        },stop);
    };
    unsigned data=0,complete=0,pass_end=0,no_room=0;
    Processing last;
    double offset=std::numeric_limits<double>::infinity();
    bool correct=true;
    const auto began=std::chrono::steady_clock::now();
    listen(p,Crypto::amateur(),s,"recorded-rs44-no-device",[&](SessionUpdate update) {
        for (const auto& r:update.receipts) {
            std::cout<<"receipt="<<int(r.decision)<<" ordinal="<<r.ordinal
                <<" score="<<r.score<<" cutoff="<<r.cutoff<<" carrier="<<r.carrier_hz;
            if(update.receive_calendar)std::cout<<" calendar="<<*update.receive_calendar;
            if(r.payload)std::cout<<" payload="<<*r.payload;
            std::cout<<'\n';
            if(r.decision==Decision::data) {
                ++data;
                correct &= r.payload==1004 && r.ordinal==878304252 && r.score>=r.cutoff;
            }
            if(r.decision==Decision::complete) {
                ++complete;pass_end+=r.satellite_pass_end;no_room+=r.satellite_pass_no_room;
            }
        }
        last=std::move(update.processing);
        if (last.carrier_acquisition && last.carrier_acquisition->offset_hz!=offset) {
            offset=last.carrier_acquisition->offset_hz;
            std::cout<<"scout sample="<<last.received<<" offset="<<offset
                <<" supported="<<last.carrier_acquisition->supported<<'\n';
        }
    },{}, {}, {}, {},false,{},audio::ChannelMode::left_mono,{},alternatives, {}, {}, &source);
    std::cout<<"SUMMARY shift="<<shift<<" date_shift="<<date_shift<<" noise_rms="<<noise_rms
        <<" DATA="<<data<<" complete="<<complete
        <<" pass_end="<<pass_end<<" no_room="<<no_room<<" gaps="<<last.input_gaps
        <<" maximum="<<last.energy_maximum.value_or(0)
        <<" cutoff="<<last.energy_maximum_cutoff.value_or(0)<<" workers="<<last.workers
        <<" peak_backlog="<<last.peak_backlog_samples
        <<" seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count()<<'\n';
    require(correct,"Recorded acquisition admitted an incorrect payload or address");
    if(std::abs(date_shift)>12.||expectation=="none")require(data==0,"Negative control admitted recorded DATA");
    else if(expectation=="word"||(date_shift==0. && !noise_rms && (shift==0. || shift==320.)))
        require(data==1&&complete==1&&pass_end==1&&no_room==1,
                "RS-44 replay did not recover its word and establish completion at pass end");
}
}

int main(int argc,char** argv) try {
    std::cout<<std::setprecision(12);
    if (argc>=3 && argc<=7 && (std::string_view(argv[1])=="--rs44"||std::string_view(argv[1])=="--rs44-auto")) {
        rs44_capture(argv[2],argc>=4?std::stod(argv[3]):0.,argc>=5?std::stod(argv[4]):0.,
                     std::string_view(argv[1])=="--rs44-auto",argc>=6?std::stod(argv[5]):0.,argc>=7?argv[6]:"");
        return 0;
    }
    require(argc==1,"usage: test_matrix_capture_replay [--rs44|--rs44-auto capture-directory [mixer-shift-hz [utc-shift-seconds [noise-rms [word|none]]]]]");
    exact_capture();
    dated_capture_origin();
    clock_loss();
    invalid_capture();
    receive_failure_stages();
    live_provider_stop();
    full_recording_row();
    scoring_stop();
    held_carrier_controls();
    std::cout<<"Matrix recorded-source transport checks passed\n";
} catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
