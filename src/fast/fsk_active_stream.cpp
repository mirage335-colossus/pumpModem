#include "fsk_active_stream.hpp"

#include "fsk_schedule.hpp"
#include "ssb_quiet.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

namespace datapump::fast::fsk::active {
namespace {

constexpr auto largest=std::numeric_limits<std::uint64_t>::max();
constexpr auto infinity=std::numeric_limits<long double>::infinity();
constexpr auto word_ticks=public_slots*data_samples_per_symbol;
constexpr auto analysis_history=2*(group_ticks+word_ticks)+maximum_data_memory*data_samples_per_symbol;
constexpr std::size_t raw_chunk=4096;
constexpr auto quiet_symbols=(detail::physical_quiet_seconds*symbol_period_denominator+
    symbol_period_numerator-1)/symbol_period_numerator;
constexpr auto retained_symbols=active_terminal_tone_symbols+quiet_symbols+
    2*(public_slots+maximum_data_symbols)+public_slots;
static_assert(physical_interval_bits%(2*maximum_data_symbols)==0);

constexpr std::size_t servo_workspace(unsigned tones) {
    constexpr std::size_t count=maximum_data_symbols+maximum_data_memory;
    const auto states=std::size_t{1}<<(tone_bits(tones)*maximum_data_memory);
    const auto rows=states*tones;
    const auto rank=1+(tones-1)*(maximum_data_memory+1);
    const auto geometry=maximum_data_memory*(rows*sizeof(double)+rank*public_slots*sizeof(long double));
    const auto fitted_words=2*(rows*data_samples_per_symbol*sizeof(Sample)+word_holdouts*sizeof(double));
    const auto fitting=word_ticks*sizeof(Sample)+rank*data_samples_per_symbol*sizeof(std::complex<long double>);
    // Each edge or state carries a pair of squared-cost bounds. The
    // extra state rows cover local and final costs alongside the trellis.
    const auto trellis=(count*rows+(count+1+3)*states+2*tone_bits(tones)*maximum_data_symbols)*2*sizeof(double);
    return geometry+fitted_words+std::max(fitting,trellis);
}

// Contiguous hook views without a per-block shift. The active horizon remains
// available after each occasional compaction; input geometry cannot grow it.
template<typename T>
class History {
public:
    explicit History(std::size_t retain): retain_(retain),limit_(2*retain) {
        data_.reserve(limit_);
    }
    void append(std::uint64_t first,std::span<const T> input) {
        if(first!=past()||input.size()>retain_||input.size()>largest-first)
            throw Error("Discontinuous active Fast FSK observations");
        if(data_.size()+input.size()>limit_) {
            const auto discard=data_.size()+input.size()-retain_;
            data_.erase(data_.begin(),data_.begin()+static_cast<std::ptrdiff_t>(discard));
            first_+=discard;
        }
        data_.insert(data_.end(),input.begin(),input.end());
    }
    void seed(std::uint64_t first,std::span<const T> input) {
        if(!data_.empty())throw Error("Repeated active Fast FSK analysis handoff");
        first_=first;
        append(first,input);
    }
    void discard_after(std::uint64_t past_tick) {
        if(past_tick<first_||past_tick>past())
            throw Error("Unsupported active Fast FSK observation extent");
        data_.resize(static_cast<std::size_t>(past_tick-first_));
    }
    std::uint64_t first() const noexcept {return first_;}
    std::uint64_t past() const noexcept {return first_+data_.size();}
    std::span<const T> samples() const noexcept {return data_;}
    std::size_t workspace_bytes() const noexcept {return data_.capacity()*sizeof(T);}
private:
    std::size_t retain_,limit_;
    std::uint64_t first_=0;
    std::vector<T> data_;
};

StreamConfig validated(StreamConfig config,const StreamHooks& hooks) {
    if(!hooks.acquire||!hooks.assess_pilot||!hooks.interval||
       bool(hooks.terminal)!=bool(hooks.interrupt_terminal)||
       config.maximum_path_ticks>maximum_data_memory*data_samples_per_symbol||
       !supported_tone_count(config.acquisition.tone_count)||
       config.startup_training_groups>fsk::active_training_groups||
       config.acquisition.following_symbols>fsk::active_startup_maximum_following_symbols||
       config.acquisition.sample_rate<fsk_public_minimum_hardware_rate||
       config.acquisition.sample_rate>192000||
       !std::isfinite(config.acquisition.clock_bound_ppm)||
       config.acquisition.clock_bound_ppm<0.||config.acquisition.clock_bound_ppm>1000.)
        throw Error("Invalid active Fast FSK stream configuration");
    return config;
}

double relative_clock(double ppm) {
    if(ppm==0.)return 0.;
    // ADC-relative bound. The slow-rate direction of the clock ratio has
    // the slightly larger reciprocal displacement.
    const auto fraction=std::nextafter(static_cast<long double>(ppm)/1000000.L,infinity);
    const auto denominator=std::nextafter(1.L-fraction,-infinity);
    return std::nextafter(static_cast<double>(std::nextafter(ppm/denominator,infinity)),
        std::numeric_limits<double>::infinity());
}

bool interval_within(const detail::FskTimingInterval& interval,std::uint64_t reference,
        std::uint64_t first,std::uint64_t past) {
    return interval.reference_tick==reference&&std::isfinite(interval.lo)&&
        std::isfinite(interval.hi)&&interval.lo>=first&&interval.hi>=interval.lo&&interval.hi<past;
}

std::optional<MarkerWindow> native_bounds(const detail::FskTimingInterval& analysis,std::uint32_t rate) {
    const auto input_first=std::nextafter(analysis.lo*rate,-infinity);
    const auto input_last=std::nextafter(analysis.hi*rate,infinity);
    const auto first=std::floor(std::nextafter(input_first/acquisition_analysis_rate,-infinity));
    const auto last=std::ceil(std::nextafter(input_last/acquisition_analysis_rate,infinity));
    if(!std::isfinite(first)||!std::isfinite(last)||last<0.L||last>=largest||first>last)return {};
    return MarkerWindow{first>0.L?static_cast<std::uint64_t>(first):0,static_cast<std::uint64_t>(last)};
}

struct NextPilot {
    detail::FskTimingInterval predicted;
    std::uint64_t observed_past;
};
struct Closing {
    std::uint64_t group;
    detail::FskTimingInterval pilot;
    MarkerWindow terminal_start;
};

}

AnalysisSupport rotate_window(AnalysisSupport observed,std::uint64_t first,
        std::size_t count,double residual_hz,std::vector<Sample>& scratch) {
    if(first<observed.first_tick||observed.samples.size()>largest-observed.first_tick||
       count>group_ticks+word_ticks||!std::isfinite(residual_hz))return {};
    const auto offset=first-observed.first_tick;
    if(offset>observed.samples.size()||count>observed.samples.size()-offset)return {};
    const auto selected=observed.samples.subspan(static_cast<std::size_t>(offset),count);
    if(residual_hz==0.)return {first,selected};

    const auto cycles=std::remainder(residual_hz,double(acquisition_analysis_rate))/acquisition_analysis_rate;
    const auto step=std::polar(1.,-2.*std::numbers::pi*cycles);
    Sample rotation{1.};
    scratch.resize(count);
    for(std::size_t i=0;i<selected.size();++i) {
        scratch[i]=selected[i]*rotation;
        rotation*=step;
    }
    return {first,scratch};
}

struct ActiveFskStream::Impl {
    StreamConfig config;
    StreamHooks hooks;
    const double clock;
    const unsigned bits_per_symbol;
    const std::size_t bits_per_group,groups_per_interval;
    History<float> raw;
    History<Sample> iq;
    std::vector<Sample> score_samples;
    TimingServo timing;
    PilotServo pilot;
    PositiveFskAcquisition acquisition;
    ModemProgress state;
    std::array<float,physical_interval_bits> soft{};
    std::optional<detail::FskTimingInterval> last_positive;
    std::optional<NextPilot> next_pilot;
    std::optional<Closing> closing;
    std::optional<std::uint64_t> completed;
    std::uint64_t next_group=1,committed_groups=0;
    double carrier_hz=0.;
    bool interrupted=false,interval_present=false;

    Impl(StreamConfig c,StreamHooks h):
        config(validated(c,h)),hooks(std::move(h)),
        clock(relative_clock(config.acquisition.clock_bound_ppm)),
        bits_per_symbol(tone_bits(config.acquisition.tone_count)),
        bits_per_group(bits_per_symbol*maximum_data_symbols),groups_per_interval(physical_interval_bits/bits_per_group),
        raw(static_cast<std::size_t>(symbol_tick(config.acquisition.sample_rate,retained_symbols))+raw_chunk),
        iq(analysis_history+config.acquisition.following_symbols*data_samples_per_symbol),
        timing(clock),pilot(config.acquisition.tone_count),acquisition(config.acquisition,[this](const AcquisitionCandidate& candidate) {
            return accept_startup(candidate);
        }) {}

    // The underlying proposal API predates stop-aware verification. Borrow
    // the current synchronous consume token only during that call.
    std::stop_token input_stop;
    bool accept_startup(const AcquisitionCandidate& candidate) {
        const auto past=acquisition.raw_samples_consumed();
        const NativeSupport observed{raw.first(),raw.samples().first(static_cast<std::size_t>(past-raw.first()))};
        const auto verified=hooks.acquire({candidate,observed},input_stop);
        if(!verified||input_stop.stop_requested()||
           !interval_within(*verified,0,candidate.first_support_tick,
                           candidate.first_support_tick+candidate.support.size())||
           verified->lo<candidate.public_first_min||verified->hi>candidate.public_first_max||
           !timing.observe(*verified))return false;
        carrier_hz=candidate.startup_carrier?candidate.startup_carrier->carrier_hz:
            candidate.suggested_carrier_hz;
        state.carrier_error_hz=carrier_hz;
        if(candidate.startup_carrier&&!config.independent_carrier)
            state.clock_error_ppm=(candidate.startup_carrier->sample_ratio-1.)*1.e6;
        last_positive=*verified;
        return true;
    }

    void reset_terminal() {
        if(!closing)return;
        closing.reset();
        hooks.interrupt_terminal();
    }

    void interrupt() {
        if(interrupted||completed)return;
        interrupted=true;
        reset_terminal();
        soft.fill(0.F);
        interval_present=false;
        next_pilot.reset();
    }

    std::size_t consume(std::span<const float> input,std::stop_token stop) {
        std::size_t consumed=0;
        while(consumed<input.size()&&!interrupted&&!completed&&!stop.stop_requested()) {
            const auto block=input.subspan(consumed,std::min(raw_chunk,input.size()-consumed));
            const auto at=acquisition.raw_samples_consumed();
            raw.append(at,block);
            std::size_t count;
            try {
                if(!acquisition.acquired()) {
                    input_stop=stop;
                    count=acquisition.consume(block,stop);
                    input_stop={};
                    if(const auto handoff=acquisition.retained_support()) {
                        auto tick=handoff->first_tick;
                        for(const auto sample:handoff->samples) {
                            const auto rotated=ActiveFskStream::derotate(sample,tick,carrier_hz);
                            if(tick==handoff->first_tick)iq.seed(tick,std::span(&rotated,1));
                            else iq.append(tick,std::span(&rotated,1));
                            ++tick;
                        }
                        state.acquired=true;
                    }
                } else {
                    count=acquisition.consume_tracking(block,[this](auto tick,Sample value) {
                        value=ActiveFskStream::derotate(value,tick,carrier_hz);
                        iq.append(tick,std::span(&value,1));
                        return true;
                    },stop);
                }
            } catch(...) {
                raw.discard_after(acquisition.raw_samples_consumed());
                input_stop={};
                interrupt();
                throw;
            }
            raw.discard_after(at+count);
            consumed+=count;
            if(state.acquired&&!stop.stop_requested()) {
                advance_pilots(stop);
                observe_terminal(stop);
            }
            if(!count)break;
        }
        if(stop.stop_requested())interrupt();
        return consumed;
    }

    std::optional<NextPilot> target() {
        if(next_group>(largest-word_ticks)/group_ticks)return {};
        const auto reference=next_group*group_ticks;
        const auto predicted=timing.predict(reference);
        const auto end=timing.predict(reference+word_ticks);
        if(!predicted||!end)return {};
        const auto past=std::ceil(std::nextafter(end->hi+config.maximum_path_ticks,infinity));
        if(!(past>=0.L&&past<largest))return {};
        return NextPilot{*predicted,static_cast<std::uint64_t>(past)};
    }

    std::optional<CausalGrid> block_grid(const detail::FskTimingInterval& predicted) const {
        if(!last_positive||last_positive->reference_tick+group_ticks!=predicted.reference_tick)return {};
        auto prior=*last_positive;
        auto following=predicted;
        // Each intermediate epoch can move by another clock displacement
        // inside the endpoint hull. Keep the fixed sample grid causal for
        // that complete class, including variable-rate holdover.
        const auto relative=std::nextafter(group_ticks*static_cast<long double>(clock),infinity);
        const auto guard=clock==0.?0.L:std::nextafter(relative/1000000.L,infinity);
        prior.lo=std::nextafter(prior.lo-guard,-infinity);
        prior.hi=std::nextafter(prior.hi+guard,infinity);
        following.lo=std::nextafter(following.lo-guard,-infinity);
        following.hi=std::nextafter(following.hi+guard,infinity);
        const auto grid=causal_grid(prior,following,config.maximum_path_ticks);
        if(!grid||grid->first_tick<iq.first()||grid->first_tick>iq.past()||
           group_ticks+word_ticks>iq.past()-grid->first_tick)return {};
        return grid;
    }

    void emit(std::uint64_t groups,const DataDecision* data,std::stop_token stop) {
        while(committed_groups<groups&&!stop.stop_requested()) {
            const auto at=committed_groups%groups_per_interval;
            const auto remaining=groups-committed_groups;
            // Skip runs of interior erasures by interval, preserving every
            // public position without proportional deferred storage.
            const auto missing=data?remaining-1:remaining;
            const auto skip=std::min<std::uint64_t>(groups_per_interval-at,missing);
            if(skip) {
                committed_groups+=skip;
                state.symbols+=skip*maximum_data_symbols;
            } else {
                for(std::size_t i=0;i<bits_per_group;++i) {
                    const auto weight=data->soft[i]!=0.F?data->soft[i]:static_cast<float>(data->bits[i]);
                    soft[at*bits_per_group+i]=weight;
                    interval_present|=weight!=0.F;
                }
                ++committed_groups;
                state.symbols+=maximum_data_symbols;
            }
            if(committed_groups%groups_per_interval==0) {
                hooks.interval(soft);
                ++state.intervals;
                state.erased_intervals+=!interval_present;
                soft.fill(0.F);
                interval_present=false;
            }
        }
    }

    void display(const DataDecision& data) const {
        if(!hooks.symbols)return;
        for(std::size_t first=0;first+bits_per_symbol<=data.bit_count;first+=bits_per_symbol) {
            unsigned label=0;
            bool complete=true;
            for(auto bit=first;bit<first+bits_per_symbol;++bit) {
                const auto weight=data.soft[bit]!=0.F?data.soft[bit]:data.bits[bit];
                complete&=weight!=0.F;
                label=(label<<1U)|unsigned(weight>0.F);
            }
            if(!complete)continue;
            const auto tone=label_to_tone(label);
            try {hooks.symbols({static_cast<float>(2.*tone/(config.acquisition.tone_count-1)-1.),0.F});} catch(...) {}
        }
    }

    void advance_pilots(std::stop_token stop) {
        while(!stop.stop_requested()&&!interrupted) {
            if(!next_pilot)next_pilot=target();
            if(!next_pilot) {interrupt();return;}
            if(iq.past()<next_pilot->observed_past)return;
            const auto predicted=next_pilot->predicted;
            next_pilot.reset();
            const auto group=next_group++;
            if(predicted.hi<iq.first())continue;
            const auto grid=block_grid(predicted);
            const auto analysis=AnalysisSupport{iq.first(),iq.samples()};
            auto assessment=hooks.assess_pilot({group,predicted,last_positive,grid,analysis,
                                                {raw.first(),raw.samples()}},stop);
            if(stop.stop_requested())return;
            if(!assessment.positive_timing||
               !interval_within(*assessment.positive_timing,predicted.reference_tick,iq.first(),iq.past())||
               !timing.observe(*assessment.positive_timing))
                continue;
            const auto verified=timing.predict(predicted.reference_tick);
            if(!verified) {interrupt();return;}
            reset_terminal();
            if(group<=config.startup_training_groups) {
                last_positive=*verified;
                continue;
            }
            const auto source_groups=group-config.startup_training_groups;
            ServoDecision result;
            if(assessment.local_data)result={true,true,*assessment.local_data};
            else if(grid&&assessment.bracket_allowance) {
                const auto scored=rotate_window(analysis,grid->first_tick,group_ticks+word_ticks,
                    assessment.carrier_offset_hz,score_samples);
                result=pilot.score(scored,*grid,*assessment.bracket_allowance,stop);
            }
            if(stop.stop_requested())return;
            const auto* data=result.leading_word_consistent&&result.following_word_consistent&&
                result.data.bit_count==bits_per_group?&result.data:nullptr;
            if(data)display(*data);
            if(data&&(std::ranges::any_of(data->bits,[](auto value){return value!=0;})||
                      std::ranges::any_of(data->soft,[](auto value){return value!=0.F;}))) {
                const auto start=detail::fsk_timing_predict(*last_positive,last_positive->reference_tick+word_ticks,clock);
                const auto first=start.qualified?native_bounds(start.interval,config.acquisition.sample_rate):std::nullopt;
                const auto end=native_bounds(*verified,config.acquisition.sample_rate);
                if(first&&end&&first->first_start<end->last_start)
                    state.last_present_signal=ReceivedSignalRange{first->first_start,end->last_start};
            }
            last_positive=*verified;
            emit(source_groups,data,stop);
            if(stop.stop_requested())return;
            if(hooks.terminal&&source_groups%groups_per_interval==0) {
                const auto after=timing.predict(verified->reference_tick+word_ticks);
                const auto start=after?native_bounds(*after,config.acquisition.sample_rate):std::nullopt;
                if(start)closing=Closing{group,*verified,*start};
            }
        }
    }

    void observe_terminal(std::stop_token stop) {
        if(!closing||stop.stop_requested()||interrupted||
           raw.past()<=closing->terminal_start.last_start)return;
        const auto receipt=hooks.terminal({closing->group,closing->pilot,closing->terminal_start,next_group,
                                            {raw.first(),raw.samples()}},stop);
        if(stop.stop_requested()||receipt.outcome!=TerminalOutcome::complete||!receipt.completion_tick||
           receipt.credited_ticks<std::uint64_t(detail::physical_quiet_seconds)*config.acquisition.sample_rate||
           !(receipt.minimum_margin>required_multiple)||
           *receipt.completion_tick<closing->terminal_start.first_start||*receipt.completion_tick>raw.past()||
           receipt.credited_ticks>*receipt.completion_tick-closing->terminal_start.first_start)
            return;
        completed=receipt.completion_tick;
        state.physical_complete=true;
    }
};

ActiveFskStream::ActiveFskStream(StreamConfig config,StreamHooks hooks):
    impl_(std::make_unique<Impl>(config,std::move(hooks))) {}
ActiveFskStream::~ActiveFskStream()=default;
ActiveFskStream::ActiveFskStream(ActiveFskStream&&) noexcept=default;
ActiveFskStream& ActiveFskStream::operator=(ActiveFskStream&&) noexcept=default;
std::size_t ActiveFskStream::consume(std::span<const float> input,std::stop_token stop) {
    return impl_->consume(input,stop);
}
void ActiveFskStream::interrupt() {impl_->interrupt();}
ModemProgress ActiveFskStream::progress() const noexcept {return impl_->state;}
std::optional<std::uint64_t> ActiveFskStream::completion() const noexcept {return impl_->completed;}
std::uint64_t ActiveFskStream::raw_samples_consumed() const noexcept {return impl_->acquisition.raw_samples_consumed();}
Sample ActiveFskStream::derotate(Sample value,std::uint64_t tick,double carrier_hz) noexcept {
    if(carrier_hz==0.)return value;
    const auto cycles=std::remainder(static_cast<long double>(tick)*carrier_hz/acquisition_analysis_rate,1.L);
    return value*std::polar(1.,-2.*std::numbers::pi*static_cast<double>(cycles));
}
std::size_t ActiveFskStream::workspace_bytes() const noexcept {
    return sizeof(*this)+sizeof(Impl)+impl_->acquisition.workspace_bytes()+
        impl_->raw.workspace_bytes()+impl_->iq.workspace_bytes()+
        impl_->score_samples.capacity()*sizeof(Sample)+servo_workspace(impl_->config.acquisition.tone_count);
}

}
