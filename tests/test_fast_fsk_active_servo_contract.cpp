#include "fast_test_fsk_waveform.hpp"
#include "fast/fsk_active_servo.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_transmitter.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <numbers>
#include <utility>
#include <vector>

using namespace datapump;
using namespace datapump::fast;
using namespace datapump::fast::fsk::active;

namespace {

void check(bool condition,const char* message) {
    if(!condition)throw Error(message);
}

void pilot_servo(unsigned delay_ticks,unsigned tone_count=4) {
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,tone_count==2?"2-62.5spacing_31.25rate-FSK":"4-31.25spacing_31.25rate-FSK");
    p.sample_rate=48000;
    const auto bits_per_group=maximum_data_symbols*(tone_count==2?1:2);
    std::array<std::uint8_t,physical_interval_bits> bits{};
    unsigned seed=667;
    for(auto& bit:bits) {
        seed=seed*1664525u+1013904223u;
        bit=(seed>>27)&1u;
    }
    const auto waveform=fast_test::fsk_waveform_fixture();
    const auto context=detail::transmit_waveform(p,waveform);
    const auto data_context=context.with_nonce(*waveform.nonce);
    bool once=false;
    fsk::Transmitter tx(p,[&](std::span<std::uint8_t> next) {
        if(std::exchange(once,true))return false;
        std::ranges::copy(bits,next.begin());
        return true;
    },{},context);

    constexpr auto word_ticks=public_slots*data_samples_per_symbol;
    const auto slot_samples=fsk::symbol_samples_floor(p.sample_rate);
    const fsk::Schedule schedule(p);
    const auto start=schedule.startup_symbols()*slot_samples;
    const auto raw_group=group_ticks*p.sample_rate/acquisition_analysis_rate;
    std::vector<float> source(start+3*raw_group);
    auto supplied=std::span(source);
    while(!supplied.empty()) {
        const auto used=tx.read(supplied.first(std::min(supplied.size(),std::size_t{2017})));
        check(used!=0,"Early waveform input ended during active test");
        supplied=supplied.subspan(used);
    }
    // Capture starts at an unrelated native tick. A dense, strong late
    // path approaches the declared support and has no delay-grid alignment.
    constexpr unsigned lead=4729;
    const auto first_public_sample=lead+(schedule.initial_settling_symbols()+schedule.preamble_symbols())*slot_samples;
    const auto direct=static_cast<long double>(first_public_sample)*acquisition_analysis_rate/p.sample_rate;
    const auto max_delay=delay_ticks*p.sample_rate/acquisition_analysis_rate;
    std::vector<float> input(source.size()+lead);
    const auto make_path=[&](std::size_t i,std::size_t delay,double gain) {
        if(i>=lead+delay)input[i]+=static_cast<float>(gain*source[i-lead-delay]);
    };
    for(std::size_t i=0;i<input.size();++i) {
        make_path(i,0,.62);
        make_path(i,max_delay-5,.71);
        for(unsigned k=1;k<=11;++k) {
            const auto delay=k*max_delay/12+3;
            const auto gain=.016*std::sin(.43*k);
            make_path(i,delay,gain);
        }
    }

    std::optional<detail::FskTimingInterval> initial;
    PilotServo detector(tone_count);
    // The direct path onset is deliberately absent from the receiver
    // inputs. Assign the full proposal only after observing the independent
    // public word; the coarse opening alone cannot establish the epoch.
    PositiveFskAcquisition scanner({p.sample_rate,delay_ticks*.5,0.,0.,tone_count},
        [&](const AcquisitionCandidate& candidate) {
            const detail::FskTimingInterval current{static_cast<long double>(candidate.public_first_min),
                static_cast<long double>(candidate.public_first_max),0};
            const detail::FskTimingInterval following{current.lo+group_ticks,current.hi+group_ticks,group_ticks};
            const auto grid=causal_grid(current,following,delay_ticks);
            if(!grid)return false;
            const AnalysisSupport candidate_word{candidate.first_support_tick,candidate.support};
            const auto word=fsk::active_pilot_word(context,0,tone_count);
            const auto confirmed=tone_count==2?detector.observed_word(candidate_word,*grid,word):
                detector.positive_word(candidate_word,*grid,2.e-5,word);
            if(!confirmed)return false;
            initial=current;
            return true;
        },[&]{return std::vector{context};});
    std::size_t consumed=0;
    while(consumed<input.size()&&!scanner.acquired()) {
        const auto count=std::min(input.size()-consumed,std::size_t{1231});
        consumed+=scanner.consume(std::span(input).subspan(consumed,count));
    }
    check(initial.has_value()&&scanner.acquired(),"A continuous preamble plus active pilots did not nominate timing");
    check(initial->lo<=direct&&initial->hi>=direct,"Positive words excluded the exact direct-path epoch");
    const auto handoff=*scanner.retained_support();
    std::vector<Sample> samples(handoff.samples.begin(),handoff.samples.end());
    const auto accept=[&](std::uint64_t tick,Sample value) {
        check(tick==handoff.first_tick+samples.size(),"Positive holdover lost an input-analysis tick");
        samples.push_back(value);
        return true;
    };
    while(consumed<input.size()) {
        const auto count=std::min(input.size()-consumed,std::size_t{1309});
        consumed+=scanner.consume_tracking(std::span(input).subspan(consumed,count),accept);
    }

    TimingServo epoch(0.);
    check(epoch.observe(*initial),"Positive timing proposal could not seed the test servo");
    const auto view=AnalysisSupport{handoff.first_tick,samples};
    unsigned certified=0;
    double minimum=std::numeric_limits<double>::infinity();
    for(unsigned n=0;n<2;++n) {
        const auto source_first_group=fsk::active_training_groups+schedule.nonce_groups();
        const auto group=source_first_group+n;
        const auto word=fsk::active_pilot_word(n==0?context:data_context,group,tone_count);
        const auto next=fsk::active_pilot_word(data_context,group+1,tone_count);
        const auto transmitted=[&](unsigned b) {
            const auto width=tone_bits(tone_count);
            const auto mask=data_context.label(detail::WaveformDomain::data,0,n*maximum_data_symbols+b/width,width);
            const auto value=bits[n*bits_per_group+b]^((mask>>(width-1-b%width))&1U);
            return value?1:-1;
        };
        const auto current=*epoch.predict(group*group_ticks);
        const auto following=*epoch.predict((group+1)*group_ticks);
        const auto grid=causal_grid(current,following,delay_ticks);
        check(grid.has_value(),"Complete positive interval did not fit the causal observation grid");
        // Integer PCM analysis shift so the entire stationary echo fits the
        // additive bank exactly. These deliberately conservative allowances
        // cover float oscillator, PCM convolution, and mixer arithmetic.
        const auto result=detector.score(view,*grid,{2.e-5,2.e-5,0.},{},word,next);
        check(result.leading_word_consistent&&result.following_word_consistent,"Long echo rejected positive pilot word");
        for(unsigned b=0;b<result.data.bit_count;++b) {
            if(!result.data.bits[b])continue;
            const auto expected=transmitted(b);
            check(result.data.bits[b]==expected,"Positive servo accepted an incorrect DATA sign");
            minimum=std::min(minimum,result.data.relative_margin_lower[b]);
            ++certified;
        }
        auto displaced=samples;
        const auto body=grid->first_tick-handoff.first_tick+word_ticks;
        for(unsigned slot=0;slot<maximum_data_symbols+grid->memory;++slot) {
            const auto gain=std::polar(.51+.042*slot,.53*slot);
            for(unsigned chip=0;chip<data_samples_per_symbol;++chip)
                displaced[body+slot*data_samples_per_symbol+chip]*=gain;
        }
        const auto local=detector.score({handoff.first_tick,displaced},*grid,
            {2.e-5,2.e-5,0.,DataEvidencePolicy::local_complex_gain},{},word,next);
        check(local.data.bit_count==bits_per_group,"Local gain had no admissible DATA observation");
        unsigned local_bits=0;
        for(unsigned b=0;b<local.data.bit_count;++b) {
            if(!local.data.bits[b])continue;
            const auto expected=transmitted(b);
            check(local.data.bits[b]==expected&&local.data.relative_margin_lower[b]>4.,
                "Local gain accepted an incorrect or under-margined DATA sign");
            ++local_bits;
        }
        check(local_bits==bits_per_group,"Local gain caused avoidable DATA erasures");
        auto damaged=samples;
        for(std::uint64_t j=0;j<group_ticks+word_ticks;++j)
            damaged[grid->first_tick-handoff.first_tick+j]+=.75*std::polar(1.,.181*j);
        const auto refused=detector.score({handoff.first_tick,damaged},*grid,{2.e-5,2.e-5,0.},{},word,next);
        check(refused.data.bit_count==0,"An incompatible active signal was scored as a DATA block");
    }
    check(certified==2*bits_per_group&&minimum>4.,"Dense echo lacks four-times whole-observation margin");
    std::cout<<"tones="<<tone_count<<" delay_ms="<<delay_ticks*.5
        <<" proposals="<<scanner.proposals_tested()<<" certified_bits="<<certified
        <<" absolute_margin_multiple="<<minimum<<"\n";
}

void projected_binary_rejects_unidentified_input() {
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,fsk_modes()[1].id);
    const auto context=detail::transmit_waveform(p,fast_test::fsk_waveform_fixture());
    const auto word=fsk::active_pilot_word(context,0,2);
    PilotServo detector(2);
    constexpr auto chips=public_slots*data_samples_per_symbol;
    constexpr CausalGrid grid{0,3};
    std::array<Sample,chips> signal{};
    check(!detector.observed_word({0,signal},grid,word),"Silence positively identified a binary pilot");
    for(const auto frequency:{-31.25,31.25,-28.4}) {
        for(unsigned n=0;n<chips;++n)
            signal[n]=std::polar(.4,frequency*n*2.*std::numbers::pi/acquisition_analysis_rate);
        check(!detector.observed_word({0,signal},grid,word),"A steady carrier positively identified a binary pilot");
    }
}

}

int main() try {
    pilot_servo(18);
    pilot_servo(56);
    pilot_servo(56,2);
    projected_binary_rejects_unidentified_input();
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
