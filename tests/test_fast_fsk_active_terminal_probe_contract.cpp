#include "fast/fsk_active_terminal_probe.hpp"
#include "fast/fsk_active_terminal_tracker.hpp"
#include "fast/fsk_active_stream.hpp"
#include "fast/fsk_active_word.hpp"
#include "fast/fsk_noise_tail_match.hpp"
#include "fast/fsk_noise_tail_wave.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_transmitter.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <ranges>
#include <stdexcept>
#include <vector>

namespace {
using namespace datapump::fast::fsk;
using namespace datapump::fast::fsk::active;
constexpr long double tau=2*std::numbers::pi_v<long double>;
constexpr long double power=.4L,noise_peak=1.e-4L;
constexpr unsigned physical_delay=2,start_symbol=5,first_guard=start_symbol+6;
constexpr long double probe=power*terminal_probe_tone_gain;

void check(bool condition,const char* what) {if(!condition)throw std::runtime_error(what);}

constexpr std::array<double,2> binary_tones{3968.75,4031.25};

long double expected_carriers(long double seconds,unsigned tone_count=4) {
    if(tone_count==2)
        return std::cos(tau*binary_tones[0]*seconds)-std::cos(tau*binary_tones[1]*seconds);
    constexpr std::array signs{1,-1,-1,1};
    long double result=0.L;
    for(unsigned tone=0;tone<signs.size();++tone) {
        const auto phase=tau*terminal_probe_nominal_hz[tone]*seconds;
        result+=signs[tone]*std::cos(phase);
    }
    return result;
}

struct Emission {
    std::vector<float> signal,broadband,guard;
};

Emission transmit(std::uint32_t rate) {
    const auto size=symbol_tick(rate,first_guard+public_word.size()+1);
    const auto marker=terminal_noise_template(rate);
    Emission result{std::vector<float>(size),std::vector<float>(size),std::vector<float>(size)};
    for(unsigned k=start_symbol;k<first_guard+public_word.size()+1;++k) {
        const auto first=symbol_tick(rate,k),past=symbol_tick(rate,k+1);
        const auto ordinal=k-start_symbol;
        for(auto i=first;i<past;++i) {
            const auto local=static_cast<long double>(i)/rate-symbol_period*start_symbol;
            const auto waveform=terminal_probe_sample(rate,k,ordinal,i-first);
            const auto transition=data_per_group+quaternary_terminal_transition_slot;
            const bool negative=ordinal<4?ordinal/2==1:
                ordinal>=transition&&(ordinal-transition)/active_group_symbols%2==0;
            const auto expected=expected_carriers(local)*(negative?-terminal_probe_tone_gain:terminal_probe_tone_gain);
            check(std::abs(waveform.real()-expected)<1.e-10,"Probe lost the exact rational native symbol phase");
            const auto crest=16.L/(3.L*std::sqrt(3.L))*terminal_probe_tone_gain;
            check(std::abs(waveform)<=crest+1.e-12L,"Terminal probe exceeded its analytical crest bound");
            check(.8L*(std::abs(waveform)+terminal_probe_broadband_gain)<1.L,
                "Terminal proof exceeds full scale at the maximum profile amplitude");
            result.broadband[i]=static_cast<float>(power*terminal_probe_broadband_gain*marker[i-first].real());
            result.signal[i]=static_cast<float>(power*waveform.real()+result.broadband[i]);
            const auto tone=k>=first_guard&&k-first_guard<public_word.size()?public_word[k-first_guard]:0U;
            result.guard[i]=static_cast<float>(power*std::cos(tau*terminal_probe_nominal_hz[tone]*local));
        }
    }
    return result;
}

std::vector<double> response_law(std::uint32_t rate,bool selective) {
    const auto taps=symbol_tick(rate,1)-1;
    std::vector<double> result(taps);
    if(!selective) {
        std::uint32_t seed=9047;
        long double total=0.L;
        for(auto& tap:result) {
            seed=1664525U*seed+1013904223U;
            tap=seed/2147483648.-1;
            total+=std::abs(tap);
        }
        for(auto& tap:result)tap*=static_cast<double>(.30L/total);
        result[0]+=.72;
    } else {
        // A dense support response retaining only the highest tone to within
        // the small fractional sampling offset. This leaves every other
        // tone below our independent observation authorization threshold.
        for(std::size_t j=0;j<result.size();++j)
            result[j]=static_cast<double>(2.L*std::cos(tau*terminal_probe_nominal_hz.back()*j/rate)/taps);
    }
    return result;
}

std::vector<float> capture(const Emission& input,std::span<const double> response,bool live) {
    std::vector<float> result(input.signal.size()+physical_delay);
    std::uint32_t seed=8230;
    for(std::size_t i=0;i<input.signal.size();++i) {
        double sample=0.;
        for(std::size_t j=0;j<std::min(i+1,response.size());++j)
            sample+=response[j]*(input.signal[i-j]+(live?input.guard[i-j]:0.F));
        seed=1664525U*seed+1013904223U;
        result[i+physical_delay]=static_cast<float>(sample+noise_peak*(seed/2147483648.L-1.L));
    }
    return result;
}

long double independent_peak(const Emission& input,std::span<const double> response,
    TerminalNoiseMatcher& matcher,std::uint32_t rate) {
    const auto halo=matcher.fsk_filter_padding();
    std::vector<float> impulse(4*halo+1),kernel(2*halo+1),leakage(symbol_tick(rate,5));
    impulse[2*halo]=1.F;
    check(matcher.filter_fsk(impulse,kernel),"Cannot calibrate the actual native finite filter");
    const std::span<const float> raw=input.broadband;
    check(matcher.filter_fsk(raw.subspan(symbol_tick(rate,start_symbol+1),leakage.size()+2*halo),leakage),
        "Cannot bound every rational phase of the emitted broadband marker");
    long double sum_h=0.L,sum_q=0.L,max_leakage=0.L;
    for(auto tap:response)sum_h+=std::abs(tap);
    for(auto tap:kernel)sum_q+=std::abs(static_cast<long double>(tap))+6.e-8L;
    for(auto value:leakage)max_leakage=std::max(max_leakage,std::abs(static_cast<long double>(value))+2.e-6L);
    return noise_peak*sum_q+sum_h*max_leakage+5.e-6L;
}

TerminalToneObservation observe(std::span<const float> raw,std::uint32_t rate,TerminalNoiseMatcher& matcher,
    unsigned last_slot,int center,long double error,unsigned run=2) {
    const auto halo=matcher.fsk_filter_padding();
    const auto first_slot=last_slot+1-run;
    const auto before=static_cast<std::int64_t>(symbol_tick(rate,first_slot))+center;
    const auto second=static_cast<std::int64_t>(symbol_tick(rate,first_slot+1))+center;
    const auto past=static_cast<std::int64_t>(symbol_tick(rate,last_slot+1))+center;
    const auto ticks=symbol_tick(rate,1)-2;
    const auto window=steady_tone_run_window({static_cast<std::uint64_t>(before+4),
        static_cast<std::uint64_t>(second+4),static_cast<std::uint64_t>(past-4),ticks},halo);
    check(window.has_value(),"Physical dense doublet lost its complete native aperture");
    check(window->first>=static_cast<std::uint64_t>(second+4)+halo,"A discarded symbol precedes the aperture");
    std::vector<float> filtered(window->past_last-window->first);
    check(matcher.filter_fsk(raw.subspan(window->first-halo,filtered.size()+2*halo),filtered),
        "Doublet lost actual filter support");
    std::vector<TerminalToneBasisRow> basis(filtered.size());
    check(prepare_terminal_tone_basis(basis,window->first,rate,TerminalToneGrid{}),
        "Cannot prepare the native tone projection grid");
    const auto seen=project_terminal_tone_basis(filtered,basis,
        error*std::sqrt(static_cast<long double>(filtered.size())));
    check(seen.has_value(),"Certified current same-band projection rejected a physical doublet");
    return *seen;
}

void exercise(std::uint32_t rate,bool selective) {
    TerminalNoiseMatcher matcher(rate);
    const auto emission=transmit(rate);
    const auto law=response_law(rate,selective);
    const auto error=independent_peak(emission,law,matcher,rate);
    const auto ended=capture(emission,law,false),continuing=capture(emission,law,true);
    const auto plus=observe(ended,rate,matcher,start_symbol+1,0,error);
    const auto minus=observe(ended,rate,matcher,start_symbol+3,0,error);
    const auto response=fit_terminal_probe(plus,minus,probe,0.L);
    check(response&&response->sign_consistent,"Actual opposite probe doublets were not recognized");
    check(response->magnitude_lower.back()>.5L,"Same physical band lost its current usable carrier");
    if(selective)check(std::ranges::count(response->magnitude_lower,0.L)==3,
        "Selective response invented three additional usable carriers");
    const auto no_signature=fit_terminal_probe(plus,plus,probe,0.L);
    check(no_signature&&!no_signature->sign_consistent,"Equal-sign observation can impersonate the signed pair");
    const auto broadband_visible=[&](unsigned symbol) {
        const auto center=symbol_tick(rate,symbol)+physical_delay;
        const auto halo=matcher.support_padding();
        const auto width=matcher.template_samples()+2*halo+4;
        return matcher.match(std::span(ended).subspan(center-halo-2,width),halo,halo+4);
    };
    const bool paired_broadband=broadband_visible(start_symbol+7)&&broadband_visible(start_symbol+12);
    if(!selective)check(paired_broadband,"Same-band addendum obscured the existing broadband terminal");
    long double minimum_guard_tone=std::numeric_limits<long double>::infinity();
    for(int center=-2;center<=2;++center) {
        for(unsigned t=0;t<guard_triple_last.size();++t) {
            const auto symbol=guard_triple_last[t];
            check(public_word[symbol-2]==t&&public_word[symbol-1]==t&&public_word[symbol]==t,
                "Public continuing guard lost a three-slot tone run");
            const auto absent=observe(ended,rate,matcher,first_guard+symbol,center,error,3);
            const auto live=observe(continuing,rate,matcher,first_guard+symbol,center,error,3);
            const auto uncertainty=absent.coefficient_l2_radius+live.coefficient_l2_radius;
            for(unsigned other=0;other<guard_triple_last.size();++other) {
                const auto difference=std::abs(live.amplitude[other]-absent.amplitude[other]);
                if(other!=t)check(difference<=uncertainty,"Continuing guard leaked into another pure tone");
                else if(!selective||t==guard_triple_last.size()-1) {
                    check(difference>4.L*uncertainty,"Observable continuing guard tone vanished in a pure run");
                    minimum_guard_tone=std::min(minimum_guard_tone,difference);
                }
            }
        }
    }
    std::cout<<"rate="<<rate<<" selective="<<selective<<" first_current_carrier_lower="<<response->magnitude_lower.back()
             <<" independent_radius="<<response->transfer_l2_radius<<" minimum_pure_guard_tone="<<minimum_guard_tone
             <<" paired_broadband="<<paired_broadband<<'\n';
}

void sustained_code(std::uint32_t rate,unsigned tone_count) {
    const auto group=public_word.size()+data_per_group;
    for(unsigned run=0;run<4;++run) {
        for(auto slot:{data_per_group+guard_triple_last[0],data_per_group+guard_triple_last[3]}) {
            const auto ordinal=run*group+slot;
            const auto symbol=start_symbol+ordinal;
            const auto first=symbol_tick(rate,symbol);
            constexpr unsigned offset=37;
            const auto seconds=static_cast<long double>(first+offset)/rate-symbol_period*start_symbol;
            const auto expected=expected_carriers(seconds,tone_count)*(run%2?-1:1)*terminal_probe_gain(tone_count);
            const auto sample=terminal_probe_sample(rate,symbol,ordinal,offset,tone_count);
            check(std::abs(sample.real()-expected)<1.e-10,
                "Sustained terminal sign lost a public guard aperture");
            if(tone_count==2)check(std::abs(sample)+terminal_probe_broadband_gain<=.99+1.e-13,
                "Binary signed terminal exceeded its bounded analytic crest");
        }
    }
}

void transmitter_code(std::uint32_t rate,unsigned tone_count) {
    namespace fast=datapump::fast;
    auto profile=fast::profile(fast::Channel::acoustic_short);
    fast::apply_fsk_mode(profile,tone_count==2?"2-62.5spacing_31.25rate-FSK":"4-31.25spacing_31.25rate-FSK");
    profile.sample_rate=rate;
    const Schedule schedule(profile);
    const auto terminal_start=schedule.startup_symbols()+schedule.interval_symbols()+public_word.size()+
        active_terminal_calibration_symbols(tone_count);
    bool emitted=false;
    Transmitter tx(profile,[&](std::span<std::uint8_t> bits) {
        if(emitted)return false;
        emitted=true;
        std::ranges::fill(bits,0);
        return true;
    });
    const auto marker=terminal_noise_template(rate);
    const auto group=public_word.size()+data_per_group;
    // Exercise both sides of each mode's actual sustained transition,
    // and compare independent canonical PCM with the terminal renderer.
    const auto transition=tone_count==4?data_per_group+quaternary_terminal_transition_slot:group;
    check(terminal_probe_sign(transition-1,tone_count)==1&&
          terminal_probe_sign(transition,tone_count)==-1&&
          terminal_probe_sign(transition+group-1,tone_count)==-1&&
          terminal_probe_sign(transition+group,tone_count)==1,
          "The sustained terminal sign must switch at the published slot");
    const std::array relative{std::size_t{0},std::size_t{1},std::size_t{2},std::size_t{3},
                              transition-1,transition,transition+group-1,transition+group};
    constexpr std::uint64_t offset=53;
    std::array<float,4096> pcm{};
    std::uint64_t first=0;
    std::size_t checked=0;
    while(checked<relative.size()) {
        const auto count=tx.read(pcm);
        check(count>0,"Canonical transmitter ended before both terminal signs");
        for(auto ordinal:relative) {
            const auto k=terminal_start+ordinal;
            const auto tick=symbol_tick(rate,k)+offset;
            if(tick<first||tick>=first+count)continue;
            const auto expected=profile.amplitude*(terminal_probe_broadband_gain*marker[offset].real()+
                terminal_probe_sample(rate,k,ordinal,offset,tone_count).real());
            check(std::abs(pcm[tick-first]-expected)<1.e-6,"Canonical transmitter lost the relative terminal sign code");
            ++checked;
        }
        first+=count;
    }
}

void late_signature_completion(unsigned tone_count,unsigned echo_samples=0) {
    constexpr unsigned rate=48000,first=15;
    constexpr std::uint64_t delay=2;
    const auto terminal=symbol_tick(rate,first)+delay;
    const auto end=symbol_tick(rate,first+active_terminal_symbol_count);
    const auto marker=terminal_noise_template(rate);
    for(const unsigned occupancy:{0U,1U,2U,3U,4U,5U,6U}) {
        const bool impostor=occupancy==4||occupancy==5;
        const bool gap=occupancy==6;
        std::vector<float> pcm(end+symbol_tick(rate,3)+echo_samples);
        for(unsigned k=first;k<first+active_terminal_symbol_count;++k) {
            const auto start=symbol_tick(rate,k),past=symbol_tick(rate,k+1);
            const auto relative=k-first;
            for(auto tick=start;tick<past;++tick) {
                const auto offset=tick-start;
                const auto legacy=terminal_probe_broadband_gain*marker[offset].real();
                auto witness=terminal_probe_sample(rate,k,relative,offset,tone_count).real();
                // Deliberately suppress the first sign reversal in the
                // positive case. The ongoing broadband is left intact.
                if(relative<terminal_probe_coded_symbols)witness*=terminal_probe_sign(relative,tone_count);
                if(impostor) {
                    // This rotating line flips at the sustained group's
                    // cadence but fails the displaced mandatory holdouts.
                    const auto polarity=occupancy==4?1.L:-1.L;
                    const auto nominal=tone_count==2?binary_tones[1]:terminal_probe_nominal_hz[1];
                    const auto hertz=nominal+polarity*.5L/(active_group_symbols*symbol_period);
                    witness=.3*std::cos(tau*hertz*tick/rate);
                }
                long double value=power*(legacy+witness);
                if(relative>=data_per_group) {
                    const auto physical=relative-data_per_group;
                    const auto group=physical/active_group_symbols;
                    const auto position=physical%active_group_symbols;
                    if(group<2&&!gap&&(occupancy&(1U<<group))) {
                        const auto label=position<public_word.size()?public_word[position]:(position%4);
                        const auto nominal=tone_count==2?binary_tones[label>>1]:terminal_probe_nominal_hz[label];
                        const auto since_symbol=(static_cast<long double>(tick)/rate-k*symbol_period);
                        const auto phase=tone_count==4?k%2*std::numbers::pi_v<long double>:0.L;
                        value+=power*std::cos(tau*nominal*since_symbol+phase);
                    }
                }
                if(!gap) {
                    pcm[tick+delay]+=static_cast<float>(value);
                    if(echo_samples)pcm[tick+delay+echo_samples]+=static_cast<float>(.22L*value);
                }
            }
        }
        const auto path_l1=echo_samples?std::optional<long double>(1.22L):std::nullopt;
        SameBandTerminal tracker({rate,power,symbol_samples_ceil(rate),0.L,0.,0.,.001L,0.L,path_l1,tone_count});
        const auto initial_pair=symbol_tick(rate,first+data_per_group+2*active_group_symbols+2);
        const auto observed=occupancy>0&&!impostor&&!gap?std::span(pcm).first(initial_pair):std::span(pcm);
        const StreamTerminal frame{64,{}, {terminal-3,terminal+3},65,{0,observed}};
        const auto result=tracker.observe(frame);
        if(impostor)check(!result.completion_tick&&result.credited_ticks==0,
            "A coherent cadence impostor and broadband marker gained terminal credit");
        else if(gap)check(!result.completion_tick&&result.credited_ticks==0,
            "A quiet gap earned physical completion credit");
        else if(occupancy)check(!result.completion_tick&&result.credited_ticks==0,
            "A legal occupied group earned physical completion credit");
        else {
            check(result.completion_tick&&result.credited_ticks>=6*rate&&result.minimum_margin>4.L,
                "Later sustained signs could not establish completion after losing the initial code");
            std::cout<<"tones="<<tone_count<<" echo_samples="<<echo_samples<<" observed_ticks="<<result.credited_ticks
                <<" terminal_multiple="<<result.minimum_margin<<'\n';
        }
    }
}
}

int main() try {
    for(auto rate:{44100U,48000U}) {
        for(auto tone_count:{2U,4U}) {
            sustained_code(rate,tone_count);
            transmitter_code(rate,tone_count);
        }
        for(auto selective:{false,true})exercise(rate,selective);
    }
    const double inf=std::numeric_limits<double>::infinity();
    const std::array<float,7> too_short{};
    const std::array<float,1536> dark{};
    std::array<TerminalToneBasisRow,dark.size()> basis;
    check(prepare_terminal_tone_basis(basis,0,48000,TerminalToneGrid{}),"Cannot prepare the dark tone projection grid");
    check(!project_terminal_tone_basis(too_short,std::span(basis).first(too_short.size()),0.L),
        "Incomplete tone projection was accepted");
    check(!project_terminal_tone_basis(dark,basis,inf),"Unbounded noise was accepted");
    const auto empty=project_terminal_tone_basis(dark,basis,0.L);
    check(empty.has_value(),"Finite dark observation did not project");
    const auto unavailable=fit_terminal_probe(*empty,*empty,probe,0.L);
    check(unavailable&&std::ranges::count(unavailable->magnitude_lower,0.L)==4,
        "A physically unobservable carrier acquired a positive magnitude lower bound");
    late_signature_completion(4);
    late_signature_completion(2);
    late_signature_completion(2,1488);
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
