#include "fsk_active_receiver.hpp"

#include "fsk_active_diffuse.hpp"
#include "fsk_observation.hpp"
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
constexpr double maximum_extended_binary_delay_ms=6.;
constexpr double maximum_extended_binary_doppler_hz=10.;
constexpr double maximum_acoustic_binary_delay_ms=7.;
constexpr double maximum_acoustic_binary_doppler_hz=30.;
constexpr double maximum_short_diffuse_delay_ms=11.;
constexpr double maximum_short_diffuse_width_hz=55.;
constexpr double maximum_extended_acoustic_clock_ppm=100./(1.-100.*.5e-6);
constexpr double local_tone_frontend_support_ms=2.;

std::array<Sample,4> tone_rotations(unsigned count,double carrier_hz) {
    std::array<Sample,4> rotation{};
    for(unsigned tone=0;tone<count;++tone)
        rotation[tone]=std::polar(1.,-2.*std::numbers::pi*(tone_offset_hz(tone,count)+carrier_hz)/analysis_rate);
    return rotation;
}

std::array<double,4> tone_powers(std::span<const Sample> input,std::span<const Sample> rotations) {
    std::array<double,4> powers{};
    for(unsigned tone=0;tone<rotations.size();++tone) {
        Sample phase{1.},sum{};
        for(const auto x:input) {
            sum+=phase*x;
            phase*=rotations[tone];
        }
        powers[tone]=std::norm(sum)/input.size();
    }
    return powers;
}

void observe_aperture(const SymbolObserver& observer,std::span<const Sample> input,std::span<const double> energies) {
    double power=0.;
    for(const auto value:input)power+=std::norm(value);
    observe_tone_scatter(observer,energies,power);
}

bool is_radio(Channel channel) noexcept {
    return channel==Channel::ssb||channel==Channel::fm;
}

bool uses_local_tone_apertures(Channel channel,const ChannelAssumptions& assumptions) noexcept {
    return is_radio(channel)||
        ((channel==Channel::acoustic||channel==Channel::acoustic_short)&&assumptions.doppler_hz>0.);
}

bool uses_diffuse_tone_covariance(const Profile& profile,const ChannelAssumptions& assumptions) noexcept {
    return uses_short_acoustic_waveform(profile)&&profile.fsk_tones==2&&
        assumptions.doppler_hz*assumptions.margin>maximum_acoustic_binary_doppler_hz;
}

TerminalEnvelope terminal_envelope(const Profile& profile,const ChannelAssumptions& assumptions) noexcept {
    if(uses_diffuse_tone_covariance(profile,assumptions))return TerminalEnvelope::diffuse;
    if(!uses_extended_binary_envelope(profile,assumptions))return TerminalEnvelope::affine;
    if(!is_radio(profile.channel)&&
       (assumptions.delay_ms*assumptions.margin>maximum_extended_binary_delay_ms||
        assumptions.doppler_hz*assumptions.margin>maximum_extended_binary_doppler_hz))
        return TerminalEnvelope::quartic;
    return TerminalEnvelope::quadratic;
}

std::optional<TrackingRange> tracked_range(const detail::FskTimingInterval& interval) {
    constexpr auto maximum=std::numeric_limits<std::uint64_t>::max();
    if(!(interval.lo>=0.L&&interval.hi>=interval.lo&&interval.hi<maximum))return {};
    return TrackingRange{static_cast<std::uint64_t>(std::floor(interval.lo)),
        static_cast<std::uint64_t>(std::ceil(interval.hi))};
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
             active_startup_confirmation_slots,profile.carrier_hz},
        support,active_practice_groups(profile),local_tones};
}

}

bool uses_extended_binary_envelope(const Profile& p,const ChannelAssumptions& assumptions) noexcept {
    return p.modulation==ModulationFamily::fsk&&p.fsk_tones==2&&uses_local_tone_apertures(p.channel,assumptions)&&
        (assumptions.delay_ms*assumptions.margin>maximum_local_tone_delay_ms||
         assumptions.doppler_hz*assumptions.margin>maximum_local_tone_doppler_hz);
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
    const bool diffuse=uses_diffuse_tone_covariance(profile,assumptions);
    if(!diffuse&&doppler>profile.symbol_rate)
        throw Error("Fast FSK Doppler width after margin exceeds the fixed 31.25-symbol/s rate");
    if(profile.carrier_hz<1000.||
       clock>1000.||std::max(frequency,profile.carrier_hz*100.e-6)>4.)
        throw Error("Fast continuous-symbol FSK requires at least a 1 kHz carrier and a bounded 1000 ppm / 4 Hz search");
    if(uses_local_tone_apertures(profile.channel,assumptions)) {
        // The service limits are defined in the declared physical domain.
        // The separately expanded capture support accounts for the ADC clock.
        const auto delay_ms=assumptions.delay_ms*assumptions.margin;
        const auto doppler_hz=assumptions.doppler_hz*assumptions.margin;
        if(uses_extended_binary_envelope(profile,assumptions)) {
            const bool radio=is_radio(profile.channel);
            const auto delay_limit=diffuse?maximum_short_diffuse_delay_ms:
                radio?maximum_extended_binary_delay_ms:maximum_acoustic_binary_delay_ms;
            const auto doppler_limit=diffuse?maximum_short_diffuse_width_hz:
                radio?maximum_extended_binary_doppler_hz:maximum_acoustic_binary_doppler_hz;
            if(delay_ms>delay_limit||doppler_hz>doppler_limit)
                throw Error(diffuse?
                    "Fast diffuse binary acoustic Short FSK requires at most 11 ms differential delay and 55 Hz diffuse Doppler width after margin":radio?
                    "Fast binary radio FSK requires at most 6 ms differential delay and 10 Hz diffuse Doppler width after margin":
                    "Fast binary acoustic FSK requires at most 7 ms differential delay and 30 Hz diffuse Doppler width after margin");
            if(!radio&&clock>maximum_extended_acoustic_clock_ppm)
                throw Error("Fast binary acoustic FSK at this spread requires at most 100 ppm relative sample clock after margin");
        } else if(delay_ms>maximum_local_tone_delay_ms||doppler_hz>maximum_local_tone_doppler_hz)
            throw Error("Fast FSK on moving paths requires at most 2 ms differential delay and 1 Hz diffuse Doppler width after margin");
    } else if(doppler>0.)
        throw Error("Fast wired FSK requires stationary propagation paths");
    return {clock,frequency,delay};
}

struct AcousticReceiver::Impl {
    const Profile profile;
    const WaveformSettings waveform_settings;
    const StreamConfig config;
    const std::stop_token stop;
    const long double sample_resolution;
    const StartupToneLimits startup_limits;
    IntervalSink sink;
    SymbolObserver input_observer,preamble_observer,scatter_observer;
    std::optional<ConstellationTerminal> terminal;
    double startup_carrier_hz=0.,tracked_carrier_offset_hz=0.;
    double startup_noise=0.;
    ModemProgress state;
    AcousticReceiveProgress observations;
    std::uint64_t next_raw_observation{},next_lock_observation{};
    ActiveFskStream stream;

    Impl(Profile wire,std::uint32_t rate,bool native_pcm,ChannelAssumptions assumptions,IntervalSink intervals,
        SymbolObserver symbols,SymbolObserver raw,std::stop_token token,WaveformSettings settings,SymbolObserver preamble,
        SymbolObserver scatter)
        :profile(wire),waveform_settings(std::move(settings)),config(receive_config(rate,wire,assumptions)),stop(token),
         sample_resolution(native_pcm?0x1p-15L:0x1p-23L),
         startup_limits{config.maximum_path_ticks,
             assumptions.margin*std::hypot(assumptions.baseband_phase_rad_sqrt_s,
                 assumptions.shift_hz>0.&&!assumptions.shared_reference?assumptions.shift_phase_rad_sqrt_s:0.)/
                 std::sqrt(1.L-assumptions.baseband_ppm*.5e-6L),
             sample_resolution,static_cast<long double>(audio::native_roundtrip_filter_halo_samples(profile.sample_rate,
                 fsk_public_minimum_hardware_rate,fsk_public_minimum_hardware_rate))/profile.sample_rate+
                 audio::Resampler::source_support_seconds(profile.sample_rate,profile.sample_rate,true)+3.L/profile.sample_rate,
                 assumptions.doppler_hz>0.,terminal_envelope(profile,assumptions),
                 uses_diffuse_tone_covariance(profile,assumptions)?assumptions.doppler_hz*assumptions.margin:0.},
         sink(std::move(intervals)),input_observer(std::move(raw)),preamble_observer(std::move(preamble)),
         scatter_observer(std::move(scatter)),
         stream(config,hooks(std::move(symbols))) {
        if(!sink)throw Error("Fast continuous-symbol FSK requires an interval sink");
    }

    StreamHooks hooks(SymbolObserver symbols) {
        StreamHooks result;
        result.openings=[this] {
            return detail::receive_waveforms(profile,waveform_settings,
                symbol_period*(active_settling_symbols+active_opening_symbols));
        };
        result.establish_nonce=[this](const auto& waveform) {
            terminal.emplace(config.acquisition,startup_limits,startup_noise,waveform,startup_carrier_hz);
        };
        result.acquire=[this](const auto& support,std::stop_token token) {return acquire(support,token);};
        result.assess_pilot=[this](const auto& support,std::stop_token token) {return pilot(support,token);};
        result.interval=[this](auto weights) {publish(weights);};
        result.symbols=std::move(symbols);
        result.preamble=preamble_observer;
        result.terminal=[this](const auto& support,std::stop_token token) {
            if(!terminal)return TerminalObservation{};
            const auto receipt=terminal->observe(support,token);
            observations.terminal_margin=receipt.minimum_margin;
            return receipt;
        };
        result.interrupt_terminal=[this] {
            if(terminal)terminal->interrupt();
            observations.terminal_margin=0.;
        };
        result.activity=[this](NativeSupport support,detail::CompletionWatch::Lock verified) {
            using Lock=detail::CompletionWatch::Lock;
            const auto blind=terminal?terminal->observe_activity(support):Lock::possible;
            const auto lock=std::max(blind,verified);
            if(lock!=Lock::unlocked||support.first_tick!=next_lock_observation)
                observations.terminal_ticks=0;
            if(lock==Lock::unlocked)observations.terminal_ticks+=support.samples.size();
            next_lock_observation=support.first_tick+support.samples.size();
            return lock;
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
        if(!candidate.waveform||token.stop_requested())return {};
        const auto frequency=candidate.suggested_carrier_hz;
        const auto noise=confirm_startup_tones(startup,config.acquisition,startup_limits,token,preamble_observer);
        if(!noise)return {};
        startup_carrier_hz=frequency;
        startup_noise=static_cast<double>(*noise);
        observed_timing(interval);
        return interval;
    }

    std::optional<DataDecision> score_local_tone_data(const StreamPilot& support,const PositivePilotProposal& pilot,
        std::stop_token token,std::optional<ReceivedSignalRange>& observed) const {
        const bool diffuse=startup_limits.terminal_envelope==TerminalEnvelope::diffuse;
        const auto core=diffuse?diffuse_tone_core:3*chips/4;
        const auto inset=(chips-core)/2;
        if(pilot.hint_tick<group_ticks||!support.preceding_positive||
           support.preceding_positive->reference_tick+group_ticks!=support.predicted.reference_tick)
            return {};
        // The observed following pattern fixes the local sampling point.
        // The entire timing family is retained for physical completion.
        const auto first=pilot.hint_tick-group_ticks+public_slots*chips+inset;
        const auto extent=(maximum_data_symbols-1)*chips+core;
        if(first<support.analysis.first_tick||first-support.analysis.first_tick>support.analysis.samples.size()||
           extent>support.analysis.samples.size()-(first-support.analysis.first_tick))return {};
        const auto count=config.acquisition.tone_count;
        const auto width=tone_bits(count);
        const auto first_data_group=config.startup_training_groups+detail::waveform_nonce_bits/(maximum_data_symbols*width);
        const auto& display=support.group>first_data_group?scatter_observer:preamble_observer;
        const auto offset=first-support.analysis.first_tick;
        // Independent startup noise and the converter averaging ratio set
        // the score scale. The fitted diffuse envelope retains that noise floor.
        const auto variance=std::max(1.e-30,4*startup_noise*startup_noise*analysis_rate/config.acquisition.sample_rate);
        if(diffuse) {
            auto result=score_diffuse_tone_data(support.analysis.samples.subspan(offset,extent),
                pilot.suggested_carrier_hz,variance,token,display);
            if(result)record_data_aperture(*result,first,extent,observed);
            return result;
        }
        const auto rotation=tone_rotations(count,pilot.suggested_carrier_hz);
        DataDecision result;
        result.bit_count=maximum_data_symbols*width;
        for(unsigned symbol=0;symbol<maximum_data_symbols;++symbol) {
            if(token.stop_requested())return {};
            const auto input=support.analysis.samples.subspan(offset+symbol*chips,core);
            const auto energy=tone_powers(input,std::span(rotation).first(count));
            if(display)observe_aperture(display,input,std::span(energy).first(count));
            for(unsigned bit=0;bit<width;++bit) {
                std::array<double,2> best{};
                for(unsigned tone=0;tone<count;++tone) {
                    const auto value=(tone_to_label(tone)>>(width-1-bit))&1U;
                    best[value]=std::max(best[value],energy[tone]);
                }
                result.soft[symbol*width+bit]=static_cast<float>(std::clamp((best[1]-best[0])/variance,-30.,30.));
            }
        }
        record_data_aperture(result,first,extent,observed);
        return result;
    }

    static void record_data_aperture(const DataDecision& data,std::uint64_t first,std::size_t extent,
            std::optional<ReceivedSignalRange>& observed) {
        // Give continuous lock credit only when every observed symbol has
        // separated bit hypotheses, including the worst decision in the bracket.
        const auto weights=std::span(data.soft).first(data.bit_count);
        if(!weights.empty()&&std::ranges::all_of(weights,[](auto weight){return std::abs(weight)>=4.F;}))
            observed=ReceivedSignalRange{first,first+extent};
    }

    std::optional<DataDecision> score_diffuse_tone_data(std::span<const Sample> observations,double carrier_hz,
        double variance,std::stop_token token,const SymbolObserver& display) const {
        constexpr auto core=diffuse_tone_core;
        double power=0.;
        for(unsigned symbol=0;symbol<maximum_data_symbols;++symbol)
            for(const auto value:observations.subspan(symbol*chips,core))power+=std::norm(value);
        power=std::max(variance,power/(maximum_data_symbols*core)-variance);
        DiffuseToneFactor<double> factor;
        // The two tone hypotheses share the same factor after derotation,
        // so their log determinants cancel in each soft decision.
        if(!factor.factor(startup_limits.diffuse_width_hz,std::max(.001,variance/power)))return {};
        std::array<std::array<Sample,core>,2> derotation{};
        for(unsigned tone=0;tone<derotation.size();++tone) {
            const auto step=-2.*std::numbers::pi*(tone_offset_hz(tone,2)+carrier_hz)/analysis_rate;
            for(std::size_t i=0;i<core;++i)derotation[tone][i]=std::polar(1.,step*i);
        }
        const auto rotation=tone_rotations(2,carrier_hz);
        DataDecision result;
        result.bit_count=maximum_data_symbols;
        for(unsigned symbol=0;symbol<maximum_data_symbols;++symbol) {
            if(token.stop_requested())return {};
            const auto input=observations.subspan(symbol*chips,core);
            std::array<double,2> scores{};
            for(unsigned tone=0;tone<derotation.size();++tone)
                scores[tone_to_label(tone)]=factor.energy(input,derotation[tone]);
            const auto difference=(scores[0]-scores[1])/power;
            if(!std::isfinite(difference))return {};
            result.soft[symbol]=static_cast<float>(std::clamp(difference,-30.,30.));
            if(display) {
                const auto energies=tone_powers(input,std::span(rotation).first(2));
                observe_aperture(display,input,std::span(energies).first(2));
            }
        }
        return result;
    }

    void observe_pilot(const StreamPilot& support,const PositivePilotProposal& proposed) const {
        const auto tones=config.acquisition.tone_count;
        const auto first=proposed.hint_tick+(chips-tone_observation_samples)/2;
        const auto rotation=tone_rotations(tones,proposed.suggested_carrier_hz);
        for(unsigned slot=0;slot<public_slots;slot+=2) {
            const auto at=first+slot*chips;
            if(at<support.analysis.first_tick||at-support.analysis.first_tick>support.analysis.samples.size()||
               tone_observation_samples>support.analysis.samples.size()-(at-support.analysis.first_tick))break;
            const auto input=support.analysis.samples.subspan(at-support.analysis.first_tick,tone_observation_samples);
            const auto energies=tone_powers(input,std::span(rotation).first(tones));
            observe_aperture(preamble_observer,input,std::span(energies).first(tones));
        }
    }

    PilotAssessment pilot(const StreamPilot& support,std::stop_token token) {
        if(!support.waveform)return {};
        ++observations.pilot_attempts;
        const auto possible=tracked_range(support.predicted);
        if(!possible||token.stop_requested())return {};
        const auto word=active_pilot_word(*support.waveform,support.group,config.acquisition.tone_count);
        const auto proposed=propose_positive_pilot(support.analysis,*possible,
            {config.maximum_path_ticks,config.acquisition.carrier_half_span_hz,tracked_carrier_offset_hz,
             config.acquisition.clock_bound_ppm,-startup_carrier_hz,config.acquisition.tone_count,
             config.acquisition.center_hz},token,word);
        const auto allowance=ServoAllowance{0.,0.,0.,DataEvidencePolicy::local_complex_gain,true};
        if(!proposed||token.stop_requested())return {};
        if(preamble_observer&&support.group<=config.startup_training_groups)
            observe_pilot(support,*proposed);
        // Support includes the complete interval from early observable
        // arrivals through the allowed delayed arrival families. A single
        // spectral peak is never the transmitted clock.
        const auto& local=proposed->local_starts;
        const ReceivedSignalRange aperture{proposed->observed.first_tick,
            proposed->observed.first_tick+proposed->observed.samples.size()};
        const detail::FskTimingInterval positive{
            std::max(support.predicted.lo,static_cast<long double>(local.lower)),
            std::min(support.predicted.hi,static_cast<long double>(local.upper)),
            support.predicted.reference_tick};
        if(config.independent_carrier) {
            if(positive.lo>positive.hi)return {};
            ++observations.positive_pilots;
            observed_timing(positive);
            tracked_carrier_offset_hz=proposed->suggested_carrier_hz;
            std::optional<ReceivedSignalRange> observed_data;
            auto data=score_local_tone_data(support,*proposed,token,observed_data);
            return {positive,{},tracked_carrier_offset_hz,std::move(data),false,aperture,observed_data};
        }
        if(positive.lo>positive.hi)return {};
        ++observations.positive_pilots;
        observed_timing(positive);
        tracked_carrier_offset_hz=refine_word_carrier(support.analysis,proposed->hint_tick,word,
            config.acquisition.tone_count,proposed->suggested_carrier_hz,-startup_carrier_hz,
            config.acquisition.carrier_half_span_hz);
        // When the expected core tones already explain most of the pilot
        // energy, fitting extra causal degrees of freedom hurts DATA through
        // weak, unmodeled echoes and broadband noise. Keep that fit for a
        // genuinely mixed response.
        const bool locally_separated=proposed->tone_strength>=.80&&proposed->tone_contrast>=.94;
        std::optional<ReceivedSignalRange> observed_data;
        auto data=score_local_tone_data(support,*proposed,token,observed_data);
        return {positive,allowance,tracked_carrier_offset_hz,std::move(data),locally_separated,aperture,observed_data};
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
        if(state.acquired) {
            state.carrier_error_hz=startup_carrier_hz+tracked_carrier_offset_hz;
            if(state.opening.stage==OpeningStage::tracking) {
                state.opening.carrier_error_hz=state.carrier_error_hz;
                if(!config.independent_carrier)state.opening.clock_error_ppm=state.clock_error_ppm;
            }
        }
        observations.input_ticks=first+count;
        return count;
    }
};

AcousticReceiver::AcousticReceiver(Profile profile,std::uint32_t rate,bool native_pcm,ChannelAssumptions assumptions,
    IntervalSink sink,SymbolObserver symbols,SymbolObserver input,std::stop_token stop,WaveformSettings waveform,
    SymbolObserver preamble,SymbolObserver scatter)
    :impl_(std::make_unique<Impl>(profile,rate,native_pcm,assumptions,std::move(sink),std::move(symbols),std::move(input),stop,
        std::move(waveform),std::move(preamble),std::move(scatter))) {}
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
    constexpr auto diffuse_scratch=sizeof(DiffuseToneFactor<double>)+sizeof(DiffuseToneFactor<Sample>)+
        4*diffuse_tone_core*sizeof(Sample)+maximum_fitted_word_size*sizeof(double);
    return sizeof(*this)+sizeof(Impl)+impl_->stream.workspace_bytes()+
        startup_tone_workspace_bound(impl_->config.acquisition)+terminal+
        (impl_->startup_limits.terminal_envelope==TerminalEnvelope::diffuse?diffuse_scratch:0);
}
unsigned AcousticReceiver::worker_budget() const noexcept {
    return 1;
}
unsigned AcousticReceiver::started_helpers() const {
    return 0;
}

} // namespace datapump::fast::fsk::active
