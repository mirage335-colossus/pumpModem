#include "fast/fsk_schedule.hpp"
#include "fast/fsk_transmitter.hpp"
#include "datapump/fast/modem.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

using namespace datapump;
using namespace datapump::fast;

namespace {
void check(bool value,const char* message) {
    if(!value)throw std::runtime_error(message);
}

struct Source {
    std::array<std::uint8_t,physical_interval_bits> bits{};
    bool operator()(std::span<std::uint8_t> output) const {
        check(output.size()==bits.size(),"FSK waveform requested a variable source interval");
        std::ranges::copy(bits,output.begin());
        return true;
    }
};

unsigned data_tone(const fsk::Schedule& schedule,
                   const std::array<std::uint8_t,physical_interval_bits>& bits,
                   const fsk::Schedule::Position& position) {
    const auto offset=position.index*schedule.bits_per_symbol;
    unsigned label=0;
    for(unsigned bit=0;bit<schedule.bits_per_symbol;++bit) {
        const auto index=offset+bit;
        label=(label<<1)|(index<bits.size()?bits[index]:0U);
    }
    return fsk::label_to_tone(label);
}

unsigned active_tone(const fsk::Schedule& schedule,
                     const std::array<std::uint8_t,physical_interval_bits>& bits,
                     const fsk::Schedule::Position& position) {
    return position.kind==fsk::Schedule::Kind::data?data_tone(schedule,bits,position):position.tone;
}

void check_waveform(const FskMode& mode,std::uint32_t sample_rate) {
    auto profile=capacity_profile(Channel::ssb);
    profile.sample_rate=sample_rate;
    apply_fsk_mode(profile,mode.id);
    const fsk::Schedule schedule(profile);
    Source source;
    for(std::size_t bit=0;bit<source.bits.size();++bit)
        source.bits[bit]=static_cast<std::uint8_t>((bit*7+bit/3+1)&1U);
    const auto expected_bits=source.bits;

    // Cover startup and two full body groups so the variable read sizes
    // cross legal opening, training, recurring sync and DATA transitions.
    const auto settling=schedule.initial_settling_symbols();
    const auto opening=settling+schedule.preamble_symbols();
    const auto startup=schedule.startup_symbols();
    const auto covered_symbols=startup+2*schedule.group_symbols(0);
    const auto covered_samples=fsk::symbol_tick(sample_rate,covered_symbols);
    std::vector<fsk::Schedule::Position> positions;
    positions.reserve(covered_symbols);
    for(std::size_t symbol=0;symbol<covered_symbols;++symbol) {
        if(symbol<settling)
            positions.push_back(schedule.settling_position(symbol));
        else if(symbol<opening)
            positions.push_back(schedule.preamble_position(symbol-settling));
        else if(symbol<startup)
            positions.push_back(schedule.training_position(symbol-opening));
        else
            positions.push_back(schedule.position(0,symbol-startup));
    }

    fsk::Transmitter analytic(profile,source);
    Transmitter projected(profile,source);
    constexpr std::array<std::size_t,7> chunk_sizes{1,7,251,23,503,2,317};
    constexpr auto capacity=*std::max_element(chunk_sizes.begin(),chunk_sizes.end());
    std::array<std::complex<float>,capacity> complex_chunk{};
    std::array<float,capacity> pcm_chunk{};
    std::uint64_t sample=0;
    std::size_t symbol=0;
    std::size_t chunk_index=0;
    std::complex<float> previous{};
    bool have_previous=false;
    std::size_t checked_active=0,checked_tone_transitions=0;
    constexpr double tau=2*std::numbers::pi;

    while(sample<covered_samples) {
        const auto request=chunk_sizes[chunk_index++%chunk_sizes.size()];
        const auto complex_count=analytic.read_analytic(std::span(complex_chunk).first(request));
        const auto pcm_count=projected.read(std::span(pcm_chunk).first(request));
        check(complex_count==request&&pcm_count==request,"FSK transmitter ended before the waveform check interval");
        const auto count=std::min(request,static_cast<std::size_t>(covered_samples-sample));
        for(std::size_t index=0;index<count;++index,++sample) {
            while(symbol+1<positions.size()&&sample>=fsk::symbol_tick(sample_rate,symbol+1))++symbol;
            const auto& position=positions[symbol];
            const auto first=fsk::symbol_tick(sample_rate,symbol);
            const auto past=fsk::symbol_tick(sample_rate,symbol+1);
            const auto offset=sample-first;
            const auto value=complex_chunk[index];
            const auto magnitude=std::abs(value);
            const auto envelope=fsk::amplitude_envelope(position,offset,past-first,sample_rate);
            check(std::abs(magnitude-profile.amplitude*envelope)<2.e-6,
                  "FSK analytic output disagrees with its bounded envelope");
            check(pcm_chunk[index]==value.real(),
                  "Fast PCM output is not the real projection of the analytic FSK waveform");

            check(position.kind!=fsk::Schedule::Kind::off,"FSK schedule inserted an OFF aperture");
            if(!position.ramp_up&&!position.ramp_down) {
                ++checked_active;
                check(std::abs(magnitude-profile.amplitude)<2.e-6,
                      "FSK active symbols do not maintain constant envelope amplitude");
            }

            if(have_previous&&std::abs(previous)>0.25F*profile.amplitude&&
               magnitude>0.25*profile.amplitude) {
                const auto prior_symbol=sample==first?symbol-1:symbol;
                const auto& prior=positions[prior_symbol];
                const auto tone=active_tone(schedule,expected_bits,prior);
                auto frequency=schedule.tone_frequency(tone);
                if(sample==first)
                    frequency+=(schedule.tone_frequency(active_tone(schedule,expected_bits,position))-
                        frequency)*fsk::symbol_rounding_samples(sample_rate,symbol);
                const auto expected=tau*frequency/sample_rate;
                auto measured=std::arg(value*std::conj(previous));
                const auto error=std::remainder(measured-expected,tau);
                check(std::abs(error)<2.e-5,
                      "FSK phase is discontinuous or has the wrong frequency across a symbol boundary");
                if(sample==first&&active_tone(schedule,expected_bits,prior)!=active_tone(schedule,expected_bits,position))
                    ++checked_tone_transitions;
            }
            previous=value;
            have_previous=true;
        }
    }
    check(checked_active>static_cast<std::size_t>(sample_rate),
          "FSK waveform check did not cover a sustained active interval");
    check(checked_tone_transitions>0,
          "FSK waveform check missed transitions between legal tones");
}
}

int main() try {
    for(const auto& mode:fsk_modes())
        for(const auto sample_rate:{44100U,48000U})
            check_waveform(mode,sample_rate);
    std::cout<<"Fast FSK constant-envelope and phase-continuity contract passed\n";
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
