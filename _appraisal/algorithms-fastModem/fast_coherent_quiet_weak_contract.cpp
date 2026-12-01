#include "fast/coherent_quiet_observer.hpp"
#include "fast/coherent_quiet_curve.hpp"
#include "fast/coherent_quiet_schedule.hpp"
#include "historical_v6_references.hpp"
#include "fast_coherent_clock_threshold.hpp"
#include "fast_coherent_clock_generalized.hpp"
#include "datapump/fast/profile.hpp"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Actual Observer/Schedule component checks. Acquisition and initial/restored
// tracking hints are externally supplied favorable oracles. Samples below are
// synthetic filtered complex observations, not Transmitter/PCM/channel output.
// No received length, EOF, codec decision or alternate detector authorizes end.
namespace {
using namespace datapump::fast;
using namespace datapump::fast::detail;
using C = std::complex<double>;
using R = long double;
constexpr std::uint64_t seed = 431;
constexpr std::uint64_t anchor_source = 63;
constexpr double anchor_tick = 8192. + 63. * 32.;
constexpr double nominal_period = 32.;
constexpr double actual_period = 32. * (1. + 150.e-6);
constexpr double live_seconds = 20.;
constexpr double wrong_hint_begin_seconds = 5., wrong_hint_end_seconds = 10.;
constexpr double wrong_hint_ticks = 12.;
constexpr double flat_radius = 2., peak_radius = 6., noise_amplitude = .01;
constexpr double support_symbols = 8.;
constexpr ChannelBounds admitted{300., 0., 0.};
unsigned assertions = 0;

void require(bool condition, const char* message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}

std::uint64_t ceiling_tick(double value) {
    if (!std::isfinite(value) || value < 0. || value >= double(std::uint64_t{1} << 51))
        throw std::runtime_error("Synthetic component coordinate exceeded its fixed native range");
    return static_cast<std::uint64_t>(std::ceil(value));
}

double source_time(std::uint64_t source) {
    if (source < anchor_source) throw std::runtime_error("Synthetic public event predates acquisition anchor");
    // The true clock is anchored at source63, not at source0.
    return anchor_tick + double(source - anchor_source) * actual_period;
}

Profile fixture_profile() {
    auto p = capacity_profile(Channel::wire);
    p.constellation = 256;
    p.symbol_rate = 1500.;
    p.rolloff = .20;
    p.pilot_spacing_symbols = 32;
    validate(p);
    return p;
}

struct Event {
    std::uint64_t source = 0, covered_first = 0, covered_past_last = 0;
    C known{};
    double time = 0.;
    std::size_t public_index = 0;
    bool live = false;
};

std::vector<Event> public_calendar(const SingleCarrierSchedule& schedule,
    double live_end, double last_event_time) {
    // Source zero is the first symbol of ordinal0's marker. The supplied
    // acquisition receipt intentionally anchors that marker's last symbol63.
    std::vector<Event> events;
    std::uint64_t interval_first = 0;
    for (std::size_t ordinal = 0;; ++ordinal) {
        const auto count = schedule.interval_symbols(ordinal);
        const auto marker = schedule.marker_symbols(ordinal);
        for (std::size_t position = ordinal == 0 ? 64 : 0; position < count; ++position) {
            const auto source = interval_first + position;
            const auto time = source_time(source);
            if (time > last_event_time) return events;
            const auto actual = fast_historical::position(schedule,ordinal,position);
            if (actual.kind == SingleCarrierSchedule::Kind::data) continue;
            Event event{source, source, source + 1, actual.known_value, time, events.size(),
                time + peak_radius <= live_end};
            if (actual.kind == SingleCarrierSchedule::Kind::pilot) {
                const auto local = position - marker;
                const auto group = local / (schedule.pilot_stride + schedule.pilot_count);
                const auto available = std::min(schedule.pilot_stride,
                    schedule.data_symbols - group * schedule.pilot_stride);
                const auto pilot_first = interval_first + marker +
                    group * (schedule.pilot_stride + schedule.pilot_count) + available;
                event.covered_first = pilot_first - available;
                event.covered_past_last = pilot_first + schedule.pilot_count;
            }
            events.push_back(event);
        }
        interval_first += count;
    }
}

enum class Signal { moderate_live, single_elevated_fragment };

class SyntheticHistory {
public:
    SyntheticHistory(std::size_t capacity, const std::vector<Event>& calendar, Signal signal)
        : samples_(capacity), events_(calendar), signal_(signal) {}

    void advance(std::uint64_t end) {
        if (end < past_last_) throw std::runtime_error("Synthetic observation clock moved backwards");
        while (past_last_ < end) {
            const auto time = double(past_last_);
            while (first_peak_ < events_.size() && events_[first_peak_].time + peak_radius < time)
                ++first_peak_;
            C value = background();
            for (auto i = first_peak_; i < events_.size() && events_[i].time - peak_radius <= time; ++i) {
                const auto& event = events_[i];
                const bool active = signal_ == Signal::moderate_live ? event.live : event.public_index / 16 == 7;
                if (!active) continue;
                const auto distance = std::abs(time - event.time);
                double envelope = 1.;
                if (distance > flat_radius) {
                    const auto u = (distance - flat_radius) / (peak_radius - flat_radius);
                    envelope = 1. - 3. * u * u + 2. * u * u * u;
                }
                const auto alternating = event.public_index % 16 & 1 ? -1. : 1.;
                const auto amplitude = signal_ == Signal::moderate_live ?
                    std::sqrt(.45) + alternating * std::sqrt(.55) : 2.;
                value += event.known * (amplitude * envelope);
            }
            samples_[past_last_ % samples_.size()] = value;
            ++past_last_;
        }
    }

    CoherentQuietHistory view() const { return {samples_, past_last_}; }
    std::size_t capacity() const { return samples_.size(); }
    std::uint64_t past_last() const { return past_last_; }

private:
    std::uint64_t next() {
        auto value = (state_ += 0x9e3779b97f4a7c15ULL);
        value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
        return value ^ (value >> 31);
    }
    C background() {
        const auto u = std::ldexp(static_cast<double>((next() >> 12) + 1), -52);
        const auto angle = 2. * std::numbers::pi * std::ldexp(static_cast<double>(next() >> 11), -53);
        return std::polar(noise_amplitude * std::sqrt(-std::log(u)), angle);
    }
    std::vector<C> samples_;
    const std::vector<Event>& events_;
    Signal signal_;
    std::uint64_t state_ = seed, past_last_ = 0;
    std::size_t first_peak_ = 0;
};

struct Metrics {
    std::uint64_t public_events = 0, wrong_hint_events = 0;
    std::uint64_t receipts_after_restore_before_tail = 0, receipts_after_restore_final = 0;
    std::uint64_t last_live_event_source = 0;
    std::uint64_t diagnostic_observation_end_tick = 0, diagnostic_extra_observation_ticks = 0;
    bool last_live_recorded = false;
    std::size_t peak_workspace = 0;
    CoherentQuietObserverProgress previous{}, last_live{};
};

void check_receipts(CoherentQuietObserver& observer, Metrics& metrics) {
    const auto progress = observer.progress();
    require(progress.timing_receipts >= metrics.previous.timing_receipts,
        "Observer timing receipt count moved backwards");
    if (progress.timing_receipts != metrics.previous.timing_receipts) {
        require(progress.timing_receipts == metrics.previous.timing_receipts + 1,
            "Event cadence skipped a receipt that this fixture needed to inspect");
        require(progress.receipt_first_source >= metrics.previous.receipt_past_last_source &&
            progress.receipt_first_tick >= metrics.previous.receipt_past_last_tick &&
            progress.receipt_first_source < progress.receipt_past_last_source &&
            progress.receipt_first_tick < progress.receipt_past_last_tick,
            "Timing receipt reused source or physical support from its predecessor");
    }
    require(progress.certificate_contradictions == 0, "Point evidence contradicted its full timing family");
    require(progress.stale_units == 0, "Bounded circular history lost required public input");
    require(progress.maximum_support_span <= observer.history_capacity() &&
        progress.support_limit_failures == 0 && !progress.support_limited,
        "Transported timing exceeded fixed observed-history support");
    metrics.previous = progress;
    metrics.peak_workspace = std::max(metrics.peak_workspace, observer.workspace_bytes());
}

void report(const char* label, const char* outcome, const CoherentQuietObserver& observer,
    const SyntheticHistory& history, const Metrics& metrics, double width_bound,
    std::uint64_t tail_begin, std::uint64_t tail_allowance) {
    const auto p = observer.progress();
    std::cout << std::setprecision(17) << "coherent_weak_component label=" << label << " outcome=" << outcome
        << " acquisition_oracle=1 tracking_hint_oracle=1 component_only=1 PCM=0 native_modulation_trial=0"
        << " whole_receiver_qualified=0"
        << " seed=" << seed << " anchor_source=" << anchor_source << " anchor_true_tick=" << anchor_tick
        << " nominal_period=" << nominal_period << " actual_period=" << actual_period
        << " declared_main_live_seconds=" << live_seconds << " tail_begin_tick=" << tail_begin
        << " tail_allowance_ticks=" << tail_allowance << " observed_past_last=" << history.past_last()
        << " canonical_tail_deadline=" << (tail_begin + tail_allowance)
        << " diagnostic_observation_end_tick=" << metrics.diagnostic_observation_end_tick
        << " diagnostic_extra_observation_ticks=" << metrics.diagnostic_extra_observation_ticks
        << " observed_at_completion_tick=" << (observer.complete() ? history.past_last() : 0)
        << " public_events=" << metrics.public_events << " wrong_hint_events=" << metrics.wrong_hint_events
        << " receipts_after_restore_before_tail=" << metrics.receipts_after_restore_before_tail
        << " receipts_after_restore_final=" << metrics.receipts_after_restore_final
        << " last_live_recorded=" << metrics.last_live_recorded
        << " last_live_event_source=" << metrics.last_live_event_source
        << " last_live_timing_receipts=" << metrics.last_live.timing_receipts
        << " last_live_anchor_source=" << metrics.last_live.anchor_source
        << " last_live_anchor_width=" << metrics.last_live.anchor_width
        << " point_calls=" << p.point_calls << " full_calls=" << p.family_calls
        << " timing_receipts=" << p.timing_receipts << " anchor_contractions=" << p.anchor_contractions
        << " receipt_first_source=" << p.receipt_first_source << " receipt_past_last_source=" << p.receipt_past_last_source
        << " receipt_first_tick=" << p.receipt_first_tick << " receipt_past_last_tick=" << p.receipt_past_last_tick
        << " last_anchor_source=" << p.anchor_source << " anchor_width=" << p.anchor_width
        << " maximum_anchor_width=" << p.maximum_anchor_width << " fixture_width_bound=" << width_bound
        << " maximum_cells=" << p.maximum_evaluated_cells << " contradictions=" << p.certificate_contradictions
        << " stale_units=" << p.stale_units << " history_capacity=" << history.capacity()
        << " maximum_support_span=" << p.maximum_support_span
        << " support_limit_failures=" << p.support_limit_failures << " support_limited=" << p.support_limited
        << " peak_workspace_bytes=" << metrics.peak_workspace << " complete=" << observer.complete()
        << " completion_tick=" << observer.completion_input_tick().value_or(0) << '\n';
}

void initialize(CoherentQuietObserver& observer, SyntheticHistory& history, Metrics& metrics) {
    const auto consumed = ceiling_tick(anchor_tick + support_symbols * nominal_period);
    history.advance(consumed);
    observer.acquisition_anchor(anchor_source, anchor_tick - .5, anchor_tick + .5, consumed);
    observer.tracking_hint(anchor_source, anchor_tick, actual_period, 0.);
    metrics.previous = observer.progress();
}

// Direct finite-kernel calculation for ONE actual retained leaf. This is a
// causal bound diagnostic, not another modem, mesh, or operational decision.
R local_derivative(CoherentQuietHistory input,std::uint64_t reference,R low,R high) {
    low+=reference;high+=reference;
    if(!std::isfinite(low)||!std::isfinite(high)||low<1||low>high||high>=R(std::uint64_t{1}<<51))
        throw std::runtime_error("Clock locality diagnostic has invalid native coordinates");
    const auto first=static_cast<std::uint64_t>(std::floor(low));
    const auto last=static_cast<std::uint64_t>(std::floor(high));
    const auto retained=input.past_last_tick>input.ring.size()?input.past_last_tick-input.ring.size():0;
    if(first-1<retained||last+3>input.past_last_tick)
        throw std::runtime_error("Clock locality diagnostic lacks actual cubic support");
    R maximum=0;
    const auto at=[&](std::uint64_t t) {return input.ring[t%input.ring.size()];};
    for(auto i=first;i<=last;++i) {
        const auto a=at(i-1),b=at(i),c=at(i+1),d=at(i+2);
        for(const auto value:{a,b,c,d})if(!std::isfinite(value.real())||!std::isfinite(value.imag()))
            throw std::runtime_error("Clock locality encountered nonfinite observed input");
        const auto f0=std::max(R(0),low-i),f1=std::min(R(1),high-i);
        const auto component=[&](R a,R b,R c,R d) {
            const auto A=(c-a)/2,B=a-2.5L*b+2*c-d/2,C=1.5L*(b-c)+(d-a)/2;
            const auto value=[&](R f){return A+2*B*f+3*C*f*f;};
            auto bound=std::max(std::abs(value(f0)),std::abs(value(f1)));
            if(C!=0) {const auto stationary=-B/(3*C);
                if(stationary>f0&&stationary<f1)bound=std::max(bound,std::abs(value(stationary)));}
            return bound+1024*std::numeric_limits<double>::epsilon()*
                (std::abs(a)+std::abs(b)+std::abs(c)+std::abs(d));
        };
        maximum=std::max(maximum,component(a.real(),b.real(),c.real(),d.real())+
            component(a.imag(),b.imag(),c.imag(),d.imag()));
    }
    return std::nextafter(maximum,std::numeric_limits<R>::infinity());
}

R local_clock_error(CoherentQuietHistory input,const CoherentQuietCurveCacheView& view,
    const CoherentQuietCurve& curve,bool raw,R low,R high) {
    const auto& word=view.word;const auto& d=curve.diagnostics();
    const auto middle=R(word.symbol_offsets.back())/2;
    R squared=0;
    for(std::size_t k=0;k<word.count;++k) {
        R error=0;
        const auto taps=raw?std::size_t{1}:word.filter_taps;
        for(std::size_t j=0;j<taps;++j) {
            const auto w=raw?C(1):word.weights[j];
            const auto weight=std::abs(R(w.real()))+std::abs(R(w.imag()));if(weight==0)continue;
            const auto lever=R(word.symbol_offsets[k])-middle+(raw?0:(R(j)-R(taps/2))*.5L);
            const auto shift=lever*d.nominal_period;
            const auto radius=std::abs(lever)*d.delta_period;
            const auto slack=1024*std::numeric_limits<double>::epsilon()*
                (std::max(std::abs(low),std::abs(high))+std::abs(shift)+radius+1);
            const auto derivative=local_derivative(input,view.reference_tick,
                low+shift-radius-slack,high+shift+radius+slack);
            error+=weight*std::abs(lever)*derivative;
        }
        squared+=error*error;
    }
    return std::nextafter(d.delta_period*std::sqrt(squared),std::numeric_limits<R>::infinity());
}

R angular_bound(R q,R n_lower,R clock,R native,R phase) {
    if(!(n_lower>0))return 1;
    const auto e=(clock+native)/std::sqrt(n_lower)+phase;
    if(!std::isfinite(e)||e>=1||e*e>=1-q)return 1;
    const auto bound=std::pow(std::sqrt(q)*std::sqrt(1-e*e)+std::sqrt(1-q)*e,2);
    return std::min(R(1),std::nextafter(bound+1024*std::numeric_limits<double>::epsilon()*(1+bound),
        std::numeric_limits<R>::infinity()));
}

struct LocalCurveBound {
    R upper=0,nominal=0,n_lower=std::numeric_limits<R>::infinity();
    R global_clock=0,local_clock=0,native=0;
    std::size_t segments=0;
};
LocalCurveBound local_curve_bound(CoherentQuietHistory input,const CoherentQuietCurveCacheView& view,
    const CoherentQuietCurve& curve,bool raw) {
    LocalCurveBound result;
    if(!raw&&std::all_of(view.word.weights.begin(),view.word.weights.begin()+view.word.filter_taps,
        [](C value){return value==C{};}))return result;
    for(const auto& segment:curve.intervals())if(segment.high>=view.low&&segment.low<=view.high) {
        const auto low=std::max(segment.low,view.low),high=std::min(segment.high,view.high);
        const auto error=local_clock_error(input,view,curve,raw,low,high);
        const auto& d=curve.diagnostics();
        result.nominal=std::max(result.nominal,segment.nominal_q);
        result.n_lower=std::min(result.n_lower,segment.n_lower);
        result.global_clock=std::max(result.global_clock,d.clock_error);
        result.native=std::max(result.native,segment.native_error);
        result.local_clock=std::max(result.local_clock,error);++result.segments;
        result.upper=std::max(result.upper,angular_bound(segment.nominal_q,segment.n_lower,error,
            segment.native_error,d.phase_error));
    }
    return result;
}

std::pair<R,R> bridge_increment(R u,R length,CoherentQuietCell admitted_cell,CoherentQuietCell secant) {
    const auto v=std::abs(u),l=R(admitted_cell.period_low),h=R(admitted_cell.period_high);
    auto low=std::max(l*v,R(secant.period_low)*length-h*(length-v));
    auto high=std::min(h*v,R(secant.period_high)*length-l*(length-v));
    if(v>length||low>high)throw std::runtime_error("Variable-clock bridge has invalid source or secant support");
    const auto rounding=1024*std::numeric_limits<double>::epsilon()*
        (std::abs(l*v)+std::abs(h*v)+std::abs(R(secant.period_low)*length)+
         std::abs(R(secant.period_high)*length)+h*length+1);
    low-=rounding;high+=rounding;
    return u>=0?std::pair{low,high}:std::pair{-high,-low};
}

R target_sample_metric(CoherentQuietHistory input,std::uint64_t reference,R low,R high,
    std::uint64_t& checked_first,std::uint64_t& checked_past_last) {
    low+=reference;high+=reference;
    if(!std::isfinite(low)||!std::isfinite(high)||low<1||low>high||high>=R(std::uint64_t{1}<<51))
        throw std::runtime_error("Variable-clock target has invalid native coordinates");
    const auto first=static_cast<std::uint64_t>(std::floor(low)),last=static_cast<std::uint64_t>(std::floor(high));
    const auto retained=input.past_last_tick>input.ring.size()?input.past_last_tick-input.ring.size():0;
    if(first-1<retained||last+3>input.past_last_tick)
        throw std::runtime_error("Variable-clock target lacks observed cubic neighbors");
    checked_first=std::min(checked_first,first-1);checked_past_last=std::max(checked_past_last,last+3);
    R metric=0;
    for(auto at=first;at<=last;++at) {
        R value=0;
        for(const auto t:{at-1,at,at+1,at+2}) {
            const auto sample=input.ring[t%input.ring.size()];
            if(!std::isfinite(sample.real())||!std::isfinite(sample.imag()))
                throw std::runtime_error("Variable-clock target encountered nonfinite observed input");
            value+=std::abs(R(sample.real()))+std::abs(R(sample.imag()));
        }
        metric=std::max(metric,value);
    }
    return std::nextafter(metric,std::numeric_limits<R>::infinity());
}

struct WarpCurveBound {
    R upper=0,nominal=0,n_lower=std::numeric_limits<R>::infinity();
    R warp_error=0,target_native=0,reference_native=0,maximum_residual=0,phase=0;
    std::uint64_t checked_first=std::numeric_limits<std::uint64_t>::max(),checked_past_last=0;
};

WarpCurveBound bridge_curve_bound(CoherentQuietHistory input,const CoherentQuietWord& original,
    std::uint64_t reference,CoherentQuietCell admitted_cell,CoherentQuietCell leaf,R length,bool raw,
    const CoherentQuietCurve* reference_curve=nullptr) {
    if(!raw&&std::all_of(original.weights.begin(),original.weights.begin()+original.filter_taps,
        [](C value){return value==C{};}))return {};
    const auto pc=reference_curve?double(reference_curve->diagnostics().nominal_period):
        std::midpoint(leaf.period_low,leaf.period_high);
    const auto word_mid=R(original.first_symbol_offset)+R(original.symbol_offsets.back())/2;
    auto descriptor=original;descriptor.first_symbol_offset=-double(descriptor.symbol_offsets.back())/2;
    auto numerical=leaf;
    // Reference only: the bridge residual below already includes full Pleaf
    // and both inter-word and intra-word variation. Do not charge them twice.
    numerical.center_low=std::nextafter(double(R(leaf.center_low)+word_mid*pc),-
        std::numeric_limits<double>::infinity());
    numerical.center_high=std::nextafter(double(R(leaf.center_high)+word_mid*pc),
        std::numeric_limits<double>::infinity());
    numerical.period_low=numerical.period_high=pc;
    std::unique_ptr<CoherentQuietCurve> owned;
    if(!reference_curve) {
        owned=std::make_unique<CoherentQuietCurve>(input,descriptor,raw,reference,numerical,pc);
        reference_curve=owned.get();
    }
    WarpCurveBound result;
    result.phase=R(original.symbol_offsets.back())/2*admitted_cell.period_high*
        std::max(std::abs(R(admitted_cell.frequency_low)),std::abs(R(admitted_cell.frequency_high)));
    for(const auto& segment:reference_curve->intervals()) {
        const auto t_low=std::max(R(leaf.center_low),segment.low-word_mid*pc);
        const auto t_high=std::min(R(leaf.center_high),segment.high-word_mid*pc);
        if(t_low>t_high)continue;
        R warp_squared=0,target_native_squared=0;
        for(std::size_t k=0;k<original.count;++k) {
            R error=0,target_native=0;
            const auto taps=raw?std::size_t{1}:original.filter_taps;
            for(std::size_t j=0;j<taps;++j) {
                const auto w=raw?C(1):original.weights[j];
                const auto weight=std::abs(R(w.real()))+std::abs(R(w.imag()));if(weight==0)continue;
                const auto u=R(original.first_symbol_offset)+original.symbol_offsets[k]+
                    (raw?0:(R(j)-R(taps/2))*.5L);
                const auto [increment_low,increment_high]=bridge_increment(u,length,admitted_cell,leaf);
                const auto nominal=u*pc;
                const auto residual=std::max(std::abs(increment_low-nominal),std::abs(increment_high-nominal));
                result.maximum_residual=std::max(result.maximum_residual,residual);
                const auto coordinate_guard=1024*std::numeric_limits<double>::epsilon()*
                    (std::max(std::abs(t_low),std::abs(t_high))+std::abs(nominal)+
                     std::max(std::abs(increment_low),std::abs(increment_high))+1);
                const auto derivative=local_derivative(input,reference,
                    t_low+std::min(nominal,increment_low)-coordinate_guard,
                    t_high+std::max(nominal,increment_high)+coordinate_guard);
                const auto target_metric=target_sample_metric(input,reference,
                    t_low+increment_low-coordinate_guard,t_high+increment_high+coordinate_guard,
                    result.checked_first,result.checked_past_last);
                error+=weight*residual*derivative;
                target_native+=weight*(1024*std::numeric_limits<double>::epsilon()*target_metric+
                    coordinate_guard*derivative);
            }
            warp_squared+=error*error;target_native_squared+=target_native*target_native;
        }
        const auto warp=std::nextafter(std::sqrt(warp_squared),std::numeric_limits<R>::infinity());
        const auto target=std::nextafter(std::sqrt(target_native_squared),std::numeric_limits<R>::infinity());
        result.upper=std::max(result.upper,angular_bound(segment.nominal_q,segment.n_lower,warp,
            segment.native_error+target,result.phase));
        result.nominal=std::max(result.nominal,segment.nominal_q);result.n_lower=std::min(result.n_lower,segment.n_lower);
        result.warp_error=std::max(result.warp_error,warp);result.target_native=std::max(result.target_native,target);
        result.reference_native=std::max(result.reference_native,segment.native_error);
    }
    return result;
}

void inspect_local_word_clock(CoherentQuietHistory input,const CoherentQuietUnit& unit,
    std::uint64_t reference,CoherentQuietCell request,CoherentQuietCell leaf,
    const CoherentQuietCurveCache& cache,R unit_length,double actual_affine_point_mean) {
    R mean=0,maximum=0;
    std::size_t reused=0,fallbacks=0;
    std::array<R,8> variable_bounds{};
    std::array<bool,2> threshold_strict{};
    std::array<R,2> threshold_caps{1,1};
    namespace generalized=datapump::fast::appraisal::clock_generalized;
    generalized::Work generalized_work;
    std::array<bool,2> generalized_strict{};
    for(std::size_t k=0;k<unit.words.size();++k) {
        const auto actual=cache.diagnostic_view(k,leaf);
        if(!actual)throw std::runtime_error("Local-word clock diagnostic lost its actual cached reference");
        const auto& word=unit.words[k];
        const auto midpoint=R(word.first_symbol_offset)+R(word.symbol_offsets.back())/2;
        const auto [midpoint_low,midpoint_high]=bridge_increment(midpoint,unit_length,request,leaf);
        const auto displacement=reference>=actual->reference_tick?R(reference-actual->reference_tick):
            -R(actual->reference_tick-reference);
        auto local=request;
        local.center_low=std::nextafter(double(displacement+leaf.center_low+midpoint_low),-
            std::numeric_limits<double>::infinity());
        local.center_high=std::nextafter(double(displacement+leaf.center_high+midpoint_high),
            std::numeric_limits<double>::infinity());
        auto descriptor=actual->word;
        descriptor.first_symbol_offset=-double(descriptor.symbol_offsets.back())/2;
        const auto local_length=R(descriptor.symbol_offsets.back())+R(descriptor.filter_taps/2);
        const auto branch=[&](bool raw,const CoherentQuietCurve* existing) {
            std::unique_ptr<CoherentQuietCurve> fallback;
            if(!existing||local.center_low<existing->low()||local.center_high>existing->high()) {
                auto numerical=local;
                const auto p0=double(actual->raw->diagnostics().nominal_period);
                numerical.period_low=numerical.period_high=p0;
                fallback=std::make_unique<CoherentQuietCurve>(input,descriptor,raw,actual->reference_tick,
                    numerical,p0);
                existing=fallback.get();++fallbacks;
            } else ++reused;
            // With local secant unconstrained beyond [Plo,Phi], the bridge
            // reduces exactly to the instantaneous local increment interval.
            return bridge_curve_bound(input,descriptor,actual->reference_tick,request,local,local_length,raw,existing);
        };
        auto detail=branch(true,actual->raw);
        if(actual->filtered) {
            const auto filtered=branch(false,actual->filtered);
            detail.upper=std::max(detail.upper,filtered.upper);detail.nominal=std::max(detail.nominal,filtered.nominal);
            detail.n_lower=std::min(detail.n_lower,filtered.n_lower);detail.warp_error=std::max(detail.warp_error,filtered.warp_error);
            detail.target_native=std::max(detail.target_native,filtered.target_native);
            detail.reference_native=std::max(detail.reference_native,filtered.reference_native);
            detail.maximum_residual=std::max(detail.maximum_residual,filtered.maximum_residual);
            detail.checked_first=std::min(detail.checked_first,filtered.checked_first);
            detail.checked_past_last=std::max(detail.checked_past_last,filtered.checked_past_last);
        }
        mean+=detail.upper;maximum=std::max(maximum,detail.upper);
        variable_bounds[k]=detail.upper;
        std::cout<<"coherent_clock_local_word index="<<k<<" source_midpoint="<<midpoint
            <<" reachable_midpoint_low="<<local.center_low<<" reachable_midpoint_high="<<local.center_high
            <<" midpoint_input_reference="<<actual->reference_tick
            <<" local_extended_span="<<local_length<<" local_residual_ticks="<<detail.maximum_residual
            <<" nominal_q_upper="<<detail.nominal<<" n_lower="<<detail.n_lower
            <<" local_warp_error="<<detail.warp_error<<" target_native_error="<<detail.target_native
            <<" reference_native_error="<<detail.reference_native<<" full_Phi_CFO_error="<<detail.phase
            <<" upper="<<detail.upper<<" target_checked_first="<<detail.checked_first
            <<" target_checked_past_last="<<detail.checked_past_last<<'\n';
        if(k==6||k==7) {
            namespace threshold=datapump::fast::appraisal::clock_threshold;
            const auto affine_period=std::midpoint(leaf.period_low,leaf.period_high);
            const auto affine_center=displacement+std::midpoint(leaf.center_low,leaf.center_high)+midpoint*affine_period;
            const threshold::Input calculation{input,actual->word,actual->raw,actual->reference_tick,
                local.center_low,local.center_high,request.period_low,request.period_high,
                detail.phase,affine_center,affine_period};
            const auto proof=threshold::calculate(calculation);
            threshold_strict[k-6]=proof.strict_fragment;
            threshold_caps[k-6]=proof.strict_fragment?R(double(.8)):R(1);
            std::cout<<"coherent_clock_threshold_word index="<<k<<" supported="<<proof.supported
                <<" segments="<<proof.segments<<" unresolved_segments="<<proof.unresolved_segments
                <<" threshold="<<proof.threshold<<" strict_fragment_clear="<<proof.strict_fragment
                <<" maximum_F_upper="<<proof.maximum_upper<<" quantitative_q_upper="<<proof.quantitative_q_upper
                <<" maximum_separate_F_upper="<<proof.maximum_separate_upper
                <<" maximum_joint_F_upper="<<proof.maximum_joint_upper
                <<" worst_low="<<proof.worst.low<<" worst_high="<<proof.worst.high
                <<" F0_upper="<<proof.worst.base<<" real_increment_linear_support="<<proof.worst.linear
                <<" separate_F_upper="<<proof.worst.separate_upper
                <<" joint_F0_linear_upper="<<proof.worst.joint_base_linear_upper
                <<" joint_F_upper="<<proof.worst.joint_upper
                <<" projected_quadratic_upper="<<proof.worst.projected_quadratic
                <<" remainder_upper="<<proof.worst.remainder<<" reference_norm_upper="<<proof.worst.nominal_norm_upper
                <<" first_order_norm_upper="<<proof.worst.first_order_norm
                <<" second_order_native_CFO_norm="<<proof.worst.second_order_norm
                <<" projected_cross_upper="<<proof.worst.projected_cross
                <<" affine_actual_q="<<proof.affine.coherence<<" affine_actual_F="<<proof.affine.functional
                <<" sign_changing_actual_q="<<proof.sign_changing.coherence
                <<" sign_changing_actual_F="<<proof.sign_changing.functional
                <<" sign_changing_knot_crossings="<<proof.sign_changing.crossed_knots
                <<" local_rate_path_checked=1 global_bridge_extension_claimed=0"
                <<" optimizer=0 new_grid=0 physical_threshold_changed=0\n";
            const generalized::Input general_input{input,actual->word,true,actual->raw,actual->reference_tick,
                local.center_low,local.center_high,request.period_low,request.period_high,
                leaf.frequency_low,leaf.frequency_high,.8};
            const auto wall_begin=std::chrono::steady_clock::now();const auto cpu_begin=std::clock();
            const auto general=generalized::bound(general_input,generalized_work);
            const auto cpu=double(std::clock()-cpu_begin)/CLOCKS_PER_SEC;
            const auto wall=std::chrono::duration<double>(std::chrono::steady_clock::now()-wall_begin).count();
            generalized_strict[k-6]=general.strict;
            std::cout<<"coherent_clock_generalized_word index="<<k<<" supported="<<general.supported
                <<" strict="<<general.strict<<" maximum_F_upper="<<general.maximum_F_upper
                <<" q_upper="<<general.q_upper<<" segments="<<general.segments
                <<" cpu_seconds="<<cpu<<" wall_seconds="<<wall
                <<" cumulative_blocks="<<generalized_work.blocks<<" cumulative_segments="<<generalized_work.segments
                <<" polynomial_coefficient_products="<<generalized_work.coefficient_products
                <<" primitive_interval_reads="<<generalized_work.primitive_interval_reads
                <<" native_read_calls="<<generalized_work.native_read_calls
                <<" duplicate_block_replays="<<generalized_work.replayed_blocks
                <<" peak_scratch_bytes="<<generalized_work.peak_scratch_bytes
                <<" completed_sweep_operations="<<generalized_work.native.arithmetic_operations
                <<" failed_queries="<<generalized_work.failed_queries<<" exhausted="<<generalized_work.exhausted
                <<" detector_clock_CFO_bound_component=1 physical_clock_carrier_binding=unqualified"
                <<" Wiener_path_coverage=unqualified PCM=0"
                <<" new_grid=0 operating_dispatch=0 reason="<<general.reason
                <<" error="<<generalized_work.last_error<<'\n';
            require(general.supported&&general.strict,"Generalized compiler lost the same captured fragment proof");
            require(proof.affine.functional<=general.maximum_F_upper&&proof.sign_changing.functional<=general.maximum_F_upper,
                "Generalized compiler excluded an existing declared native path");
        }
    }
    mean=std::min(R(1),std::nextafter(mean/coherent_quiet_words*(1+64*std::numeric_limits<R>::epsilon()),
        std::numeric_limits<R>::infinity()));
    require(mean>=actual_affine_point_mean,"Local-word warp enclosure excluded its admissible affine point");
    std::cout<<"coherent_clock_local_word_result mean_upper="<<mean<<" fragment_upper="<<maximum
        <<" SAME_variable_clock_leaf_negative="<<(mean<=R(.30)&&maximum<R(.8))
        <<" existing_reference_curves="<<reused<<" appraisal_only_fallback_curves="<<fallbacks
        <<" cross_word_choices_independently_relaxed=1 affine_certificate_min=0"
        <<" new_hypothesis_grid=0 production_search_policy=0\n";
    R capped_sum=0;
    bool strict_all=threshold_strict[0]&&threshold_strict[1];
    for(std::size_t k=0;k<6;++k) {capped_sum+=variable_bounds[k];strict_all&=variable_bounds[k]<R(double(.8));}
    capped_sum+=threshold_caps[0]+threshold_caps[1];
    const auto capped_mean=std::nextafter(capped_sum/8*(1+64*std::numeric_limits<R>::epsilon()),
        std::numeric_limits<R>::infinity());
    std::cout<<"coherent_clock_threshold_result unchanged_words=0,1,2,3,4,5 threshold_words=6,7"
        <<" mean_upper="<<capped_mean<<" all_fragment_strict="<<strict_all
        <<" SAME_variable_clock_leaf_negative="<<(capped_mean<=R(.30)&&strict_all)
        <<" strict_flag_separate_from_closed_point8_cap=1 physical_threshold_changed=0"
        <<" width_criterion_unchanged=1 production_policy=0\n";
    std::cout<<"coherent_clock_generalized_result same_captured_words=6,7 all_fragment_strict="
        <<(generalized_strict[0]&&generalized_strict[1])
        <<" detector_clock_CFO_bound_component=1 physical_clock_carrier_binding=unqualified"
        <<" Wiener_path_coverage=unqualified PCM=0"
        <<" original_width_assertion_unchanged=1 operating_dispatch=0\n";
}

void inspect_variable_clock_bridge(CoherentQuietHistory input,const CoherentQuietUnit& unit,
    std::uint64_t reference,CoherentQuietCell request,CoherentQuietCell leaf,double actual_affine_point_mean,
    const CoherentQuietCurveCache& cache) {
    R a=std::numeric_limits<R>::infinity(),b=-a;
    for(const auto& word:unit.words) {
        const auto tap=R(word.filter_taps/2)*.5L;
        a=std::min(a,R(word.first_symbol_offset)-tap);
        b=std::max(b,R(word.first_symbol_offset)+word.symbol_offsets.back()+tap);
    }
    if(!(a<=0&&b>=0&&a<b))throw std::runtime_error("Variable-clock bridge lacks its true extended endpoints");
    const auto length=b-a;
    std::cout<<"coherent_clock_bridge_cell source_reference="<<unit.source_reference<<" A="<<a<<" B="<<b
        <<" actual_extended_length="<<length<<" T_parameter_is_path_t0=1 secant_period_low="<<leaf.period_low
        <<" secant_period_high="<<leaf.period_high<<" instantaneous_period_low="<<request.period_low
        <<" instantaneous_period_high="<<request.period_high<<" reference_Pc="
        <<std::midpoint(leaf.period_low,leaf.period_high)<<" arbitrary_absolutely_continuous_path=1\n";
    R mean=0,maximum=0;
    for(std::size_t k=0;k<unit.words.size();++k) {
        const auto& word=unit.words[k];
        auto detail=bridge_curve_bound(input,word,reference,request,leaf,length,true);
        bool identity=true;
        for(std::size_t j=0;j<word.filter_taps;++j)
            identity&=word.weights[j]==(j==word.filter_taps/2?C(1):C{});
        if(!identity) {
            const auto filtered=bridge_curve_bound(input,word,reference,request,leaf,length,false);
            detail.upper=std::max(detail.upper,filtered.upper);detail.nominal=std::max(detail.nominal,filtered.nominal);
            detail.n_lower=std::min(detail.n_lower,filtered.n_lower);detail.warp_error=std::max(detail.warp_error,filtered.warp_error);
            detail.target_native=std::max(detail.target_native,filtered.target_native);
            detail.reference_native=std::max(detail.reference_native,filtered.reference_native);
            detail.maximum_residual=std::max(detail.maximum_residual,filtered.maximum_residual);
            detail.checked_first=std::min(detail.checked_first,filtered.checked_first);
            detail.checked_past_last=std::max(detail.checked_past_last,filtered.checked_past_last);
        }
        mean+=detail.upper;maximum=std::max(maximum,detail.upper);
        std::cout<<"coherent_clock_bridge_word index="<<k<<" maximum_residual_ticks="<<detail.maximum_residual
            <<" nominal_q_upper="<<detail.nominal<<" n_lower="<<detail.n_lower<<" warp_error="<<detail.warp_error
            <<" reference_native_error="<<detail.reference_native<<" target_native_error="<<detail.target_native
            <<" CFO_full_admitted_Phi_error="<<detail.phase<<" upper="<<detail.upper
            <<" target_checked_first="<<detail.checked_first<<" target_checked_past_last="<<detail.checked_past_last<<'\n';
    }
    mean=std::nextafter(mean/coherent_quiet_words*(1+64*std::numeric_limits<R>::epsilon()),
        std::numeric_limits<R>::infinity());
    mean=std::min(R(1),mean);
    require(mean>=actual_affine_point_mean,"Variable-clock bridge excluded its admissible actual affine point");
    std::cout<<"coherent_clock_bridge_result mean_upper="<<mean<<" fragment_upper="<<maximum
        <<" actual_admissible_affine_point_mean="<<actual_affine_point_mean
        <<" SAME_variable_clock_leaf_negative="<<(mean<=R(.30)&&maximum<R(.8))
        <<" affine_bounds_used_as_certificate=0 new_hypothesis_grid=0 production_search_policy=0"
        <<" arithmetic_scope=existing_engineering_allowance formal_FP_certificate=0\n";
    inspect_local_word_clock(input,unit,reference,request,leaf,cache,length,actual_affine_point_mean);
}

void inspect_retained_boundary(CoherentQuietHistory input,const CoherentQuietUnit& unit,
    std::uint64_t reference,CoherentQuietCell request,const CoherentQuietEvidence& evidence,
    const CoherentQuietCurveCache& cache) {
    const auto cell=evidence.highest_retained_cell;
    auto point=cell;
    point.center_low=point.center_high=std::midpoint(cell.center_low,cell.center_high);
    point.period_low=point.period_high=std::midpoint(cell.period_low,cell.period_high);
    point.frequency_low=point.frequency_high=std::midpoint(cell.frequency_low,cell.frequency_high);
    const auto measured=coherent_quiet_point_presence(input,unit.words,reference,point);
    R mean=0,maximum=0,conditioned_mean=0,conditioned_local_mean=0;
    R conditioned_maximum=0,conditioned_local_maximum=0;
    std::cout<<std::setprecision(20)<<"coherent_clock_locality_cell component_only=1 alternate_modem=0"
        <<" source_reference="<<unit.source_reference<<" reference="<<reference
        <<" observed_past_last="<<input.past_last_tick<<" request_center_low="<<request.center_low
        <<" request_center_high="<<request.center_high<<" retained_hull_width="
        <<evidence.compatible_cell_hull.center_high-evidence.compatible_cell_hull.center_low
        <<" leaf_center_low="<<cell.center_low<<" leaf_center_high="<<cell.center_high
        <<" leaf_period_low="<<cell.period_low<<" leaf_period_high="<<cell.period_high
        <<" leaf_frequency_low="<<cell.frequency_low<<" leaf_frequency_high="<<cell.frequency_high
        <<" actual_common_point_mean="<<measured.maximum_sampled_mean<<'\n';
    for(std::size_t k=0;k<unit.words.size();++k) {
        const auto view=cache.diagnostic_view(k,cell);
        if(!view)throw std::runtime_error("Clock locality cell was outside its actual cached certificate");
        auto detail=local_curve_bound(input,*view,*view->raw,true);
        if(view->filtered) {
            const auto filtered=local_curve_bound(input,*view,*view->filtered,false);
            detail.upper=std::max(detail.upper,filtered.upper);detail.nominal=std::max(detail.nominal,filtered.nominal);
            detail.n_lower=std::min(detail.n_lower,filtered.n_lower);detail.global_clock=std::max(detail.global_clock,filtered.global_clock);
            detail.native=std::max(detail.native,filtered.native);detail.local_clock=std::max(detail.local_clock,filtered.local_clock);
            detail.segments+=filtered.segments;
        }
        if(!detail.segments)throw std::runtime_error("Clock locality cell did not overlap any actual curve segment");
        const auto actual=cache.upper(k,cell);
        if(!actual)throw std::runtime_error("Clock locality original bound was unavailable");
        mean+=detail.upper;maximum=std::max(maximum,detail.upper);
        std::cout<<"coherent_clock_locality_word index="<<k<<" nominal_q_upper="<<detail.nominal
            <<" n_lower="<<detail.n_lower<<" global_clock_error="<<detail.global_clock<<" local_clock_error="<<detail.local_clock
            <<" native_error="<<detail.native<<" CFO_error="<<view->raw->diagnostics().phase_error
            <<" original_curve_upper="<<*actual<<" direct_local_upper="<<detail.upper<<" segments="<<detail.segments<<'\n';

        R conditioned=*actual,conditioned_local=*actual;
        if(k==6||k==7) {
            // Numerical expansion centre only: the actual common leaf's
            // complete X rectangle, P interval, CFO and samples remain.
            require(!view->filtered,"Clock-centre control expected its original identity-only fixture");
            auto centered=view->word;
            centered.first_symbol_offset=-double(centered.symbol_offsets.back())/2.;
            auto domain=cell;
            domain.center_low=std::nextafter(double(view->low),-std::numeric_limits<double>::infinity());
            domain.center_high=std::nextafter(double(view->high),std::numeric_limits<double>::infinity());
            const auto period=std::midpoint(cell.period_low,cell.period_high);
            CoherentQuietCurve curve(input,centered,true,view->reference_tick,domain,period);
            const CoherentQuietCurveCacheView centered_view{&curve,nullptr,centered,view->reference_tick,view->low,view->high};
            const auto refined=local_curve_bound(input,centered_view,curve,true);
            const auto refined_global=curve.query(view->low,view->high);
            require(refined.segments>0,"Clock-centre control omitted its retained marginal rectangle");
            conditioned=std::min(R(*actual),refined_global);
            conditioned_local=std::min(R(*actual),refined.upper);
            std::cout<<"coherent_clock_centre_word index="<<k<<" old_nominal_period="<<view->raw->diagnostics().nominal_period
                <<" actual_leaf_period_low="<<cell.period_low<<" actual_leaf_period_high="<<cell.period_high
                <<" centred_nominal_period="<<period<<" full_leaf_delta_period="<<curve.diagnostics().delta_period
                <<" marginal_X_low="<<view->low<<" marginal_X_high="<<view->high
                <<" nominal_q_upper="<<refined.nominal<<" n_lower="<<refined.n_lower
                <<" global_clock_error="<<refined.global_clock<<" local_clock_error="<<refined.local_clock
                <<" native_error="<<refined.native<<" CFO_error="<<curve.diagnostics().phase_error
                <<" old_upper="<<*actual<<" centred_global_upper="<<refined_global
                <<" centred_local_upper="<<refined.upper<<" min_old_centred_global="<<conditioned
                <<" min_old_centred_local="<<conditioned_local<<" new_hypothesis_grid=0\n";
        }
        conditioned_mean+=conditioned;conditioned_local_mean+=conditioned_local;
        conditioned_maximum=std::max(conditioned_maximum,conditioned);
        conditioned_local_maximum=std::max(conditioned_local_maximum,conditioned_local);
    }
    mean=std::nextafter(mean/unit.words.size()*(1+64*std::numeric_limits<R>::epsilon()),
        std::numeric_limits<R>::infinity());
    require(mean>=measured.maximum_sampled_mean,"Direct local bound excluded its actual common-cell point");
    std::cout<<"coherent_clock_locality_result direct_mean_upper="<<mean<<" direct_fragment_upper="<<maximum
        <<" SAME_cell_negative="<<(mean<=R(.30)&&maximum<R(.8))
        <<" threshold_changed=0 width_criterion_changed=0 mesh_changed=0"
        <<" arithmetic_scope=existing_engineering_allowance formal_FP_certificate=0\n";
    const auto upward_mean=[](R sum) {return std::nextafter(sum/coherent_quiet_words*
        (1+64*std::numeric_limits<R>::epsilon()),std::numeric_limits<R>::infinity());};
    conditioned_mean=upward_mean(conditioned_mean);conditioned_local_mean=upward_mean(conditioned_local_mean);
    require(conditioned_mean>=measured.maximum_sampled_mean&&conditioned_local_mean>=measured.maximum_sampled_mean,
        "Conditioned expansion-centre certificate excluded its actual common point");
    std::cout<<"coherent_clock_centre_result changed_words=6,7 unchanged_words=0,1,2,3,4,5"
        <<" global_mean_upper="<<conditioned_mean<<" global_fragment_upper="<<conditioned_maximum
        <<" local_mean_upper="<<conditioned_local_mean<<" local_fragment_upper="<<conditioned_local_maximum
        <<" global_SAME_cell_negative="<<(conditioned_mean<=R(.30)&&conditioned_maximum<R(.8))
        <<" local_SAME_cell_negative="<<(conditioned_local_mean<=R(.30)&&conditioned_local_maximum<R(.8))
        <<" physical_leaf_unchanged=1 width_criterion_unchanged=1 production_rebuild_policy=0\n";
    inspect_variable_clock_bridge(input,unit,reference,request,cell,measured.maximum_sampled_mean,cache);
}

void moderate_continuation_and_noise_tail(const Profile& p, const std::vector<Event>& events,
    double width_bound, std::uint64_t tail_allowance,bool boundary_diagnostic) {
    CoherentQuietObserver observer(p, admitted, 1, 0);
    const auto capacity = observer.history_capacity();
    SyntheticHistory history(capacity, events, Signal::moderate_live);
    Metrics metrics;
    initialize(observer, history, metrics);
    bool captured_boundary=false;
    if(boundary_diagnostic)observer.set_family_diagnostic([&](CoherentQuietHistory input,const CoherentQuietUnit& unit,
        std::uint64_t reference,CoherentQuietCell request,const CoherentQuietEvidence& evidence,
        const CoherentQuietCurveCache& cache) {
        // Predeclared from the ORIGINAL width failure, not a new phase search.
        if(!captured_boundary&&unit.source_reference==11423&&evidence.family_partition_complete&&
           evidence.has_compatible_cell_hull) {
            captured_boundary=true;inspect_retained_boundary(input,unit,reference,request,evidence,cache);
        }
    });
    const auto live_end = anchor_tick + live_seconds * p.sample_rate;
    std::uint64_t actual_tail_begin = 0;
    for (const auto& event : events) if (event.live)
        actual_tail_begin = std::max(actual_tail_begin, ceiling_tick(event.time + peak_radius));
    const auto tail_deadline = actual_tail_begin + tail_allowance;
    if (!events.empty()) {
        metrics.diagnostic_observation_end_tick = ceiling_tick(events.back().time + support_symbols * actual_period);
        if (metrics.diagnostic_observation_end_tick > tail_deadline)
            metrics.diagnostic_extra_observation_ticks = metrics.diagnostic_observation_end_tick - tail_deadline;
    }
    CoherentQuietWord identity;
    bool restored = false;
    std::uint64_t receipts_at_restore = 0;
    try {
        require(capacity >= 4 && actual_tail_begin > ceiling_tick(anchor_tick + 19. * p.sample_rate),
            "Moderate fixture did not retain its twenty-second live source geometry");
        for (const auto& event : events) {
            history.advance(ceiling_tick(event.time + support_symbols * actual_period));
            const auto elapsed = (event.time - anchor_tick) / p.sample_rate;
            const bool wrong = elapsed >= wrong_hint_begin_seconds && elapsed < wrong_hint_end_seconds;
            if (!restored && elapsed >= wrong_hint_end_seconds) {
                receipts_at_restore = observer.progress().timing_receipts;
                restored = true;
            }
            observer.tracking_hint(event.source, event.time + (wrong ? wrong_hint_ticks : 0.), actual_period, 0.);
            observer.public_symbol(event.source, event.known, event.covered_first, event.covered_past_last, identity);
            observer.observe(history.view());
            ++metrics.public_events;
            metrics.wrong_hint_events += wrong;
            check_receipts(observer, metrics);
            const auto progress = observer.progress();
            if (restored)
                metrics.receipts_after_restore_final = progress.timing_receipts - receipts_at_restore;
            if (event.live) {
                metrics.last_live = progress;
                metrics.last_live_event_source = event.source;
                metrics.last_live_recorded = true;
                if (restored)
                    metrics.receipts_after_restore_before_tail = progress.timing_receipts - receipts_at_restore;
            }
            require(observer.history_capacity() == capacity && history.capacity() == capacity,
                "Observer changed its fixed circular-history capacity during continuation");
            require(observer.progress().maximum_anchor_width <= width_bound,
                "Moderate continuation exceeded the predeclared old-horizon timing-width bound");
            if (event.time < live_end) require(!observer.complete(), "Observer completed during continuing moderate input");
            if (event.time >= live_end && observer.complete()) break;
        }
        require(metrics.wrong_hint_events > 0 && restored && metrics.last_live_recorded &&
            metrics.receipts_after_restore_before_tail > 0,
            "Incorrect-hint phase or fresh timing after restoration was not exercised before the noise tail");
        require(metrics.last_live.timing_receipts >= 2 && source_time(metrics.last_live.anchor_source) >
            anchor_tick + 15. * p.sample_rate, "Fresh moderate timing did not progress beyond the old clock horizon");
        require(observer.complete() && observer.completion_input_tick().has_value(),
            "Actual nonzero noise tail did not establish physical completion within its predeclared allowance");
        require(*observer.completion_input_tick() >= actual_tail_begin + 6 * std::uint64_t(p.sample_rate),
            "Physical completion credited quiet before six seconds of actual noise-only input");
        // The helper's canonical allowance already includes observation
        // lookahead. Extra scheduled input is failure-diagnostic drain only;
        // neither a late completion nor a backdated receipt can pass here.
        require(*observer.completion_input_tick() <= tail_deadline,
            "Physical completion exceeded the declared canonical noise-tail allowance");
        require(history.past_last() <= tail_deadline,
            "Completion required observation beyond the declared canonical noise-tail allowance");
        require(*observer.completion_input_tick() <= history.past_last(), "Completion escaped observed input support");
        report("moderate_continuation", "passed_bounded_component_fixture", observer, history, metrics,
            width_bound, actual_tail_begin, tail_allowance);
    } catch (...) {
        report("moderate_continuation", "failed_diagnostic", observer, history, metrics,
            width_bound, actual_tail_begin, tail_allowance);
        throw;
    }
}

void stale_elevated_fragment(const Profile& p, const std::vector<Event>& events, double width_bound) {
    CoherentQuietObserver observer(p, admitted, 1, 0);
    SyntheticHistory history(observer.history_capacity(), events, Signal::single_elevated_fragment);
    Metrics metrics;
    initialize(observer, history, metrics);
    CoherentQuietWord identity;
    CoherentQuietObserverProgress first_receipt{};
    bool have_receipt = false;
    try {
        require(events.size() >= 15 * 16, "Elevated-fragment control lacked its fixed public schedule");
        for (std::size_t i = 0; i < 15 * 16; ++i) {
            const auto& event = events[i];
            history.advance(ceiling_tick(event.time + support_symbols * actual_period));
            observer.tracking_hint(event.source, event.time, actual_period, 0.);
            observer.public_symbol(event.source, event.known, event.covered_first, event.covered_past_last, identity);
            observer.observe(history.view());
            ++metrics.public_events;
            check_receipts(observer, metrics);
            const auto progress = observer.progress();
            if (i == 8 * 16 - 1) {
                require(progress.timing_receipts == 1,
                    "Initial elevated public fragment did not establish its first full timing receipt");
                first_receipt = progress;
                have_receipt = true;
            } else if (have_receipt) {
                require(progress.timing_receipts == first_receipt.timing_receipts &&
                    progress.receipt_first_source == first_receipt.receipt_first_source &&
                    progress.receipt_past_last_source == first_receipt.receipt_past_last_source &&
                    progress.receipt_first_tick == first_receipt.receipt_first_tick &&
                    progress.receipt_past_last_tick == first_receipt.receipt_past_last_tick,
                    "The same elevated fragment advanced a fresh source/physical timing receipt");
            }
            require(!observer.complete(), "An elevated rolling fragment authorized physical completion");
        }
        require(have_receipt && metrics.public_events == 15 * 16,
            "Elevated-fragment reuse control did not cover all seven overlapping successors");
        report("same_elevated_fragment", "passed_bounded_component_fixture", observer, history, metrics, width_bound, 0, 0);
    } catch (...) {
        report("same_elevated_fragment", "failed_diagnostic", observer, history, metrics, width_bound, 0, 0);
        throw;
    }
}
}

int main(int argc,char** argv) {
    try {
        const bool boundary_diagnostic=argc==2&&std::string_view(argv[1])=="--clock-boundary-diagnostic";
        if(argc!=1&&!boundary_diagnostic)throw std::runtime_error("Use --clock-boundary-diagnostic or no arguments");
        const auto p = fixture_profile();
        const SingleCarrierSchedule schedule(p);
        require(schedule.marker_span == 64 && schedule.marker_cadence == 16 && schedule.pilot_count == 16 &&
            schedule.pilot_stride == 32, "Weak Observer fixture diverged from its declared actual public geometry");
        const auto window_symbols = coherent_quiet_words * (schedule.pilot_stride + schedule.pilot_count) +
            2 * schedule.marker_span;
        const auto old_horizon = 6.25 + double(window_symbols) / p.symbol_rate;
        // A useful explicit fixture assertion, not a universal timing theorem.
        const auto width_bound = 1. + 2. * admitted.clock_ppm * 1.e-6 * p.sample_rate * old_horizon;
        const auto tail = coherent_quiet_tail_samples(p);
        const auto live_end = anchor_tick + live_seconds * p.sample_rate;
        const auto calendar_end = live_end + double(tail) +
            (2. * window_symbols + support_symbols) * actual_period;
        const auto events = public_calendar(schedule, live_end, calendar_end);
        std::cout << std::setprecision(17) << "coherent_weak_plan acquisition_oracle=1 component_only=1"
            << " live_seconds=" << live_seconds << " wrong_hint_begin_seconds=" << wrong_hint_begin_seconds
            << " wrong_hint_end_seconds=" << wrong_hint_end_seconds << " wrong_hint_ticks=" << wrong_hint_ticks
            << " public_window_symbols=" << window_symbols << " old_horizon_seconds=" << old_horizon
            << " fixture_width_bound=" << width_bound << " tail_helper_ticks=" << tail
            << " planned_public_events=" << events.size() << " seed=" << seed << std::endl;
        stale_elevated_fragment(p, events, width_bound);
        moderate_continuation_and_noise_tail(p, events, width_bound, tail,boundary_diagnostic);
        std::cout << "Fast weak coherent Observer component contract passed: " << assertions << " assertions\n";
    } catch (const std::exception& error) {
        std::cerr << "Fast weak coherent Observer component contract failed after " << assertions
            << " assertions: " << error.what() << '\n';
        return 1;
    }
}
