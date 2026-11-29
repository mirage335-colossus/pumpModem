#include "fast_test_key.hpp"
#include "resource_test_margin.hpp"
#include "datapump/fast/codec.hpp"
#include "datapump/fast/compression.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "datapump/fast/simulation.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace datapump;
using namespace datapump::fast;
namespace {
constexpr double reference_snr_db=-6;
bool legacy_convolutional=false;
unsigned ldpc_depth=0,ldpc_markers=0,ldpc_pilots=0;
constexpr double reference_bandwidth_hz=17500;
constexpr std::size_t target_source_bytes=2560;
constexpr std::size_t minimum_attachment_bytes=32;
constexpr std::size_t echo_delay_samples=240;
constexpr std::uint64_t memory_quota=1024*1024;

void require(bool ok,const std::string& message) {
    if(!ok)throw std::runtime_error(message);
}

Profile short_profile() {
    // Keep this FEC/noise fixture at its original selected-band SNR. The
    // adverse-channel default has separate fade-margin reception checks.
    const auto preset=resolve_snr_preset(Channel::acoustic_short,reference_snr_db,ChannelAssumptions{});
    auto p=preset.profile;
    if(legacy_convolutional) {
        // Exercise the previous compact convolutional coding choice with the
        // current fixed single-carrier waveform, independently of Auto.
        p=profile(Channel::acoustic_short);p.acoustic_ofdm=false;p.ofdm_training_blocks=16;
        p.carrier_hz=1800;p.rolloff=.20;p.amplitude*=std::sqrt(2.)/4.5;
        p.symbol_rate=920.14612674713135;p.constellation=4;p.code_rate=CodeRate::half;
        p.compact_convolutional=true;p.interleave_depth=1;
        p.marker_spacing_intervals=1;p.pilot_spacing_symbols=64;
    }
    if(ldpc_depth)p.interleave_depth=ldpc_depth;
    if(ldpc_markers)p.marker_spacing_intervals=ldpc_markers;
    if(ldpc_pilots)p.pilot_spacing_symbols=ldpc_pilots;
    require(preset.reference_bandwidth_hz==reference_bandwidth_hz&&
        preset.expected_snr_db==reference_snr_db,
        "weak short acoustic preset lost its original-band -6 dB reference");
    require(p.channel==Channel::acoustic_short&&p.capacity_mode&&
        p.compact_convolutional==legacy_convolutional&&p.interleave_depth==(ldpc_depth?ldpc_depth:1),
        "weak short acoustic regression no longer uses the separate short profile");
    require(p.sample_rate==48000,"short acoustic fixture changed its sample rate");
    const auto selected_snr=reference_snr_db+10*std::log10(reference_bandwidth_hz/occupied_bandwidth_hz(p));
    require(std::abs(selected_snr-6)<.01&&!p.acoustic_ofdm&&p.constellation==4&&
        (legacy_convolutional||p.ldpc_frame_bits==1944),
        "weak short acoustic fixture lost its 6 dB selected-band QPSK geometry");
    return p;
}

double noise_sigma(const Profile& p) {
    // This is SNR over the ORIGINAL 17.5 kHz channel, not the narrowed
    // occupied band. Real white PCM noise contributes 2B/Fs of its power in
    // that band. Keep its density fixed through startup and absence.
    const auto nominal_power=p.acoustic_ofdm?std::pow(p.amplitude/4.5,2):p.amplitude*p.amplitude/2;
    return std::sqrt(nominal_power*p.sample_rate/
        (2*reference_bandwidth_hz*std::pow(10.,reference_snr_db/10)));
}

Bytes random_content(bool short_message) {
    Bytes bytes(short_message?minimum_attachment_bytes:target_source_bytes);std::mt19937 random(0x61327368);
    for(auto& byte:bytes)byte=static_cast<std::uint8_t>(random());
    bytes.front()=bytes.back()=0;
    return bytes;
}

Bytes text_content(bool short_message,std::string_view message={}) {
    if(!message.empty())return Bytes(message.begin(),message.end());
    if(short_message) {
        const std::string text="é";
        return Bytes(text.begin(),text.end());
    }
    Bytes text(target_source_bytes);std::mt19937 random(0x74657874);
    for(auto& byte:text)byte=static_cast<std::uint8_t>(' '+random()%95);
    text.back()='\n';return text;
}

std::vector<float> resample(const std::vector<float>& input,double ppm) {
    if(ppm==0)return input;
    const auto ratio=1+ppm*1e-6;
    std::vector<float> output(static_cast<std::size_t>(std::ceil(static_cast<double>(input.size())*ratio)));
    // The same 48-tap Blackman-windowed sinc used by the existing acoustic
    // regression avoids introducing linear-interpolation treble attenuation.
    for(std::size_t i=0;i<output.size();++i) {
        const auto coordinate=static_cast<double>(i)/ratio;
        const auto center=static_cast<std::int64_t>(coordinate);
        double sum=0,weight=0;
        for(int j=-23;j<=24;++j) {
            const auto k=center+j;
            if(k<0||k>=static_cast<std::int64_t>(input.size()))continue;
            const auto t=static_cast<double>(k)-coordinate;
            const auto sinc=std::abs(t)<1e-12?1.:std::sin(std::numbers::pi*t)/(std::numbers::pi*t);
            const auto w=sinc*(.42+.5*std::cos(std::numbers::pi*t/24)+
                .08*std::cos(2*std::numbers::pi*t/24));
            sum+=input[static_cast<std::size_t>(k)]*w;weight+=w;
        }
        output[i]=weight?static_cast<float>(sum/weight):0;
    }
    return output;
}

struct Fixture {
    Profile profile=short_profile();
    Bytes source;
    std::string filename;
    std::optional<Crypto> key;
    TransmitEstimate estimate;
    std::size_t encoded_bytes=0;
    std::vector<float> waveform;
    Bytes expected_bits;
    Fixture(bool encrypted,bool attachment,bool short_text=false,std::string_view message={}):
        source(attachment?random_content(short_text):text_content(short_text,message)),
        filename(attachment?"café.bin":""),
        key(encrypted?std::optional<Crypto>(fast_test::key(Bytes(32,0x69))):std::nullopt) {
        const auto prepared=attachment?
            prepare_xz_attachment(byte_source(source),filename,memory_quota):
            prepare_xz_source(byte_source(source),memory_quota);
        encoded_bytes=prepared.encoded.size();
        require(prepared.source_bytes==source.size(),"XZ source accounting included its attachment envelope");
        if(attachment&&!short_text)require(prepared.encoded.size()>target_source_bytes,
            "short acoustic target fixture stopped exercising an incompressible 2.5 KiB file");
        estimate=estimate_transmission(profile,encrypted,prepared.encoded.size());
        if(short_text&&!attachment) {
            require(prepared.encoded.size()<=capacity_source_bytes_per_cycle(profile,encrypted),
                "weak short acoustic minimum fixture no longer fits one source cycle");
            require(estimate.seconds<=(ldpc_depth?16.5:12.5),
                "weak short acoustic minimum transfer exceeded its bounded airtime");
        }
        auto encoder=fast::testing::deterministic_encoder(profile,key,byte_source(prepared.encoded),
            0x73686f7274617564ULL,SourceEncoding::xz);
        Transmitter tx(profile,[&](std::span<std::uint8_t> bits) {
            const auto have=encoder.next_interval(bits);
            if(have)expected_bits.insert(expected_bits.end(),bits.begin(),bits.end());
            return have;
        });
        std::array<float,977> chunk{};
        while(!tx.finished()) {
            const auto count=tx.read(chunk);
            waveform.insert(waveform.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));
        }
        require(encoder.intervals_emitted()==estimate.intervals&&
            encoder.intervals_emitted()%cycle_intervals(profile)==0&&
            waveform.size()+end_silence_samples(profile)==estimate.samples,
            "short acoustic estimate differs from actual complete sampled coding cycles and absence");
        require(end_silence_samples(profile)>=6ULL*profile.sample_rate,
            "short acoustic estimate omitted the mandatory six-second physical absence");
    }
};

void reject_diffuse_echo() {
    const auto p=short_profile();
    ChannelAssumptions effects;
    effects.delay_ms=1000.*echo_delay_samples/p.sample_rate;
    const auto rejects=[&](auto&& action) {
        try {action();}
        catch(const Error& error) {
            require(std::string_view(error.what()).find("diffuse channel")!=std::string_view::npos,
                "short acoustic echo rejected for an unrelated reason");
            return;
        }
        throw std::runtime_error("short acoustic diffuse echo reached waveform processing");
    };
    rejects([&]{validate_waveform_assumptions(p,effects);});
    rejects([&]{Receiver receiver(p,[](std::span<const float>,bool)->std::optional<ValidatedCapacityCycle>{return {};},{},{},{},effects);});
    SimulationSettings injected;
    injected.delay_ms=effects.delay_ms;
    std::size_t source_calls=0;
    rejects([&]{SimulationChannel channel(p,injected,[&](std::span<std::complex<float>>) {
        ++source_calls;return std::size_t{0};
    });});
    require(source_calls==0,"short acoustic rejected echo consumed its source");
    std::cout<<"echo_rejected delay_ms="<<effects.delay_ms<<" generated_samples=0 source_calls=0\n";
}

std::vector<float> channel_signal(const Fixture& fixture,double ppm) {
    constexpr std::size_t startup_samples=1371;
    std::vector<float> input(startup_samples+fixture.waveform.size());
    std::copy(fixture.waveform.begin(),fixture.waveform.end(),input.begin()+startup_samples);
    // Clock drift is applied before receiver noise so it cannot color the noise.
    // These retained reception fixtures declare and inject no diffuse spread.
    return resample(input,ppm);
}

void sampled_completion(const char* label,bool encrypted,bool attachment,bool short_text,
                        double ppm,std::uint32_t seed,std::string_view message={}) {
    const Fixture f(encrypted,attachment,short_text,message);
    if(!message.empty()&&source_bootstrap_framing(f.profile))require(f.encoded_bytes<=60&&f.estimate.intervals==1&&
        f.estimate.seconds>=10.&&f.estimate.seconds<=10.5,
        "default clipboard fox did not fit its first ten-second fixed allocation");
    const auto signal=channel_signal(f,ppm);
    StreamDecoder decoder(f.profile,f.key,memory_quota,SourceEncoding::xz);
    std::uint64_t intervals=0,hard_errors=0,unknown_bits=0;
    Receiver receiver(f.profile,[&](std::span<const float> soft) {
        require(++intervals<=f.estimate.intervals,"short acoustic receiver invented tail intervals");
        for(std::size_t i=0;i<soft.size();++i) {
            unknown_bits+=soft[i]==0;
            hard_errors+=(soft[i]>0)!=f.expected_bits[(intervals-1)*physical_interval_bits+i];
        }
        decoder.push_interval(soft);
    });
    std::mt19937 random(seed);
    std::normal_distribution<float> gaussian(0,static_cast<float>(noise_sigma(f.profile)));
    std::array<float,1201> chunk{};
    for(std::size_t at=0;at<signal.size();) {
        const auto count=std::min(chunk.size(),signal.size()-at);
        for(std::size_t i=0;i<count;++i)chunk[i]=signal[at+i]+gaussian(random);
        receiver.push(std::span<const float>(chunk).first(count));at+=count;
        require(!receiver.progress().physical_complete,
            std::string(label)+": continuing signal was classified complete");
        require(!decoder.snapshot().complete&&!decoder.result()&&!decoder.snapshot().source_bytes,
            "short acoustic source or metadata escaped before physical completion");
    }
    require(receiver.progress().acquired,std::string(label)+": valid short training was not acquired");
    decoder.finish(false);
    require(!decoder.result()&&!decoder.snapshot().complete,
        "short acoustic cancellation or codec completion substituted for physical absence");
    const auto feed_noise=[&](std::uint64_t samples) {
        while(samples) {
            const auto count=std::min<std::uint64_t>(samples,chunk.size());
            for(std::size_t i=0;i<count;++i)chunk[i]=gaussian(random);
            receiver.push(std::span<const float>(chunk).first(count));samples-=count;
        }
    };
    const auto partial=static_cast<std::uint64_t>(5.5*f.profile.sample_rate);
    feed_noise(partial);
    require(!receiver.progress().physical_complete,
        "short acoustic profile completed after fewer than six seconds of observed absence");
    decoder.finish(receiver.progress().physical_complete);
    require(!decoder.result()&&!decoder.snapshot().complete&&!decoder.snapshot().source_bytes,
        "short acoustic partial absence exposed source bytes or attachment metadata");
    feed_noise(end_silence_samples(f.profile)-partial);
    receiver.finish();decoder.finish(receiver.progress().physical_complete);
    const auto state=decoder.snapshot();const auto result=decoder.result();
    std::cout<<label<<" source_bytes="<<f.source.size()<<" air_seconds="<<f.estimate.seconds
        <<" encoded_bytes="<<f.encoded_bytes
        <<" spread=none ppm="<<ppm<<" acquired="<<receiver.progress().acquired
        <<" complete="<<state.complete<<" intervals="<<intervals
        <<" hard_errors="<<hard_errors<<" unknown_bits="<<unknown_bits
        <<" changed_bits="<<state.ldpc_changed_bits<<" failed_frames="<<state.ldpc_failed_frames
        <<" receiver_workspace_bytes="<<receiver.workspace_bytes()
        <<" status="<<state.status<<'\n';
    require(receiver.progress().physical_complete&&state.physical_end&&state.complete&&result,
        std::string(label)+": noisy short acoustic source did not complete exactly");
    require(result->size()==f.source.size()&&state.source_bytes==f.source.size()&&
        Bytes(result->bytes().begin(),result->bytes().end())==f.source,
        "short acoustic source bytes changed or include the attachment envelope");
    require(result->is_attachment()==attachment&&result->filename()==f.filename,
        "short acoustic text or attachment metadata changed");
    require(state.encrypted==encrypted&&state.authenticated==encrypted,
        "short acoustic keyed/public integrity state changed");
    require(intervals==f.estimate.intervals&&state.intervals==f.estimate.intervals&&
        !state.failed_cycles&&!state.ldpc_failed_frames&&
        state.coding_cycles==f.estimate.intervals/cycle_intervals(f.profile),
        "weak short acoustic noisy coding fixture lost fixed cycle positions");
    require(hard_errors>0,"weak short acoustic noisy case did not exercise error correction");
    if(legacy_convolutional)require(!state.ldpc_frames&&!state.ldpc_iterations&&!state.ldpc_changed_bits,
        "compact convolutional correction was mislabeled as LDPC evidence");
    // Both callback interfaces now exercise the production competing model
    // acquisition, whose established bound is 64 MiB. The retired coherent-only
    // test route's 8 MiB target did not cover that native acquisition workspace.
    require(datapump::testing::benchmark_below(receiver.workspace_bytes(),std::size_t{64*1024*1024},"test_fast_acoustic_short_weak.receiver_workspace_bytes","workspace_bytes"),"short acoustic receiver exceeded canonical workspace bound");
}

void incomplete_controls() {
    const Fixture f(true,true,true);
    StreamDecoder decoder(f.profile,f.key,memory_quota,SourceEncoding::xz);
    Receiver receiver(f.profile,[&](std::span<const float> soft,bool feedback) {
        return decoder.push_interval(soft,feedback);
    },{},{},{});
    receiver.push(f.waveform);receiver.finish();decoder.finish(receiver.progress().physical_complete);
    require(receiver.progress().acquired&&!receiver.progress().physical_complete&&
        !decoder.snapshot().physical_end&&!decoder.snapshot().complete&&!decoder.result()&&
        !decoder.snapshot().source_bytes,
        "short acoustic sampled EOF substituted for physical absence");

    std::uint64_t intervals=0;
    Receiver truncated(f.profile,[&](std::span<const float>,bool) -> std::optional<ValidatedCapacityCycle> {
        ++intervals;
        return std::nullopt;
    },{},{},{});
    const auto prefix=f.profile.acoustic_ofdm?
        (preamble_symbols(f.profile)-1)*(f.profile.ofdm_fft_size+f.profile.ofdm_prefix_samples):
        static_cast<std::uint64_t>((preamble_symbols(f.profile)-1)*f.profile.sample_rate/f.profile.symbol_rate);
    truncated.push(std::span<const float>(f.waveform).first(prefix));
    truncated.push(std::vector<float>(f.profile.sample_rate*8));truncated.finish();
    require(!truncated.progress().acquired&&!truncated.progress().physical_complete&&!intervals,
        "weak short acoustic incomplete training was accepted without its complete initial marker");
    std::cout<<"incomplete_controls EOF and incomplete training remain pending\n";
}

void marker_holdout_control() {
    const auto p=short_profile();
    require(!p.acoustic_ofdm,"compact marker control requires the -6 dB single-carrier profile");
    // One interval supplies one marker only; a later valid marker must not
    // rescue the deliberately damaged initial acquisition evidence.
    bool sent=false;
    Transmitter tx(p,[&](std::span<std::uint8_t> bits) {
        if(sent)return false;
        std::mt19937 random(0x686f6c64);
        for(auto& bit:bits)bit=static_cast<std::uint8_t>(random()&1U);
        sent=true;return true;
    });
    std::vector<float> waveform;std::array<float,977> chunk{};
    while(!tx.finished()) {
        const auto count=tx.read(chunk);
        waveform.insert(waveform.end(),chunk.begin(),chunk.begin()+static_cast<std::ptrdiff_t>(count));
    }
    const auto sps=static_cast<double>(p.sample_rate)/p.symbol_rate;
    const auto pulse_radius=std::ceil(6.4/p.rolloff);
    // Leave the complete preamble and 64 fitting symbols intact. Invert the
    // middle 80 of the separate 128 QPSK verification symbols, well beyond
    // their fixed sign-error allowance. These signs must not fit the channel.
    const auto begin=static_cast<std::size_t>(std::ceil((preamble_symbols(p)+64+24+pulse_radius)*sps));
    const auto end=static_cast<std::size_t>(std::floor((preamble_symbols(p)+64+104+pulse_radius)*sps));
    require(end<waveform.size(),"compact held-out marker corruption exceeded the waveform");
    for(auto i=begin;i<end;++i)waveform[i]=-waveform[i];
    std::uint64_t intervals=0;
    Receiver receiver(p,[&](std::span<const float>,bool) -> std::optional<ValidatedCapacityCycle> {
        ++intervals;
        return std::nullopt;
    },{},{},{});
    receiver.push(waveform);
    receiver.push(std::vector<float>(end_silence_samples(p)));
    receiver.finish();
    require(!receiver.progress().acquired&&!receiver.progress().physical_complete&&!intervals,
        "compact marker admitted corrupted independent verification signs");
    std::cout<<"marker_holdout_control acquired=0 intervals=0 complete=0\n";
}

void noise_only() {
    const auto p=short_profile();std::uint64_t intervals=0;
    StreamDecoder decoder(p,std::nullopt,memory_quota,SourceEncoding::xz);
    Receiver receiver(p,[&](std::span<const float> soft,bool feedback) {
        ++intervals;
        return decoder.push_interval(soft,feedback);
    },{},{},{});
    std::mt19937 random(0x6e6f6973);
    std::normal_distribution<float> gaussian(0,static_cast<float>(noise_sigma(p)));
    std::array<float,1201> chunk{};
    auto remaining=static_cast<std::uint64_t>(p.sample_rate)*20;
    while(remaining) {
        const auto count=std::min<std::uint64_t>(remaining,chunk.size());
        for(std::size_t i=0;i<count;++i)chunk[i]=gaussian(random);
        receiver.push(std::span<const float>(chunk).first(count));remaining-=count;
    }
    receiver.finish();decoder.finish(receiver.progress().physical_complete);
    require(!receiver.progress().acquired&&!receiver.progress().physical_complete&&!intervals&&
        !decoder.snapshot().complete&&!decoder.result(),
        "short acoustic noise-only recording invented acquisition, intervals or a source");
    require(datapump::testing::benchmark_below(receiver.workspace_bytes(),std::size_t{8*1024*1024},"test_fast_acoustic_short_weak.receiver_workspace_bytes","workspace_bytes"),"short acoustic noise-only PCM grew without bound");
    std::cout<<"noise_only acquired=0 intervals=0 complete=0 receiver_workspace_bytes="<<receiver.workspace_bytes()<<'\n';
}
}

int main(int argc,char** argv) {try {
    std::string_view selected;
    for(int i=1;i<argc;++i) {
        if(std::string_view(argv[i])=="--legacy-convolutional")legacy_convolutional=true;
        else if(std::string_view(argv[i]).starts_with("--depth="))ldpc_depth=std::stoul(argv[i]+8);
        else if(std::string_view(argv[i]).starts_with("--markers="))ldpc_markers=std::stoul(argv[i]+10);
        else if(std::string_view(argv[i]).starts_with("--pilots="))ldpc_pilots=std::stoul(argv[i]+9);
        else selected=argv[i];
    }
    unsigned executed=0,failed=0;
    const auto run=[&](const char* name,const std::function<void()>& test) {
        if(!selected.empty()&&selected!=name)return;
        ++executed;
        try{test();}catch(const std::exception& error){++failed;std::cerr<<name<<": "<<error.what()<<'\n';}
    };
    run("echo_rejected",reject_diffuse_echo);
    run("flat_text",[]{sampled_completion("flat_text",false,false,true,0,7607);});
    run("public_text_no_spread",[]{sampled_completion("public_text_no_spread",false,false,true,100,7601);});
    run("keyed_text_no_spread",[]{sampled_completion("keyed_text_no_spread",true,false,true,-100,7602);});
    run("clipboard_public_no_spread",[]{sampled_completion("clipboard_public_no_spread",false,false,true,100,7608,"fox");});
    run("clipboard_keyed_no_spread",[]{sampled_completion("clipboard_keyed_no_spread",true,false,true,-100,7609,"fox");});
    run("public_attachment_no_spread",[]{sampled_completion("public_attachment_no_spread",false,true,true,0,7603);});
    run("keyed_attachment_no_spread",[]{sampled_completion("keyed_attachment_no_spread",true,true,true,100,7604);});
    run("long_text_no_spread",[]{sampled_completion("long_text_no_spread",false,false,false,0,7605);});
    run("long_attachment_no_spread",[]{sampled_completion("long_attachment_no_spread",true,true,false,-100,7606);});
    run("incomplete_controls",incomplete_controls);
    run("marker_holdout_control",marker_holdout_control);
    run("noise_only",noise_only);
    require(executed>0,"unknown short acoustic case");
    if(failed){std::cerr<<failed<<" of "<<executed<<" weak short acoustic cases failed\n";return 1;}
    std::cout<<"Fast weak short acoustic sampled tests passed ("<<executed<<" cases)\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
