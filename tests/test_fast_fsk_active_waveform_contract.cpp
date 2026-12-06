#include "fast_test_fsk_waveform.hpp"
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

void waveform(Channel channel,std::uint32_t rate,std::size_t mode,bool reserve=false) {
    auto profile=fast::profile(channel);
    apply_fsk_mode(profile,fsk_modes()[mode].id);
    profile.sample_rate=rate;
    const fsk::Schedule base(profile);
    profile.generous_preamble=reserve;
    const fsk::Schedule schedule(profile);
    const auto fixture=fast_test::fsk_waveform_fixture();
    const auto opening_context=datapump::fast::detail::transmit_waveform(profile,fixture);
    const auto data_context=opening_context.with_nonce(*fixture.nonce);
    const auto nonce_bits=datapump::fast::detail::encode_waveform_nonce(*fixture.nonce);
    const auto startup=schedule.startup_symbols();
    const auto opening=schedule.initial_settling_symbols()+schedule.preamble_symbols();
    const auto known=fsk::active::pilot_word_size;
    if(reserve) {
        const auto minimum=(base.startup_symbols()*(channel==Channel::acoustic_short?6:7)+4)/5;
        check(startup>=minimum&&startup-minimum<fsk::active_group_symbols&&
            schedule.nonce_groups()==base.nonce_groups()&&schedule.initial_settling_symbols()==base.initial_settling_symbols(),
            "Active FSK reserve did not add whole practice groups before the fixed nonce");
    }
    check(fsk::symbol_tick(rate,startup+known)>=40ULL*rate&&end_silence_samples(profile)>=6ULL*rate,
        "Active acoustic FSK does not meet its startup or terminal timing contract");
    const auto groups=physical_interval_bits/(schedule.bits_per_symbol*fsk::data_per_group);
    check(schedule.groups_per_interval==groups&&schedule.interval_symbols()==groups*(known+fsk::data_per_group)&&
        schedule.group_start(groups-1)==(groups-1)*(known+fsk::data_per_group),
        "Active training changed the fixed DATA payload positions");
    const auto pilot0=fsk::active_pilot_word(opening_context,0,schedule.tones());
    const auto pilot1=fsk::active_pilot_word(opening_context,1,schedule.tones());
    check(pilot0!=pilot1,"Active FSK timing words use distinct cryptographic addresses");
    const auto other_epoch=datapump::fast::detail::WaveformContext(profile,fixture,*fixture.epoch+1);
    check(fsk::active_opening_word(opening_context,schedule.tones())!=
          fsk::active_opening_word(other_epoch,schedule.tones()),"Active FSK opening reused an epoch");
    std::array<std::uint8_t,physical_interval_bits> bits{};
    for(std::size_t i=0;i<bits.size();++i)bits[i]=((i*13+i/5)%17)>8;
    unsigned intervals=0;
    Transmitter tx(profile,[&](std::span<std::uint8_t> next) {
        if(intervals++)return false;
        std::ranges::copy(bits,next.begin());
        return true;
    },{},fixture);

    const auto closing_first=startup+schedule.interval_symbols();
    const auto marker=closing_first+known;
    const auto terminal=fsk::symbol_tick(rate,marker+fsk::active_terminal_tone_symbols);
    const auto closing_group=(startup-opening)/fsk::active_group_symbols+groups;
    const auto terminal_word=fsk::active_terminal_word(data_context,closing_group,schedule.tones());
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
                    else position={fsk::Schedule::Kind::sync,(symbol-closing_first)%known,0,false,false};
                    const auto tone=symbol>=marker?terminal_word[symbol-marker]:
                        fast_test::expected_fsk_tone(schedule,opening_context,data_context,nonce_bits,bits,position,symbol);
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

void check_physical_completion(unsigned tones) {
    using namespace fsk::active;
    constexpr unsigned rate=48000;
    constexpr unsigned slot=1536;
    constexpr unsigned first=4800;
    constexpr auto marker_end=first+fsk::active_terminal_tone_symbols*slot;
    constexpr auto after_marker=marker_end+7*rate;
    enum class Input { end, omitted, continuing, wrong_nonce, rival_overlap, quiet_interrupted };
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,fsk_modes()[tones==4?0:1].id);
    const auto settings=fast_test::fsk_waveform_fixture();
    const auto opening=datapump::fast::detail::transmit_waveform(p,settings);
    const auto stream=opening.with_nonce(*settings.nonce);
    const auto word=fsk::active_terminal_word(stream,1,tones);
    const auto unrelated=fsk::active_terminal_word(opening.with_nonce({99,78}),1,tones);
    std::array<unsigned,fsk::active_terminal_tone_symbols> continuing{};
    for(std::size_t i=0;i<continuing.size();++i) {
        const auto group=i/fsk::active_group_symbols;
        const auto position=i%fsk::active_group_symbols;
        if(position<pilot_word_size)continuing[i]=fsk::active_pilot_word(stream,2+group,tones)[position];
        else continuing[i]=fsk::label_to_tone(stream.label(datapump::fast::detail::WaveformDomain::data,
            0,group*fsk::data_per_group+position-pilot_word_size,tone_bits(tones)));
    }
    const auto carrier=[&](unsigned tone,unsigned tick) {
        return .3F*std::cos(2*std::numbers::pi*tone_frequency_hz(tone,tones)*tick/rate);
    };
    for(const auto fixture:{Input::end,Input::omitted,Input::continuing,Input::wrong_nonce,Input::rival_overlap,
                            Input::quiet_interrupted}) {
        std::mt19937 random(314);
        std::normal_distribution<float> noise(0.F,.02F);
        std::vector<float> pcm(after_marker);
        for(unsigned tick=0;tick<pcm.size();++tick) {
            pcm[tick]=noise(random);
            if(tick<first)continue;
            const auto symbol=(tick-first)/slot;
            if(tick<marker_end&&fixture!=Input::omitted) {
                const auto tone=fixture==Input::continuing?
                    continuing[symbol]:
                    (fixture==Input::wrong_nonce?unrelated:word)[symbol];
                pcm[tick]+=carrier(tone,tick-first);
                if(fixture==Input::rival_overlap&&symbol%fsk::active_group_symbols==15)
                    pcm[tick]+=carrier((tone+1)%tones,tick-first);
            }
            if(fixture==Input::quiet_interrupted&&tick>=marker_end+rate&&tick<marker_end+rate+slot)
                pcm[tick]+=carrier(0,tick);
        }
        ConstellationTerminal receiver({rate,32.,.4,100.,tones,0},{64,0.L,0x1p-23L,0.L},.022L,stream,0.);
        FskAnalysisStream analysis(rate);
        std::vector<Sample> observed;
        analysis.consume(pcm,[&](auto,auto value){observed.push_back(value);return true;});
        // A last positive pilot can leave more than one symbol of timing
        // uncertainty. The complete family still has common tone interiors.
        const MarkerWindow possible{first-slot,first+slot};
        const auto partial=receiver.observe({1,{},possible,2,{0,std::span(pcm).first(marker_end-slot/2)},{0,observed}});
        check(partial.outcome!=TerminalOutcome::complete,"Terminal classifier invented unobserved marker support");
        const auto full=receiver.observe({1,{},possible,2,{0,pcm},{0,observed}});
        if(fixture==Input::end||fixture==Input::quiet_interrupted)
            check(full.outcome==TerminalOutcome::complete&&full.minimum_margin>4.&&
                full.completion_tick>=marker_end&&full.completion_tick<marker_end+rate/2,
                "Legal terminal did not complete at the end of its native support");
        else
            check(full.outcome!=TerminalOutcome::complete,
                "Unconfirmed termination or overlapping activity gained physical completion credit");
    }
}
}

int main() try {
    for(const auto tones:{2U,4U})check_physical_completion(tones);
    for(std::size_t mode=0;mode<fsk_modes().size();++mode) {
        waveform(Channel::acoustic_short,44100,mode);
        waveform(Channel::acoustic_short,48000,mode);
        waveform(Channel::wire,48000,mode);
    }
    waveform(Channel::acoustic_short,48000,0,true);
    waveform(Channel::wire,48000,1,true);
    std::cout<<"Fast active FSK phase and waveform contract passed\n";
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
