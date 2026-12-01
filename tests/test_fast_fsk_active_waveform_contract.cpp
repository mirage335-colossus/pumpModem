#include "fast/fsk_active_startup.hpp"
#include "fast/fsk_active_word.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_transmitter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>

using namespace datapump;
using namespace datapump::fast;

namespace {
void check(bool condition,const char* message) {
    if(!condition)throw Error(message);
}

void check_aes_references() {
    // Independent AES-256-CTR fixtures with the public all-zero key and
    // the DPFSKP, DPFSKA and DPFSKT counters.
    constexpr std::array<unsigned,4> binary_start{1,0,1,0},binary_end{0,1,0,1};
    constexpr std::array<unsigned,4> four_start{3,1,0,2},four_end{0,2,1,3};
    for(unsigned run=0;run<4;++run) {
        check(fsk::active_startup_tone(run,2)==binary_start[run]&&
              fsk::active_terminal_tone(run,2)==binary_end[run]&&
              fsk::active_startup_tone(run,4)==four_start[run]&&
              fsk::active_terminal_tone(run,4)==four_end[run],
              "FSK AES endpoint reference domain or legal run permutation changed");
    }
    constexpr std::array<unsigned,12> practice{1,2,1,2,0,1,1,2,3,0,0,2};
    for(std::size_t slot=0;slot<practice.size();++slot)
        check(fsk::active_practice_tone(0,slot,4)==practice[slot]&&
              fsk::active_practice_tone(0,slot,2)==(practice[slot]>>1U),
              "FSK practice tone does not map the specified AES ciphertext bits");
    constexpr std::array<unsigned,18> binary{1,1,0,1,0,1,1,1,1,0,0,1,1,0,0,1,0,0};
    constexpr std::array<unsigned,18> four{2,1,1,0,2,0,1,3,1,3,1,2,1,2,3,1,3,2};
    check(fsk::active_opening_word(2)==binary&&fsk::active_opening_word(4)==four,
          "FSK opening does not map its independent AES counter and fixed ciphertext windows");
}

void waveform(Channel channel,std::uint32_t rate,std::size_t mode) {
    auto profile=fast::profile(channel);
    apply_fsk_mode(profile,fsk_modes()[mode].id);
    profile.sample_rate=rate;
    const fsk::Schedule schedule(profile);
    const auto startup=schedule.startup_symbols();
    const auto opening=schedule.initial_settling_symbols()+schedule.preamble_symbols();
    const auto known=fsk::active::public_word.size();
    check(fsk::symbol_tick(rate,startup+known)>=40ULL*rate&&end_silence_samples(profile)>=6ULL*rate,
        "Active acoustic FSK does not meet its startup or terminal timing contract");
    const auto groups=physical_interval_bits/(schedule.bits_per_symbol*fsk::data_per_group);
    check(schedule.groups_per_interval==groups&&schedule.interval_symbols()==groups*(known+fsk::data_per_group)&&
        schedule.group_start(groups-1)==(groups-1)*(known+fsk::data_per_group),
        "Active training changed the fixed DATA payload positions");
    const auto timing=fsk::active::public_word_for(schedule.tones());
    for(std::size_t i=0;i<known;++i) {
        const auto position=schedule.position(0,i);
        check(position.kind==fsk::Schedule::Kind::sync&&position.tone==timing[i],
            "Active recurring word does not match the trained geometry");
    }
    for(std::size_t i=0;i<schedule.preamble_symbols();++i) {
        const auto position=schedule.preamble_position(i);
        const auto expected=fsk::active_opening_word(schedule.tones())[i];
        check(position.kind==fsk::Schedule::Kind::preamble&&position.tone==expected,
            "Active startup still has an OFF slot");
    }
    for(unsigned run=0;run<fsk::active_startup_tone_runs;++run) {
        const auto first=fsk::active_startup_tone_first+run*fsk::active_startup_tone_slots;
        for(unsigned index=0;index<fsk::active_startup_tone_slots;++index) {
            const auto position=schedule.training_position(first+index);
            check(position.kind==fsk::Schedule::Kind::preamble&&position.tone==fsk::active_startup_tone(run,schedule.tones())&&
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
    const auto marker=closing_first+known;
    const auto terminal=fsk::symbol_tick(rate,marker+fsk::active_terminal_tone_symbols);
    check(fsk::data_transmission_samples(profile,1)==fsk::symbol_tick(rate,closing_first)&&
          transmission_samples(profile,1)==terminal,"Active format lost its local source sample estimates");
    std::array<std::complex<float>,2221> block{};
    std::uint64_t tick=0,symbol=0,first=0,next=fsk::symbol_tick(rate,1);
    while(const auto count=tx.read_analytic(block)) {
        for(const auto sample:std::span(block).first(count)) {
            if(fsk::ramp_seconds*rate<=tick&&terminal-tick>=fsk::ramp_seconds*rate) {
                check(std::abs(std::abs(sample)-profile.amplitude)<1.e-6,"Active FSK introduced an amplitude gap");
                if(tick==first||tick==next-1) {
                    fsk::Schedule::Position position{};
                    if(symbol<schedule.initial_settling_symbols())position=schedule.settling_position(symbol);
                    else if(symbol<opening)position=schedule.preamble_position(symbol-schedule.initial_settling_symbols());
                    else if(symbol<startup)position=schedule.training_position(symbol-opening);
                    else if(symbol<closing_first)position=schedule.position(0,symbol-startup);
                    else if(symbol<closing_first+known)
                        position={fsk::Schedule::Kind::sync,symbol-closing_first,
                            timing[symbol-closing_first],false,false};
                    else {
                        const auto index=symbol-closing_first-known;
                        const auto run=static_cast<unsigned>(index/fsk::active_terminal_tone_slots);
                        const auto tone=fsk::active_terminal_tone(run,schedule.tones());
                        position={fsk::Schedule::Kind::sync,index,tone,false,false};
                    }
                    auto tone=position.tone;
                    if(position.kind==fsk::Schedule::Kind::data) {
                        const auto label=schedule.tones()==2?bits[position.index]:
                            (bits[2*position.index]<<1)|bits[2*position.index+1];
                        tone=fsk::label_to_tone(label);
                    }
                    const long double local=static_cast<long double>(tick)/rate-.032L*symbol;
                    const auto carrier_cycles=std::remainder(profile.carrier_hz*.032L*symbol,1.L);
                    const auto phase=std::numbers::pi_v<long double>*
                        ((schedule.tones()==2?0:symbol%2)+2*(schedule.tone_frequency(tone)*local+carrier_cycles));
                    const auto expected=std::polar(profile.amplitude,static_cast<double>(phase));
                    check(std::abs(static_cast<std::complex<double>>(sample)-expected)<1.e-6,
                        "Active FSK rounded boundary lost the known phase trajectory");
                }
            }
            if(++tick==next) {
                first=next;
                next=fsk::symbol_tick(rate,++symbol+1);
            }
        }
    }
    check(tick==terminal&&tx.finished()&&tx.samples_generated()==terminal,"Active FSK terminal sample extent changed");
}

void margin_from_known_symbols(unsigned tones) {
    constexpr auto width=fsk::active::public_word.size()+fsk::data_per_group;
    const auto known=fsk::active::public_word_for(tones);
    const auto required=tones==2?14U:20U;
    for(unsigned phase=0;phase<width;++phase) {
        for(unsigned run=0;run<fsk::active_terminal_tone_runs;++run) {
            const auto tone=fsk::active_terminal_tone(run,tones);
            unsigned mismatches=0;
            for(unsigned slot=0;slot<fsk::active_terminal_tone_slots;++slot) {
                const auto pos=(phase+slot)%width;
                mismatches+=pos<known.size()&&known[pos]!=tone;
            }
            check(mismatches>=required,"A legal continuation can imitate a terminal tone run");
        }
    }
}

void check_physical_completion(unsigned tones,bool increased_noise) {
    using namespace fsk::active;
    constexpr unsigned rate=48000;
    constexpr unsigned slot=1536;
    constexpr unsigned first=4800;
    constexpr auto marker_end=first+fsk::active_terminal_tone_symbols*slot;
    constexpr auto after_marker=marker_end+7*rate;
    enum class Input { end, omitted, continuing, marker_overlap, quiet_interrupted };
    const auto known=public_word_for(tones);
    const auto carrier=[&](unsigned tone,unsigned tick) {
        return .3F*std::cos(2*std::numbers::pi*tone_frequency_hz(tone,tones)*tick/rate);
    };
    for(const auto fixture:{Input::end,Input::omitted,Input::continuing,Input::marker_overlap,
                            Input::quiet_interrupted}) {
        std::mt19937 random(314);
        std::normal_distribution<float> noise(0.F,.02F);
        std::vector<float> pcm(after_marker);
        for(unsigned tick=0;tick<pcm.size();++tick) {
            const auto gain=increased_noise&&tick>=first?7.5F:1.F;
            pcm[tick]=gain*noise(random);
            if(tick<first)continue;
            const auto symbol=(tick-first)/slot;
            if(tick<marker_end&&fixture!=Input::omitted) {
                const auto position=symbol%fsk::active_group_symbols;
                const auto tone=fixture==Input::continuing?
                    (position<known.size()?known[position]:symbol%tones):
                    fsk::active_terminal_tone(symbol/fsk::active_terminal_tone_slots,tones);
                pcm[tick]+=carrier(tone,tick-first);
                if(fixture==Input::marker_overlap&&symbol==fsk::active_terminal_tone_slots/2)
                    pcm[tick]+=carrier((tone+1)%tones,tick-first);
            }
            if(fixture==Input::quiet_interrupted&&tick>=marker_end+rate&&tick<marker_end+rate+slot)
                pcm[tick]+=carrier(0,tick);
        }
        ConstellationTerminal receiver({rate,32.,.4,100.,tones,0},{64,0.L,0x1p-23L,0.L},.022L);
        // A last positive pilot can leave more than one symbol of timing
        // uncertainty. The complete family still has common tone interiors.
        const MarkerWindow possible{first-slot,first+slot};
        const auto partial=receiver.observe({1,{},possible,2,{0,std::span(pcm).first(marker_end+rate/2)}});
        check(partial.outcome!=TerminalOutcome::complete,"Terminal classifier invented an unobserved quiet suffix");
        const auto full=receiver.observe({1,{},possible,2,{0,pcm}});
        if(fixture==Input::end)
            check(full.outcome==TerminalOutcome::complete&&full.minimum_margin>4.&&
                full.credited_ticks>=6ULL*rate&&full.completion_tick>marker_end+6ULL*rate,
                "Legal terminal and observed quiet did not finish within the bound");
        else if(fixture==Input::quiet_interrupted)
            check(full.outcome!=TerminalOutcome::complete&&full.credited_ticks<6ULL*rate,
                "Separated quiet runs supplied false physical completion");
        else
            check(full.outcome!=TerminalOutcome::complete&&full.credited_ticks==0,
                "Unconfirmed termination or ongoing tone activity gained physical completion credit");
    }
}
}

int main() try {
    check_aes_references();
    margin_from_known_symbols(2);
    margin_from_known_symbols(4);
    for(const auto tones:{2U,4U})for(const auto increased_noise:{false,true})
        check_physical_completion(tones,increased_noise);
    for(std::size_t mode=0;mode<fsk_modes().size();++mode) {
        waveform(Channel::acoustic_short,44100,mode);
        waveform(Channel::acoustic_short,48000,mode);
        waveform(Channel::wire,48000,mode);
    }
    std::cout<<"Fast active FSK phase and waveform contract passed\n";
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
