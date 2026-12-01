#include "fast/fsk_active_word.hpp"
#include "fast/fsk_active_terminal_probe.hpp"
#include "fast/fsk_active_quaternary_transition.hpp"
#include "fast/fsk_noise_tail_wave.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_transmitter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>

using namespace datapump;
using namespace datapump::fast;

namespace {
void check(bool condition,const char* message) {
    if(!condition)throw Error(message);
}

void waveform(std::uint32_t rate,std::size_t mode) {
    auto profile=fast::profile(Channel::acoustic_short);
    apply_fsk_mode(profile,fsk_modes()[mode].id);
    profile.sample_rate=rate;
    const fsk::Schedule schedule(profile);
    const auto startup=schedule.startup_symbols();
    const auto opening=schedule.initial_settling_symbols()+schedule.preamble_symbols();
    const auto known=fsk::active::public_word.size();
    check(fsk::symbol_tick(rate,startup+known)>=40ULL*rate&&end_silence_samples(profile)==0,
        "Active acoustic FSK does not meet its startup or terminal timing contract");
    const auto groups=physical_interval_bits/(schedule.bits_per_symbol*fsk::data_per_group);
    check(schedule.groups_per_interval==groups&&schedule.interval_symbols()==groups*(known+fsk::data_per_group)&&
        schedule.group_start(groups-1)==(groups-1)*(known+fsk::data_per_group),
        "Active training changed the fixed DATA payload positions");
    const auto mapped=[&](unsigned tone) {return tone>>(schedule.tones()==2?1:0);};
    for(std::size_t i=0;i<known;++i) {
        const auto position=schedule.position(0,i);
        check(position.kind==fsk::Schedule::Kind::sync&&position.tone==mapped(fsk::active::public_word[i]),
            "Active recurring word does not match the trained geometry");
    }
    constexpr std::array<unsigned,18> binary_opening{1,1,0,0,1,0,1,0,1,1,0,0,1,1,0,1,0,0};
    for(std::size_t i=0;i<schedule.preamble_symbols();++i) {
        const auto position=schedule.preamble_position(i);
        const auto expected=schedule.tones()==2?binary_opening[i]:i<fsk::active_opening_tones.size()?
            fsk::active_opening_tones[i]:fsk::preamble_pattern[i-fsk::active_opening_tones.size()]/64;
        check(position.kind==fsk::Schedule::Kind::preamble&&position.tone==expected,
            "Active startup still has an OFF slot");
    }
    for(unsigned run=0;run<fsk::active_startup_tone_runs;++run) {
        const auto first=fsk::active_startup_tone_first+run*fsk::active_startup_tone_slots;
        for(unsigned index=0;index<fsk::active_startup_tone_slots;++index) {
            const auto position=schedule.training_position(first+index);
            check(position.kind==fsk::Schedule::Kind::preamble&&position.tone==run%schedule.tones()&&
                !position.ramp_up&&!position.ramp_down,"Active startup tone run changed or inserted an envelope gap");
        }
    }
    std::array<std::uint8_t,physical_interval_bits> bits{};
    for(std::size_t i=0;i<bits.size();++i)bits[i]=((i*13+i/5)%17)>8;
    unsigned intervals=0;
    Transmitter tx(profile,[&](std::span<std::uint8_t> next) {
        if(intervals++)return false;
        std::ranges::copy(bits,next.begin());
        return true;
    });

    const auto closing_first=startup+schedule.interval_symbols();
    const auto marker=closing_first+known+fsk::active_terminal_calibration_symbols(schedule.tones());
    const auto past=fsk::symbol_tick(rate,marker);
    const auto terminal=fsk::symbol_tick(rate,marker+fsk::active_terminal_symbol_count);
    const auto terminal_word=fsk::terminal_noise_template(rate);
    check(fsk::data_transmission_samples(profile,1)==fsk::symbol_tick(rate,closing_first)&&
          transmission_samples(profile,1)==terminal,"Active format lost its local source sample estimates");
    std::array<std::complex<float>,2221> block{};
    std::uint64_t tick=0,symbol=0,first=0,next=fsk::symbol_tick(rate,1);
    while(const auto count=tx.read_analytic(block)) {
        for(const auto sample:std::span(block).first(count)) {
            if(fsk::ramp_seconds*rate<=tick&&tick<past) {
                check(std::abs(std::abs(sample)-profile.amplitude)<1.e-6,"Active FSK introduced an amplitude gap");
                if(tick==first||tick==next-1) {
                    fsk::Schedule::Position position{};
                    if(symbol<schedule.initial_settling_symbols())position=schedule.settling_position(symbol);
                    else if(symbol<opening)position=schedule.preamble_position(symbol-schedule.initial_settling_symbols());
                    else if(symbol<startup)position=schedule.training_position(symbol-opening);
                    else if(symbol<closing_first)position=schedule.position(0,symbol-startup);
                    else if(symbol<closing_first+known)
                        position={fsk::Schedule::Kind::sync,symbol-closing_first,
                            mapped(fsk::active::public_word[symbol-closing_first]),false,false};
                    else {
                        const auto index=symbol-closing_first-known;
                        const auto& word=fsk::active::quaternary_closing_word;
                        const auto tone=index<word.size()?word[index]:fsk::active_training_tones[index-word.size()];
                        position={fsk::Schedule::Kind::sync,index,tone,false,false};
                    }
                    auto tone=position.tone;
                    if(position.kind==fsk::Schedule::Kind::data) {
                        const auto label=schedule.tones()==2?bits[position.index]:
                            (bits[2*position.index]<<1)|bits[2*position.index+1];
                        tone=fsk::label_to_tone(label);
                    }
                    const long double local=static_cast<long double>(tick)/rate-.032L*symbol;
                    const auto phase=std::numbers::pi_v<long double>*
                        ((schedule.tones()==2?0:symbol%2)+2*schedule.tone_frequency(tone)*local);
                    const auto expected=std::polar(profile.amplitude,static_cast<double>(phase));
                    check(std::abs(static_cast<std::complex<double>>(sample)-expected)<1.e-6,
                        "Active FSK rounded boundary lost the known phase trajectory");
                }
            } else if(tick>=past&&tick-first==(next-first)/2) {
                const auto relative=symbol-marker;
                const auto offset=tick-first;
                const auto expected=profile.amplitude*(fsk::active::terminal_probe_broadband_gain*
                    static_cast<std::complex<double>>(terminal_word[offset])+
                    fsk::active::terminal_probe_sample(rate,symbol,relative,offset,schedule.tones()));
                check(std::abs(static_cast<std::complex<double>>(sample)-expected)<1.e-6,
                    "Native transmitter did not emit the signed terminal word at its physical position");
            }
            if(++tick==next) {
                first=next;
                next=fsk::symbol_tick(rate,++symbol+1);
            }
        }
    }
    check(tick==terminal&&tx.finished()&&tx.samples_generated()==terminal,"Active FSK terminal sample extent changed");
}
}

int main() try {
    for(std::size_t mode=0;mode<fsk_modes().size();++mode) {
        waveform(44100,mode);
        waveform(48000,mode);
    }
    std::cout<<"Fast active FSK phase and waveform contract passed\n";
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
