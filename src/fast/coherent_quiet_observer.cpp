#include "coherent_quiet_observer.hpp"
#include "coherent_quiet_schedule.hpp"
#include "coherent_quiet_curve.hpp"
#include "single_carrier_waveform.hpp"
#include "ssb_quiet.hpp"
#include "ssb_receiver.hpp"
#include "ssb_acquisition_workers.hpp"
#include "datapump/fast/modem.hpp"
#include "datapump/execution_resources.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numeric>

namespace datapump::fast::detail {
namespace {
using L=long double;
constexpr L pi=3.141592653589793238462643383279502884L;
constexpr std::size_t queued_units=64;
constexpr CoherentQuietLimits operating_work_limits{1024,24};

L difference(std::uint64_t a,std::uint64_t b) {return a>=b?L(a-b):-L(b-a);}
std::uint64_t tick(L value) {
    if(!std::isfinite(value)||value<0||value>=L(std::numeric_limits<std::uint64_t>::max()))
        throw Error("Fast coherent public timing exceeds native input coordinates");
    return static_cast<std::uint64_t>(std::ceil(value));
}
std::size_t public_window_symbols(const Profile& p) {
    const SingleCarrierSchedule schedule(p);
    // Capacity supplies sixteen contiguous pilot symbols; classic supplies
    // four, so four separate pilots form one actual sixteen-symbol fragment.
    const auto pilots=(coherent_quiet_word_symbols+schedule.pilot_count-1)/schedule.pilot_count;
    return coherent_quiet_words*pilots*(schedule.pilot_stride+schedule.pilot_count)+2*schedule.marker_span;
}
}

struct CoherentQuietObserver::Impl {
    Profile profile;
    ChannelBounds admitted;
    std::size_t factor=1,history=0;
    std::uint64_t delay=0,guard=0,eligible_after=0,latest_present=0;
    struct Receipt {
        std::uint64_t first_source=0,past_last_source=0,first_tick=0,past_last_tick=0;
    };
    Receipt timing_receipt,attempt_receipt;
    CoherentQuietObserverProgress diagnostics;
    double period_low=0,period_high=0,frequency_bound=0;
    CoherentQuietSchedule schedule;
    std::array<CoherentQuietUnit,queued_units> pending{};
    std::size_t first=0,count=0,peak_temporary=0;
    std::uint64_t retry_after=0;
    SsbQuietRun quiet;
    struct Anchor {
        std::uint64_t source=0,reference=0;
        double low=0,high=0;
    };
    std::optional<Anchor> anchor;
    struct Hint {std::uint64_t source=0,reference=0;double offset=0,period=0,frequency=0;};
    std::optional<Hint> hint;
    std::shared_ptr<SsbWorkPool> workers;
    std::unique_ptr<CoherentQuietCurveCache> curves;
    std::size_t stack_bytes=0;
    bool resources_resolved=false;
    CoherentQuietFamilyDiagnostic family_diagnostic;

    Impl(const Profile& p,ChannelBounds bounds,std::size_t processing_factor,std::uint64_t filter_delay)
        :profile(p),admitted(bounds),factor(processing_factor),delay(filter_delay),quiet(p.sample_rate,processing_factor) {
        validate(p);
        if(!factor||!std::has_single_bit(factor)||!std::isfinite(bounds.clock_ppm)||bounds.clock_ppm<0||
           bounds.clock_ppm>1000||!std::isfinite(bounds.frequency_hz)||bounds.frequency_hz<0||
           !std::isfinite(bounds.delay_ms)||bounds.delay_ms<0)
            throw Error("Fast coherent quiet requires bounded public channel geometry");
        const L clock=bounds.clock_ppm*1.e-6L;
        const L processing=L(p.sample_rate)/factor;
        const L nominal=processing/p.symbol_rate;
        period_low=std::nextafter(double(nominal/(1+clock)),0.);
        period_high=std::nextafter(double(nominal/(1-clock)),std::numeric_limits<double>::infinity());
        frequency_bound=std::nextafter(double(2*pi*bounds.frequency_hz/processing),std::numeric_limits<double>::infinity());
        const L pulse=single_carrier_pulse_radius(p)*processing/p.symbol_rate;
        guard=tick((pulse+bounds.delay_ms*.001L*processing)/(1-clock)+L(delay)/factor+4);
        const L symbols=public_window_symbols(p)+2*single_carrier_pulse_radius(p)+
            2*coherent_quiet_filter_taps+16+(p.capacity_mode?2048:128)*clock;
        const L horizon=L(coherent_quiet_tail_samples(p))/p.sample_rate+
            L(public_window_symbols(p))/p.symbol_rate;
        // Curve preparation keeps forward rolling padding and the separate
        // within-fragment clock triangle on both observed history edges.
        const auto preparation=3*public_window_symbols(p)*(L(period_high)-period_low);
        const SingleCarrierSchedule calendar(p);
        // Whole marker delivery and the canonical DATA lookahead can defer a
        // newly completed fragment beyond its last actual public sample.
        const auto emission=(calendar.marker_span+8)*L(period_high)+19;
        const auto capacity=std::ceil(symbols*nominal/(1-clock)+2*clock*processing*horizon+
            2*preparation+emission+64);
        if(!std::isfinite(capacity)||capacity<4||capacity>=L(std::numeric_limits<std::size_t>::max()/sizeof(std::complex<double>)))
            throw Error("Fast coherent public history exceeds native memory geometry");
        history=static_cast<std::size_t>(capacity);
    }

    void interrupt() noexcept {quiet.interrupt();}
    void add_unit(CoherentQuietUnit unit) {
        if(count==pending.size()) {first=(first+1)%pending.size();--count;interrupt();}
        pending[(first+count)%pending.size()]=std::move(unit);++count;
    }
    void pop() {first=(first+1)%pending.size();--count;retry_after=0;}

    struct Request {std::uint64_t reference=0;CoherentQuietCell cell;};
    Request request(const CoherentQuietUnit& unit) const {
        const auto source=difference(unit.source_reference,anchor->source);
        L low=std::numeric_limits<L>::infinity(),high=-low;
        for(const auto offset:{anchor->low,anchor->high})for(const auto period:{period_low,period_high}) {
            const auto value=L(anchor->reference)+offset+source*period;
            low=std::min(low,value);high=std::max(high,value);
        }
        const auto middle=std::floor((low+high)/2);
        const auto reference=tick(middle);
        const auto center_low=std::nextafter(double(low-L(reference)),-std::numeric_limits<double>::infinity());
        const auto center_high=std::nextafter(double(high-L(reference)),std::numeric_limits<double>::infinity());
        return {reference,{center_low,center_high,period_low,period_high,-frequency_bound,frequency_bound}};
    }

    void configure_curves(const CoherentQuietUnit& unit,const Request& geometry) {
        if(resources_resolved)return;
        const L processing=L(profile.sample_rate)/factor;
        const L nominal=processing/profile.symbol_rate;
        const auto window=public_window_symbols(profile);
        const auto horizon=L(coherent_quiet_tail_samples(profile))/profile.sample_rate+L(window)/profile.symbol_rate;
        const auto drift=2*admitted.clock_ppm*1.e-6L*processing*horizon+
            L(window)*(period_high-period_low);
        auto worst_domain=geometry.cell;
        worst_domain.center_low=std::nextafter(double(L(worst_domain.center_low)-drift),-
            std::numeric_limits<double>::infinity());
        worst_domain.center_high=std::nextafter(double(L(worst_domain.center_high)+drift),
            std::numeric_limits<double>::infinity());
        auto worst=unit.words.front();worst.first_symbol_offset=0;worst.filter_taps=coherent_quiet_filter_taps;
        worst.weights.fill(1.);worst.known.fill(1.);
        const SingleCarrierSchedule calendar(profile);
        const auto extent=profile.capacity_mode?15u:std::min<unsigned>(coherent_quiet_maximum_symbol_offset,
            3*(calendar.pilot_stride+calendar.pilot_count)+2*calendar.marker_span+3);
        for(std::size_t k=0;k<worst.count;++k)worst.symbol_offsets[k]=unsigned(k)*extent/15;
        const auto lease=[&](unsigned lanes) {
            const auto raw=CoherentQuietCurve::workspace_bound(worst,true,worst_domain,double(nominal),lanes);
            const auto filtered=CoherentQuietCurve::workspace_bound(worst,false,worst_domain,double(nominal),lanes);
            constexpr auto limit=std::numeric_limits<std::size_t>::max();
            if(raw>limit-filtered||(raw+filtered)>(limit-1024*1024)/coherent_quiet_words)
                throw Error("Fast coherent cache reservation overflow");
            return (raw+filtered)*coherent_quiet_words+1024*1024;
        };
        std::optional<execution::HostResources> host;
        try {host=execution::host_resources();}catch(const Error&) {}
        auto budget=lease(1);
        if(host) {
            if(!host->hardware_threads||host->hardware_threads>std::numeric_limits<unsigned>::max()/2)
                throw Error("Fast coherent worker budget exceeds native capacity");
            if(host->available_memory_bytes)try {stack_bytes=execution::worker_stack_bytes();}
                catch(const Error&) {host->available_memory_bytes.reset();}
            if(host->available_memory_bytes) {
                constexpr std::uint64_t mib=1024*1024;
                const auto available=*host->available_memory_bytes;
                const auto headroom=std::clamp(available/10,512*mib,2048*mib);
                if(history>(std::numeric_limits<std::uint64_t>::max()-sizeof(*this))/(2*sizeof(std::complex<double>)))
                    throw Error("Fast coherent history reservation overflow");
                const auto shared=2*history*sizeof(std::complex<double>)+sizeof(*this);
                if(available<=headroom||available-headroom<=shared)
                    throw Error("Fast coherent physical completion exceeds available DSP memory");
                const auto remaining=available-headroom-shared;
                const auto stacks=[&](unsigned lanes) -> std::uint64_t {
                    if(stack_bytes>std::numeric_limits<std::uint64_t>::max()/lanes-1024)
                        throw Error("Fast coherent worker reservation overflow");
                    return std::uint64_t(lanes)*1024+std::uint64_t(lanes-1)*stack_bytes;
                };
                const auto fits=[&](unsigned lanes) {
                    const auto threads=stacks(lanes);
                    return threads<remaining&&lease(lanes)<=remaining-threads;
                };
                if(!fits(1))throw Error("Fast coherent physical completion exceeds available DSP memory");
                unsigned low=1,high=2*host->hardware_threads;
                while(low<high) {
                    const auto middle=low+(high-low+1)/2;
                    if(fits(middle))low=middle;else high=middle-1;
                }
                budget=static_cast<std::size_t>(std::min<std::uint64_t>(remaining-stacks(low),
                    std::numeric_limits<std::size_t>::max()));
                if(low>1)try {workers=std::make_shared<SsbWorkPool>(low);}
                    catch(const std::bad_alloc&) {}catch(const std::system_error&) {}
            }
        }
        curves=std::make_unique<CoherentQuietCurveCache>(double(nominal),workers,double(window),budget);
        resources_resolved=true;
    }

    bool whole_support(CoherentQuietHistory input,const CoherentQuietUnit& unit,const Request& geometry) const {
        L low=std::numeric_limits<L>::infinity(),high=-low;
        constexpr auto rounding=4*1024*std::numeric_limits<double>::epsilon();
        for(const auto& word:unit.words) {
            const auto tap=L(word.filter_taps/2)*.5L;
            for(const auto offset:{L(word.first_symbol_offset)-tap,
                    L(word.first_symbol_offset)+word.symbol_offsets.back()+tap})
                for(const auto center:{geometry.cell.center_low,geometry.cell.center_high})
                    for(const auto period:{period_low,period_high}) {
                        const auto at=L(center)+offset*period;
                        const auto slack=rounding*(std::abs(L(center))+std::abs(offset*period)+1);
                        low=std::min(low,at-slack);high=std::max(high,at+slack);
                    }
        }
        const auto first=L(geometry.reference)+std::floor(low)-1;
        const auto end=L(geometry.reference)+std::floor(high)+3;
        const auto retained=input.past_last_tick>input.ring.size()?input.past_last_tick-input.ring.size():0;
        return std::isfinite(first)&&std::isfinite(end)&&first>=L(retained)&&end<=L(input.past_last_tick);
    }

    std::optional<CoherentQuietCell> point(const CoherentQuietUnit& unit,const Request& geometry) const {
        if(!hint)return {};
        const auto value=difference(hint->reference,geometry.reference)+hint->offset+
            difference(unit.source_reference,hint->source)*hint->period;
        if(!std::isfinite(value)||value<geometry.cell.center_low||value>geometry.cell.center_high)return {};
        const auto center=double(value);
        return CoherentQuietCell{center,center,hint->period,hint->period,hint->frequency,hint->frequency};
    }

    Receipt source_receipt(const CoherentQuietUnit& unit) const {
        L first=std::numeric_limits<L>::infinity(),past_last=-first;
        for(const auto& word:unit.words) {
            first=std::min(first,L(word.first_symbol_offset));
            past_last=std::max(past_last,L(word.first_symbol_offset)+word.symbol_offsets.back()+1);
        }
        return {tick(L(unit.source_reference)+first),tick(L(unit.source_reference)+past_last),0,0};
    }

    bool refresh_due(const Receipt& unit) const {
        // Only a wholly fresh public unit starts another scheduled family
        // refresh. Classic fragments may span much more than a quarter second.
        // An inconclusive full attempt must not be retried on every overlap.
        return unit.first_source>=attempt_receipt.past_last_source&&
            difference(unit.past_last_source,attempt_receipt.past_last_source)*period_high>=
                L(profile.sample_rate)/factor*.25L;
    }

    static bool fresh(const Receipt& candidate,const Receipt& previous) {
        return candidate.first_source<candidate.past_last_source&&candidate.first_tick<candidate.past_last_tick&&
            candidate.first_source>=previous.past_last_source&&candidate.first_tick>=previous.past_last_tick;
    }

    void retain_signal(std::uint64_t past_last) {
        latest_present=std::max(latest_present,past_last);
        if(guard>std::numeric_limits<std::uint64_t>::max()-latest_present)
            throw Error("Fast coherent quiet guard exceeds native timing");
        eligible_after=std::max(eligible_after,latest_present+guard);
    }

    void signal_guard(const CoherentQuietEvidence& point) {
        // Guard only actually positive words, never the later end of a rolling
        // unit that also contains quiet. This receipt authorizes no absence.
        const auto retain=[&](const CoherentQuietPositiveWord& word) {
            if(word.present)retain_signal(word.physical_past_last_tick);
        };
        for(const auto& word:point.nonabsence_words)retain(word);
        for(const auto& word:point.positive_words)retain(word);
    }

    std::size_t future_support_span(double anchor_width) const {
        const auto window=L(public_window_symbols(profile));
        const SingleCarrierSchedule calendar(profile);
        const auto extent=profile.capacity_mode?15u:std::min<unsigned>(coherent_quiet_maximum_symbol_offset,
            3*(calendar.pilot_stride+calendar.pilot_count)+2*calendar.marker_span+3);
        const auto horizon=L(coherent_quiet_tail_samples(profile))/profile.sample_rate+
            window/profile.symbol_rate;
        const auto advance=horizon*profile.symbol_rate;
        const auto padding=window*(L(period_high)-period_low);
        CoherentQuietCell future{
            std::nextafter(double(advance*period_low-padding),-std::numeric_limits<double>::infinity()),
            std::nextafter(double(anchor_width+advance*period_high+padding),std::numeric_limits<double>::infinity()),
            period_low,period_high,-frequency_bound,frequency_bound};
        CoherentQuietWord word;word.filter_taps=coherent_quiet_filter_taps;
        word.known.fill(1.);word.weights.fill(1.);
        for(std::size_t k=0;k<word.count;++k)word.symbol_offsets[k]=unsigned(k)*extent/15;
        constexpr auto reference=std::uint64_t{1}<<60;
        auto first=std::numeric_limits<std::uint64_t>::max(),end=std::uint64_t{0};
        // Endpoint fragments bound every actual marker/pilot arrangement in
        // the fixed public window; the same native support API supplies the
        // within-fragment clock triangle and four-sample cubic halo.
        for(const auto start:{-window/2,window/2-extent}) {
            word.first_symbol_offset=double(start);
            const auto required=CoherentQuietCurve::required_support(word,false,reference,future,
                double(L(profile.sample_rate)/factor/profile.symbol_rate));
            first=std::min(first,required.first);end=std::max(end,required.past_last);
        }
        const auto emission=std::ceil((calendar.marker_span+8)*L(period_high)+19);
        const auto span=L(end-first)+emission+2;
        if(!std::isfinite(span)||span>=L(std::numeric_limits<std::size_t>::max()))
            throw Error("Fast coherent future observation support exceeds native resources");
        return static_cast<std::size_t>(span);
    }

    void transport(const CoherentQuietUnit& unit,const Request& geometry,
        const CoherentQuietEvidence& family,const CoherentQuietEvidence& point,Receipt receipt) {
        // Moderate point evidence can veto quiet, but the supported operating
        // path refreshes timing only from an actually measured strong point.
        if(point.presence!=CoherentQuietPresence::present||
           coherent_quiet_timing_receipt(family,point)!=CoherentQuietTimingReceipt::compatible||
           !fresh(receipt,timing_receipt))return;
        const auto& hull=family.compatible_cell_hull;
        const auto previous_width=geometry.cell.center_high-geometry.cell.center_low;
        const auto width=hull.center_high-hull.center_low;
        const auto span=future_support_span(width);
        diagnostics.maximum_support_span=std::max(diagnostics.maximum_support_span,span);
        if(span>history) {
            ++diagnostics.support_limit_failures;diagnostics.support_limited=true;
            interrupt();return;
        }
        // Every compatible, ambiguous and unvisited cell survives. Moving the
        // coordinate origin is not itself a contraction or a noise certificate.
        anchor=Anchor{unit.source_reference,geometry.reference,hull.center_low,hull.center_high};
        diagnostics.support_limited=false;
        timing_receipt=receipt;++diagnostics.timing_receipts;
        if(width<previous_width)++diagnostics.anchor_contractions;
        diagnostics.receipt_first_source=receipt.first_source;
        diagnostics.receipt_past_last_source=receipt.past_last_source;
        diagnostics.receipt_first_tick=receipt.first_tick;
        diagnostics.receipt_past_last_tick=receipt.past_last_tick;
        diagnostics.anchor_source=anchor->source;diagnostics.anchor_width=width;
    }

    std::pair<std::uint64_t,std::uint64_t> covered(const CoherentQuietUnit& unit) const {
        L begin=-std::numeric_limits<L>::infinity(),end=std::numeric_limits<L>::infinity();
        for(const auto offset:{anchor->low,anchor->high})for(const auto period:{period_low,period_high}) {
            const auto origin=L(anchor->reference)+offset;
            begin=std::max(begin,origin+difference(unit.covered_first_source_symbol,anchor->source)*period);
            end=std::min(end,origin+difference(unit.covered_past_last_source_symbol,anchor->source)*period);
        }
        // Credit only the common physical intersection, rounded inward.
        return {tick(begin),tick(std::floor(end))};
    }

    std::uint64_t raw_tick(std::uint64_t processing) const {
        if(processing>std::numeric_limits<std::uint64_t>::max()/factor||processing*factor<delay)
            throw Error("Fast coherent quiet input mapping exceeds native timing");
        return processing*factor-delay;
    }

    void absent(CoherentQuietHistory input,std::uint64_t begin,std::uint64_t end) {
        begin=std::max(begin,eligible_after);
        if(begin>=end)return;
        const auto raw_end=raw_tick(end);
        if(const auto previous=quiet.observed_run()) {
            if(raw_end<=previous->past_last)return;
            const auto raw_begin=raw_tick(begin);
            if(raw_begin<=previous->past_last)begin=(previous->past_last+delay)/factor;
        }
        if(begin>=end)return;
        const auto retained=input.past_last_tick>input.ring.size()?input.past_last_tick-input.ring.size():0;
        if(begin<retained||end>input.past_last_tick) {interrupt();return;}
        while(begin<end) {
            const auto index=static_cast<std::size_t>(begin%input.ring.size());
            const auto samples=static_cast<std::size_t>(std::min<std::uint64_t>(end-begin,input.ring.size()-index));
            const auto first_tick=raw_tick(begin),past_last=raw_tick(begin+samples);
            quiet.observe({first_tick,factor,input.ring.subspan(index,samples)},
                {first_tick,past_last},SsbPublicPresence::absent);
            begin+=samples;
        }
    }

    void observe(CoherentQuietHistory input,std::stop_token stop) {
        if(!anchor||quiet.completion_tick()||input.past_last_tick<retry_after)return;
        while(count&&!stop.stop_requested()&&!quiet.completion_tick()) {
            auto& unit=pending[first];
            const auto geometry=request(unit);
            auto receipt=source_receipt(unit);
            diagnostics.maximum_anchor_width=std::max(diagnostics.maximum_anchor_width,
                geometry.cell.center_high-geometry.cell.center_low);
            CoherentQuietEvidence evidence,point_evidence;
            // This SAME checked point is evaluated even when a full refresh is
            // due. Its negative result can never stand in for the full family.
            if(whole_support(input,unit,geometry))if(const auto carried=point(unit,geometry)) {
                ++diagnostics.point_calls;
                point_evidence=coherent_quiet_point_presence(input,unit.words,geometry.reference,*carried,stop);
            }
            bool nonabsence=point_evidence.fully_observed&&point_evidence.has_nonabsence_point;
            if(nonabsence) {interrupt();signal_guard(point_evidence);}
            const bool optional_refresh=nonabsence&&refresh_due(receipt);
            const bool full=!nonabsence||optional_refresh;
            if(full) {
                configure_curves(unit,geometry);
                ++diagnostics.family_calls;
                evidence=coherent_quiet_family(input,unit.words,geometry.reference,geometry.cell,operating_work_limits,stop,
                    curves.get(),unit.source_reference);
                if(family_diagnostic)family_diagnostic(input,unit,geometry.reference,geometry.cell,evidence,*curves);
            } else {
                // A measured nonabsence point interrupts quiet but neither
                // exports a hull nor advances the timing-receipt age.
                pop();continue;
            }
            peak_temporary=std::max(peak_temporary,evidence.workspace_bytes);
            diagnostics.maximum_evaluated_cells=std::max(diagnostics.maximum_evaluated_cells,evidence.evaluated_cells);
            if(stop.stop_requested())return;
            if(coherent_quiet_exhausted_budget(evidence)!=CoherentQuietExhaustedBudget::none) {
                // This unit is an erasure, never an absence certificate or a
                // timing refresh. Do not replay it or back-credit through its
                // observed gap from a later overlapping rolling window.
                interrupt();
                if(evidence.fully_observed)signal_guard(evidence);
                eligible_after=std::max(eligible_after,evidence.required_past_last_tick);
                receipt.first_tick=evidence.required_first_tick;
                receipt.past_last_tick=evidence.required_past_last_tick;
                attempt_receipt=receipt;
                pop();return;
            }
            if(evidence.presence==CoherentQuietPresence::pending) {
                retry_after=evidence.required_past_last_tick;return;
            }
            // Strong words discovered elsewhere in the full family retain
            // their own actual causal support even when a different weak
            // point supplies the disjoint timing receipt.
            if(evidence.fully_observed)signal_guard(evidence);
            if(!nonabsence&&evidence.has_nonabsence_point) {
                ++diagnostics.point_calls;
                point_evidence=coherent_quiet_point_presence(input,unit.words,geometry.reference,
                    evidence.nonabsence_point,stop);
                nonabsence=point_evidence.fully_observed&&point_evidence.has_nonabsence_point;
                if(nonabsence) {
                    // This public point is a cheap future hint only; it does
                    // not select which cells survive full-family transport.
                    const auto& value=point_evidence.nonabsence_point;
                    hint=Hint{unit.source_reference,geometry.reference,value.center_low,value.period_low,value.frequency_low};
                    interrupt();signal_guard(point_evidence);
                }
            }
            receipt.first_tick=nonabsence?point_evidence.required_first_tick:evidence.required_first_tick;
            receipt.past_last_tick=nonabsence?point_evidence.required_past_last_tick:evidence.required_past_last_tick;
            if(stop.stop_requested())return;
            if(refresh_due(receipt))attempt_receipt=receipt;
            const auto timing=coherent_quiet_timing_receipt(evidence,point_evidence);
            if(timing==CoherentQuietTimingReceipt::contradiction) {
                ++diagnostics.certificate_contradictions;interrupt();
            } else if(nonabsence) {
                if(timing==CoherentQuietTimingReceipt::compatible)
                    transport(unit,geometry,evidence,point_evidence,receipt);
            } else if(evidence.presence==CoherentQuietPresence::absent) {
                if(diagnostics.support_limited) {interrupt();pop();continue;}
                const auto [begin,end]=covered(unit);
                if(end>input.past_last_tick) {retry_after=end;return;}
                if(begin<end)absent(input,begin,end);
                else interrupt();
            } else if(!evidence.fully_observed||!evidence.family_partition_complete||!evidence.has_compatible_cell_hull||
                      evidence.presence!=CoherentQuietPresence::unscored||evidence.has_nonabsence_point||
                      diagnostics.support_limited) {
                interrupt();
                if(!evidence.fully_observed)++diagnostics.stale_units;
            }
            // A fully evaluated ambiguous window supplies no quiet ticks.
            // A later complete absence certificate can extend a prior run
            // only where its common physical coverage overlaps or touches
            // the certified endpoint. The ledger restarts at any real gap.
            pop();
        }
    }
};

CoherentQuietObserver::CoherentQuietObserver(const Profile& p,ChannelBounds bounds,std::size_t factor,std::uint64_t delay)
    :impl_(std::make_unique<Impl>(p,bounds,factor,delay)) {}
CoherentQuietObserver::~CoherentQuietObserver()=default;
CoherentQuietObserver::CoherentQuietObserver(CoherentQuietObserver&&) noexcept=default;
CoherentQuietObserver& CoherentQuietObserver::operator=(CoherentQuietObserver&&) noexcept=default;
void CoherentQuietObserver::acquisition_anchor(std::uint64_t source,double low,double high,std::uint64_t consumed) {
    auto& p=*impl_;
    if(!std::isfinite(low)||!std::isfinite(high)||low<0||high<low)
        throw Error("Fast coherent acquisition requires its complete public search interval");
    const auto reference=tick(std::floor((L(low)+high)/2));
    p.anchor=Impl::Anchor{source,reference,
        std::nextafter(low-double(reference),-std::numeric_limits<double>::infinity()),
        std::nextafter(high-double(reference),std::numeric_limits<double>::infinity())};
    p.schedule.reset();p.first=p.count=0;p.retry_after=0;p.interrupt();
    p.latest_present=tick(high);
    if(source==std::numeric_limits<std::uint64_t>::max()||consumed<p.latest_present)
        throw Error("Fast coherent acquisition consumed support is invalid");
    // Acquisition can inspect later lookahead than its marker endpoint. Its
    // actual consumed input, rather than a guessed pulse radius, excludes all
    // that support from the first fresh nonabsence timing receipt.
    p.timing_receipt=p.attempt_receipt=Impl::Receipt{source,source+1,0,consumed};
    p.diagnostics={};p.diagnostics.anchor_source=source;
    p.diagnostics.anchor_width=p.anchor->high-p.anchor->low;
    p.diagnostics.maximum_anchor_width=p.diagnostics.anchor_width;
    p.diagnostics.receipt_first_source=source;p.diagnostics.receipt_past_last_source=source+1;
    p.diagnostics.receipt_past_last_tick=consumed;
    if(p.guard>std::numeric_limits<std::uint64_t>::max()-p.latest_present)
        throw Error("Fast coherent acquisition guard exceeds native timing");
    p.eligible_after=p.latest_present+p.guard;
}
void CoherentQuietObserver::tracking_hint(std::uint64_t source,double time,double period,double frequency) {
    auto& p=*impl_;
    if(!std::isfinite(time)||time<0||time>=0x1p51||!std::isfinite(period)||!std::isfinite(frequency)||
       period<p.period_low||period>p.period_high||std::abs(frequency)>p.frequency_bound)return;
    const auto reference=static_cast<std::uint64_t>(std::floor(time));
    p.hint=Impl::Hint{source,reference,time-double(reference),period,frequency};
}
void CoherentQuietObserver::observe_public_presence(double past_last) {
    auto& p=*impl_;
    if(!p.anchor)return;
    p.interrupt();
    p.retain_signal(tick(past_last));
}
void CoherentQuietObserver::public_symbol(std::uint64_t source,std::complex<double> known,
    std::uint64_t first,std::uint64_t end,const CoherentQuietWord& filter) {
    if(!impl_->anchor)return;
    if(auto unit=impl_->schedule.push(source,known,first,end,filter))impl_->add_unit(std::move(*unit));
}
void CoherentQuietObserver::observe(CoherentQuietHistory input,std::stop_token stop) {impl_->observe(input,stop);}
bool CoherentQuietObserver::complete() const noexcept {return impl_->quiet.completion_tick().has_value();}
std::optional<std::uint64_t> CoherentQuietObserver::completion_input_tick() const noexcept {return impl_->quiet.completion_tick();}
std::size_t CoherentQuietObserver::history_capacity() const noexcept {return impl_->history;}
CoherentQuietObserverProgress CoherentQuietObserver::progress() const noexcept {return impl_->diagnostics;}
void CoherentQuietObserver::set_family_diagnostic(CoherentQuietFamilyDiagnostic diagnostic) {
    impl_->family_diagnostic=std::move(diagnostic);
}
std::size_t CoherentQuietObserver::workspace_bytes() const noexcept {
    const auto retained=impl_->curves?impl_->curves->workspace_bytes():0;
    const auto pool=impl_->workers?impl_->workers->reserved_bytes(impl_->stack_bytes):0;
    const auto work=std::max(retained,impl_->peak_temporary);
    const auto base=sizeof(*this)+sizeof(Impl);
    if(work>std::numeric_limits<std::size_t>::max()-base||pool>std::numeric_limits<std::size_t>::max()-base-work)
        return std::numeric_limits<std::size_t>::max();
    return base+work+pool;
}

std::uint64_t coherent_quiet_tail_samples(const Profile& p) {
    validate(p);
    constexpr L clock=.001L;
    const auto public_window=L(public_window_symbols(p))/p.symbol_rate;
    const SingleCarrierSchedule schedule(p);
    const auto pilot_words=(coherent_quiet_word_symbols+schedule.pilot_count-1)/schedule.pilot_count;
    const auto fragment_step=L(pilot_words*(schedule.pilot_stride+schedule.pilot_count))/p.symbol_rate;
    const auto pulse=2*single_carrier_pulse_radius(p)/p.symbol_rate;
    const auto preparation=3*public_window*(2*clock/(1-clock*clock));
    // A transition unit may still contain the last present pilot. Reserve
    // one more quiet run in the wide wire family for interrupted scoring.
    const auto quiet_budget=supports_wide_wire_tracking(p)||uses_local_qam_tracking(p)?12.L:6.L;
    const auto evidence_window=public_window+quiet_budget+fragment_step;
    const auto observation=evidence_window+pulse+.024L+
        16.L/p.symbol_rate+clock*(quiet_budget+public_window)+preparation+4.L/p.sample_rate;
    const auto seconds=std::max(6.25L,observation/(1-clock));
    return tick(seconds*p.sample_rate);
}
} // namespace datapump::fast::detail
