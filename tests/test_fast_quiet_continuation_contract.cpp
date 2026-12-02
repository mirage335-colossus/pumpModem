// Short acoustic continuation after a brief signal interruption. The
// transmitter's public local calendar defines every phase; decoded content
// defines none.
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "fast/single_carrier_waveform.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>
using namespace datapump;
using namespace datapump::fast;
using namespace datapump::fast::detail;
namespace {
void check(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
double ar_reference_integral(double low,double high,double fs) {
    constexpr double rho=.7;
    const auto k=(1.+rho)/(1.-rho);
    const auto primitive=[&](double f){return std::atan(k*std::tan(std::numbers::pi*f/fs));};
    return fs/std::numbers::pi*(primitive(high)-primitive(low));
}
std::uint64_t interval_boundary(const Profile& p,const SingleCarrierSchedule& schedule,std::size_t ordinal) {
    return static_cast<std::uint64_t>(std::ceil((schedule.training_count+
        single_carrier_pulse_radius(p)+schedule.total_interval_symbols(ordinal))*p.sample_rate/p.symbol_rate));
}
}
int main(int argc,char** argv) try {
    constexpr std::uint64_t noise_seed=431;
    constexpr double rho=.7;
    const bool wide_declaration=argc==2&&std::string_view(argv[1])=="--diffuse-echo-wide-declaration";
    const bool diffuse_echo=wide_declaration||(argc==2&&std::string_view(argv[1])=="--diffuse-echo");
    check(argc==1||diffuse_echo,"Unknown continuation test argument");
    const auto configured_snr=diffuse_echo?-3.:-6.;
    const auto p=resolve_snr_preset(Channel::acoustic_short,configured_snr,ChannelAssumptions{}).profile;
    check(!p.acoustic_ofdm&&p.constellation==4&&p.ldpc_frame_bits==1944&&p.code_rate==CodeRate::two_thirds&&
        p.interleave_depth==1&&p.pilot_spacing_symbols==32,"Continuation test lost its fixed acoustic geometry");
    if(diffuse_echo)check(p.symbol_rate==1000.,"Diffuse echo case lost its established 1000-baud preset");
    ChannelAssumptions declaration{};
    if(diffuse_echo) {
        declaration.delay_ms=5.;
        if(wide_declaration)declaration.doppler_hz=30.;
        const auto rejects_diffuse=[&](auto&& action) {
            try { action(); }
            catch(const Error& error) {
                check(std::string_view(error.what()).find("diffuse channel")!=std::string_view::npos,
                    "Diffuse declaration was rejected for an unrelated reason");
                return;
            }
            throw std::runtime_error("Unqualified diffuse QAM reached input processing");
        };
        rejects_diffuse([&]{validate_waveform_assumptions(p,declaration);});
        rejects_diffuse([&]{validate_receiver_assumptions(p,declaration);});
        const ValidatedIntervalSink sink=[](std::span<const float>,bool)
            ->std::optional<ValidatedCapacityCycle>{return {};};
        rejects_diffuse([&]{Receiver receiver(p,sink,{},{},{},declaration);});
        // Both echo scopes require rejection before constructing a transmitter.
        std::cout<<"continuation_admission mode="
                 <<(wide_declaration?"diffuse_echo_wide_declaration":"diffuse_echo")<<" seed="<<noise_seed
                 <<" baud="<<p.symbol_rate<<" declared_delay_ms="<<declaration.delay_ms
                 <<" declared_doppler_hz="<<declaration.doppler_hz<<" processed_samples=0 generated_samples=0"
                 <<" validator_rejected=1 canonical_receiver_rejected=1\n";
        return 0;
    }
    const SingleCarrierSchedule schedule(p);
    Bytes source(1024);std::mt19937_64 data(0x7a56117);
    for(auto& value:source)value=static_cast<std::uint8_t>(data());
    const auto estimate=estimate_transmission(p,false,source.size());
    check(estimate.intervals>=10,"Source does not support post-interruption data");
    auto encoder=datapump::fast::testing::deterministic_encoder(p,std::nullopt,byte_source(source),0x52a11,SourceEncoding::raw);
    std::vector<Bytes> bits;
    constexpr std::uint64_t epoch=0x52a11;
    const WaveformSettings waveform_settings{std::nullopt,epoch,{},std::array<std::uint8_t,16>{0x11,0x52}};
    Transmitter tx(p,[&](std::span<std::uint8_t> interval) {
        if(!encoder.next_interval(interval))return false;
        bits.emplace_back(interval.begin(),interval.end());return true;
    },{},waveform_settings);
    std::vector<float> waveform;std::array<float,4096> block{};
    while(const auto n=tx.read(block))waveform.insert(waveform.end(),block.begin(),block.begin()+n);
    check(bits.size()==estimate.intervals&&waveform.size()==transmission_samples(p,bits.size()),
        "Continuation source estimate differs from native TX geometry");
    StreamDecoder oracle(p,std::nullopt,1024*1024,SourceEncoding::raw);
    std::vector<ValidatedCapacityCycle> expected;
    for(const auto& interval:bits) {
        std::array<float,physical_interval_bits> soft{};
        std::ranges::transform(interval,soft.begin(),[](auto bit){return bit?64.F:-64.F;});
        if(auto receipt=oracle.push_interval_with_feedback(soft))expected.push_back(std::move(*receipt));
    }
    check(expected.size()==bits.size()/cycle_intervals(p),"Noiseless codec oracle failed its fixed source");
    oracle.finish(false);check(!oracle.result(),"Codec oracle exposed source without physical completion");

    constexpr std::size_t interruption_first_interval=4;
    constexpr double interruption_seconds=3.5;
    constexpr double active_snr_db=20.;
    const auto interruption_first=interval_boundary(p,schedule,interruption_first_interval);
    const auto interruption_last=interruption_first+static_cast<std::uint64_t>(interruption_seconds*p.sample_rate);
    check(interruption_first<interruption_last&&interruption_last<waveform.size()&&
        interruption_last-interruption_first<45ULL*p.sample_rate,
        "Brief physical interruption must fit within the missing-terminal timeout");
    auto resume_ordinal=interruption_first_interval;
    while(resume_ordinal<bits.size()&&interval_boundary(p,schedule,resume_ordinal)<interruption_last)
        ++resume_ordinal;
    check(resume_ordinal<bits.size(),"Interruption left no source intervals for resumed reception");

    // The active link stays at one strongly admitted SNR. The interruption
    // removes the transmitted component briefly while channel noise continues.
    const auto integral=ar_reference_integral(500.,18000.,p.sample_rate);
    const auto sigma=std::sqrt(p.amplitude*p.amplitude*p.sample_rate/
        (4.*integral*std::pow(10.,active_snr_db/10.)));
    std::mt19937_64 noise(noise_seed);std::normal_distribution<double> normal;
    auto ar=normal(noise);const auto innovation=std::sqrt(1.-rho*rho);
    std::vector<float> pcm(waveform.size());
    for(std::size_t i=0;i<pcm.size();++i) {
        ar=rho*ar+innovation*normal(noise);
        const bool interrupted=i>=interruption_first&&i<interruption_last;
        pcm[i]=static_cast<float>((interrupted?0.F:waveform[i])+sigma*ar);
    }

    StreamDecoder decoder(p,std::nullopt,1024*1024,SourceEncoding::raw);
    std::uint64_t received=0,resumed_nonzero_intervals=0,resumed_exact_cycles=0,validated_cycles=0;
    std::uint64_t hard_errors=0,unknown_bits=0;
    const auto capture_clock=std::make_shared<std::atomic<double>>(epoch);
    const WaveformSettings receive_waveform{std::nullopt,std::nullopt,capture_clock};
    Receiver receiver(p,[&](std::span<const float> soft,bool requested) -> std::optional<ValidatedCapacityCycle> {
        check(received<bits.size(),"Receiver manufactured an interval after the fixed source");
        const auto ordinal=received++;
        const bool nonzero=std::ranges::any_of(soft,[](float value){return value!=0.F;});
        if(ordinal>=resume_ordinal&&nonzero)++resumed_nonzero_intervals;
        for(std::size_t k=0;k<soft.size();++k) {
            unknown_bits+=soft[k]==0.F;
            hard_errors+=(soft[k]>0.F)!=bool(bits[ordinal][k]);
        }
        auto receipt=decoder.push_interval_with_feedback(soft);
        if(receipt) {
            ++validated_cycles;
            check(receipt->wire_ordinal<expected.size(),"Receiver validated an unknown source cycle");
            const auto& reference=expected[receipt->wire_ordinal];
            check(receipt->validation==reference.validation&&receipt->protected_bits==reference.protected_bits,
                "Validated resumed source cycle differs from the transmitted protected bits");
            const auto cycle_first=receipt->wire_ordinal*cycle_intervals(p);
            if(cycle_first>=resume_ordinal)++resumed_exact_cycles;
        }
        return requested?std::move(receipt):std::nullopt;
    },{},{},{},declaration,{},ReceiverInputModel::unknown,receive_waveform);
    std::size_t at=0,peak_workspace=receiver.workspace_bytes();
    const auto feed_to=[&](std::size_t end,std::string_view phase) {
        while(at<end) {
            const auto n=std::min<std::size_t>(1201,end-at);
            // Step the UTC source at the interruption. The receiver must
            // resume the retained transfer calendar without epoch discovery.
            const auto clock_step=at>=interruption_first?3600.:0.;
            capture_clock->store(epoch+static_cast<double>(at+n)/p.sample_rate+clock_step,
                std::memory_order_relaxed);
            receiver.push(std::span<const float>(pcm).subspan(at,n));at+=n;
            peak_workspace=std::max(peak_workspace,receiver.workspace_bytes());
            check(!receiver.progress().physical_complete,
                "Receiver completed during continuing data before its terminal");
            check(!decoder.result()&&!decoder.snapshot().complete&&!decoder.snapshot().source_bytes,
                "Protected source escaped before physical completion");
        }
        const auto state=decoder.snapshot();
        std::cout<<std::setprecision(12)<<"phase="<<phase<<" input_tick="<<at<<" input_seconds="<<double(at)/p.sample_rate
            <<" backend="<<receiver.backend_name()<<" acquired="<<receiver.progress().acquired
            <<" physical_complete="<<receiver.progress().physical_complete<<" intervals="<<receiver.progress().intervals
            <<" erased_intervals="<<receiver.progress().erased_intervals<<" validated_cycles="<<validated_cycles
            <<" resumed_nonzero_intervals="<<resumed_nonzero_intervals<<" resumed_exact_cycles="<<resumed_exact_cycles
            <<" failed_frames="<<state.ldpc_failed_frames<<" failed_cycles="<<state.failed_cycles
            <<" peak_receiver_workspace_bytes="<<peak_workspace<<std::endl;
    };
    std::cout<<std::setprecision(12)<<"contract=strong_link_interruption_continuation seed="<<noise_seed
        <<" mode=short_acoustic_no_spread"<<" active_snr_db="<<active_snr_db
        <<" interruption_first_tick="<<interruption_first<<" interruption_last_tick="<<interruption_last
        <<" interruption_seconds="<<double(interruption_last-interruption_first)/p.sample_rate
        <<" resumed_ordinal="<<resume_ordinal<<" symbol_rate="<<p.symbol_rate
        <<" source_bytes="<<source.size()<<" source_intervals="<<bits.size()
        <<" waveform_samples="<<waveform.size()<<" backend="<<receiver.backend_name()<<std::endl;
    feed_to(static_cast<std::size_t>(interruption_first),"strong_prefix");
    check(receiver.progress().acquired&&validated_cycles>0,"Strong prefix did not acquire and validate the source bootstrap");
    feed_to(static_cast<std::size_t>(interruption_last),"physical_interruption");
    const auto terminal_start=static_cast<std::size_t>(std::floor(
        (preamble_symbols(p)+schedule.total_interval_symbols(bits.size()))*p.sample_rate/p.symbol_rate));
    check(terminal_start>interruption_last&&terminal_start<waveform.size(),
        "Short acoustic fixture did not locate its terminal after resumption");
    feed_to(terminal_start,"strong_resumption");
    check(receiver.progress().acquired&&receiver.progress().erased_intervals>0&&unknown_bits>0,
        "Brief physical interruption produced no scored erasures");
    check(resumed_nonzero_intervals>0&&resumed_exact_cycles>0,
        "Strong resumed data did not return at its original source positions");
    check(received==receiver.progress().intervals&&received<=bits.size()&&bits.size()-received<=1,
        "Brief interruption changed the fixed source ordinal calendar or left more than the final interval pending");
    const auto cycle=cycle_intervals(p);
    const auto first_resumed_cycle=(resume_ordinal+cycle-1)/cycle;
    check(resumed_exact_cycles==received/cycle-first_resumed_cycle,
        "A fully observed resumed cycle failed its original protected-bit check");
    at+=receiver.consume(std::span<const float>(pcm).subspan(at));
    std::vector<float> drain(p.sample_rate/4);
    for(auto& value:drain) {
        ar=rho*ar+innovation*normal(noise);
        value=static_cast<float>(sigma*ar);
    }
    at+=receiver.consume(drain);
    check(receiver.physical_completion_input_tick()==at&&at<=waveform.size()+drain.size()&&received==bits.size(),
        "The resumed coherent stream did not verify its terminal or retain all scheduled positions");
    std::cout<<"continuation_verified_terminal=1 erased_intervals="<<receiver.progress().erased_intervals
        <<" resumed_nonzero_intervals="<<resumed_nonzero_intervals<<" resumed_exact_cycles="<<resumed_exact_cycles
        <<" hard_errors="<<hard_errors<<" unknown_bits="<<unknown_bits<<std::endl;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
