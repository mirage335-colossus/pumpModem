// One fixed canonical-receiver continuation regression. The transmitter's
// public local calendar defines every phase; decoded content defines none.
#include "datapump/fast/codec.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/fast/preset.hpp"
#include "fast/single_carrier_waveform.hpp"
#include "fast/ssb_receiver.hpp"
#include "fast/ssb_local_fir.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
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
    const auto started=std::chrono::steady_clock::now();
    constexpr std::uint64_t noise_seed=431;
    constexpr std::size_t prefix_intervals=2,weak_intervals=4;
    constexpr double strong_snr=20.,weak_snr=-9.,rho=.7;
    const bool wide_declaration=argc==2&&std::string_view(argv[1])=="--modeled-echo-wide-declaration";
    const bool modeled_echo=wide_declaration||(argc==2&&std::string_view(argv[1])=="--modeled-echo");
    check(argc==1||modeled_echo,"Unknown continuation test argument");
    const auto configured_snr=modeled_echo?-3.:-6.;
    const auto p=resolve_snr_preset(Channel::acoustic_short,configured_snr,ChannelAssumptions{}).profile;
    check(!p.acoustic_ofdm&&p.constellation==4&&p.ldpc_frame_bits==1944&&p.code_rate==CodeRate::two_thirds&&
        p.interleave_depth==1&&p.pilot_spacing_symbols==32,"Continuation test lost its fixed acoustic geometry");
    if(modeled_echo)check(p.symbol_rate==1000.,"Modeled echo case lost its established 1000-baud preset");
    ChannelAssumptions declaration{};
    if(modeled_echo) {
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
        // The prior 431 multipath results remain historical research. Both
        // echo scopes now require rejection before constructing a transmitter;
        // a successful sparse-path fit cannot admit a diffuse QAM waveform.
        std::cout<<"continuation_admission mode="
                 <<(wide_declaration?"modeled_echo_wide_declaration":"modeled_echo")<<" seed="<<noise_seed
                 <<" baud="<<p.symbol_rate<<" declared_delay_ms="<<declaration.delay_ms
                 <<" declared_doppler_hz="<<declaration.doppler_hz<<" processed_samples=0 generated_samples=0"
                 <<" validator_rejected=1 canonical_receiver_rejected=1\n";
        return 0;
    }
    const SingleCarrierSchedule schedule(p);
    Bytes source(1024);std::mt19937_64 data(0x7a56117);
    for(auto& value:source)value=static_cast<std::uint8_t>(data());
    const auto estimate=estimate_transmission(p,false,source.size());
    check(estimate.intervals>=prefix_intervals+weak_intervals+2,"Source does not support strong resumption");
    auto encoder=datapump::fast::testing::deterministic_encoder(p,std::nullopt,byte_source(source),0x52a11,SourceEncoding::raw);
    std::vector<Bytes> bits;
    Transmitter tx(p,[&](std::span<std::uint8_t> interval) {
        if(!encoder.next_interval(interval))return false;
        bits.emplace_back(interval.begin(),interval.end());return true;
    });
    std::vector<float> waveform;std::array<float,4096> block{};
    while(const auto n=tx.read(block))waveform.insert(waveform.end(),block.begin(),block.begin()+n);
    check(bits.size()==estimate.intervals&&waveform.size()==transmission_samples(p,bits.size()),
        "Continuation source estimate differs from native TX geometry");
    const auto weak_first=interval_boundary(p,schedule,prefix_intervals);
    const auto weak_last=interval_boundary(p,schedule,prefix_intervals+weak_intervals);
    check(weak_first<weak_last&&weak_last<waveform.size()&&weak_last-weak_first>6ULL*p.sample_rate,
        "Weak continuation does not exceed six actual seconds");

    // Exact protected-cycle comparison uses the same local emitted bits. It
    // never exposes source or passes a physical-end event to the oracle.
    StreamDecoder oracle(p,std::nullopt,1024*1024,SourceEncoding::raw);
    std::vector<ValidatedCapacityCycle> expected;
    for(const auto& interval:bits) {
        std::array<float,physical_interval_bits> soft{};
        std::ranges::transform(interval,soft.begin(),[](auto bit){return bit?64.F:-64.F;});
        if(auto receipt=oracle.push_interval_with_feedback(soft))expected.push_back(std::move(*receipt));
    }
    check(expected.size()==bits.size()/cycle_intervals(p),"Noiseless codec oracle failed its fixed source");
    oracle.finish(false);check(!oracle.result(),"Codec oracle exposed source without physical quiet");

    const auto integral=ar_reference_integral(500.,18000.,p.sample_rate);
    const auto sigma=[&](double snr) {return std::sqrt(p.amplitude*p.amplitude*p.sample_rate/
        (4.*integral*std::pow(10.,snr/10.)));};
    const auto strong_sigma=sigma(strong_snr),weak_sigma=sigma(weak_snr);
    std::mt19937_64 noise(noise_seed);std::normal_distribution<double> normal;
    auto ar=normal(noise);const auto innovation=std::sqrt(1.-rho*rho);
    const auto tail=end_silence_samples(p);
    std::vector<float> pcm(waveform.size()+tail);
    for(std::size_t i=0;i<pcm.size();++i) {
        ar=rho*ar+innovation*normal(noise);
        const auto density=i>=weak_first&&i<weak_last?weak_sigma:strong_sigma;
        pcm[i]=static_cast<float>((i<waveform.size()?waveform[i]:0.F)+density*ar);
    }

    StreamDecoder decoder(p,std::nullopt,1024*1024,SourceEncoding::raw);
    std::uint64_t received=0,resumed_nonzero_intervals=0,resumed_exact_cycles=0,validated_cycles=0;
    std::uint64_t hard_errors=0,unknown_bits=0;
    Receiver receiver(p,[&](std::span<const float> soft,bool requested) -> std::optional<ValidatedCapacityCycle> {
        check(received<bits.size(),"Receiver manufactured an interval after the fixed source");
        const auto ordinal=received++;
        const bool nonzero=std::ranges::any_of(soft,[](float value){return value!=0.F;});
        if(ordinal>=prefix_intervals+weak_intervals&&nonzero)++resumed_nonzero_intervals;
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
            if(receipt->wire_ordinal>=prefix_intervals+weak_intervals)++resumed_exact_cycles;
        }
        return requested?std::move(receipt):std::nullopt;
    },{},{},{},declaration);
    const auto* ssb=ReceiverDiagnostics::ssb(receiver);
    check(ssb!=nullptr,"Continuation fixture bypassed the canonical modeled receiver");
    std::size_t at=0,peak_workspace=receiver.workspace_bytes();
    std::uint64_t maximum_live_quiet=0,maximum_weak_quiet=0;
    const auto report=[&](std::string_view phase) {
        const auto& q=ssb->quiet_progress();const auto& model=ssb->model_progress();
        const auto state=decoder.snapshot();
        std::cout<<std::setprecision(12)<<"phase="<<phase<<" input_tick="<<at<<" input_seconds="<<double(at)/p.sample_rate
            <<" backend="<<receiver.backend_name()
            <<" acquired="<<receiver.progress().acquired<<" physical_complete="<<receiver.progress().physical_complete
            <<" intervals="<<receiver.progress().intervals<<" erased_intervals="<<receiver.progress().erased_intervals
            <<" validated_cycles="<<validated_cycles<<" resumed_nonzero_intervals="<<resumed_nonzero_intervals
            <<" resumed_exact_cycles="<<resumed_exact_cycles<<" failed_frames="<<state.ldpc_failed_frames
            <<" failed_cycles="<<state.failed_cycles<<" selected="<<(model.selected?int(*model.selected):-1)
            <<" local_taps="<<model.local_taps<<" quiet_longest_seconds="<<double(q.longest_quiet_ticks)/p.sample_rate
            <<" maximum_weak_quiet_seconds="<<double(maximum_weak_quiet)/p.sample_rate
            <<" quiet_absent="<<q.absent.units<<" quiet_present="<<q.present.units
            <<" quiet_no_detection="<<q.no_detection.units<<" quiet_unscored="<<q.unscored.units
            <<" low_power_calibrated_units="<<q.low_power_calibrated_units
            <<" low_power_coherent_veto_units="<<q.low_power_coherent_veto_units
            <<" joint_marker_tests="<<q.joint_marker_tests<<" joint_marker_nulls="<<q.joint_marker_nulls
            <<" last_joint_fraction="<<q.last_joint_marker_fraction
            <<" last_joint_noise_reference="<<q.last_joint_noise_reference
            <<" last_joint_normalized_excess="<<q.last_joint_normalized_excess
            <<" minimum_retained="<<q.last_marker_minimum_retained_fraction
            <<" low_power_ceiling="<<q.low_power_ceiling.value_or(-1.)
            <<" peak_receiver_workspace_bytes="<<peak_workspace<<std::endl;
    };
    const auto feed_to=[&](std::size_t end,bool live,bool weak,std::string_view phase) {
        while(at<end) {
            const auto n=std::min<std::size_t>(1201,end-at);
            receiver.push(std::span<const float>(pcm).subspan(at,n));at+=n;
            peak_workspace=std::max(peak_workspace,receiver.workspace_bytes());
            if(live) {
                const auto ticks=ssb->quiet_progress().longest_quiet_ticks;
                maximum_live_quiet=std::max(maximum_live_quiet,ticks);
                if(weak)maximum_weak_quiet=std::max(maximum_weak_quiet,ticks);
                if(receiver.progress().physical_complete) {
                    report(phase);throw std::runtime_error("Canonical receiver completed during continuing transmission");
                }
                check(!decoder.result()&&!decoder.snapshot().complete&&!decoder.snapshot().source_bytes,
                    "Protected source escaped before scored physical quiet");
            }
        }
        report(phase);
    };
    std::cout<<std::setprecision(12)<<"contract=canonical_quiet_continuation seed="<<noise_seed
        <<" mode=default_short_no_spread"
        <<" noise=AR1_0.7 marker_statistic=geometry_normalized_excess frozen_marker_maximum_excess="
        <<ssb_marker_null_maximum_excess<<" geometry_expected_snr_db="<<configured_snr<<" symbol_rate="<<p.symbol_rate
        <<" snr_basis=nominal_amplitude_squared_over_2 declared_delay_ms="<<declaration.delay_ms
        <<" declared_doppler_hz="<<declaration.doppler_hz
        <<" source_bytes="<<source.size()<<" source_intervals="<<bits.size()<<" strong_reference_snr_db="<<strong_snr
        <<" weak_reference_snr_db="<<weak_snr<<" weak_first_tick="<<weak_first<<" weak_last_tick="<<weak_last
        <<" weak_seconds="<<double(weak_last-weak_first)/p.sample_rate<<" waveform_samples="<<waveform.size()
        <<" tail_samples="<<tail<<" backend="<<receiver.backend_name()<<std::endl;
    feed_to(weak_first,true,false,"strong_prefix");
    check(receiver.progress().acquired&&validated_cycles>0,"Strong prefix did not acquire and validate the source bootstrap");
    feed_to(weak_last,true,true,"weak_continuation");
    feed_to(waveform.size(),true,false,"strong_resumption");
    check(resumed_nonzero_intervals>0&&resumed_exact_cycles>0,"Strong resumption was not processed at its original source positions");
    decoder.finish(false);check(!decoder.result(),"Live waveform EOF manufactured source completion");
    feed_to(waveform.size()+static_cast<std::size_t>(5.5*p.sample_rate),false,false,"partial_quiet");
    check(!receiver.progress().physical_complete,"Receiver completed before the required scored physical quiet");
    feed_to(pcm.size(),false,false,"actual_quiet");
    receiver.finish();decoder.finish(receiver.progress().physical_complete);
    check(receiver.progress().physical_complete,"Actual native quiet did not finish the continued waveform");
    check(received==bits.size(),"Interior FEC holes lost the fixed source ordinal calendar");
    if(decoder.result())check(Bytes(decoder.result()->bytes().begin(),decoder.result()->bytes().end())==source,
        "Completed source differs from transmitted bytes");
    const auto state=decoder.snapshot();
    std::cout<<"canonical_continuation_pass=1 physical_complete=1 exact_whole_source="<<bool(decoder.result())
        <<" holes_permitted="<<bool(state.failed_cycles)<<" failed_cycles="<<state.failed_cycles
        <<" failed_frames="<<state.ldpc_failed_frames<<" resumed_exact_cycles="<<resumed_exact_cycles
        <<" maximum_live_quiet_seconds="<<double(maximum_live_quiet)/p.sample_rate
        <<" hard_errors="<<hard_errors<<" unknown_bits="<<unknown_bits
        <<" wall_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<std::endl;
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
