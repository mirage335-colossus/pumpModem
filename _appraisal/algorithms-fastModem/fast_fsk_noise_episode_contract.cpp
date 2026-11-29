#include "datapump/fast/modem.hpp"
#include "fast/fsk_compatibility.hpp"
#include "fast/fsk_receiver.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/ssb_receiver.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string_view>

// Source-only declaration until the parent clears the operating gate. These
// controls add noise to the unchanged canonical waveform; they inject no
// amplitude fade, Doppler/delay spread, phase drift or sample-clock impairment.
using namespace datapump;
using namespace datapump::fast;
namespace {
enum class Case {stationary_white,interior_white,interior_colored,tail_noise_rise};
void check(bool value,const char* reason) {if(!value)throw std::runtime_error(reason);}
Case parse_case(std::string_view name) {
    if(name=="stationary-white")return Case::stationary_white;
    if(name=="interior-white")return Case::interior_white;
    if(name=="interior-colored")return Case::interior_colored;
    if(name=="tail-noise-rise")return Case::tail_noise_rise;
    throw Error("FSK episode case must be stationary-white, interior-white, interior-colored or tail-noise-rise");
}
std::string_view name(Case value) {
    switch(value) {
    case Case::stationary_white:return "stationary-white";
    case Case::interior_white:return "interior-white";
    case Case::interior_colored:return "interior-colored";
    case Case::tail_noise_rise:return "tail-noise-rise";
    }
    return {};
}
void snapshot(std::string_view phase,const Receiver& receiver) {
    const auto* native=detail::ReceiverDiagnostics::fsk(receiver);check(native,"Episode receiver lost its native FSK backend");
    const auto q=native->quiet_progress();
    std::cout<<"episode_phase="<<phase<<" acquired="<<receiver.progress().acquired
        <<" physical_complete="<<receiver.progress().physical_complete<<" groups="<<q.groups
        <<" sync_present="<<q.sync_present<<" data_present="<<q.data_present<<" stale="<<q.stale_timing
        <<" off_count="<<q.prior_off_count<<" epoch_changes="<<q.off_departures
        <<" raw_alarm_cores="<<q.off_raw_departures<<" color_alarm_cores="<<q.off_color_departures
        <<" noise_observations="<<q.noise_observations<<" quarantined_groups="<<q.quarantined_groups
        <<" last_quarantined_interval="<<q.last_quarantined_interval<<" last_quarantined_group="<<q.last_quarantined_group
        <<" episodes="<<q.episodes_started<<" accepted="<<q.accepted_episodes
        <<" body_vetoes="<<q.body_vetoes<<" ratio_vetoes="<<q.ratio_vetoes
        <<" ratio="<<q.ratio<<" cutoff="<<q.cutoff<<" ledger_ticks="<<q.ledger_ticks
        <<" received="<<q.received_tick<<" next_required="<<q.next_required_tick<<'\n';
}
void run(Case selected,unsigned seed) {
    auto p=capacity_profile(Channel::acoustic_short);apply_fsk_mode(p,"4-6.25spacing_6.25rate-FSK");
    // Constant source scale is fixed BEFORE admission and noise normalization.
    // It preserves both stated SNRs while keeping ordinary noise excursions
    // comfortably inside normalized-PCM headroom. No clipping is introduced.
    p.amplitude=.001;
    const ChannelAssumptions clean;
    validate_receiver_assumptions(p,clean);
    const auto receipt=detail::fsk_waveform_reference(p,clean);check(receipt.admitted,receipt.reason.c_str());
    const fsk::Schedule schedule(p);
    const auto emitted=transmission_samples(p,1),tail=end_silence_samples(p);
    check(emitted+tail<=360ULL*p.sample_rate,"FSK noise episode exceeded its 360-second input budget");
    constexpr std::size_t weak_first_group=2,weak_past_group=4;
    const auto weak_first=fsk::symbol_tick(p.sample_rate,schedule.preamble_symbols()+schedule.group_start(weak_first_group));
    const auto weak_past=fsk::symbol_tick(p.sample_rate,schedule.preamble_symbols()+schedule.group_start(weak_past_group));
    check(weak_past-weak_first>6ULL*p.sample_rate,"FSK weak episode does not cover six seconds");
    // Standard real-noise convention: variance=N0/2. A constant-amplitude
    // tone's phase-averaged retained-core energy is A^2*Ncore/2, hence
    // Es/N0=A^2*Ncore/(4*variance). No rounded per-sample weak SNR is used.
    constexpr double weak_es_n0=3.5,strong_sample_snr=100.;
    const auto strong_sigma=p.amplitude/std::sqrt(2*strong_sample_snr);
    const auto weak_sigma=p.amplitude*std::sqrt(receipt.core_count/(4*weak_es_n0));
    const auto validate_noise=[&](double sigma) {
        detail::validate_fsk_supported_cn0(10*std::log10(p.amplitude*p.amplitude*p.sample_rate/(4*sigma*sigma)));
    };
    validate_noise(strong_sigma);
    // Retained manual research cases obey the same configured-service gate.
    // Their formerly useful weak controls are now explicitly unsupported;
    // rejection occurs before source reads or any generated waveform.
    if(selected!=Case::stationary_white)validate_noise(weak_sigma);
    const bool interior=selected==Case::interior_white||selected==Case::interior_colored;
    const auto rho=selected==Case::interior_colored?.7:0.;
    std::array<std::uint8_t,physical_interval_bits> expected{};
    std::mt19937 payload(seed^0x46534b50U);for(auto& bit:expected)bit=payload()&1U;
    std::array<float,physical_interval_bits> captured{};std::size_t callbacks=0,pulls=0;
    Transmitter transmitter(p,[&](std::span<std::uint8_t> out) {
        check(out.size()==expected.size(),"FSK noise fixture changed fixed source geometry");
        if(pulls++)return false;
        std::ranges::copy(expected,out.begin());return true;
    });
    Receiver receiver(p,IntervalSink([&](std::span<const float> soft) {
        check(callbacks++==0&&soft.size()==captured.size(),"FSK noise fixture manufactured an interval");
        std::ranges::copy(soft,captured.begin());
    }));
    check(pulls==0,"FSK noise fixture pulled source before streaming");
    const auto* native=detail::ReceiverDiagnostics::fsk(receiver);check(native,"FSK episode selected another backend");
    std::array<bool,physical_interval_bits> mandated_erasures{};
    std::size_t observed_quarantines=0;
    const auto observe_quarantine=[&] {
        const auto q=native->quiet_progress();
        if(q.prior_off_count<8)check(q.episode_groups==0&&q.ledger_ticks==0,
            "FSK credited physical quiet before its independent reference finished rebuilding");
        if(q.quarantined_groups==observed_quarantines)return;
        check(q.quarantined_groups==observed_quarantines+1,"Noise fixture skipped an epoch-change receipt");
        const auto which=q.last_quarantined_group;
        if(interior) {
            check(q.last_quarantined_interval==0&&observed_quarantines<2&&
                (observed_quarantines==0?which==weak_first_group:
                 which==weak_past_group+1),
                "FSK erased an unmandated strong group outside the declared noise-step recovery window");
            // UP clears group2; group3 supplies four high-noise references.
            // DOWN at group4 occurs before K=8 exists and appends four low
            // references. The fixed group5 burst confirms the raw decline.
        } else check(selected==Case::tail_noise_rise&&observed_quarantines==0&&
            q.last_quarantined_interval==1&&which==0,
            "FSK quarantined a group without a declared noise-level change");
        check(q.prior_off_count==0&&q.noise_observations==0&&q.episode_groups==0,
            "FSK confirmed epoch change retained an obsolete noise estimate or current-burst reference");
        if(q.last_quarantined_interval==0) {
            const auto first=which*fsk::data_per_group*schedule.bits_per_symbol;
            const auto count=std::min<std::size_t>(fsk::data_per_group*schedule.bits_per_symbol,mandated_erasures.size()-first);
            std::fill_n(mandated_erasures.begin()+static_cast<std::ptrdiff_t>(first),count,true);
        }
        ++observed_quarantines;
    };
    std::mt19937_64 noise(seed^0x4e4f495345ULL);std::normal_distribution<double> normal;
    double colored=0.;bool initial_noise=true;
    const auto add_noise=[&](std::span<float> samples,std::uint64_t first) {
        for(std::size_t i=0;i<samples.size();++i) {
            const auto tick=first+i;
            const bool weak=(interior&&tick>=weak_first&&tick<weak_past)||
                (selected==Case::tail_noise_rise&&tick>=emitted);
            const auto z=normal(noise);
            // The normalized AR state is continuous across every source and
            // noise-level boundary. Scaling changes its marginal variance;
            // colored Es/N0 is only the same WHITE-reference normalization,
            // not an assertion of equal energy in the wanted projector.
            if(initial_noise){colored=z;initial_noise=false;}
            else colored=rho*colored+std::sqrt(1-rho*rho)*z;
            samples[i]+=static_cast<float>((weak?weak_sigma:strong_sigma)*colored);
        }
    };
    std::array<float,4093> buffer{};constexpr std::array<std::size_t,6> chunks{4093,127,997,2048,31,811};
    std::size_t chunk=0;std::uint64_t observed=0;bool weak_start_seen=false,weak_end_seen=false;
    const auto started=std::chrono::steady_clock::now();
    const auto deadline=[&] {check(std::chrono::steady_clock::now()-started<std::chrono::seconds(180),
        "FSK noise episode exceeded its 180-second local wall budget");};
    while(const auto count=transmitter.read(std::span(buffer).first(chunks[chunk++%chunks.size()]))) {
        deadline();auto samples=std::span(buffer).first(count);add_noise(samples,observed);
        check(receiver.consume(samples)==count,"FSK receiver stopped consuming a continuing noise episode");observed+=count;
        observe_quarantine();
        if(receiver.progress().physical_complete) {snapshot("premature-completion",receiver);throw Error("FSK completed during continuing weak/resumed traffic");}
        if(interior&&!weak_start_seen&&observed>=weak_first) {snapshot("weak-start",receiver);weak_start_seen=true;}
        if(interior&&!weak_end_seen&&observed>=weak_past) {snapshot("strong-resumption",receiver);weak_end_seen=true;}
    }
    check(observed==emitted&&pulls==2&&transmitter.finished(),"FSK noise fixture changed its public source endpoint");
    check(receiver.progress().acquired&&!receiver.progress().physical_complete,"FSK noise fixture confused input endpoint with quiet");
    snapshot("source-end",receiver);
    std::uint64_t trailing=0;
    while(trailing<tail&&!receiver.progress().physical_complete) {
        deadline();const auto count=static_cast<std::size_t>(std::min<std::uint64_t>(tail-trailing,buffer.size()));
        auto samples=std::span(buffer).first(count);std::ranges::fill(samples,0.F);add_noise(samples,emitted+trailing);
        const auto consumed=receiver.consume(samples);check(consumed==count||receiver.progress().physical_complete,"FSK quiet input stalled");
        observe_quarantine();
        trailing+=count;
        if(trailing<6ULL*p.sample_rate)check(!receiver.progress().physical_complete,"FSK noise episode credited less than six seconds of quiet");
    }
    receiver.finish();snapshot("final",receiver);
    check(callbacks==1,"FSK noise fixture lost its fixed physical interval");
    check(observed_quarantines==(interior?2U:selected==Case::tail_noise_rise?1U:0U),
        "FSK did not explicitly quarantine each declared noise-epoch transition");
    std::size_t strong_bits=0,weak_errors=0,quarantined_strong_bits=0;
    const auto weak_first_bit=weak_first_group*fsk::data_per_group*schedule.bits_per_symbol;
    const auto weak_past_bit=weak_past_group*fsk::data_per_group*schedule.bits_per_symbol;
    for(std::size_t bit=0;bit<captured.size();++bit) {
        check(std::isfinite(captured[bit]),"FSK noise episode produced nonfinite soft evidence");
        if(mandated_erasures[bit])check(captured[bit]==0.F,"FSK quarantined DATA position contained asserted soft evidence");
        const bool correct=captured[bit]!=0.F&&(captured[bit]>0.F)==bool(expected[bit]);
        if(interior&&bit>=weak_first_bit&&bit<weak_past_bit)weak_errors+=!correct;
        else if(mandated_erasures[bit])++quarantined_strong_bits;
        else {check(correct,"FSK strong/resumed source position was corrupted or erased");++strong_bits;}
    }
    const auto completion=receiver.physical_completion_input_tick();
    std::cout<<std::setprecision(12)<<"episode_case="<<name(selected)<<" seed="<<seed
        <<" tx_amplitude="<<p.amplitude
        <<" weak_white_reference_es_n0="<<weak_es_n0<<" strong_sample_snr="<<strong_sample_snr
        <<" core_count="<<receipt.core_count<<" strong_sigma="<<strong_sigma<<" weak_sigma="<<weak_sigma
        <<" ar1="<<rho<<" weak_first_tick="<<weak_first<<" weak_past_tick="<<weak_past
        <<" source_samples="<<emitted<<" supplied_quiet_samples="<<trailing<<" strong_exact_bits="<<strong_bits
        <<" mandated_quarantined_strong_bits="<<quarantined_strong_bits<<" quarantined_groups="<<observed_quarantines
        <<" weak_bit_errors_or_erasures="<<weak_errors<<" completion_tick="<<completion.value_or(0)
        <<" worker_budget="<<native->worker_budget()<<" started_helpers="<<native->started_helpers()
        <<" workspace_bound="<<receiver.workspace_bytes()<<'\n';
    check(native->started_helpers()<native->worker_budget(),"FSK noise episode exceeded its worker budget");
    // The tail-rise case deliberately retains the standard public tail. A
    // failure exposes the fresh-reference latency; this source does not add a
    // longer tail or change its expected physical-completion outcome.
    check(receiver.progress().physical_complete&&completion&&*completion>=emitted+6ULL*p.sample_rate&&
        *completion<=emitted+trailing,"FSK noise episode failed actual physical quiet completion");
}
}
int main(int argc,char** argv) try {
    Case selected=Case::interior_white;unsigned seed=461;
    for(int i=1;i<argc;++i) {
        const std::string_view argument(argv[i]);
        if(argument.starts_with("--case="))selected=parse_case(argument.substr(7));
        else if(argument=="--seed=461")seed=461;
        else if(argument=="--seed=467")seed=467;
        else throw Error("Use --case=stationary-white|interior-white|interior-colored|tail-noise-rise and --seed=461|467");
    }
    run(selected,seed);
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
