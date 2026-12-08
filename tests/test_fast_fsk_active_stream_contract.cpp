#include "fast_test_fsk_waveform.hpp"
#include "fast/fsk_active_stream.hpp"
#include "fast/fsk_active_startup.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_transmitter.hpp"
#include "fast_test_key.hpp"
#include "datapump/fast/compression.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <limits>

using namespace datapump;
using namespace datapump::fast;
using namespace datapump::fast::fsk::active;

namespace {

void require(bool value,const char* message) {
    if(!value)throw Error(message);
}

constexpr unsigned rate=48000;
constexpr unsigned allowance_ticks=16;
constexpr ServoAllowance noise{2.e-5,2.e-5,0.};

std::optional<CausalGrid> word_grid(detail::FskTimingInterval interval) {
    if(interval.lo<0||interval.hi<interval.lo)return {};
    const auto early=std::floor(interval.lo);
    const auto depth=std::ceil((interval.hi-early+allowance_ticks)/data_samples_per_symbol);
    if(depth>maximum_data_memory)return {};
    return CausalGrid{static_cast<std::uint64_t>(early),std::max(1u,static_cast<unsigned>(depth))};
}

struct Calibration {
    PilotServo servo;
    ConstellationTerminal ledger;
    explicit Calibration(const detail::WaveformContext& context)
        :ledger({rate,8.,0.,100.},{allowance_ticks,0.,0x1p-23L,0.},0x1p-23L,context,0.) {}
    double minimum_terminal_margin=std::numeric_limits<double>::infinity();

    std::optional<detail::FskTimingInterval> acquire(const StreamStartup& startup,std::stop_token) {
        const auto& c=startup.candidate;
        const detail::FskTimingInterval time{static_cast<long double>(c.public_first_min),
            static_cast<long double>(c.public_first_max),0};
        const auto grid=word_grid(time);
        if(!grid||!c.waveform)return {};
        const auto word=fsk::active_pilot_word(*c.waveform,0,4);
        const auto matched=servo.positive_word({c.first_support_tick,c.support},*grid,noise.pilot_slot_l2,word);
        return matched?std::optional(time):std::nullopt;
    }

    PilotAssessment pilot(const StreamPilot& pilot,std::stop_token) {
        const auto grid=word_grid(pilot.predicted);
        if(!grid||!pilot.waveform)return {};
        const auto word=fsk::active_pilot_word(*pilot.waveform,pilot.group,4);
        if(!servo.positive_word(pilot.analysis,*grid,noise.pilot_slot_l2,word))return {};
        return {pilot.predicted,noise};
    }

    void interrupt() {
        ledger.interrupt();
    }

    TerminalObservation terminal(const StreamTerminal& candidate,std::stop_token stop) {
        const auto result=ledger.observe(candidate,stop);
        if(result.outcome==TerminalOutcome::complete)
            minimum_terminal_margin=std::min(minimum_terminal_margin,static_cast<double>(result.minimum_margin));
        return result;
    }
};

void test() {
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,fsk_modes()[0].id);
    p.sample_rate=rate;
    p.amplitude=.3;
    Bytes message{'f','o','x'};
    const auto crypto=fast_test::sequence_key(42);
    auto prepared=prepare_xz_source(byte_source(message));
    auto encoder=fast::testing::deterministic_encoder(p,crypto,byte_source(std::move(prepared.encoded)),
        720813,SourceEncoding::xz);
    auto waveform=fast_test::fsk_waveform_fixture();
    waveform.key=crypto;
    const auto context=detail::transmit_waveform(p,waveform);
    fsk::Transmitter tx(p,[&](std::span<std::uint8_t> output){return encoder.next_interval(output);},{},context);
    StreamDecoder codec(p,crypto,1ULL<<20,SourceEncoding::xz);
    Calibration calibrated(context.with_nonce(*waveform.nonce));
    StreamHooks hooks;
    hooks.openings=[&]{return std::vector{context};};
    hooks.acquire=[&](const auto& c,std::stop_token s){return calibrated.acquire(c,s);};
    hooks.assess_pilot=[&](const auto& c,std::stop_token s){return calibrated.pilot(c,s);};
    hooks.interval=[&](auto soft){codec.push_interval(soft);};
    hooks.terminal=[&](const auto& c,std::stop_token s){return calibrated.terminal(c,s);};
    hooks.interrupt_terminal=[&]{calibrated.interrupt();};
    ActiveFskStream rx({{rate,8.,0.,100.},allowance_ticks,fsk::active_training_groups},std::move(hooks));

    constexpr std::size_t lead=6181,delay=373,chunk=1973;
    std::array<float,delay> previous{};
    std::size_t position=0;
    double worst_workspace{};
    const auto receive=[&](std::span<const float> input) {
        std::array<float,chunk> affected;
        for(std::size_t i=0;i<input.size();++i) {
            auto& age=previous[position%delay];
            affected[i]=input[i]+.05F*age;
            age=input[i];
            ++position;
        }
        const auto used=rx.consume(std::span(affected).first(input.size()));
        require(used==input.size()||rx.completion().has_value(),"Native stream dropped a known PCM prefix");
        worst_workspace=std::max(worst_workspace,static_cast<double>(rx.workspace_bytes()));
    };
    const std::array<float,chunk> zeros{};
    for(std::size_t i=0;i<lead;i+=chunk)receive(std::span(zeros).first(std::min(lead-i,chunk)));
    std::array<float,chunk> source;
    while(!rx.completion()) {
        const auto read=tx.read(source);
        if(!read)break;
        receive(std::span(source).first(read));
        if(rx.progress().intervals)require(!codec.result(),"Codec exposed data before physical completion");
    }
    const auto tx_end=position;
    constexpr auto support=rate/2;
    for(std::size_t i=0;i<support&&!rx.completion();i+=chunk)
        receive(std::span(zeros).first(std::min<std::uint64_t>(support-i,chunk)));
    require(rx.completion().has_value()&&*rx.completion()>=tx_end-fsk::symbol_samples_ceil(rate)&&
        *rx.completion()<=tx_end+support,"Verified terminal did not complete at the end of its observed support");
    const auto state=rx.progress();
    require(state.intervals==encoder.intervals_emitted()&&state.physical_complete&&calibrated.minimum_terminal_margin>4.,
        "Canonical stream did not retain fixed coding cadence and terminal margin");
    require(state.waveform_timing&&state.waveform_timing->epoch==*waveform.epoch&&
        state.waveform_timing->nonce==*waveform.nonce&&state.waveform_timing->locked_samples>=5ULL*rate,
        "Verified active FSK terminal discarded the authenticated five-second servo span");
    require(state.waveform_timing->input_origin-state.waveform_timing->origin_uncertainty_samples<=lead&&
        state.waveform_timing->input_origin+state.waveform_timing->origin_uncertainty_samples>=lead&&
        state.waveform_timing->origin_uncertainty_samples<.3*rate,
        "Active FSK opening origin did not cover the known waveform start within 0.3 seconds");
    codec.finish(state.physical_complete);
    const auto file=codec.result();
    require(file&&std::ranges::equal(file->bytes(),message)&&codec.snapshot().authenticated_groups>0,
        "Canonical native stream did not release the exact authenticated source");
    std::cout<<"stream_intervals="<<state.intervals<<" received="<<rx.raw_samples_consumed()
        <<" workspace_bytes="<<worst_workspace<<" terminal_margin="<<calibrated.minimum_terminal_margin<<"\n";
}

}

int main() try {test();}
catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
