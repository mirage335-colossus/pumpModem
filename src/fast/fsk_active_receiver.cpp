#include "fsk_active_receiver.hpp"

#include "fsk_schedule.hpp"
#include "fsk_active_startup.hpp"
#include "fsk_active_terminal_tracker.hpp"
#include "phase_envelope.hpp"

#include "datapump/audio.hpp"
#include "datapump/resampler.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace datapump::fast::fsk::active {
namespace {

constexpr auto analysis_rate=acquisition_analysis_rate;
constexpr auto chips=data_samples_per_symbol;
constexpr auto maximum_room_support=chips;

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
    const auto declaration=acoustic_receiver_bounds(profile,assumptions);
    const auto clock=std::max(100.,declaration.clock_ppm);
    const auto carrier=std::max(profile.carrier_hz*clock/1.e6,declaration.frequency_hz);
    return {{rate,1000.*maximum_room_support/analysis_rate,carrier,clock,profile.fsk_tones,
             active_startup_confirmation_slots},
        maximum_room_support,active_training_groups};
}

}

ChannelBounds acoustic_receiver_bounds(const Profile& profile,const ChannelAssumptions& assumptions) {
    validate(profile);
    validate(assumptions);
    if(!uses_active_training(profile))
        throw Error("Fast active training requires a nominal acoustic FSK waveform");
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
    if(clock>1000.||frequency>4.)
        throw Error("Fast FSK acoustic oscillator declaration exceeds the bounded 1000 ppm / 4 Hz search");
    // Both the active pilot fit and the terminal exclusion require local
    // shared transfer. A nonzero diffuse width specifies a population,
    // without a bound on an individual tap's change between observations.
    if(doppler>0.)
        throw Error("Fast FSK acoustic profiles have no qualified receiver for independently moving diffuse paths");
    return {clock,frequency,delay};
}

struct AcousticReceiver::Impl {
    const StreamConfig config;
    const std::stop_token stop;
    const double payload_amplitude;
    const long double sample_resolution;
    const StartupToneLimits startup_limits;
    const std::size_t groups_per_interval;
    IntervalSink sink;
    SymbolObserver input_observer;
    PilotServo servo;
    std::optional<SameBandTerminal> terminal;
    double startup_carrier_hz=0.,tracked_carrier_offset_hz=0.;
    std::vector<Sample> startup_support,pilot_support;
    ModemProgress state;
    AcousticReceiveProgress observations;
    std::uint64_t next_raw_observation{};
    ActiveFskStream stream;

    Impl(Profile profile,std::uint32_t rate,bool native_pcm,ChannelAssumptions assumptions,IntervalSink intervals,
        SymbolObserver symbols,SymbolObserver raw,std::stop_token token)
        :config(receive_config(rate,profile,assumptions)),stop(token),payload_amplitude(profile.amplitude),
         sample_resolution(native_pcm?0x1p-15L:0x1p-23L),
         startup_limits{config.maximum_path_ticks,
             assumptions.margin*std::hypot(assumptions.baseband_phase_rad_sqrt_s,
                 assumptions.shift_hz>0.&&!assumptions.shared_reference?assumptions.shift_phase_rad_sqrt_s:0.)/
                 std::sqrt(1.L-assumptions.baseband_ppm*.5e-6L),
             sample_resolution,static_cast<long double>(audio::native_roundtrip_filter_halo_samples(profile.sample_rate,
                 fsk_public_minimum_hardware_rate,fsk_public_minimum_hardware_rate))/profile.sample_rate+
                 audio::Resampler::source_support_seconds(profile.sample_rate,profile.sample_rate,true)+3.L/profile.sample_rate},
         groups_per_interval(physical_interval_bits/(tone_bits(profile.fsk_tones)*data_per_group)),
         sink(std::move(intervals)),input_observer(std::move(raw)),servo(profile.fsk_tones),
         stream(config,hooks(std::move(symbols))) {
        if(!sink)throw Error("Fast acoustic FSK requires an interval sink");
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
        const auto corrected=rotate_window({candidate.first_support_tick,candidate.support},grid->first_tick,
            public_slots*chips,frequency,startup_support);
        if(!servo.observed_word(corrected,*grid)||!confirm_startup_tones(startup,config.acquisition,startup_limits,token))
            return {};
        startup_carrier_hz=frequency;
        const auto rate=config.acquisition.sample_rate;
        // The observed repeated terminal signs supply the ambient and
        // probe model check. Charge sample representation separately from
        // that observed mismatch. Live PCM can come from a 16-bit device.
        terminal.emplace(SameBandTerminalConfig{rate,payload_amplitude,symbol_samples_ceil(rate),
            config.acquisition.clock_bound_ppm,frequency,.05,sample_resolution,0.L,std::nullopt,
            config.acquisition.tone_count,config.acquisition.tone_count==2,
            static_cast<unsigned>(active_terminal_calibration_symbols(config.acquisition.tone_count))});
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
        if(terminal&&support.group>config.startup_training_groups&&
           (support.group-config.startup_training_groups)%groups_per_interval==0)
            terminal->set_carrier_center(startup_carrier_hz+tracked_carrier_offset_hz);
    }

    PilotAssessment pilot(const StreamPilot& support,std::stop_token token) {
        if(support.group<=active_startup_last_overlapped_group)return {};
        ++observations.pilot_attempts;
        const auto possible=tracked_range(support.predicted);
        if(!possible||token.stop_requested())return {};
        const auto proposed=propose_positive_pilot(support.analysis,*possible,
            {config.maximum_path_ticks,config.acquisition.carrier_half_span_hz,tracked_carrier_offset_hz,
             config.acquisition.clock_bound_ppm,-startup_carrier_hz,config.acquisition.tone_count},token);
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
        return {timing,allowance,tracked_carrier_offset_hz};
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
    return impl_->terminal?impl_->terminal->worker_budget():1;
}
unsigned AcousticReceiver::started_helpers() const {
    return impl_->terminal?impl_->terminal->started_helpers():0;
}

} // namespace datapump::fast::fsk::active
