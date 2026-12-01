#include "datapump/fast/preset.hpp"
#include "fast/fsk_active_acquisition.hpp"
#include "fast/fsk_active_servo.hpp"
#include "fast/fsk_active_stream.hpp"
#include "fast/fsk_active_word.hpp"
#include "fast/fsk_schedule.hpp"
#include "fast/fsk_transmitter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <vector>

using namespace datapump;
using namespace datapump::fast;
using namespace datapump::fast::fsk::active;

namespace {

constexpr double tau=2*std::numbers::pi;
constexpr unsigned slot=fsk::symbol_samples_rounded(acquisition_analysis_rate);
constexpr auto startup=fsk::active_settling_symbols+fsk::Schedule::preamble_symbols();
constexpr auto group_symbols=public_word.size()+fsk::data_per_group;
constexpr std::array<double,4> tone_offsets{-46.875,-15.625,15.625,46.875};

void check(bool value,const char* message) {
    if(!value)throw Error(message);
}

std::vector<float> startup_pcm(std::uint32_t rate,std::size_t additional=0,unsigned tone_count=4) {
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,tone_count==2?"2-62.5spacing_31.25rate-FSK":"4-31.25spacing_31.25rate-FSK");
    p.sample_rate=rate;
    unsigned intervals=0;
    fsk::Transmitter tx(p,[&](std::span<std::uint8_t> next) {
        if(intervals++)return false;
        std::ranges::fill(next,0);
        return true;
    });
    std::vector<float> pcm(fsk::symbol_tick(rate,startup+public_word.size()+6+additional));
    check(tx.read(pcm)==pcm.size(),"The canonical transmitter omitted the active startup fixture");
    return pcm;
}

// This fixture hook checks independent positive samples from the recurring
// word. It never receives an expected origin from the channel generator.
bool sampled_public_word(const AcquisitionCandidate& candidate,unsigned tone_count=4) {
    constexpr auto length=3*slot/4;
    constexpr auto inset=(slot-length)/2;
    const auto tones=public_word_for(tone_count);
    const auto expected=[&](std::uint64_t at,unsigned symbol,double frequency) {
        const auto index=at-candidate.first_support_tick+symbol*slot+inset;
        if(index>candidate.support.size()||candidate.support.size()-index<length)
            return std::array<double,3>{};
        const auto samples=candidate.support.subspan(index,length);
        std::array<double,4> powers{};
        for(unsigned tone=0;tone<tone_count;++tone) {
            const auto offset=tone_count==2?(tone==0?-31.25:31.25):tone_offsets[tone];
            const auto step=std::polar(1.,-tau*(offset+frequency)/acquisition_analysis_rate);
            std::complex<double> rotation=1.,signal=0.;
            for(auto sample:samples) {signal+=sample*rotation;rotation*=step;}
            powers[tone]=std::norm(signal)/length;
        }
        auto raw=0.;
        for(auto sample:samples)raw+=std::norm(sample);
        return std::array{powers[tones[symbol]],*std::ranges::max_element(powers),raw};
    };
    constexpr unsigned held_out=3;
    double best=0.;
    std::uint64_t basis=0;
    const auto shift=candidate.suggested_carrier_hz;
    for(auto basis_tick=candidate.public_first_min;basis_tick<=candidate.public_first_max;++basis_tick) {
        double wanted=0.,strongest=0.,power=0.;
        for(unsigned symbol=0;symbol<public_word.size()-held_out;++symbol) {
            const auto values=expected(basis_tick,symbol,shift);
            wanted+=values[0];
            strongest+=values[1];
            power+=values[2];
        }
        if(!(strongest>0.&&power>0.)||wanted<.65*strongest||wanted<.1*power)continue;
        const auto quality=(wanted/strongest)*(wanted/power);
        if(quality>best) {best=quality;basis=basis_tick;}
    }
    if(!(best>0.))return false;
    unsigned resolved=0;
    double wanted=0.,power=0.;
    for(unsigned sym=public_word.size()-held_out;sym<public_word.size();++sym) {
        const auto values=expected(basis,sym,shift);
        resolved+=values[0]>=.86*values[1];
        wanted+=values[0];
        power+=values[2];
    }
    return resolved>=2&&power>0.&&wanted>.1*power;
}

double interpolated(std::span<const float> pcm,double at) {
    if(at<0.||at>=pcm.size()-1)return 0.;
    const auto where=static_cast<std::size_t>(at);
    return std::lerp(double(pcm[where]),double(pcm[where+1]),at-where);
}

void receive_start(std::uint32_t wire_rate,std::uint32_t capture_rate,double lead_seconds,double skip_seconds,
        double ppm,double sigma,double delay_ms,double echo_gain,bool hold_first_boundary=false,unsigned tone_count=4) {
    const auto tx=startup_pcm(wire_rate,0,tone_count);
    const auto lead=std::llround(lead_seconds*capture_rate);
    const auto rate_ratio=1+ppm*1.e-6;
    const auto wire_per_capture=wire_rate*rate_ratio/capture_rate;
    const auto source_skip=skip_seconds*wire_rate;
    const auto total=lead+std::llround((tx.size()-source_skip)/wire_per_capture);
    std::vector<float> pcm(total);
    std::mt19937 random(112657);
    std::normal_distribution<float> white(0.F,static_cast<float>(sigma*std::sqrt(capture_rate/48000.)));
    for(std::size_t i=0;i<pcm.size();++i) {
        const auto tick=(static_cast<double>(i)-lead)*wire_per_capture+source_skip;
        const auto signal=i<static_cast<std::size_t>(lead)?
            .32*std::cos(tau*4030.*i/capture_rate):
            .9*(interpolated(tx,tick)+echo_gain*interpolated(tx,tick-delay_ms*.001*wire_rate));
        pcm[i]=static_cast<float>(signal+white(random));
    }
    std::uint64_t lower=0,upper=0;
    unsigned proposals=0;
    PositiveFskAcquisition rx({capture_rate,24.,.5,100.,tone_count},[&](const auto& observed) {
        ++proposals;
        check(observed.first_support_tick<=observed.public_first_min&&
            observed.support.size()>=public_word.size()*slot&&
            observed.public_first_min<observed.hint_public_tick&&
            observed.hint_public_tick<observed.public_first_max,
            "Positive acquisition did not retain its bounded observed candidate family");
        if(!sampled_public_word(observed,tone_count))return false;
        lower=observed.public_first_min;
        upper=observed.public_first_max;
        return true;
    });
    std::stop_source cancel;
    cancel.request_stop();
    check(!rx.consume(pcm,cancel.get_token())&&!rx.raw_samples_consumed()&&!rx.retained_support(),
        "Stopped startup consumed input or created an epoch");
    std::size_t received=0;
    while(received<pcm.size()&&!rx.acquired()) {
        const auto extent=std::min<std::size_t>(pcm.size()-received,hold_first_boundary?793U:403U);
        const auto n=rx.consume(std::span(pcm).subspan(received,extent));
        check(n==extent||rx.acquired(),"Active FSK stopped before positive verification");
        received+=n;
    }
    check(rx.acquired()&&proposals&&rx.raw_samples_consumed()==received&&received<pcm.size()&&
        !rx.consume(std::span(pcm).subspan(received)),"Active FSK did not preserve the unused input after acquisition");
    const auto truth=(lead/double(capture_rate)+(startup*fsk::symbol_period-skip_seconds)/rate_ratio)*
        acquisition_analysis_rate;
    check(lower<=truth&&truth<=upper,"Acoustic fixture's true start was outside the proposed family");
    check(rx.baseband_count()>=truth+public_word.size()*slot/rate_ratio&&
        rx.baseband_count()-truth<public_word.size()*slot+2*slot,
        "Active FSK emitted before the complete following word or used a capture-relative startup wait");

    const auto handoff=rx.retained_support();
    const auto first_continuation=rx.baseband_count();
    check(handoff&&handoff->first_tick+handoff->samples.size()==first_continuation,
        "Positive handoff lost already observed analysis samples");
    std::vector<std::complex<double>> reference;
    FskAnalysisStream uninterrupted(capture_rate);
    check(uninterrupted.consume(pcm,[&](auto tick,auto value) {
        check(tick==reference.size(),"Uninterrupted converter skipped an analysis tick");
        reference.push_back(value);
        return true;
    })==pcm.size(),"Uninterrupted converter did not consume all input");
    check(std::ranges::equal(handoff->samples,std::span(reference).subspan(handoff->first_tick,handoff->samples.size())),
        "Retained handoff samples differ from uninterrupted capture");
    auto next_tick=first_continuation;
    const FskAnalysisStream::Observe first_observer=[&](auto tick,auto value) {
        check(tick==next_tick++&&tick<reference.size()&&value==reference[tick],
            "Tracking converter changed phase or skipped an analysis tick");
        return next_tick!=first_continuation+13;
    };
    check(!rx.consume_tracking(std::span(pcm).subspan(received),first_observer,cancel.get_token())&&
          next_tick==first_continuation,
          "Stopped tracking consumed input or generated an analysis sample");
    received+=rx.consume_tracking(std::span(pcm).subspan(received),first_observer);
    check(next_tick==first_continuation+13&&received<pcm.size(),
        "Tracking consumer failed to report its precise pause");
    check(rx.consume_tracking(std::span(pcm).subspan(received),[&](auto tick,auto value) {
        check(tick==next_tick++&&tick<reference.size()&&value==reference[tick],
            "Converter restart changed phase or skipped an analysis tick");
        return true;
    })==pcm.size()-received&&rx.raw_samples_consumed()==pcm.size()&&
        next_tick==reference.size()&&rx.baseband_count()==reference.size(),
        "Tracking handoff did not preserve uninterrupted capture extent");
    check(rx.retained_support()->samples.data()==handoff->samples.data()&&
          rx.retained_support()->samples.size()==handoff->samples.size(),
          "Tracking invalidated the retained startup support");
}

void reject_nonwords(unsigned tone_count=4) {
    constexpr unsigned rate=48000;
    std::array<float,8191> samples;
    std::mt19937 random(22981);
    std::normal_distribution<float> white(0,.30F);
    for(bool tone:{false,true}) {
        unsigned proposals=0;
        PositiveFskAcquisition rx({rate,24.,.5,100.,tone_count},[&](const auto&) {++proposals;return false;});
        unsigned count=0;
        while(count<8U*rate) {
            const auto n=std::min<std::size_t>(samples.size(),8U*rate-count);
            const auto frequency=tone_count==2?4031.25:4030.;
            for(unsigned i=0;i<n;++i)
                samples[i]=white(random)+(tone?.32F*std::cos(tau*frequency*(count+i)/rate):0.F);
            check(rx.consume(std::span(samples).first(n))==n,"Nonword capture stopped");
            count+=n;
        }
        check(!rx.acquired()&&proposals==0,"A noise or tone capture masqueraded as the patterned positive startup");
    }
}

void opening_distance(std::size_t mode,unsigned required) {
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,fsk_modes()[mode].id);
    const fsk::Schedule schedule(p);
    constexpr auto count=static_cast<int>(fsk::Schedule::preamble_symbols());
    const auto tone=[&](int symbol) {
        if(symbol<0)return schedule.settling_position(schedule.initial_settling_symbols()-1).tone;
        if(symbol<count)return schedule.preamble_position(static_cast<std::size_t>(symbol)).tone;
        return schedule.training_position(static_cast<std::size_t>(symbol-count)).tone;
    };
    unsigned minimum=count;
    for(int shift=1-count;shift<count;++shift) {
        if(shift==0)continue;
        unsigned difference=0;
        for(int i=0;i<count;++i)difference+=tone(i)!=tone(i+shift);
        minimum=std::min(minimum,difference);
    }
    check(minimum>=required,"FSK opening has an ambiguous shifted overlap with the public startup");
}

void binary_opening_with_echo(std::uint32_t capture_rate,double ppm,bool added_noise) {
    constexpr unsigned wire_rate=48000;
    constexpr std::uint64_t lead=19213;
    constexpr double gain=.9, echo_delay=.030*wire_rate, echo_gain=.22;
    constexpr double clock=500./(1.-500.*.5e-6);
    const auto tx=startup_pcm(wire_rate,0,2);
    const auto rate_ratio=1.+ppm*1.e-6;
    const auto wire_per_capture=rate_ratio*wire_rate/capture_rate;
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,"2-62.5spacing_31.25rate-FSK");
    const auto bandwidth=expected_snr_reference_band(p.channel).bandwidth_hz();
    const auto sigma=gain*p.amplitude*std::sqrt(capture_rate/(4.*bandwidth));
    std::mt19937 random(ppm<0.?58391U:194678U);
    std::normal_distribution<float> white(0.F,static_cast<float>(sigma));
    std::vector<float> pcm(lead+static_cast<std::size_t>(tx.size()/wire_per_capture));
    for(std::size_t i=0;i<pcm.size();++i) {
        const auto tick=(static_cast<double>(i)-lead)*wire_per_capture;
        pcm[i]=static_cast<float>(gain*(interpolated(tx,tick)+echo_gain*interpolated(tx,tick-echo_delay)))+
            (added_noise?white(random):0.F);
    }
    const auto truth=acquisition_analysis_rate*(lead/double(capture_rate)+startup*fsk::symbol_period/rate_ratio);
    PilotServo servo(2);
    bool verified=false;
    PositiveFskAcquisition acquisition({capture_rate,32.,4000.*clock*1.e-6,clock,2},[&](const auto& candidate) {
        const auto extent=candidate.public_first_max-candidate.public_first_min+slot;
        const auto memory=static_cast<unsigned>((extent+slot-1)/slot);
        const auto frequency=candidate.startup_carrier?candidate.startup_carrier->carrier_hz:candidate.suggested_carrier_hz;
        std::vector<Sample> derotated;
        derotated.reserve(candidate.support.size());
        for(std::size_t i=0;i<candidate.support.size();++i)
            derotated.push_back(ActiveFskStream::derotate(candidate.support[i],candidate.first_support_tick+i,frequency));
        const auto accepted=servo.observed_word({candidate.first_support_tick,derotated},{candidate.public_first_min,memory});
        if(accepted) {
            check(candidate.public_first_min<=truth&&truth<=candidate.public_first_max,
                "Projected binary opening verified a clock that excludes the physical start");
            check(std::abs(frequency-4000.*ppm*1.e-6)<.045,
                "Projected binary opening did not retain its observed carrier estimate");
            verified=true;
        }
        return accepted;
    });
    for(std::size_t consumed=0;consumed<pcm.size()&&!acquisition.acquired();)
        consumed+=acquisition.consume(std::span(pcm).subspan(consumed,std::min<std::size_t>(4093,pcm.size()-consumed)));
    check(acquisition.acquired()&&verified,"Binary opening missed its authentic epoch under echo");
}

void binary_opening_rejects_continuing_data() {
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,"2-62.5spacing_31.25rate-FSK");
    constexpr auto mimicking_group=3;
    bool emitted=false;
    fsk::Transmitter tx(p,[&](std::span<std::uint8_t> bits) {
        if(emitted)return false;
        emitted=true;
        std::ranges::fill(bits,0);
        // Put the last 16 opening tones immediately before a real public
        // word. The adjacent two pilot tones make this a 16/18 match.
        std::ranges::copy(std::span(fsk::active_opening_word(2)).last(fsk::data_per_group),
            bits.begin()+mimicking_group*fsk::data_per_group);
        return true;
    });
    const auto startup_symbols=fsk::Schedule(p).startup_symbols();
    const auto first=fsk::symbol_tick(p.sample_rate,startup_symbols);
    std::vector<float> pcm(fsk::symbol_tick(p.sample_rate,startup_symbols+6*group_symbols));
    check(tx.read(pcm)==pcm.size(),"Binary ongoing DATA fixture ended early");
    unsigned proposals=0;
    PositiveFskAcquisition scanner({p.sample_rate,32.,.5,100.,2},[&](const auto&) {
        ++proposals;
        return false;
    });
    check(scanner.consume(std::span(pcm).subspan(first))==pcm.size()-first&&proposals==0,
        "Ongoing binary DATA imitated a positive startup after a static preamble alias");
}

void ordinary_four_tone_data_does_not_acquire() {
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,fsk_modes().front().id);
    const fsk::Schedule schedule(p);
    const auto opening_lookalike=std::span(fsk::active_opening_word(4)).last(fsk::data_per_group);
    auto sent_intervals=0U;
    fsk::Transmitter source(p,[&](std::span<std::uint8_t> bits) {
        if(sent_intervals++)return false;
        std::ranges::fill(bits,0);
        for(std::size_t i=0;i<opening_lookalike.size();++i) {
            const auto label=fsk::tone_to_label(opening_lookalike[i]);
            bits[2*i]=static_cast<std::uint8_t>(label>>1);
            bits[2*i+1]=static_cast<std::uint8_t>(label&1);
        }
        return true;
    });
    const auto settling=fsk::symbol_tick(p.sample_rate,schedule.initial_settling_symbols());
    const auto source_start=fsk::symbol_tick(p.sample_rate,schedule.startup_symbols());
    const auto source_past=fsk::symbol_tick(p.sample_rate,schedule.startup_symbols()+8*group_symbols);
    std::vector<float> waveform(source_past);
    check(source.read(waveform)==waveform.size(),"Ordinary FSK startup control ended early");
    unsigned intervals=0;
    Receiver receiver(p,[&](std::span<const float>) {++intervals;});
    receiver.push(std::span(waveform).first(settling));
    receiver.push(std::span(waveform).subspan(source_start));
    receiver.finish();
    check(!receiver.progress().acquired&&!receiver.progress().physical_complete&&intervals==0,
        "An ordinary FSK DATA and pilot sequence imitated the startup preamble");
}

void sustained_tones_do_not_confirm_a_real_opening() {
    auto p=profile(Channel::acoustic_short);
    apply_fsk_mode(p,fsk_modes().front().id);
    const fsk::Schedule schedule(p);
    auto waveform=startup_pcm(p.sample_rate,fsk::active_startup_tone_past);
    const auto first=fsk::symbol_tick(p.sample_rate,
        schedule.initial_settling_symbols()+schedule.preamble_symbols()+fsk::active_startup_tone_first);
    const auto first_tone=tau*schedule.tone_frequency(0)/p.sample_rate;
    const auto second_tone=tau*schedule.tone_frequency(2)/p.sample_rate;
    for(const bool co_present:{false,true}) {
        for(auto tick=first;tick<waveform.size();++tick) {
            const auto one=std::cos(first_tone*tick);
            const auto signal=co_present?.5*(one+std::cos(second_tone*tick)):one;
            waveform[tick]=static_cast<float>(p.amplitude*signal);
        }
        auto intervals=0U;
        Receiver receiver(p,[&](std::span<const float>) {++intervals;});
        receiver.push(waveform);
        receiver.finish();
        check(!receiver.progress().acquired&&!receiver.progress().physical_complete&&intervals==0,
            "Sustained legal tones confirmed startup after a genuine opening");
    }
}

void recurring_positive(std::uint32_t wire_rate,std::uint32_t capture_rate,double ppm,double delay_ms,
        unsigned tone_count=4) {
    constexpr auto groups=7;
    constexpr auto first_group=fsk::active_startup_last_overlapped_group+1;
    constexpr auto last_group=first_group+groups-1;
    const auto tx=startup_pcm(wire_rate,last_group*group_symbols,tone_count);
    const auto lead=static_cast<std::size_t>(std::llround(.11873*capture_rate));
    constexpr double skip_seconds=22.357;
    const auto ratio=1+ppm*1.e-6;
    const auto native_ratio=ratio*wire_rate/capture_rate;
    const auto skipped=skip_seconds*wire_rate;
    const auto late_samples=delay_ms*.001*wire_rate-2.;
    std::vector<float> pcm(lead+static_cast<std::size_t>((tx.size()-skipped)/native_ratio));
    std::mt19937 random(89221);
    std::normal_distribution<float> noise(0.F,.015F);
    for(std::size_t i=0;i<pcm.size();++i) {
        const auto start=(static_cast<double>(i)-lead)*native_ratio+skipped;
        auto received=i<lead?.32*std::cos(tau*4015.*i/capture_rate):
            .46*interpolated(tx,start)+1.05*interpolated(tx,start-late_samples);
        if(i>=lead)for(unsigned ray=1;ray<=11;++ray)
            received+=.027*std::sin(ray*.64)*interpolated(tx,start-ray*late_samples/12.);
        pcm[i]=static_cast<float>(received+noise(random));
    }
    std::optional<TrackingRange> startup_range;
    std::optional<StartupCarrierEstimate> startup_carrier;
    PositiveFskAcquisition acquisition({capture_rate,delay_ms,.5,100.,tone_count},[&](const auto& candidate) {
        if(!sampled_public_word(candidate,tone_count))return false;
        startup_range=TrackingRange{candidate.public_first_min,candidate.public_first_max};
        startup_carrier=candidate.startup_carrier;
        check(!startup_carrier||(startup_carrier->past_tick<candidate.hint_preamble_tick&&
            startup_carrier->first_tick>=candidate.first_support_tick),
            "Startup carrier nomination used samples outside earlier positive support");
        return true;
    });
    std::size_t consumed=0;
    while(consumed<pcm.size()&&!acquisition.acquired())
        consumed+=acquisition.consume(std::span(pcm).subspan(consumed,std::min<std::size_t>(1013,pcm.size()-consumed)));
    check(startup_range.has_value()&&startup_carrier&&std::abs(startup_carrier->carrier_hz-4000.*ppm*1.e-6)<.045&&
        std::abs(startup_carrier->sample_ratio-ratio)<1.2e-5,
        "Fixed positive settling tone did not recover the native carrier/sample-ratio nomination");

    const auto support=*acquisition.retained_support();
    std::vector<std::complex<double>> stream(support.samples.begin(),support.samples.end());
    const FskAnalysisStream::Observe append=[&](auto tick,auto value) {
        check(tick==support.first_tick+stream.size(),"Recurrent pilot handoff dropped an analysis tick");
        stream.push_back(value);
        return true;
    };
    while(consumed<pcm.size()) {
        const auto chunk=std::span(pcm).subspan(consumed,std::min<std::size_t>(717,pcm.size()-consumed));
        consumed+=acquisition.consume_tracking(chunk,append);
    }
    const auto path=static_cast<unsigned>(std::ceil(delay_ms*acquisition_analysis_rate/1000.));
    const PositivePilotConfig config{path,.5,startup_carrier->carrier_hz,100.,0.,tone_count};
    const auto view=AnalysisSupport{support.first_tick,stream};
    const auto initial=(lead/double(capture_rate)+(startup*fsk::symbol_period-skip_seconds)/ratio)*
        acquisition_analysis_rate;
    check(startup_range->lower<=initial&&initial<=startup_range->upper,
        "Initial proposal lost the earlier non-dominant path");
    for(auto group=first_group;group<=last_group;++group) {
        const auto elapsed=group*group_symbols*slot;
        const auto carried=positive_tracking_range(startup_range->lower,startup_range->upper,elapsed,100.,0);
        const auto nomination=carried?propose_positive_pilot(view,*carried,config):std::nullopt;
        check(nomination&&nomination->searched_starts.lower==carried->lower&&
            nomination->searched_starts.upper==carried->upper,
            "Recurrent positive scan skipped the complete carried start family");
        const auto actual=initial+elapsed/ratio;
        check(nomination->local_starts.lower<=actual&&actual<=nomination->local_starts.upper&&
           nomination->hint_tick>=carried->lower&&nomination->hint_tick<=carried->upper+path,
            "A stronger late diffuse path displaced the recurrent timing proposal past the direct epoch");
        if(group!=first_group+2)continue;

        const auto position=nomination->observed.first_tick-view.first_tick;
        const auto end=position+nomination->observed.samples.size();
        // Deliberately invalidate every adjoining payload/sample. The
        // candidate must be unchanged because all timing hypotheses use
        // the same observed portion of the transmitted public word.
        auto altered=stream;
        const auto poison=std::complex<double>{std::numeric_limits<double>::quiet_NaN(),0.};
        std::ranges::fill(std::span(altered).first(position),poison);
        std::ranges::fill(std::span(altered).subspan(end),poison);
        const auto reproduced=propose_positive_pilot({view.first_tick,altered},*carried,config);
        check(reproduced&&reproduced->hint_tick==nomination->hint_tick&&
              reproduced->tone_strength==nomination->tone_strength&&
              reproduced->tone_contrast==nomination->tone_contrast,
            "Recurrent pilot read outside the common positive word");
        check(!propose_positive_pilot({view.first_tick,std::span(stream).first(end-1)},*carried,config),
            "Incomplete recurrent aperture was treated as observed");
        std::stop_source cancel;
        cancel.request_stop();
        check(!propose_positive_pilot(view,*carried,config,cancel.get_token()),
            "Cancelled recurring pilot produced timing evidence");

        std::vector<std::complex<double>> nonword(nomination->observed.samples.size());
        for(std::size_t n=0;n<nonword.size();++n)
            nonword[n]=.32*std::polar(1.,tau*(tone_count==2?31.25:15.625)*n/acquisition_analysis_rate);
        check(!propose_positive_pilot({nomination->observed.first_tick,nonword},*carried,config),
            "An unrelated continuing tone produced recurrent timing evidence");
    }
}

void settling_carrier_phase_wander() {
    constexpr unsigned rate=48000;
    constexpr double ppm=-75.;
    constexpr double ratio=1+ppm*1.e-6;
    constexpr double lowest=4000.+tone_offsets.front();
    constexpr double skipped=13.977;
    const auto lead=std::llround(.3917*rate);
    const auto tx=startup_pcm(rate);
    const auto size=lead+std::llround((tx.size()-skipped*rate)/ratio);
    std::vector<float> capture(size);
    for(std::size_t i=0;i<capture.size();++i) {
        const auto at=(static_cast<double>(i)-lead)*ratio+skipped*rate;
        const auto time_to_opener=fsk::active_settling_symbols*fsk::symbol_period-at/rate;
        // A moving strong reflection creates a nearly constant local
        // phase slope while the actual capture clock remains unchanged.
        const auto moving_for=std::clamp(.9-time_to_opener,0.,.9);
        // A path change inside the final longer portion also exercises
        // independent phase unwrapping in the other, unperturbed portions.
        const auto path_step=time_to_opener<.67?.18:0.;
        const auto delay=(53.-path_step-.26*moving_for)*rate/lowest;
        const auto signal=i<static_cast<std::size_t>(lead)?.17*std::cos(tau*4031.*i/rate):
            .32*interpolated(tx,at)+1.19*interpolated(tx,at-delay);
        capture[i]=static_cast<float>(signal);
    }
    const auto estimate=[&](std::span<const float> pcm) {
        std::optional<StartupCarrierEstimate> measured;
        std::uint64_t before=0;
        PositiveFskAcquisition scanner({rate,24.,.5,100.},[&](const auto& candidate) {
            if(!sampled_public_word(candidate))return false;
            before=candidate.hint_preamble_tick;
            measured=candidate.startup_carrier;
            return true;
        });
        for(std::size_t received=0;received<pcm.size()&&!scanner.acquired();)
            received+=scanner.consume(pcm.subspan(received,std::min<std::size_t>(1013,pcm.size()-received)));
        check(scanner.acquired()&&measured&&measured->past_tick<before,
            "Carrier nomination did not stay in the earlier settling tone");
        return *measured;
    };
    const auto full=estimate(capture);
    // Same recorded samples, with the recording start moved into the
    // settling run. This forces the existing short fallback naturally.
    const auto cut=static_cast<std::size_t>(8.73*rate);
    const auto short_capture=estimate(std::span(capture).subspan(cut));
    constexpr double expected=4000.*ppm*1.e-6;
    check(full.past_tick-full.first_tick==16384&&short_capture.past_tick-short_capture.first_tick==512,
        "Full and late-start captures did not select their bounded observed phase apertures");
    check(std::abs(full.carrier_hz-expected)<.04&&std::abs(short_capture.carrier_hz-expected)>.12,
        "The longer positive aperture did not suppress the same-signal local reflection phase slope");
}

void bounds() {
    const auto r=positive_tracking_range(10,14,10000,100,8);
    check(r&&r->lower==10000&&r->upper==10024,
        "Active tracking omitted possible late holdover or path changes");
    const auto zero=positive_tracking_range(10,14,0,0,0);
    check(zero&&zero->lower==10&&zero->upper==14,"Zero elapsed tracking changed the verified family");
    check(!positive_tracking_range(14,10,0,0,0)&&
          !positive_tracking_range(10,14,std::numeric_limits<std::uint64_t>::max(),100,0)&&
          !positive_tracking_range(10,14,10000,100,std::numeric_limits<std::uint64_t>::max()),
          "Active tracking silently wrapped an extent");
}

}

int main() try {
    receive_start(48000,48000,.2311,0.,-75.,.298108,0.,0.);
    receive_start(48000,44100,1.4111,18.636,75.,.298108,24.,.45,true);
    receive_start(44100,48000,.7419,22.215,-75.,.594804,16.,.10);
    receive_start(48000,48000,.55,16.397,-75.,.298108,16.,2.);
    recurring_positive(48000,44100,-75.,28.);
    recurring_positive(44100,48000,75.,18.);
    recurring_positive(48000,48000,75.,84.);
    receive_start(48000,48000,.1621,19.271,-75.,.015,0.,0.,false,2);
    recurring_positive(44100,48000,75.,28.,2);
    opening_distance(0,10);
    opening_distance(1,8);
    binary_opening_with_echo(44100,-360.,true);
    binary_opening_with_echo(48000,360.,true);
    binary_opening_with_echo(44100,-360.,false);
    binary_opening_rejects_continuing_data();
    ordinary_four_tone_data_does_not_acquire();
    sustained_tones_do_not_confirm_a_real_opening();
    settling_carrier_phase_wander();
    reject_nonwords();
    reject_nonwords(2);
    bounds();
    std::cout<<"Fast acoustic active acquisition uses observed positive words on unknown native epochs\n";
} catch(const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
}
