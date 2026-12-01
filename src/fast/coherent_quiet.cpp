#include "coherent_quiet.hpp"
#include "coherent_quiet_curve.hpp"
#include "ssb_acquisition_workers.hpp"
#include "filter_history.hpp"
#include "datapump/types.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <vector>

namespace datapump::fast::detail {
namespace {
using C=std::complex<double>;
using L=long double;
constexpr double mean_limit=.30,fragment_limit=.80,strong_mean=.64;
constexpr L arithmetic=1024*std::numeric_limits<double>::epsilon();

bool finite(C value) {return std::isfinite(value.real())&&std::isfinite(value.imag());}
L magnitude(C value) {return std::abs(L(value.real()))+std::abs(L(value.imag()));}
double upper(L value) {
    return std::nextafter(static_cast<double>(value),std::numeric_limits<double>::infinity());
}
struct Coordinate {std::uint64_t integer=0;double fraction=0.;};
std::optional<Coordinate> coordinate(std::uint64_t reference,double relative) {
    if(!std::isfinite(relative)||std::abs(relative)>=0x1p51)return {};
    const auto whole=std::floor(relative);
    const auto displacement=static_cast<std::int64_t>(whole);
    if(displacement<0&&std::uint64_t(-displacement)>reference)return {};
    if(displacement>=0&&std::uint64_t(displacement)>std::numeric_limits<std::uint64_t>::max()-reference)return {};
    const auto integer=displacement<0?reference-std::uint64_t(-displacement):reference+std::uint64_t(displacement);
    return Coordinate{integer,relative-whole};
}
// Component-wise extrema of the derivative quadratic cover the complete
// cubic segment. The component 1-norm then bounds its complex magnitude.
double segment_derivative(C a,C b,C c,C d) {
    const auto component=[](L a,L b,L c,L d) {
        const auto A=(c-a)/2,B=a-2.5L*b+2*c-d/2,C=1.5L*(b-c)+(d-a)/2;
        const auto derivative=[&](L f){return A+2*B*f+3*C*f*f;};
        auto bound=std::max(std::abs(derivative(0)),std::abs(derivative(1)));
        if(C!=0) {const auto point=-B/(3*C);if(point>0&&point<1)bound=std::max(bound,std::abs(derivative(point)));}
        return bound+arithmetic*(std::abs(a)+std::abs(b)+std::abs(c)+std::abs(d));
    };
    return upper(component(a.real(),b.real(),c.real(),d.real())+
        component(a.imag(),b.imag(),c.imag(),d.imag()));
}
struct History {
    CoherentQuietHistory input;
    std::uint64_t first=0;
    std::size_t leaves=0;
    std::vector<double> tree;

    History(CoherentQuietHistory h,std::uint64_t support_first,std::uint64_t support_end):input(h),first(support_first+1),
        leaves(std::bit_ceil(static_cast<std::size_t>(support_end-support_first-3))),tree(2*leaves) {
        for(auto i=first;i+2<support_end;++i)
            tree[leaves+static_cast<std::size_t>(i-first)]=segment_derivative(at(i-1),at(i),at(i+1),at(i+2));
        for(auto i=leaves;i-->1;)tree[i]=std::max(tree[2*i],tree[2*i+1]);
    }
    C at(std::uint64_t i) const {return input.ring[i%input.ring.size()];}
    double range(std::size_t first,std::size_t end) const {
        double result=0;
        for(first+=leaves,end+=leaves;first<end;first/=2,end/=2) {
            if(first&1)result=std::max(result,tree[first++]);
            if(end&1)result=std::max(result,tree[--end]);
        }
        return result;
    }
    double derivative(std::uint64_t first,std::uint64_t end) const {
        return range(static_cast<std::size_t>(first-this->first),static_cast<std::size_t>(end-this->first));
    }
};
struct WordScore {double sampled=0.,upper=1.;};
struct SampleBound {C value{};L error=0.;};
using PreparedWords=std::array<std::array<SampleBound,coherent_quiet_word_symbols>,coherent_quiet_words>;
struct PreparedGeometry {
    CoherentQuietCell cell;
    std::array<PreparedWords,2> branches;
};
bool same_timing(CoherentQuietCell a,CoherentQuietCell b) {
    return a.center_low==b.center_low&&a.center_high==b.center_high&&
        a.period_low==b.period_low&&a.period_high==b.period_high;
}
bool identity_filter(const CoherentQuietWord& word) {
    for(std::size_t j=0;j<word.filter_taps;++j)
        if(word.weights[j]!=(j==word.filter_taps/2?C(1):C{}))return false;
    return true;
}

constexpr auto raw_tap=coherent_quiet_filter_taps;
constexpr auto sample_sites=coherent_quiet_word_symbols*(raw_tap+1);
struct WordSamples {
    std::array<double,sample_sites> offsets{};
    std::array<std::array<unsigned,raw_tap+1>,coherent_quiet_word_symbols> indices{};
    unsigned count=0;
    bool identity=false;
};

WordSamples word_samples(const CoherentQuietWord& word) {
    struct Site {double offset;unsigned symbol,tap;};
    std::array<Site,sample_sites> sites;
    unsigned count=0;
    WordSamples plan;
    plan.identity=identity_filter(word);
    for(unsigned k=0;k<word.count;++k) {
        const auto offset=word.first_symbol_offset+word.symbol_offsets[k];
        sites[count++]={offset,k,raw_tap};
        if(!plan.identity)for(unsigned j=0;j<word.filter_taps;++j) {
            if(word.weights[j]!=C{})
                sites[count++]={offset+(double(j)-double(word.filter_taps/2))*.5,k,j};
        }
    }
    std::ranges::sort(std::span(sites).first(count),{},&Site::offset);
    for(const auto& site:std::span(sites).first(count)) {
        if(!plan.count||site.offset!=plan.offsets[plan.count-1])plan.offsets[plan.count++]=site.offset;
        plan.indices[site.symbol][site.tap]=plan.count-1;
    }
    return plan;
}

struct ObservedSample {C value;L error,scale;};

bool prepare_word(const History& history,const CoherentQuietWord& word,const WordSamples& plan,
    std::uint64_t reference,CoherentQuietCell cell,
    std::span<SampleBound,coherent_quiet_word_symbols> raw_output,
    std::span<SampleBound,coherent_quiet_word_symbols> filtered_output,
    std::span<ObservedSample,sample_sites> samples,CoherentQuietEvidence& work) {
    const auto center=std::midpoint(cell.center_low,cell.center_high);
    const auto period=std::midpoint(cell.period_low,cell.period_high);
    const auto half_center=(cell.center_high-cell.center_low)*.5;
    const auto half_period=(cell.period_high-cell.period_low)*.5;
    // Adjacent pilot symbols can use the same cubic input at overlapping
    // filter taps. The point, radius and error are functions only of the
    // effective offset and the common physical timing cell.
    for(unsigned i=0;i<plan.count;++i) {
        const auto offset=plan.offsets[i];
        const auto time=center+offset*period;
        const auto rounding=arithmetic*(std::abs(L(center))+std::abs(L(offset)*period)+1);
        const auto radius=upper(L(half_center)+std::abs(L(offset))*half_period+rounding);
        const auto at=coordinate(reference,time),lo=coordinate(reference,time-radius),hi=coordinate(reference,time+radius);
        if(!at||!lo||!hi||lo->integer<1||hi->integer>std::numeric_limits<std::uint64_t>::max()-3)return false;
        const auto sample=cubic_history_point(history.input.ring,at->integer,at->fraction);
        ++work.interpolation_samples;
        const auto local=magnitude(history.at(at->integer-1))+magnitude(history.at(at->integer))+
            magnitude(history.at(at->integer+1))+magnitude(history.at(at->integer+2));
        samples[i]={sample,history.derivative(lo->integer,hi->integer+1)*radius+arithmetic*local,local};
    }
    const auto project=[&](bool raw,std::span<SampleBound,coherent_quiet_word_symbols> output) {
        for(unsigned k=0;k<word.count;++k) {
            C value{};L error=0,scale=0;
            const auto first=raw?raw_tap:0;
            const auto end=raw?raw_tap+1:word.filter_taps;
            for(auto j=first;j<end;++j) {
                const auto weight=raw?C(1):word.weights[j];
                if(weight==C{})continue;
                const auto& sample=samples[plan.indices[k][j]];
                value+=weight*sample.value;
                error+=magnitude(weight)*sample.error;
                scale+=magnitude(weight)*sample.scale;
                work.filter_macs+=!raw;
            }
            error+=arithmetic*scale;
            if(!finite(value)||!std::isfinite(error))return false;
            output[k]={value,error};
        }
        return true;
    };
    if(!project(true,raw_output))return false;
    if(plan.identity) {
        std::ranges::copy(raw_output,filtered_output.begin());
        ++work.identity_projection_reuses;
        return true;
    }
    return project(false,filtered_output);
}
void prepare_carrier(std::span<std::complex<L>> table,CoherentQuietCell cell) {
    const auto frequency=std::midpoint(cell.frequency_low,cell.frequency_high);
    const auto period=std::midpoint(cell.period_low,cell.period_high);
    constexpr L pi=3.141592653589793238462643383279502884L;
    const auto angle=std::remainder(L(frequency)*period,2*pi);
    std::complex<L> rotation(1,0),term(1,0);
    for(unsigned n=1;n<=48;++n) {term*=std::complex<L>(0,angle)/L(n);rotation+=term;}
    table[0]=1;
    for(std::size_t k=1;k<table.size();++k)table[k]=table[k-1]*rotation;
}
std::optional<WordScore> word_score(const CoherentQuietWord& word,
    std::span<const SampleBound,coherent_quiet_word_symbols> samples,
    std::span<const std::complex<L>> carrier,CoherentQuietCell cell) {
    const auto period=std::midpoint(cell.period_low,cell.period_high);
    const auto half_period=(cell.period_high-cell.period_low)*.5;
    const auto frequency=std::midpoint(cell.frequency_low,cell.frequency_high);
    const auto half_frequency=(cell.frequency_high-cell.frequency_low)*.5;
    L norm=0,error_squared=0,template_norm=0;
    std::complex<L> cross{};
    for(std::size_t k=0;k<word.count;++k) {
        const auto& sample=samples[k];
        auto error=sample.error;
        const auto offset=L(word.symbol_offsets[k])-L(word.symbol_offsets[word.count-1])*.5L;
        const auto known=std::complex<L>(word.known[k].real(),word.known[k].imag())*carrier[word.symbol_offsets[k]];
        const auto y=std::complex<L>(sample.value.real(),sample.value.imag());
        cross+=y*std::conj(known);norm+=std::norm(y);template_norm+=std::norm(known);
        const auto phase_radius=std::abs(offset)*(std::abs(L(frequency))*half_period+
            L(cell.period_high)*half_frequency);
        const auto phase_error=std::min(L(2),phase_radius)+
            arithmetic*(1+std::abs(L(frequency)*period))*(carrier.size()+1);
        error+=(std::abs(y.real())+std::abs(y.imag())+error)*phase_error;
        error_squared+=error*error;
    }
    if(!(template_norm>0)||!std::isfinite(template_norm)||!std::isfinite(norm)||!std::isfinite(error_squared))return {};
    if(norm==0&&error_squared==0)return WordScore{0.,0.};
    const auto r=std::sqrt(norm),E=std::sqrt(error_squared);
    const auto z=std::abs(cross)/std::sqrt(template_norm);
    const auto slack=arithmetic*(r+z+E);
    const auto sampled=norm>0?std::clamp(L(std::norm(cross)/(template_norm*norm)),L(0),L(1)):L(0);
    const auto denominator=r-E-slack;
    const auto bound=denominator>0?std::min(L(1),std::pow((z+E+slack)/denominator,2)):L(1);
    return WordScore{static_cast<double>(sampled),upper(bound)};
}
}

struct CoherentQuietCurveCache::Impl {
    struct Entry {
        std::optional<std::uint64_t> source;
        CoherentQuietWord word;
        CoherentQuietCell domain;
        std::uint64_t reference=0;
        std::unique_ptr<CoherentQuietCurve> raw,filtered;
    };
    double nominal;
    double future_extent;
    std::shared_ptr<SsbWorkPool> workers;
    std::vector<std::unique_ptr<Entry>> entries;
    std::array<Entry*,coherent_quiet_words> active{};
    std::array<CoherentQuietWord,coherent_quiet_words> current{};
    std::uint64_t reference=0;
    std::size_t peak=0;
    std::size_t budget;
    CoherentQuietCurveCacheProgress progress;
    explicit Impl(double period,std::shared_ptr<SsbWorkPool> pool,double extent,std::size_t byte_budget)
        :nominal(period),future_extent(extent),workers(std::move(pool)),budget(byte_budget) {
        if(!std::isfinite(period)||period<=0||!std::isfinite(extent)||extent<0||extent>=0x1p51)
            throw Error("Invalid coherent quiet nominal geometry");
        entries.reserve(coherent_quiet_words);
    }
    static L difference(std::uint64_t a,std::uint64_t b) {return a>=b?L(a-b):-L(b-a);}
    static std::optional<std::uint64_t> identity(std::optional<std::uint64_t> source,double offset) {
        if(!source||!std::isfinite(offset)||std::abs(offset)>=0x1p51||offset!=std::floor(offset))return {};
        const auto displacement=static_cast<std::int64_t>(offset);
        if(displacement<0) {
            if(std::uint64_t(-displacement)>*source)return {};
            return *source-std::uint64_t(-displacement);
        }
        if(std::uint64_t(displacement)>std::numeric_limits<std::uint64_t>::max()-*source)return {};
        return *source+std::uint64_t(displacement);
    }
    static bool descriptor(const CoherentQuietWord& a,const CoherentQuietWord& b) {
        return a.count==b.count&&a.filter_taps==b.filter_taps&&a.known==b.known&&a.weights==b.weights&&
            a.symbol_offsets==b.symbol_offsets;
    }
    std::pair<L,L> range(const Entry& entry,const CoherentQuietWord& word,CoherentQuietCell cell) const {
        const auto offset=L(word.first_symbol_offset)+L(word.symbol_offsets.back())/2;
        const auto displacement=difference(reference,entry.reference);
        L low=std::numeric_limits<L>::infinity(),high=-low;
        for(const auto center:{cell.center_low,cell.center_high})for(const auto period:{cell.period_low,cell.period_high}) {
            const auto value=displacement+L(center)+offset*period;
            low=std::min(low,value);high=std::max(high,value);
        }
        return {low,high};
    }
    std::size_t bytes() const noexcept {
        auto bytes=sizeof(*this)+entries.capacity()*sizeof(std::unique_ptr<Entry>);
        for(const auto& entry:entries) {
            bytes+=sizeof(Entry);
            if(entry->raw)bytes+=entry->raw->diagnostics().retained_bytes;
            if(entry->filtered)bytes+=entry->filtered->diagnostics().retained_bytes;
        }
        return bytes;
    }
    void prepare(CoherentQuietHistory input,std::span<const CoherentQuietWord,coherent_quiet_words> words,
        std::uint64_t input_reference,CoherentQuietCell domain,std::optional<std::uint64_t> source,std::stop_token stop) {
        reference=input_reference;std::ranges::copy(words,current.begin());active.fill(nullptr);progress={};
        auto remaining_preparation_operations=coherent_quiet_preparation_operation_limit;
        std::array<std::optional<std::uint64_t>,coherent_quiet_words> identities{};
        for(std::size_t i=0;i<words.size();++i)identities[i]=identity(source,words[i].first_symbol_offset);
        for(std::size_t i=0;i<words.size()&&!stop.stop_requested();++i) {
            Entry* found=nullptr;
            std::optional<std::size_t> replacement;
            if(identities[i])for(auto& entry:entries)if(entry->source==identities[i]) {
                const auto [low,high]=range(*entry,words[i],domain);
                const auto frequency=std::max(std::abs(domain.frequency_low),std::abs(domain.frequency_high));
                const auto old_frequency=std::max(std::abs(entry->domain.frequency_low),std::abs(entry->domain.frequency_high));
                if(descriptor(entry->word,words[i])&&entry->raw&&low>=entry->raw->low()&&high<=entry->raw->high()&&
                   domain.period_low>=entry->domain.period_low&&domain.period_high<=entry->domain.period_high&&
                   frequency<=old_frequency) {found=entry.get();break;}
                if(std::ranges::find(active,entry.get())==active.end())
                    replacement=static_cast<std::size_t>(&entry-entries.data());
            }
            if(found) {active[i]=found;++progress.reused;continue;}
            std::size_t slot=replacement.value_or(entries.size());
            if(slot==coherent_quiet_words) {
                const auto disposable=std::ranges::find_if(entries,[&](const auto& entry) {
                    return std::ranges::find(active,entry.get())==active.end()&&
                        (!entry->source||std::ranges::find(identities,entry->source)==identities.end());
                });
                if(disposable==entries.end())throw Error("Coherent quiet cache ownership exceeded its fixed bound");
                slot=static_cast<std::size_t>(disposable-entries.begin());
            }
            // Release the replaced immutable curve before preparing its
            // successor; the other active rolling fragments remain owned.
            if(slot<entries.size())entries[slot]=std::make_unique<Entry>();
            auto candidate=std::make_unique<Entry>();
            candidate->source=identities[i];candidate->word=words[i];candidate->domain=domain;candidate->reference=reference;
            auto preparation_domain=domain;
            const auto padding=L(future_extent)*(L(domain.period_high)-domain.period_low);
            if(std::isfinite(padding)&&padding>=0) {
                preparation_domain.center_low=std::nextafter(double(L(domain.center_low)-padding),-
                    std::numeric_limits<double>::infinity());
                preparation_domain.center_high=std::nextafter(double(L(domain.center_high)+padding),
                    std::numeric_limits<double>::infinity());
            }
            const auto admit=[&](bool raw,std::size_t extra) -> std::optional<std::size_t> {
                const auto operations=CoherentQuietCurve::counted_operation_bound(words[i],raw,preparation_domain,nominal);
                if(operations>remaining_preparation_operations)
                    return {};
                remaining_preparation_operations-=operations;
                const auto bound=CoherentQuietCurve::workspace_bound(words[i],raw,preparation_domain,nominal,
                    workers?workers->worker_budget():1);
                const auto owned=bytes();
                if(owned>budget||extra>budget-owned||bound>budget-owned-extra)
                    throw Error("Fast coherent physical completion exceeds available DSP workspace");
                return owned+extra+bound;
            };
            auto required=CoherentQuietCurve::required_support(words[i],true,reference,preparation_domain,nominal);
            if(!identity_filter(words[i])) {
                const auto filtered=CoherentQuietCurve::required_support(words[i],false,reference,preparation_domain,nominal);
                if(filtered.past_last) {
                    required.first=std::min(required.first,filtered.first);
                    required.past_last=std::max(required.past_last,filtered.past_last);
                }
            }
            const auto retained=input.past_last_tick>input.ring.size()?input.past_last_tick-input.ring.size():0;
            if(required.first<retained||required.past_last>input.past_last_tick) {
                progress.required_first_tick=required.first;progress.required_past_last_tick=required.past_last;
                progress.stale=required.first<retained;progress.pending=!progress.stale;
                return;
            }
            try {
                const auto raw=admit(true,sizeof(Entry));
                // Curves only tighten the complete family's direct interval
                // bounds. A missing curve leaves the original bound in force.
                if(!raw)continue;
                peak=std::max(peak,*raw);
                candidate->raw=std::make_unique<CoherentQuietCurve>(input,words[i],true,reference,preparation_domain,nominal,workers,stop);
                if(!identity_filter(words[i])) {
                    const auto filtered=admit(false,sizeof(Entry)+candidate->raw->diagnostics().retained_bytes);
                    if(!filtered)continue;
                    peak=std::max(peak,*filtered);
                    candidate->filtered=std::make_unique<CoherentQuietCurve>(
                        input,words[i],false,reference,preparation_domain,nominal,workers,stop);
                }
            } catch(const CoherentQuietCurveCapacityUnavailable&) {
                // Segment reservations are ceilings on an optional bound.
                // The complete direct interval family still has to be scored.
                continue;
            } catch(const CoherentQuietCurveInputUnavailable&) {
                // The geometry preflight normally schedules this support.
                // An unexpected missing observation cannot fall through to
                // quiet or silently restart a costly unqualified scorer.
                if(stop.stop_requested())return;
                ++progress.unavailable;
                return;
            }
            auto preparation_peak=bytes()+sizeof(Entry);
            const auto raw_peak=candidate->raw->diagnostics().workspace_bytes;
            const auto filtered_peak=candidate->filtered?candidate->raw->diagnostics().retained_bytes+
                candidate->filtered->diagnostics().workspace_bytes:0;
            preparation_peak+=std::max(raw_peak,filtered_peak);
            peak=std::max(peak,preparation_peak);
            found=candidate.get();
            if(slot==entries.size())entries.push_back(std::move(candidate));
            else entries[slot]=std::move(candidate);
            active[i]=found;peak=std::max(peak,bytes());
            ++progress.prepared;
        }
    }
};

CoherentQuietCurveCache::CoherentQuietCurveCache(double period,std::shared_ptr<SsbWorkPool> workers,double extent,std::size_t budget)
    :impl_(std::make_unique<Impl>(period,std::move(workers),extent,budget)) {}
CoherentQuietCurveCache::~CoherentQuietCurveCache()=default;
CoherentQuietCurveCache::CoherentQuietCurveCache(CoherentQuietCurveCache&&) noexcept=default;
CoherentQuietCurveCache& CoherentQuietCurveCache::operator=(CoherentQuietCurveCache&&) noexcept=default;
void CoherentQuietCurveCache::prepare(CoherentQuietHistory h,std::span<const CoherentQuietWord,coherent_quiet_words> w,
    std::uint64_t r,CoherentQuietCell c,std::optional<std::uint64_t> s,std::stop_token stop) {impl_->prepare(h,w,r,c,s,stop);}
std::optional<double> CoherentQuietCurveCache::upper(std::size_t index,CoherentQuietCell cell) const {
    if(index>=coherent_quiet_words||!impl_->active[index])return {};
    const auto& entry=*impl_->active[index];
    if(!std::isfinite(cell.period_low)||!std::isfinite(cell.period_high)||!std::isfinite(cell.frequency_low)||
       !std::isfinite(cell.frequency_high)||cell.period_low<entry.domain.period_low||cell.period_high>entry.domain.period_high||
       cell.period_low>cell.period_high||cell.frequency_low>cell.frequency_high||
       std::max(std::abs(cell.frequency_low),std::abs(cell.frequency_high))>
           std::max(std::abs(entry.domain.frequency_low),std::abs(entry.domain.frequency_high)))return {};
    const auto [low,high]=impl_->range(entry,impl_->current[index],cell);
    auto bound=entry.raw->query(low,high);
    if(entry.filtered)bound=std::max(bound,entry.filtered->query(low,high));
    return std::min(1.,detail::upper(bound));
}
std::optional<CoherentQuietCurveCacheView> CoherentQuietCurveCache::diagnostic_view(
    std::size_t index,CoherentQuietCell cell) const {
    if(!upper(index,cell))return {};
    const auto& entry=*impl_->active[index];
    const auto [low,high]=impl_->range(entry,impl_->current[index],cell);
    return CoherentQuietCurveCacheView{entry.raw.get(),entry.filtered.get(),entry.word,entry.reference,low,high};
}
std::size_t CoherentQuietCurveCache::workspace_bytes() const noexcept {return sizeof(*this)+std::max(impl_->peak,impl_->bytes());}
const CoherentQuietCurveCacheProgress& CoherentQuietCurveCache::progress() const noexcept {return impl_->progress;}

namespace {
CoherentQuietEvidence family(CoherentQuietHistory input,
    std::span<const CoherentQuietWord,coherent_quiet_words> words,std::uint64_t reference,
    CoherentQuietCell initial,CoherentQuietLimits limits,std::stop_token stop,CoherentQuietCurveCache* curves,
    std::optional<std::uint64_t> source_reference,bool scalar,
    const CoherentQuietComponentBounds* component=nullptr) {
    CoherentQuietEvidence result;
    const auto fail=[&](std::string_view reason) {
        result.reason=reason;result.has_compatible_cell_hull=false;result.family_partition_complete=false;
        return result;
    };
    if(input.ring.size()<4||input.ring.size()>std::numeric_limits<std::size_t>::max()/(4*sizeof(double))||
       !limits.maximum_cells||!limits.maximum_depth||limits.maximum_depth>60||
       !std::isfinite(initial.center_low)||!std::isfinite(initial.center_high)||
       !std::isfinite(initial.period_low)||!std::isfinite(initial.period_high)||
       !std::isfinite(initial.frequency_low)||!std::isfinite(initial.frequency_high)||
       initial.center_low>initial.center_high||initial.period_low<=0||initial.period_low>initial.period_high||
       initial.frequency_low>initial.frequency_high||std::max(std::abs(initial.frequency_low),std::abs(initial.frequency_high))>4.)
        return fail("unsupported public timing geometry");
    double low=std::numeric_limits<double>::infinity(),high=-low;
    unsigned maximum_symbol_offset=0;
    for(const auto& word:words) {
        if(word.count!=16||!word.filter_taps||!(word.filter_taps&1)||
           word.filter_taps>coherent_quiet_filter_taps||!std::isfinite(word.first_symbol_offset))
            return fail("unsupported public word geometry");
        if(word.symbol_offsets[0]||word.symbol_offsets.back()>coherent_quiet_maximum_symbol_offset)
            return fail("unsupported public fragment extent");
        for(auto k=std::size_t{0};k<word.count;++k) {
            if(!finite(word.known[k]))return fail("nonfinite public word");
            if(k&&word.symbol_offsets[k]<=word.symbol_offsets[k-1])return fail("public symbols must be distinct and ordered");
        }
        L template_energy=0;
        for(const auto value:word.known)template_energy+=L(value.real())*value.real()+L(value.imag())*value.imag();
        if(!(template_energy>0)||!std::isfinite(template_energy))return fail("public template must have finite positive energy");
        maximum_symbol_offset=std::max(maximum_symbol_offset,word.symbol_offsets.back());
        for(auto j=std::size_t{0};j<word.filter_taps;++j)if(!finite(word.weights[j]))return fail("nonfinite public filter");
        const auto tap=double(word.filter_taps/2)*.5;
        for(const auto symbol:{word.first_symbol_offset-tap,word.first_symbol_offset+word.symbol_offsets.back()+tap})
            for(const auto center:{initial.center_low,initial.center_high})
                for(const auto period:{initial.period_low,initial.period_high}) {
                    const auto time=center+symbol*period;
                    const auto slack=upper(4*arithmetic*(std::abs(L(center))+std::abs(L(symbol)*period)+1));
                    low=std::min(low,time-slack);high=std::max(high,time+slack);
                }
    }
    const auto first=coordinate(reference,low),last=coordinate(reference,high);
    if(!first||!last||!first->integer||last->integer>std::numeric_limits<std::uint64_t>::max()-3)
        return fail("public timing support exceeds native coordinates");
    result.required_first_tick=first->integer-1;
    result.required_past_last_tick=last->integer+3;
    const auto retained=input.past_last_tick>input.ring.size()?input.past_last_tick-input.ring.size():0;
    if(result.required_first_tick<retained)return fail("public timing support is stale");
    if(result.required_past_last_tick>input.past_last_tick) {
        result.presence=CoherentQuietPresence::pending;return fail("public timing support is not yet observed");
    }
    result.fully_observed=true;result.exact_zero=true;
    for(auto i=result.required_first_tick;i<result.required_past_last_tick;++i) {
        const auto value=input.ring[i%input.ring.size()];
        if(!finite(value))return fail("nonfinite public timing input");
        result.exact_zero&=value==C{};
    }
    if(result.exact_zero) {
        result.presence=CoherentQuietPresence::absent;result.reason="fully observed zero public timing family";
        result.family_partition_complete=true;
        result.negative_leaf_cells=1;result.negative_parameter_fraction=1.;
        return result;
    }
    std::unique_ptr<CoherentQuietCurveCache> local_curves;
    if(scalar) {
        if(!curves) {
            local_curves=std::make_unique<CoherentQuietCurveCache>(std::midpoint(initial.period_low,initial.period_high));
            curves=local_curves.get();
        }
        curves->prepare(input,words,reference,initial,source_reference,stop);
        if(stop.stop_requested())return fail("public timing cancelled");
        result.workspace_bytes=curves->workspace_bytes();
        const auto& preparation=curves->progress();
        if(preparation.pending||preparation.stale||preparation.unavailable) {
            if(preparation.required_past_last_tick) {
                result.required_first_tick=std::min(result.required_first_tick,preparation.required_first_tick);
                result.required_past_last_tick=std::max(result.required_past_last_tick,preparation.required_past_last_tick);
            }
            if(preparation.pending)result.presence=CoherentQuietPresence::pending;
            return fail(preparation.pending?"public curve support is not yet observed":"public curve support unavailable or stale");
        }
    }
    History history(input,result.required_first_tick,result.required_past_last_tick);
    result.workspace_bytes+=history.tree.capacity()*sizeof(double);
    struct Pending {CoherentQuietCell cell;unsigned depth;};
    std::array<Pending,64> pending{};std::size_t ready=1;
    pending[0]={initial,0};
    constexpr std::size_t geometry_cache_entries=64;
    std::vector<PreparedGeometry> cache;cache.reserve(geometry_cache_entries);
    std::size_t next_cache=0;
    std::vector<std::complex<L>> carrier(maximum_symbol_offset+1);
    std::array<WordSamples,coherent_quiet_words> sample_plans;
    for(std::size_t i=0;i<words.size();++i)sample_plans[i]=word_samples(words[i]);
    std::array<ObservedSample,sample_sites> sample_scratch;
    result.workspace_bytes+=sizeof(pending)+cache.capacity()*sizeof(PreparedGeometry)+
        carrier.capacity()*sizeof(std::complex<L>)+sizeof(std::array<WordScore,coherent_quiet_words>)+
        sizeof(std::array<std::array<WordScore,2>,coherent_quiet_words>)+
        sizeof(sample_plans)+sizeof(sample_scratch);
    bool present=false;
    const auto retain=[&](CoherentQuietCell cell) {
        if(!result.has_compatible_cell_hull) {
            result.compatible_cell_hull=cell;result.highest_retained_cell=cell;
            result.has_compatible_cell_hull=true;return;
        }
        if(cell.center_high>result.highest_retained_cell.center_high)result.highest_retained_cell=cell;
        auto& hull=result.compatible_cell_hull;
        hull.center_low=std::min(hull.center_low,cell.center_low);hull.center_high=std::max(hull.center_high,cell.center_high);
        hull.period_low=std::min(hull.period_low,cell.period_low);hull.period_high=std::max(hull.period_high,cell.period_high);
        hull.frequency_low=std::min(hull.frequency_low,cell.frequency_low);hull.frequency_high=std::max(hull.frequency_high,cell.frequency_high);
    };
    const auto bounded_result=[&](std::string_view reason) {
        result.family_partition_complete=true;
        if(present)result.presence=CoherentQuietPresence::present;
        result.reason=reason;return result;
    };
    const auto word_receipt=[&](std::size_t index,CoherentQuietCell cell) -> CoherentQuietPositiveWord {
        const auto& word=words[index];
        const auto source=word.first_symbol_offset+word.symbol_offsets.back();
        const auto end=std::midpoint(cell.center_low,cell.center_high)+
            (word.first_symbol_offset+word.symbol_offsets.back()+word.filter_taps*.25)*
                std::midpoint(cell.period_low,cell.period_high);
        if(const auto tick=coordinate(reference,end);tick&&tick->integer<=std::numeric_limits<std::uint64_t>::max()-3) {
            return {true,source,tick->integer+3};
        }
        return {};
    };
    const auto note_present=[&](std::size_t index,CoherentQuietCell cell) {
        const auto receipt=word_receipt(index,cell);
        if(!receipt.present)return;
        result.latest_present_tick=std::max(result.latest_present_tick,receipt.physical_past_last_tick);
        auto& stored=result.positive_words[index];
        stored.present=true;stored.source_end_offset=receipt.source_end_offset;
        stored.physical_past_last_tick=std::max(stored.physical_past_last_tick,receipt.physical_past_last_tick);
    };
    while(ready&&!stop.stop_requested()) {
        if(result.evaluated_cells>=limits.maximum_cells) {
            for(const auto& item:std::span(pending).first(ready))retain(item.cell);
            return bounded_result("public timing work bound exhausted");
        }
        const auto item=pending[--ready];++result.evaluated_cells;
        auto prepared=std::ranges::find_if(cache,[&](const auto& entry){return same_timing(entry.cell,item.cell);});
        if(prepared==cache.end()) {
            if(cache.size()<geometry_cache_entries) {cache.emplace_back();prepared=cache.end()-1;}
            else {prepared=cache.begin()+next_cache;next_cache=(next_cache+1)%geometry_cache_entries;}
            prepared->cell=item.cell;++result.prepared_geometries;
            for(std::size_t i=0;i<words.size();++i)
                if(!prepare_word(history,words[i],sample_plans[i],reference,item.cell,
                        prepared->branches[1][i],prepared->branches[0][i],sample_scratch,result))
                    return fail("public timing samples could not be bounded");
        }
        prepare_carrier(carrier,item.cell);++result.carrier_tables;
        bool negative=true;
        bool strong_here=false;
        double sampled=0,bound=0;
        std::array<double,coherent_quiet_words> word_coherence{};
        std::array<std::array<WordScore,2>,coherent_quiet_words> component_scores{};
        bool component_positive=false;
        if(component) {
            double mean=0;
            for(std::size_t i=0;i<words.size();++i) {
                const auto raw=word_score(words[i],prepared->branches[1][i],carrier,item.cell);
                const auto filtered=sample_plans[i].identity?raw:word_score(words[i],prepared->branches[0][i],carrier,item.cell);
                if(!raw||!filtered)return fail("component public point could not be measured");
                component_scores[i]={*raw,*filtered};
                const auto value=std::max(raw->sampled,filtered->sampled);
                mean+=value;component_positive|=value>=fragment_limit;
            }
            component_positive|=mean/words.size()>=strong_mean;
        }
        for(std::size_t i=0;i<words.size();++i) {
            const auto& word=words[i];
            const auto raw=component?std::optional(component_scores[i][0]):
                word_score(word,prepared->branches[1][i],carrier,item.cell);
            const auto filtered=component?std::optional(component_scores[i][1]):
                sample_plans[i].identity?raw:word_score(word,prepared->branches[0][i],carrier,item.cell);
            if(!filtered||!raw)return fail("public timing cell could not be bounded");
            // Projection choice may differ between words. Physical timing,
            // clock and CFO remain the SAME cell for the complete unit.
            word_coherence[i]=std::max(filtered->sampled,raw->sampled);
            auto upper=std::max(filtered->upper,raw->upper);
            if(component) {
                // This component model REPLACES every affine negative bound;
                // the sampled common affine member below remains a veto only.
                upper=1.;
                if(!component_positive&&component->upper&&curves)if(const auto view=curves->diagnostic_view(i,item.cell))
                    if(const auto bound=component->upper(component->context,i,item.cell,*view)) {
                        if(!std::isfinite(*bound)||*bound<0.||*bound>1.)return fail("invalid component public bound");
                        upper=*bound;
                    }
            } else if(scalar&&curves)if(const auto bound=curves->upper(i,item.cell))upper=std::min(upper,*bound);
            // The observed common-cell point is itself in the family. No
            // auxiliary certificate can discard its measured coherence.
            upper=std::max(upper,word_coherence[i]);
            sampled+=word_coherence[i];bound+=upper;
            result.maximum_fragment_upper=std::max(result.maximum_fragment_upper,upper);
            if(word_coherence[i]>=fragment_limit) {
                present=true;
                strong_here=true;
                note_present(i,item.cell);
            }
            negative&=upper<fragment_limit;
        }
        sampled/=words.size();bound/=words.size();
        const auto previous_maximum=result.maximum_sampled_mean;
        result.maximum_sampled_mean=std::max(previous_maximum,sampled);
        result.maximum_mean_upper=std::max(result.maximum_mean_upper,bound);
        if(sampled>=strong_mean) {
            present=true;
            strong_here=true;
            for(std::size_t i=0;i<words.size();++i)if(word_coherence[i]>=strong_mean)note_present(i,item.cell);
        }
        if((sampled>mean_limit||strong_here)&&(!result.has_nonabsence_point||sampled>previous_maximum)) {
            result.has_nonabsence_point=true;
            result.nonabsence_point={std::midpoint(item.cell.center_low,item.cell.center_high),
                std::midpoint(item.cell.center_low,item.cell.center_high),
                std::midpoint(item.cell.period_low,item.cell.period_high),
                std::midpoint(item.cell.period_low,item.cell.period_high),
                std::midpoint(item.cell.frequency_low,item.cell.frequency_high),
                std::midpoint(item.cell.frequency_low,item.cell.frequency_high)};
            result.nonabsence_words={};
            for(std::size_t i=0;i<words.size();++i)if(word_coherence[i]>mean_limit)
                result.nonabsence_words[i]=word_receipt(i,result.nonabsence_point);
        }
        negative&=bound<=mean_limit;
        if(negative) {
            const auto width=item.cell.center_high-item.cell.center_low;
            if(!result.negative_leaf_cells)result.smallest_negative_center_width=width;
            else result.smallest_negative_center_width=std::min(result.smallest_negative_center_width,width);
            result.largest_negative_center_width=std::max(result.largest_negative_center_width,width);
            result.largest_negative_leaf_mean_upper=std::max(result.largest_negative_leaf_mean_upper,bound);
            ++result.negative_leaf_cells;
            const auto ratio=[](double low,double high,double original_low,double original_high) -> L {
                return original_high>original_low?(L(high)-low)/(L(original_high)-original_low):L(1);
            };
            const auto volume=ratio(item.cell.center_low,item.cell.center_high,initial.center_low,initial.center_high)*
                ratio(item.cell.period_low,item.cell.period_high,initial.period_low,initial.period_high)*
                ratio(item.cell.frequency_low,item.cell.frequency_high,initial.frequency_low,initial.frequency_high);
            result.negative_parameter_fraction=double(std::min(L(1),L(result.negative_parameter_fraction)+volume));
            continue;
        }
        auto a=item.cell,b=item.cell;
        double maximum_offset=0;
        for(const auto& word:words)maximum_offset=std::max(maximum_offset,
            std::max(std::abs(word.first_symbol_offset),std::abs(word.first_symbol_offset+word.symbol_offsets.back()))+word.filter_taps*.25);
        const auto period=std::midpoint(a.period_low,a.period_high);
        const auto center_extent=(a.center_high-a.center_low)/period;
        const auto period_extent=(a.period_high-a.period_low)*maximum_offset/period;
        const auto frequency_extent=(a.frequency_high-a.frequency_low)*a.period_high*maximum_symbol_offset*.5/3.141592653589793;
        // A small inconclusive cell must remain in the compatible family.
        // Repeated subdivision cannot turn moderate observed coherence into
        // strong presence or absence, and must not consume the whole budget.
        if(center_extent+period_extent<=.0625&&frequency_extent<=.0625) {retain(item.cell);continue;}
        if(item.depth>=limits.maximum_depth) {
            retain(item.cell);for(const auto& item:std::span(pending).first(ready))retain(item.cell);
            return bounded_result("public timing depth bound exhausted");
        }
        if(center_extent>=period_extent&&center_extent>=frequency_extent) {
            const auto middle=std::midpoint(a.center_low,a.center_high);
            if(middle<=a.center_low||middle>=a.center_high) {retain(item.cell);continue;}
            a.center_high=b.center_low=middle;
        } else if(period_extent>=frequency_extent) {
            const auto middle=std::midpoint(a.period_low,a.period_high);
            if(middle<=a.period_low||middle>=a.period_high) {retain(item.cell);continue;}
            a.period_high=b.period_low=middle;
        } else {
            const auto middle=std::midpoint(a.frequency_low,a.frequency_high);
            if(middle<=a.frequency_low||middle>=a.frequency_high) {retain(item.cell);continue;}
            a.frequency_high=b.frequency_low=middle;
        }
        if(ready+2>pending.size()) {
            retain(item.cell);for(const auto& item:std::span(pending).first(ready))retain(item.cell);
            return bounded_result("public timing subdivision storage exhausted");
        }
        pending[ready++]={a,item.depth+1};pending[ready++]={b,item.depth+1};
    }
    if(stop.stop_requested())return fail("public timing cancelled");
    if(result.has_compatible_cell_hull)return bounded_result("public timing retains compatible or ambiguous cells");
    result.family_partition_complete=true;
    result.presence=CoherentQuietPresence::absent;result.reason="every common public timing cell is absent";
    return result;
}
}

CoherentQuietExhaustedBudget coherent_quiet_exhausted_budget(const CoherentQuietEvidence& evidence) noexcept {
    if(evidence.reason=="public timing work bound exhausted")return CoherentQuietExhaustedBudget::cells;
    if(evidence.reason=="public timing depth bound exhausted")return CoherentQuietExhaustedBudget::depth;
    if(evidence.reason=="public timing subdivision storage exhausted")return CoherentQuietExhaustedBudget::storage;
    return CoherentQuietExhaustedBudget::none;
}

CoherentQuietTimingReceipt coherent_quiet_timing_receipt(const CoherentQuietEvidence& family,
    const CoherentQuietEvidence& point,bool cancelled) noexcept {
    if(cancelled||family.presence==CoherentQuietPresence::pending||!family.fully_observed||!family.family_partition_complete||
       !point.fully_observed||!point.has_nonabsence_point)return CoherentQuietTimingReceipt::unscored;
    if(family.presence==CoherentQuietPresence::absent)return CoherentQuietTimingReceipt::contradiction;
    if(!family.has_compatible_cell_hull)return CoherentQuietTimingReceipt::unscored;
    const auto& p=point.nonabsence_point;const auto& h=family.compatible_cell_hull;
    if(!std::isfinite(p.center_low)||p.center_low!=p.center_high||!std::isfinite(p.period_low)||
       p.period_low<=0.||p.period_low!=p.period_high||!std::isfinite(p.frequency_low)||
       p.frequency_low!=p.frequency_high)return CoherentQuietTimingReceipt::unscored;
    if(!std::isfinite(h.center_low)||!std::isfinite(h.center_high)||h.center_low>h.center_high||
       !std::isfinite(h.period_low)||!std::isfinite(h.period_high)||h.period_low<=0.||h.period_low>h.period_high||
       !std::isfinite(h.frequency_low)||!std::isfinite(h.frequency_high)||h.frequency_low>h.frequency_high)
        return CoherentQuietTimingReceipt::unscored;
    const bool includes=p.center_low>=h.center_low&&p.center_high<=h.center_high&&
        p.period_low>=h.period_low&&p.period_high<=h.period_high&&
        p.frequency_low>=h.frequency_low&&p.frequency_high<=h.frequency_high;
    return includes?CoherentQuietTimingReceipt::compatible:CoherentQuietTimingReceipt::contradiction;
}

CoherentQuietEvidence coherent_quiet_family(CoherentQuietHistory input,
    std::span<const CoherentQuietWord,coherent_quiet_words> words,std::uint64_t reference,
    CoherentQuietCell initial,CoherentQuietLimits limits,std::stop_token stop,CoherentQuietCurveCache* cache,
    std::optional<std::uint64_t> source_reference) {
    return family(input,words,reference,initial,limits,stop,cache,source_reference,true);
}

CoherentQuietEvidence coherent_quiet_component_family(CoherentQuietHistory input,
    std::span<const CoherentQuietWord,coherent_quiet_words> words,std::uint64_t reference,
    CoherentQuietCell initial,CoherentQuietComponentBounds bounds,CoherentQuietLimits limits,
    std::stop_token stop,CoherentQuietCurveCache* cache,std::optional<std::uint64_t> source_reference) {
    return family(input,words,reference,initial,limits,stop,cache,source_reference,true,&bounds);
}
CoherentQuietEvidence coherent_quiet_point_presence(CoherentQuietHistory input,
    std::span<const CoherentQuietWord,coherent_quiet_words> words,std::uint64_t reference,
    CoherentQuietCell point,std::stop_token stop) {
    if(point.center_low!=point.center_high||point.period_low!=point.period_high||point.frequency_low!=point.frequency_high)
        return {};
    auto result=family(input,words,reference,point,{1,1},stop,nullptr,{},false);
    // This API cannot export point absence or a falsely narrowed interval.
    result.has_compatible_cell_hull=false;
    if(result.presence!=CoherentQuietPresence::present)result.presence=CoherentQuietPresence::unscored;
    return result;
}
} // namespace datapump::fast::detail
