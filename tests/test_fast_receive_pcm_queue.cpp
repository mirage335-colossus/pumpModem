#include "fast/receive_pcm_queue.hpp"
#include "fast/fsk_parallel.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/playback_buffer.hpp"
#include "fast/session_state.hpp"
#include "datapump/fast/preset.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace datapump::fast;
using namespace datapump::fast::detail;

void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

void check_playback_profiles() {
    const auto stages=[](const Profile& profile,const char* message) {
        validate(profile);
        require(needs_playback_buffer(profile),message);
    };
    auto ofdm=capacity_profile(Channel::acoustic);
    stages(ofdm,"Ordinary Bulk OFDM skipped PCM staging");
    ofdm.interleave_depth=16;
    stages(ofdm,"Deep stationary Bulk OFDM skipped PCM staging");
    ofdm.constellation=4;
    ofdm.ofdm_fft_size=8192;
    ofdm.ofdm_pilot_stride=2;
    ofdm.ofdm_long_delay=true;
    ofdm.ofdm_interleaved=true;
    stages(ofdm,"Dense-tracking Bulk OFDM skipped PCM staging");

    auto compact=capacity_profile(Channel::acoustic_short);
    compact.channel=Channel::acoustic;
    compact.short_acoustic_waveform=true;
    compact.acoustic_ofdm=false;
    compact.ofdm_training_blocks=16;
    compact.constellation=4;
    compact.code_rate=CodeRate::half;
    compact.ldpc_frame_bits=1944;
    compact.interleave_depth=4;
    compact.symbol_rate=31.25;
    compact.carrier_hz=1800.;
    stages(compact,"Compact Bulk QAM skipped PCM staging");

    auto tones=capacity_profile(Channel::acoustic);
    for(const auto& mode:fsk_modes()) {
        apply_fsk_mode(tones,mode.id);
        for(const auto rate:{44100U,48000U,192000U}) {
            tones.sample_rate=rate;
            stages(tones,"Bulk single-group FSK skipped PCM staging");
        }
    }
    tones.sample_rate=48000;
    apply_fsk_mode(tones,fsk::parallel::constellation_id);
    stages(tones,"Bulk 125 Hz single-pair FSK skipped PCM staging");
    apply_fsk_mode(tones,fsk::parallel::mode_id);
    stages(tones,"Bulk parallel FSK skipped PCM staging");
    tones.short_acoustic_waveform=true;
    tones.fsk_observations=fsk::parallel::diversity_observations;
    stages(tones,"Bulk diversity FSK skipped PCM staging");

    stages(capacity_profile(Channel::ssb),"Single-carrier SSB skipped PCM staging");
    stages(resolve_snr_preset(Channel::ssb,default_expected_snr(Channel::ssb)).profile,
        "Stationary SSB OFDM skipped PCM staging");
    const ChannelAssumptions clean{};
    const auto wire=resolve_snr_preset(Channel::wire,default_expected_snr(Channel::wire),clean);
    stages(wire.profile,"Tested dense Audio cable skipped PCM staging");
    require(playback_buffer_block_count(wire.profile)==128&&
            playback_buffer_block_count(capacity_profile(Channel::ssb))==default_playback_buffer_blocks,
        "Dense cable and radio must use their respective PCM reserve bounds");
    for(const auto snr:{40.,50.})
        stages(resolve_generous_snr_preset(wire,snr,0,clean).profile,"Generous dense Audio cable skipped PCM staging");
    for(const auto channel:{Channel::acoustic_short,Channel::wire,Channel::fm})
        require(!needs_playback_buffer(capacity_profile(channel)),"PCM staging changed another channel's playback path");
}

void check_playback_continuity() {
    using namespace std::chrono_literals;
    struct Produced { std::size_t samples=0,end_sample=0; };
    const std::array cases{std::pair{false,default_playback_buffer_blocks},
        std::pair{true,default_playback_buffer_blocks},std::pair{true,dense_cable_playback_buffer_blocks}};
    for(const auto [starve,blocks]:cases) {
        std::stop_source stop;
        datapump::execution::Mutex mutex;
        datapump::execution::StopCondition condition;
        const auto caller=datapump::execution::current_context();
        const auto reserve=2400*blocks;
        const auto length=starve?reserve:2400*2+17;
        std::size_t generated=0,posted=0,block_end=0;
        std::atomic<bool> started=false;
        bool blocked=false;
        PlaybackBuffer<Produced> buffer(stop.get_token(),[&](std::span<float> output) {
            started=true;
            require(datapump::execution::current_context()!=caller,"PCM generated on the playback callback");
            if(starve&&generated==length) {
                std::unique_lock lock(mutex);
                blocked=true;
                condition.notify_all();
                condition.wait(lock,stop.get_token(),[]{return false;});
            }
            const auto count=std::min(length-generated,output.size());
            for(auto& sample:output.first(count))sample=static_cast<float>(++generated);
            return Produced{count,generated};
        },blocks);
        require(buffer.workspace_bytes()>=reserve*sizeof(float),"PCM reserve omitted owned storage from workspace");
        struct Cancel {
            std::stop_source& stop;
            ~Cancel() {stop.request_stop();}
        } cancel{stop};

        std::array<float,1001> output{};
        require(!buffer.read({}).samples&&!started.load(),"Empty pull started the PCM source");
        while(posted<length) {
            const auto next=buffer.read(output);
            require(next.samples,"Playback staging dropped prepared samples");
            for(const auto sample:std::span(output).first(next.samples))
                require(sample==static_cast<float>(++posted),"Playback staging altered PCM order or inserted silence");
            if(next.delivered) {
                block_end+=next.delivered->samples;
                require(next.delivered->end_sample==block_end&&block_end==posted,
                    "Playback metadata preceded its posted samples");
            }
            if(starve&&posted==2400) {
                std::unique_lock lock(mutex);
                require(condition.wait_for(lock,2s,[&]{return blocked;}),"Stalled PCM source never reached the refill");
            }
        }
        require(block_end==length,"PCM staging omitted final block metadata");
        if(starve) {
            bool failed=false;
            try {(void)buffer.read(output);}catch(const datapump::Error&){failed=true;}
            require(failed,"Stalled PCM source reported EOF or inserted silence");
            stop.request_stop();
            const auto next=buffer.read(output);
            require(!next.samples&&!next.delivered,"Cancelled playback submitted stale PCM");
        } else {
            const auto end=buffer.read(output);
            require(!end.samples&&end.delivered&&end.delivered->end_sample==length&&
                !buffer.read(output).delivered,"Playback staging changed or repeated EOF metadata");
        }
    }

    PlaybackBuffer<Produced> failed({},[](std::span<float>) -> Produced {
        throw datapump::Error("fixture waveform generation failed");
    });
    std::array<float,1> output{};
    bool reported=false;
    try {(void)failed.read(output);}
    catch(const datapump::Error& error) {reported=std::string_view(error.what())=="fixture waveform generation failed";}
    require(reported,"Playback staging suppressed a waveform-generation fault");

    std::stop_source stop;
    PlaybackBuffer<Produced> cancelled(stop.get_token(),[](std::span<float> pcm) {
        std::ranges::fill(pcm,.25f);
        return Produced{pcm.size()};
    });
    require(cancelled.read(output).samples==1&&output.front()==.25f,"PCM cancellation fixture did not prime");
    stop.request_stop();
    output.front()=-1.f;
    const auto after_stop=cancelled.read(output);
    require(!after_stop.samples&&!after_stop.delivered&&output.front()==-1.f,
        "Playback staging released already queued PCM after cancellation");
}

void check_profile_caps() {
    auto ssb=capacity_profile(Channel::ssb);
    require(receive_pcm_capacity(ssb)==8*ssb.sample_rate,"Dense-pilot SSB capture lost its bounded backlog budget");
    ssb.ldpc_frame_bits=64800;
    require(receive_pcm_capacity(ssb)==8*ssb.sample_rate,"The full-frame SSB capture budget changed");
    ssb.pilot_spacing_symbols=128;
    require(receive_pcm_capacity(ssb)==8*ssb.sample_rate,"SSB backlog reserve changed with pilot geometry");
    auto dense=capacity_profile(Channel::ssb);
    dense.ldpc_frame_bits=64800;dense.constellation=4096;dense.code_rate=CodeRate::eight_ninths;
    require(receive_pcm_capacity(dense)==8*dense.sample_rate,"Qualified high-rate SSB lost its modeled capture budget");
    dense.sample_rate=44100;
    require(receive_pcm_capacity(dense)==8*dense.sample_rate,"SSB backlog reserve changed with sample rate");
    auto ofdm=capacity_profile(Channel::acoustic);
    ofdm.interleave_depth=2;
    require(receive_pcm_capacity(ofdm)==4*ofdm.sample_rate,"OFDM capture lost its minimum reserve");
    ofdm.interleave_depth=16;
    require(receive_pcm_capacity(ofdm)==9*ofdm.sample_rate,"Deep OFDM capture lost its coding burst reserve");
    ofdm.sample_rate=48001;
    ofdm.interleave_depth=7;
    require(receive_pcm_capacity(ofdm)==216005,"OFDM capture rounded an odd frame reserve down");
    for(const unsigned depth:{0U,17U}) {
        ofdm.interleave_depth=depth;
        bool rejected=false;
        try { (void)receive_pcm_capacity(ofdm); }
        catch(const std::invalid_argument&) { rejected=true; }
        require(rejected,"OFDM capture accepted an invalid local coding depth");
    }
    auto acoustic_fsk=capacity_profile(Channel::acoustic_short);
    for(const auto& mode:fsk_modes()) {
        apply_fsk_mode(acoustic_fsk,mode.id);
        for(const auto rate:{44100U,48000U}) {
            acoustic_fsk.sample_rate=rate;
            const auto four_groups=(16ULL*fsk::active_group_symbols*rate+124)/125;
            require(receive_pcm_capacity(acoustic_fsk)==rate+four_groups,
                "Active acoustic FSK capture lost its paired terminal comparison reserve");
        }
    }
    auto wire=capacity_profile(Channel::wire);
    require(receive_pcm_capacity(wire)==3*wire.sample_rate,"Wire capture lost its four-frame burst reserve");
    wire.interleave_depth=16;
    require(receive_pcm_capacity(wire)==9*wire.sample_rate,"Wire capture lost its maximum-depth bound");
    wire.extended_line_blocks=true;
    require(receive_pcm_capacity(wire)==17*wire.sample_rate,"Bulk wire capture lost its adjacent-row burst reserve");
    wire.extended_line_blocks=false;
    wire.sample_rate=48001;
    wire.interleave_depth=3;
    require(receive_pcm_capacity(wire)==120003,"Wire capture rounded an odd frame reserve down");
    for(const unsigned depth:{0U,17U}) {
        wire.interleave_depth=depth;
        bool rejected=false;
        try { (void)receive_pcm_capacity(wire); }
        catch(const std::invalid_argument&) { rejected=true; }
        require(rejected,"Wire capture accepted an invalid local coding depth");
    }
    const auto fm=capacity_profile(Channel::fm);
    require(receive_pcm_capacity(fm)==fm.sample_rate,"Unsupported single-carrier geometry inherited a modeled capture budget");
}

void check_capture_clock_reanchors() {
    constexpr auto rate=48000U;
    constexpr auto quarter_samples=rate/4;
    constexpr auto quarters=8*60*60*4;
    constexpr auto delayed_start=32*181*4-12;
    constexpr auto delayed_end=delayed_start+12*4;
    constexpr auto wall_step=(7*60*60+13)*4;
    constexpr double steady_start=48900.;
    constexpr double utc_start=1796161000.;
    for(const double ppm:{100.,-990.}) {
        CaptureClockAnchor anchor;
        const auto elapsed=[&](unsigned quarter) {
            return .25*quarter/(1.+ppm*1e-6);
        };
        double previous_origin=0.;
        for(unsigned quarter=1;quarter<=quarters;++quarter) {
            const auto capture_time=elapsed(quarter);
            const auto stamp_adjustment=quarter>=wall_step?5400.:0.;
            // For twelve seconds, hold ordered ingress and then deliver that
            // entire burst across a sample-clock window boundary.
            const bool delayed=quarter>delayed_start&&quarter<=delayed_end;
            const auto ingress_time=delayed?elapsed(delayed_end)+.002*(quarter-delayed_start):
                capture_time+.002*(quarter%5);
            const auto origin=anchor.observe(quarter_samples,rate,utc_start+ingress_time+stamp_adjustment,
                steady_start+ingress_time);
            const auto inferred=origin+.25*quarter;
            const auto captured=utc_start+capture_time+stamp_adjustment;
            require(std::abs(inferred-captured)<.1,"Fast capture clock drifted away from audio ingress time");
            if(quarter==wall_step)
                require(std::abs(origin-previous_origin-5400.)<.02,
                    "Fast capture clock retained a stale UTC offset after a wall-clock step");
            previous_origin=origin;
        }
    }
}

void check_wire_coding_burst() {
    const auto wire=capacity_profile(Channel::wire);
    const auto rate=static_cast<std::size_t>(wire.sample_rate);
    ReceivePcmQueue queue(receive_pcm_capacity(wire));
    CaptureClockAnchor anchor;
    constexpr double utc_start=1796161000.;
    constexpr double steady_start=48900.;
    double capture_origin=0.;
    std::array<float,1200> block{};
    std::size_t written=0,read=0;
    const auto capture=[&](std::size_t count) {
        while(count) {
            auto input=std::span(block).first(std::min(count,block.size()));
            for(auto& sample:input)sample=static_cast<float>(written++);
            const auto capture_end=static_cast<double>(written)/rate;
            capture_origin=anchor.observe(input.size(),wire.sample_rate,utc_start+capture_end,steady_start+capture_end);
            require(queue.push(input),"Wire coding burst dropped capture samples");
            count-=input.size();
        }
    };
    const auto consume=[&](std::size_t count) {
        while(count) {
            auto output=std::span(block).first(std::min(count,block.size()));
            require(queue.pop(output)==output.size(),"Wire coding burst lost a PCM block");
            for(auto sample:output)
                require(sample==static_cast<float>(read++),"Wire coding burst changed capture time or order");
            require(std::abs(capture_origin+static_cast<double>(read)/rate-
                (utc_start+static_cast<double>(written-queue.status().queued_samples)/rate))<1e-5,
                "Wire coding burst dated queued PCM from the newest capture instead of its sample position");
            count-=output.size();
        }
    };

    // Capture continues while the receiver spends two seconds on the fixed
    // LDPC cycle. The consumer then resumes while later samples keep arriving.
    capture(2*rate);
    require(queue.status().queued_samples==2*rate,"Wire capture did not retain the coding burst");
    consume(rate);
    capture(2*rate);
    require(queue.status().queued_samples==3*rate&&queue.status().peak_samples==3*rate,
        "Wire capture did not reach its exact bounded extent");
    queue.close();
    consume(3*rate);
    require(read==written&&!queue.status().overflow&&!queue.status().queued_samples,
        "Wire capture did not drain the continuous burst and wrapped tail");
}

void check_acoustic_coding_burst() {
    for(const auto channel:{Channel::acoustic,Channel::acoustic_short}) {
        auto profile=capacity_profile(Channel::acoustic);
        profile.channel=channel;
        profile.interleave_depth=16;
        const auto rate=static_cast<std::size_t>(profile.sample_rate);
        ReceivePcmQueue queue(receive_pcm_capacity(profile));
        std::array<float,1200> block{};
        std::size_t written=0,read=0;
        const auto capture=[&](std::size_t count) {
            while(count) {
                auto input=std::span(block).first(std::min(count,block.size()));
                for(auto& sample:input)sample=static_cast<float>(written++);
                require(queue.push(input),"Acoustic capture dropped samples during a coding burst");
                count-=input.size();
            }
        };
        const auto consume=[&](std::size_t count) {
            while(count) {
                auto output=std::span(block).first(std::min(count,block.size()));
                require(queue.pop(output)==output.size(),"Acoustic capture lost a coding-burst block");
                for(const auto sample:output)
                    require(sample==static_cast<float>(read++),"Acoustic coding burst changed PCM order");
                count-=output.size();
            }
        };
        // An eight-second blocked cycle exceeds the previous four-second
        // FIFO. Then drain and refill across the ring boundary.
        capture(8*rate);
        consume(6*rate);
        capture(5*rate);
        queue.close();
        consume(7*rate);
        require(read==written && !queue.status().overflow && queue.status().peak_samples==8*rate,
            "Acoustic capture failed to drain its bounded coding burst");
        require(queue.workspace_bytes()>=sizeof(queue)+queue.capacity()*sizeof(float),
            "Acoustic capture did not account for its PCM reserve");

        ReceivePcmQueue excess(receive_pcm_capacity(profile));
        for(std::size_t count=0;count<9*rate;count+=block.size()) {
            const auto part=std::min(block.size(),9*rate-count);
            require(excess.push(std::span(block).first(part)),"Acoustic capture rejected its bounded extent");
        }
        require(!excess.push(std::span(block).first(1))&&excess.status().overflow&&excess.status().closed,
            "Acoustic capture did not explicitly fail after its bounded extent");
    }
}

void check_wrap_and_close() {
    ReceivePcmQueue queue(5);
    const std::array first{1.F,2.F,3.F,4.F};
    const std::array second{5.F,6.F,7.F,8.F};
    std::array<float,5> output{};
    require(queue.push(first) && queue.pop(std::span(output).first(3))==3 &&
        output[0]==1.F && output[1]==2.F && output[2]==3.F,"Capture queue changed the first PCM prefix");
    require(queue.push(second),"Capture queue did not accept a full wrapped extent");
    queue.close();
    require(queue.pop(output)==output.size() && output==std::array{4.F,5.F,6.F,7.F,8.F},
        "Capture queue changed the wrapped PCM order at normal EOF");
    const auto status=queue.status();
    require(status.peak_samples==5 && !status.queued_samples && status.closed && !status.overflow &&
        !queue.push(first) && !queue.pop(output),"Capture queue lost its high-water mark or reopened after EOF");
    require(queue.workspace_bytes()>=sizeof(queue)+queue.capacity()*sizeof(float),
        "Capture queue did not charge its allocated PCM ring");
}

void check_faults_and_stop() {
    const std::array samples{.25F,.5F};
    std::array<float,2> output{};
    ReceivePcmQueue overflow(3);
    require(overflow.push(samples) && !overflow.push(samples) && !overflow.pop(output) && !overflow.push(samples),
        "Capture queue retained post-gap data after overflow");
    const auto overflowed=overflow.status();
    require(overflowed.closed && overflowed.overflow && overflowed.peak_samples==2 && overflowed.queued_samples==2,
        "Capture queue lost its overflow receipt");
    ReceivePcmQueue failed(3);
    require(failed.push(samples),"Capture fault fixture did not enqueue");
    failed.close("capture discontinuity");
    failed.close();
    require(!failed.pop(output) && failed.status().error=="capture discontinuity" && !failed.push(samples),
        "Capture queue drained into a discontinuity or discarded its error");
    ReceivePcmQueue cancelled(3);
    require(cancelled.push(samples),"Capture cancellation fixture did not enqueue");
    std::stop_source stop;
    stop.request_stop();
    require(!cancelled.pop(output,stop.get_token()) && cancelled.status().queued_samples==2,
        "Stopped capture consumer discarded or reported samples");
    const std::runtime_error cancellation("audio operation cancelled");
    const std::runtime_error fault("capture discontinuity");
    require(expected_audio_cancellation(cancellation,stop.get_token()) &&
            !expected_audio_cancellation(cancellation,{}) && !expected_audio_cancellation(fault,stop.get_token()),
            "Capture teardown suppressed a genuine device fault or mislabeled cancellation");
}
}

int main() {
    try {
        check_playback_profiles();
        check_playback_continuity();
        check_profile_caps();
        check_capture_clock_reanchors();
        check_wire_coding_burst();
        check_acoustic_coding_burst();
        check_wrap_and_close();
        check_faults_and_stop();
        return 0;
    }catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
