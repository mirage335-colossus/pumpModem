#include "fsk_active_stream.hpp"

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
constexpr auto terminal_prefix_symbols=76U;
constexpr auto terminal_ticks=active_terminal_tone_symbols*data_samples_per_symbol;
static_assert(terminal_prefix_symbols<active_terminal_tone_symbols);
constexpr auto analysis_history=2*(group_ticks+word_ticks)+maximum_data_memory*data_samples_per_symbol;
// Ordinary pilot receipts need at most one word of lookahead. A closing
// hypothesis can defer them until the overlapping terminal prefix is scored.
constexpr unsigned maximum_pilot_lookahead_seconds=3;
constexpr std::size_t raw_chunk=4096;
constexpr std::string_view nonce_rejected="Fast FSK could not verify the protected start nonce";
constexpr std::string_view timing_exhausted="Fast FSK could not continue within its symbol timing bounds";
constexpr auto retained_symbols=active_terminal_tone_symbols+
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
    Profile maximum_startup;
    maximum_startup.fsk_tones=2;
    maximum_startup.generous_preamble=true;
    if(!hooks.acquire||!hooks.assess_pilot||!hooks.interval||
       bool(hooks.terminal)!=bool(hooks.interrupt_terminal)||
       config.maximum_path_ticks>maximum_data_memory*data_samples_per_symbol||
       !supported_tone_count(config.acquisition.tone_count)||
       config.startup_training_groups>fsk::active_practice_groups(maximum_startup)||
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

std::uint64_t native_boundary(std::uint64_t analysis_tick,std::uint32_t rate) {
    const auto seconds=analysis_tick/acquisition_analysis_rate;
    const auto fraction=((analysis_tick%acquisition_analysis_rate)*rate+acquisition_analysis_rate-1)/
        acquisition_analysis_rate;
    return seconds>(largest-fraction)/rate?largest:seconds*rate+fraction;
}

struct NextPilot {
    detail::FskTimingInterval predicted;
    std::uint64_t observed_past;
};
struct Closing {
    std::uint64_t group;
    detail::FskTimingInterval pilot;
    MarkerWindow terminal_start;
    std::optional<bool> positive_prefix;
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
    const std::size_t bits_per_group,groups_per_interval,first_data_group;
    History<float> raw;
    History<Sample> iq;
    std::vector<Sample> score_samples;
    TimingServo timing;
    PilotServo pilot;
    detail::CompletionWatch completion_watch;
    PositiveFskAcquisition acquisition;
    std::optional<detail::WaveformContext> waveform;
    std::optional<detail::WaveformContext> data_waveform;
    std::array<float,detail::waveform_nonce_bits> nonce_soft{};
    ModemProgress state;
    std::array<float,physical_interval_bits> soft{};
    std::optional<detail::FskTimingInterval> last_positive;
    std::optional<NextPilot> next_pilot;
    std::optional<Closing> closing;
    std::optional<std::uint64_t> completed;
    bool terminal_prefix_skipped=false;
    std::uint64_t activity_cursor{};
    std::array<ReceivedSignalRange,8> verified_apertures{};
    std::size_t next_verified_aperture{};
    std::uint64_t next_group=1,committed_groups=0;
    std::uint64_t lock_group{};
    long double lock_first_hi{};
    bool lock_started=false;
    double opening_input_origin{};
    double opening_origin_uncertainty{};
    std::uint64_t opening_epoch{};
    double carrier_hz=0.;
    bool interrupted=false,interval_present=false;

    Impl(StreamConfig c,StreamHooks h):
        config(validated(c,h)),hooks(std::move(h)),
        clock(relative_clock(config.acquisition.clock_bound_ppm)),
        bits_per_symbol(tone_bits(config.acquisition.tone_count)),
        bits_per_group(bits_per_symbol*maximum_data_symbols),groups_per_interval(physical_interval_bits/bits_per_group),
        first_data_group(config.startup_training_groups+detail::waveform_nonce_bits/bits_per_group),
        raw(static_cast<std::size_t>(symbol_tick(config.acquisition.sample_rate,retained_symbols))+raw_chunk),
        iq(analysis_history+config.acquisition.following_symbols*data_samples_per_symbol),
        timing(clock),pilot(config.acquisition.tone_count),completion_watch(config.acquisition.sample_rate),
        acquisition(config.acquisition,[this](const AcquisitionCandidate& candidate) {
            return accept_startup(candidate);
        },hooks.openings,hooks.preamble) {}

    // The underlying proposal API predates stop-aware verification. Borrow
    // the current synchronous consume token only during that call.
    std::stop_token input_stop;
    bool accept_startup(const AcquisitionCandidate& candidate) {
        const auto past=acquisition.raw_samples_consumed();
        const NativeSupport observed{raw.first(),raw.samples().first(static_cast<std::size_t>(past-raw.first()))};
        const auto verified=hooks.acquire({candidate,observed},input_stop);
        if(!verified||!candidate.waveform||input_stop.stop_requested()||
           !interval_within(*verified,0,candidate.first_support_tick,
                           candidate.first_support_tick+candidate.support.size())||
           verified->lo<candidate.public_first_min||verified->hi>candidate.public_first_max||
           !timing.observe(*verified))return false;
        carrier_hz=candidate.suggested_carrier_hz;
        state.carrier_error_hz=carrier_hz;
        if(!config.independent_carrier)
            state.clock_error_ppm=carrier_hz/config.acquisition.center_hz*1.e6;
        last_positive=*verified;
        waveform=candidate.waveform;
        // Back-project the verified first public pilot across the opening and
        // settling symbols. Keep this origin independent of later clock drift.
        const auto analysis_to_input=double(config.acquisition.sample_rate)/acquisition_analysis_rate;
        const auto prefix=static_cast<long double>(symbol_tick(acquisition_analysis_rate,
            fsk::active_settling_symbols+fsk::active_opening_symbols));
        const auto drift=prefix*clock*1.e-6L;
        opening_epoch=candidate.waveform->epoch();
        opening_input_origin=static_cast<double>((verified->lo+verified->hi)/2-prefix)*analysis_to_input;
        opening_origin_uncertainty=static_cast<double>((verified->hi-verified->lo)/2+drift+1)*analysis_to_input;
        return true;
    }

    void break_lock() noexcept {
        lock_started=false;
        if(state.waveform_timing)state.waveform_timing->locked_samples=0;
    }

    void note_lock(std::uint64_t group,const detail::FskTimingInterval& interval) noexcept {
        if(!state.waveform_timing)return;
        if(!lock_started||group!=lock_group+1) {
            lock_started=true;
            lock_group=group;
            lock_first_hi=interval.hi;
            state.waveform_timing->locked_samples=0;
            return;
        }
        lock_group=group;
        const auto elapsed=std::max(0.L,interval.lo-lock_first_hi);
        const auto native=elapsed*config.acquisition.sample_rate/acquisition_analysis_rate;
        state.waveform_timing->locked_samples=native>=std::numeric_limits<std::uint64_t>::max()?
            std::numeric_limits<std::uint64_t>::max():static_cast<std::uint64_t>(std::floor(native));
    }

    void reset_terminal() {
        if(!closing)return;
        closing.reset();
        hooks.interrupt_terminal();
        if(terminal_prefix_skipped)break_lock();
        terminal_prefix_skipped=false;
    }

    void interrupt(std::string_view failure={}) {
        if(interrupted||completed)return;
        interrupted=true;
        state.failure=failure;
        state.opening={};
        completion_watch.interrupt();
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
                        state.opening.stage=OpeningStage::tracking;
                    } else state.opening=acquisition.opening_progress();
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
                observe_activity(stop);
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
                    auto weight=data->soft[i]!=0.F?data->soft[i]:static_cast<float>(data->bits[i]);
                    const auto mask=data_waveform->label(detail::WaveformDomain::data,
                        committed_groups/groups_per_interval,at*maximum_data_symbols+i/bits_per_symbol,bits_per_symbol);
                    if((mask>>(bits_per_symbol-1-i%bits_per_symbol))&1U)weight=-weight;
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

    const detail::WaveformContext& references(std::uint64_t group) const {
        return group<=first_data_group?*waveform:*data_waveform;
    }

    void observe_nonce(std::uint64_t following_group,const DataDecision* data) {
        if(data) {
            const auto offset=(following_group-config.startup_training_groups-1)*bits_per_group;
            for(std::size_t i=0;i<bits_per_group;++i) {
                auto value=data->soft[i]!=0.F?data->soft[i]:static_cast<float>(data->bits[i]);
                const auto mask=waveform->label(detail::WaveformDomain::nonce,0,(offset+i)/bits_per_symbol,
                    bits_per_symbol);
                if((mask>>(bits_per_symbol-1-i%bits_per_symbol))&1U)value=-value;
                nonce_soft[offset+i]=value;
            }
        }
        if(following_group!=first_data_group)return;
        const auto nonce=detail::decode_waveform_nonce(nonce_soft);
        if(!nonce) {interrupt(nonce_rejected);return;}
        data_waveform=waveform->with_nonce(*nonce);
        state.waveform_timing=WaveformTiming{opening_epoch,*nonce,opening_input_origin,0,
            opening_origin_uncertainty};
        break_lock();
        if(hooks.establish_nonce)hooks.establish_nonce(*data_waveform);
        if(hooks.activity)reset_loss_monitor();
    }

    void reset_loss_monitor() {
        activity_cursor=raw.past();
        completion_watch.arm(activity_cursor);
    }

    void complete(std::uint64_t tick) {
        completed=tick;
        state.physical_complete=true;
    }

    void observe_activity(std::stop_token stop) {
        using Lock=detail::CompletionWatch::Lock;
        if(completed||!completion_watch.armed())return;
        const auto rate=config.acquisition.sample_rate;
        const auto aperture=activity_aperture(rate);
        // Raw history covers several seconds, while a cursor advances on
        // each delivered block. If support was dropped, count no lost PCM.
        if(activity_cursor<raw.first()) {
            reset_loss_monitor();
            return;
        }
        auto activity_past=raw.past();
        if(next_pilot) {
            // Leave time for a scheduled pilot to certify its own aperture.
            // The cap prevents a wide or stalled hypothesis from hiding PCM.
            auto first=next_pilot->predicted;
            if(last_positive&&last_positive->reference_tick+group_ticks==first.reference_tick) {
                // The following pilot can also verify the intervening DATA,
                // but only when the preceding pilot was observed in sequence.
                const auto data=timing.predict(last_positive->reference_tick+word_ticks);
                if(data)first=*data;
            }
            const auto earliest=native_bounds(first,rate);
            const auto cap=std::uint64_t(rate)*maximum_pilot_lookahead_seconds;
            const auto lower=activity_past>cap?activity_past-cap:0;
            if(earliest)activity_past=std::min(activity_past,std::max(lower,earliest->first_start));
        }
        while(activity_cursor<=activity_past&&aperture<=activity_past-activity_cursor&&!stop.stop_requested()) {
            const auto start=activity_cursor;
            const auto samples=raw.samples().subspan(static_cast<std::size_t>(start-raw.first()),aperture);
            activity_cursor+=aperture;
            auto verified=Lock::unlocked;
            for(const auto& support:verified_apertures) {
                if(support.first<=start&&support.past_last>=activity_cursor) {
                    verified=Lock::locked;
                    break;
                }
                if(support.first<activity_cursor&&support.past_last>start)verified=Lock::possible;
            }
            if(completion_watch.observe(activity_cursor,hooks.activity({start,samples},verified))) {
                complete(activity_cursor);
                return;
            }
        }
    }

    void note_verified_aperture(const ReceivedSignalRange& analysis) {
        if(analysis.first<iq.first()||analysis.past_last>iq.past()||analysis.first>=analysis.past_last)return;
        const auto rate=config.acquisition.sample_rate;
        const auto first=native_boundary(analysis.first,rate);
        const auto past=native_boundary(analysis.past_last,rate);
        if(past<=activity_cursor||past>raw.past())return;
        // Four groups of receipts cover more than five seconds at the fixed
        // group cadence, longer than the maximum unscored native history.
        verified_apertures[next_verified_aperture]={first,past};
        next_verified_aperture=(next_verified_aperture+1)%verified_apertures.size();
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

    std::optional<bool> terminal_prefix(std::stop_token stop) {
        if(closing->positive_prefix)return closing->positive_prefix;
        constexpr auto prefix_ticks=terminal_prefix_symbols*data_samples_per_symbol;
        const auto reference=closing->pilot.reference_tick+word_ticks;
        if(reference>largest-prefix_ticks)return false;
        const auto start=timing.predict(reference);
        const auto end=timing.predict(reference+prefix_ticks);
        if(!start||!end||start->lo<0.L||end->hi>=largest-config.maximum_path_ticks)return false;
        if(iq.past()<std::ceil(end->hi+config.maximum_path_ticks))return {};
        const auto word=active_terminal_word(*data_waveform,closing->group,config.acquisition.tone_count);
        const auto prefix=propose_positive_pilot({iq.first(),iq.samples()},
            {static_cast<std::uint64_t>(std::floor(start->lo)),static_cast<std::uint64_t>(std::ceil(start->hi))},
            {config.maximum_path_ticks,config.acquisition.carrier_half_span_hz,0.,
             config.acquisition.clock_bound_ppm,-carrier_hz,config.acquisition.tone_count,config.acquisition.center_hz},
            stop,std::span(word).first(terminal_prefix_symbols));
        if(stop.stop_requested())return {};
        // An apparent short ordinary word can occur inside an addressed
        // terminal. The stronger prefix reserves only its overlapping
        // pilot apertures. It cannot establish physical completion.
        closing->positive_prefix=prefix&&prefix->tone_strength>=.70&&prefix->tone_contrast>=.90;
        return closing->positive_prefix;
    }

    void advance_pilots(std::stop_token stop) {
        while(!stop.stop_requested()&&!interrupted) {
            if(!next_pilot)next_pilot=target();
            if(!next_pilot) {interrupt(timing_exhausted);return;}
            if(iq.past()<next_pilot->observed_past)return;
            const auto predicted=next_pilot->predicted;
            if(closing&&predicted.reference_tick-closing->pilot.reference_tick<word_ticks+terminal_ticks) {
                const auto prefix=terminal_prefix(stop);
                if(!prefix)return;
                if(*prefix) {
                    // This short authenticated prefix reserves its overlapping
                    // pilot aperture but does not itself prove physical end.
                    // Keep the last real servo span until the terminal ledger
                    // confirms completion or rejects this hypothesis.
                    terminal_prefix_skipped=true;
                    ++next_group;
                    next_pilot.reset();
                    continue;
                }
            }
            next_pilot.reset();
            const auto group=next_group++;
            if(group>first_data_group&&!data_waveform) {interrupt(nonce_rejected);return;}
            if(predicted.hi<iq.first()) {
                if(!terminal_prefix_skipped)break_lock();
                if(group==first_data_group)observe_nonce(group,nullptr);
                continue;
            }
            const auto grid=block_grid(predicted);
            const auto analysis=AnalysisSupport{iq.first(),iq.samples()};
            auto assessment=hooks.assess_pilot({group,predicted,last_positive,grid,analysis,
                                                {raw.first(),raw.samples()},&references(group)},stop);
            if(stop.stop_requested())return;
            if(!assessment.positive_timing||
               !interval_within(*assessment.positive_timing,predicted.reference_tick,iq.first(),iq.past())||
               !timing.observe(*assessment.positive_timing)) {
                if(!terminal_prefix_skipped)break_lock();
                if(group==first_data_group)observe_nonce(group,nullptr);
                continue;
            }
            const auto verified=timing.predict(predicted.reference_tick);
            if(!verified) {break_lock();interrupt(timing_exhausted);return;}
            if(group<=config.startup_training_groups) {
                break_lock();
                last_positive=*verified;
                continue;
            }
            ServoDecision result;
            if(grid&&assessment.bracket_allowance&&!(assessment.prefer_local_data&&assessment.local_data)) {
                const auto scored=rotate_window(analysis,grid->first_tick,group_ticks+word_ticks,
                    assessment.carrier_offset_hz,score_samples);
                const auto earlier=active_pilot_word(references(group-1),group-1,config.acquisition.tone_count);
                const auto later=active_pilot_word(references(group),group,config.acquisition.tone_count);
                result=pilot.score(scored,*grid,*assessment.bracket_allowance,stop,earlier,later);
            }
            if(!(result.leading_word_consistent&&result.following_word_consistent&&
                 result.data.bit_count==bits_per_group)&&assessment.local_data)
                result={true,true,*assessment.local_data};
            if(stop.stop_requested())return;
            const auto* data=result.leading_word_consistent&&result.following_word_consistent&&
                result.data.bit_count==bits_per_group?&result.data:nullptr;
            if(group<=first_data_group) {
                break_lock();
                last_positive=*verified;
                observe_nonce(group,data);
                continue;
            }
            note_lock(group,*verified);
            const auto source_groups=group-first_data_group;
            if(completion_watch.armed()) {
                if(assessment.observed_pilot)note_verified_aperture(*assessment.observed_pilot);
                if(data&&assessment.observed_data)note_verified_aperture(*assessment.observed_data);
            }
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
                if(start) {
                    reset_terminal();
                    closing=Closing{group,*verified,*start,{}};
                }
            }
        }
    }

    void observe_terminal(std::stop_token stop) {
        if(!closing||stop.stop_requested()||interrupted||
           raw.past()<=closing->terminal_start.last_start)return;
        const auto receipt=hooks.terminal({closing->group,closing->pilot,closing->terminal_start,next_group,
                                            {raw.first(),raw.samples()},{iq.first(),iq.samples()}},stop);
        if(stop.stop_requested())return;
        if(receipt.outcome==TerminalOutcome::missing_terminal) {
            reset_terminal();
            return;
        }
        if(receipt.outcome!=TerminalOutcome::complete||!receipt.completion_tick||
           !(receipt.minimum_margin>required_multiple)||
           *receipt.completion_tick<closing->terminal_start.last_start||*receipt.completion_tick>raw.past())
            return;
        complete(*receipt.completion_tick);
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
