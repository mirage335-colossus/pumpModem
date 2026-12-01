#include "fsk_active_receiver.hpp"

#include "fsk_schedule.hpp"
#include "fsk_active_startup.hpp"
#include "phase_envelope.hpp"

#include "datapump/audio.hpp"
#include "datapump/resampler.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace datapump::fast::fsk::active {
namespace {

constexpr auto analysis_rate=acquisition_analysis_rate;
constexpr auto chips=data_samples_per_symbol;
constexpr auto maximum_room_support=chips;
constexpr double maximum_local_tone_delay_ms=2.;
constexpr double maximum_local_tone_doppler_hz=1.;
constexpr double local_tone_frontend_support_ms=2.;

bool uses_local_tone_apertures(Channel channel,const ChannelAssumptions& assumptions) noexcept {
    return channel==Channel::ssb||channel==Channel::fm||
        ((channel==Channel::acoustic||channel==Channel::acoustic_short)&&assumptions.doppler_hz>0.);
}

std::optional<TrackingRange> tracked_range(const detail::FskTimingInterval& interval) {
    constexpr auto maximum=std::numeric_limits<std::uint64_t>::max();
    if(!(interval.lo>=0.L&&interval.hi>=interval.lo&&interval.hi<maximum))return {};
    return TrackingRange{static_cast<std::uint64_t>(std::floor(interval.lo)),
        static_cast<std::uint64_t>(std::ceil(interval.hi))};
}

std::optional<CausalGrid> fit_grid(const detail::FskTimingInterval& interval,unsigned path) {
    const auto aperture=tracked_range(interval);
    if(!aperture)return {};
    const auto extent=aperture->upper-aperture->lower+path;
    const auto memory=std::max<std::uint64_t>(1,(extent+chips-1)/chips);
    if(memory>maximum_data_memory)return {};
    return CausalGrid{aperture->lower,static_cast<unsigned>(memory)};
}

StreamConfig receive_config(std::uint32_t rate,const Profile& profile,const ChannelAssumptions& assumptions) {
    const auto declaration=active_receiver_bounds(profile,assumptions);
    const auto clock=std::max(100.,declaration.clock_ppm);
    const auto carrier=std::max(profile.carrier_hz*clock/1.e6,declaration.frequency_hz);
    const auto local_tones=uses_local_tone_apertures(profile.channel,assumptions);
    const auto support=local_tones?static_cast<unsigned>(std::ceil(
        (declaration.delay_ms+local_tone_frontend_support_ms)*analysis_rate/1000.)):
        static_cast<unsigned>(maximum_room_support);
    return {{rate,1000.*support/analysis_rate,carrier,clock,profile.fsk_tones,
             active_startup_confirmation_slots,profile.carrier_hz,local_tones},
        support,active_training_groups,local_tones};
}

}

ChannelBounds active_receiver_bounds(const Profile& profile,const ChannelAssumptions& assumptions) {
    validate(profile);
    validate(assumptions);
    if(!uses_active_training(profile))
        throw Error("Fast continuous-symbol FSK requires a supported tone plan");
    if(assumptions.selective_slow_depth>0.||assumptions.selective_fast_depth>0.)
        throw Error("Fast FSK selective amplitude modulation has no qualified temporal and frequency model");
    if(!detail::within_exercised_phase_envelope(assumptions))
        throw Error("Fast FSK phase diffusion exceeds the exercised oscillator envelope; reduce phase noise or search margin");
    const auto scale=1.-assumptions.baseband_ppm*.5e-6;
    const auto clock=assumptions.baseband_ppm*assumptions.margin/scale;
    const auto radio_ppm=assumptions.shared_reference?assumptions.baseband_ppm:assumptions.shift_ppm;
    const auto frequency=(profile.carrier_hz*assumptions.baseband_ppm+assumptions.shift_hz*radio_ppm)*
        assumptions.margin*1.e-6/scale;
    const auto delay=assumptions.delay_ms*assumptions.margin*(2.-scale);
    const auto doppler=assumptions.doppler_hz*assumptions.margin/scale;
    if(!(delay<symbol_period*1000.)||!(doppler<profile.fsk_spacing_hz))
        throw Error("Fast FSK symbol duration must exceed differential delay, and tone spacing must exceed Doppler width");
    if(profile.carrier_hz<1000.||
       clock>1000.||std::max(frequency,profile.carrier_hz*100.e-6)>4.)
        throw Error("Fast continuous-symbol FSK requires at least a 1 kHz carrier and a bounded 1000 ppm / 4 Hz search");
    if(uses_local_tone_apertures(profile.channel,assumptions)) {
        // The service limits are defined in the declared physical domain.
        // The separately expanded capture support accounts for the ADC clock.
        if(assumptions.delay_ms*assumptions.margin>maximum_local_tone_delay_ms||
           assumptions.doppler_hz*assumptions.margin>maximum_local_tone_doppler_hz)
            throw Error("Fast FSK on moving paths requires at most 2 ms differential delay and 1 Hz diffuse Doppler width after margin");
    } else if(doppler>0.)
        throw Error("Fast wired FSK requires stationary propagation paths");
    return {clock,frequency,delay};
}

struct AcousticReceiver::Impl {
    const StreamConfig config;
    const std::stop_token stop;
    const long double sample_resolution;
    const StartupToneLimits startup_limits;
    IntervalSink sink;
    SymbolObserver input_observer;
    PilotServo servo;
    std::optional<ConstellationTerminal> terminal;
    double startup_carrier_hz=0.,tracked_carrier_offset_hz=0.;
    double startup_noise=0.;
    std::vector<Sample> startup_support,pilot_support;
    ModemProgress state;
    AcousticReceiveProgress observations;
    std::uint64_t next_raw_observation{};
    ActiveFskStream stream;

    Impl(Profile profile,std::uint32_t rate,bool native_pcm,ChannelAssumptions assumptions,IntervalSink intervals,
        SymbolObserver symbols,SymbolObserver raw,std::stop_token token)
        :config(receive_config(rate,profile,assumptions)),stop(token),
         sample_resolution(native_pcm?0x1p-15L:0x1p-23L),
         startup_limits{config.maximum_path_ticks,
             assumptions.margin*std::hypot(assumptions.baseband_phase_rad_sqrt_s,
                 assumptions.shift_hz>0.&&!assumptions.shared_reference?assumptions.shift_phase_rad_sqrt_s:0.)/
                 std::sqrt(1.L-assumptions.baseband_ppm*.5e-6L),
             sample_resolution,static_cast<long double>(audio::native_roundtrip_filter_halo_samples(profile.sample_rate,
                 fsk_public_minimum_hardware_rate,fsk_public_minimum_hardware_rate))/profile.sample_rate+
                 audio::Resampler::source_support_seconds(profile.sample_rate,profile.sample_rate,true)+3.L/profile.sample_rate},
         sink(std::move(intervals)),input_observer(std::move(raw)),servo(profile.fsk_tones),
         stream(config,hooks(std::move(symbols))) {
        if(!sink)throw Error("Fast continuous-symbol FSK requires an interval sink");
    }

    StreamHooks hooks(SymbolObserver symbols) {
        StreamHooks result;
        result.acquire=[this](const auto& support,std::stop_token token) {return acquire(support,token);};
        result.assess_pilot=[this](const auto& support,std::stop_token token) {return pilot(support,token);};
        result.interval=[this](auto weights) {publish(weights);};
        result.symbols=std::move(symbols);
        result.terminal=[this](const auto& support,std::stop_token token) {
            if(!terminal)return TerminalObservation{};
            const auto receipt=terminal->observe(support,token);
            observations.terminal_ticks=receipt.credited_ticks;
            observations.terminal_margin=receipt.minimum_margin;
            return receipt;
        };
        result.interrupt_terminal=[this] {
            if(terminal)terminal->interrupt();
            observations.terminal_ticks=0;
            observations.terminal_margin=0.;
        };
        return result;
    }

    void observed_timing(const detail::FskTimingInterval& timing) {
        if(!observations.first_public_timing)observations.first_public_timing=timing;
        observations.last_public_timing=timing;
        const auto lower=timing.lo-timing.reference_tick,upper=timing.hi-timing.reference_tick;
        const auto width=timing.hi-timing.lo;
        if(observations.timing_publications++==0) {
            observations.timing_relative_lower_max=lower;
            observations.timing_relative_upper_min=upper;
            observations.timing_width_min=observations.timing_width_max=width;
        } else {
            observations.timing_relative_lower_max=std::max(observations.timing_relative_lower_max,lower);
            observations.timing_relative_upper_min=std::min(observations.timing_relative_upper_min,upper);
            observations.timing_width_min=std::min(observations.timing_width_min,width);
            observations.timing_width_max=std::max(observations.timing_width_max,width);
        }
    }

    std::optional<detail::FskTimingInterval> acquire(const StreamStartup& startup,std::stop_token token) {
        const auto& candidate=startup.candidate;
        const detail::FskTimingInterval interval{static_cast<long double>(candidate.public_first_min),
            static_cast<long double>(candidate.public_first_max),0};
        const auto grid=fit_grid(interval,config.maximum_path_ticks);
        if(!grid||token.stop_requested())return {};
        const auto frequency=candidate.startup_carrier?candidate.startup_carrier->carrier_hz:
            candidate.suggested_carrier_hz;
        const AnalysisSupport observed{candidate.first_support_tick,candidate.support};
        if(config.independent_carrier) {
            const auto possible=tracked_range(interval);
            const auto& limits=config.acquisition;
            if(!possible||!propose_positive_pilot(observed,*possible,{config.maximum_path_ticks,
                limits.carrier_half_span_hz,frequency,limits.clock_bound_ppm,0.,limits.tone_count,
                limits.center_hz},token))return {};
        } else {
            const auto corrected=rotate_window(observed,grid->first_tick,public_slots*chips,frequency,startup_support);
            if(!servo.observed_word(corrected,*grid))return {};
        }
        const auto noise=confirm_startup_tones(startup,config.acquisition,startup_limits,token);
        if(!noise)return {};
        startup_carrier_hz=frequency;
        startup_noise=static_cast<double>(*noise);
        terminal.emplace(config.acquisition,startup_limits,*noise);
        observed_timing(interval);
        return interval;
    }

    void observe_pilot(const StreamPilot& support,const detail::FskTimingInterval& timing,
        std::stop_token token) {
        ++observations.positive_pilots;
        observed_timing(timing);
        const auto& previous=support.preceding_positive;
        if(previous&&timing.reference_tick>=group_ticks&&
           previous->reference_tick==timing.reference_tick-group_ticks) {
            const auto earlier=tracked_range(*previous),current=tracked_range(timing);
            if(earlier&&current) {
                const auto fresh=recurring_carrier_hz(support.analysis,*earlier,*current,
                    config.acquisition.clock_bound_ppm,tracked_carrier_offset_hz,token);
                if(fresh&&std::abs(startup_carrier_hz+*fresh)<=config.acquisition.carrier_half_span_hz)
                    tracked_carrier_offset_hz=*fresh;
            }
        }
    }

    std::optional<DataDecision> score_local_tone_data(const StreamPilot& support,const PositivePilotProposal& pilot,
        std::stop_token token) const {
        constexpr auto core=3*chips/4;
        constexpr auto inset=(chips-core)/2;
        constexpr auto tau=2.*std::numbers::pi;
        if(pilot.hint_tick<group_ticks||!support.preceding_positive||
           support.preceding_positive->reference_tick+group_ticks!=support.predicted.reference_tick)
            return {};
        // The observed following pattern fixes the local sampling point.
        // The entire timing family is retained for physical completion.
        const auto first=pilot.hint_tick-group_ticks+public_slots*chips+inset;
        constexpr auto extent=(maximum_data_symbols-1)*chips+core;
        if(first<support.analysis.first_tick||first-support.analysis.first_tick>support.analysis.samples.size()||
           extent>support.analysis.samples.size()-(first-support.analysis.first_tick))return {};
        const auto count=config.acquisition.tone_count;
        const auto width=tone_bits(count);
        const auto offset=first-support.analysis.first_tick;
        std::array<Sample,4> rotation{};
        for(unsigned tone=0;tone<count;++tone)
            rotation[tone]=std::polar(1.,-tau*(tone_offset_hz(tone,count)+pilot.suggested_carrier_hz)/analysis_rate);
        // Use the independent startup PCM reference with the converter's
        // averaging ratio to scale the reliability, then bound outliers.
        const auto variance=std::max(1.e-30,4*startup_noise*startup_noise*analysis_rate/config.acquisition.sample_rate);
        DataDecision result;
        result.bit_count=maximum_data_symbols*width;
        for(unsigned symbol=0;symbol<maximum_data_symbols;++symbol) {
            if(token.stop_requested())return {};
            const auto input=support.analysis.samples.subspan(offset+symbol*chips,core);
            std::array<double,4> energy{};
            for(unsigned tone=0;tone<count;++tone) {
                Sample phase{1.},sum{};
                for(const auto x:input) {
                    sum+=phase*x;
                    phase*=rotation[tone];
                }
                energy[tone]=std::norm(sum)/core;
            }
            for(unsigned bit=0;bit<width;++bit) {
                std::array<double,2> best{};
                for(unsigned tone=0;tone<count;++tone) {
                    const auto value=(tone_to_label(tone)>>(width-1-bit))&1U;
                    best[value]=std::max(best[value],energy[tone]);
                }
                result.soft[symbol*width+bit]=static_cast<float>(std::clamp((best[1]-best[0])/variance,-30.,30.));
            }
        }
        return result;
    }

    PilotAssessment pilot(const StreamPilot& support,std::stop_token token) {
        if(support.group<=active_startup_last_overlapped_group)return {};
        ++observations.pilot_attempts;
        const auto possible=tracked_range(support.predicted);
        if(!possible||token.stop_requested())return {};
        const auto proposed=propose_positive_pilot(support.analysis,*possible,
            {config.maximum_path_ticks,config.acquisition.carrier_half_span_hz,tracked_carrier_offset_hz,
             config.acquisition.clock_bound_ppm,-startup_carrier_hz,config.acquisition.tone_count,
             config.acquisition.center_hz},token);
        const auto allowance=ServoAllowance{0.,0.,0.,DataEvidencePolicy::local_complex_gain,true};
        if(!proposed||token.stop_requested())return {};
        // Support includes the complete interval from early observable
        // arrivals through the allowed delayed arrival families. A single
        // spectral peak is never the transmitted clock.
        const auto& local=proposed->local_starts;
        const detail::FskTimingInterval positive{
            std::max(support.predicted.lo,static_cast<long double>(local.lower)),
            std::min(support.predicted.hi,static_cast<long double>(local.upper)),
            support.predicted.reference_tick};
        if(config.independent_carrier) {
            if(positive.lo>positive.hi)return {};
            ++observations.positive_pilots;
            observed_timing(positive);
            tracked_carrier_offset_hz=proposed->suggested_carrier_hz;
            return {positive,{},tracked_carrier_offset_hz,score_local_tone_data(support,*proposed,token)};
        }
        const auto verifies=[&](const detail::FskTimingInterval& timing) {
            const auto grid=fit_grid(timing,config.maximum_path_ticks);
            if(!grid||token.stop_requested())return false;
            const auto corrected=rotate_window(support.analysis,grid->first_tick,
                public_word.size()*chips,tracked_carrier_offset_hz,pilot_support);
            return servo.observed_word(corrected,*grid);
        };
        auto timing=positive;
        if(!verifies(timing)) {
            timing=support.predicted;
            if(!verifies(timing))return {};
        }
        observe_pilot(support,timing,token);
        return {timing,allowance,tracked_carrier_offset_hz,{}};
    }

    void publish(std::span<const float> weights) {
        const auto width=tone_bits(config.acquisition.tone_count)*data_per_group;
        for(std::size_t first=0;first<weights.size();first+=width)
            observations.erased_data_groups+=std::ranges::find(weights.subspan(first,width),0.F)!=
                weights.subspan(first,width).end();
        sink(weights);
    }

    std::size_t consume(std::span<const float> input) {
        const auto first=stream.raw_samples_consumed();
        const auto count=stream.consume(input,stop);
        if(input_observer) {
            while(next_raw_observation<first+count) {
                if(next_raw_observation>=first)
                    try {input_observer({input[next_raw_observation-first],0.F});} catch(...) {}
                next_raw_observation+=config.acquisition.sample_rate/64;
            }
        }
        state=stream.progress();
        if(state.acquired)state.carrier_error_hz=startup_carrier_hz+tracked_carrier_offset_hz;
        observations.input_ticks=first+count;
        return count;
    }
};

AcousticReceiver::AcousticReceiver(Profile profile,std::uint32_t rate,bool native_pcm,ChannelAssumptions assumptions,
    IntervalSink sink,SymbolObserver symbols,SymbolObserver input,std::stop_token stop)
    :impl_(std::make_unique<Impl>(profile,rate,native_pcm,assumptions,std::move(sink),std::move(symbols),std::move(input),stop)) {}
AcousticReceiver::~AcousticReceiver()=default;
AcousticReceiver::AcousticReceiver(AcousticReceiver&&) noexcept=default;
AcousticReceiver& AcousticReceiver::operator=(AcousticReceiver&&) noexcept=default;
std::size_t AcousticReceiver::consume(std::span<const float> input) {return impl_->consume(input);}
void AcousticReceiver::finish() {impl_->stream.interrupt();}
const ModemProgress& AcousticReceiver::progress() const noexcept {return impl_->state;}
const AcousticReceiveProgress& AcousticReceiver::observations() const noexcept {return impl_->observations;}
std::uint32_t AcousticReceiver::input_sample_rate() const noexcept {return impl_->config.acquisition.sample_rate;}
std::optional<std::uint64_t> AcousticReceiver::completion() const noexcept {return impl_->stream.completion();}
std::size_t AcousticReceiver::workspace_bytes() const noexcept {
    const auto terminal=impl_->terminal?impl_->terminal->workspace_bytes():0;
    return sizeof(*this)+sizeof(Impl)+impl_->stream.workspace_bytes()+
        startup_tone_workspace_bound(impl_->config.acquisition)+
        (impl_->startup_support.capacity()+impl_->pilot_support.capacity())*sizeof(Sample)+terminal;
}
unsigned AcousticReceiver::worker_budget() const noexcept {
    return 1;
}
unsigned AcousticReceiver::started_helpers() const {
    return 0;
}

} // namespace datapump::fast::fsk::active
