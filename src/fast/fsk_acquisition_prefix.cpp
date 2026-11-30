#include "fsk_acquisition_prefix.hpp"
#include "fsk_compatibility.hpp"
#include "fsk_schedule.hpp"
#include "ssb_acquisition_workers.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cfenv>
#include <cmath>
#include <complex>
#include <functional>
#include <limits>
#include <tuple>
#include <utility>

namespace datapump::fast::detail {
namespace {
using C=std::complex<double>;
using R=long double;
constexpr std::size_t maximum_shapes=8,maximum_bins=9,maximum_edges=768;
void require(bool value,const char* message) {if(!value)throw Error(message);}
void cancelled(std::stop_token stop) {require(!stop.stop_requested(),"FSK acquisition prefix cancelled");}
void arithmetic_environment() {
#if defined(__FAST_MATH__)
    throw Error("FSK acquisition prefix does not support fast-math arithmetic");
#endif
    require(std::fegetround()==FE_TONEAREST&&std::numeric_limits<double>::is_iec559&&
        std::numeric_limits<double>::digits==53&&std::numeric_limits<float>::is_iec559&&
        std::numeric_limits<float>::digits==24,"FSK acquisition prefix requires IEEE FP64 round-to-nearest arithmetic");
    require(std::numeric_limits<R>::radix==2&&std::numeric_limits<R>::has_denorm==std::denorm_present,
        "FSK acquisition prefix requires binary long-double arithmetic with gradual underflow");
    // Actual-type probes also reject reduced x87 precision and active flush
    // modes; numeric_limits alone cannot establish the bound arithmetic.
    volatile R tiny_long=std::numeric_limits<R>::denorm_min();
    volatile R twice_long=tiny_long+tiny_long;
    volatile R one_long=1;
    volatile R epsilon_long=std::numeric_limits<R>::epsilon();
    volatile R incremented_long=one_long+epsilon_long;
    volatile R difference_long=incremented_long-one_long;
    require(tiny_long>0&&twice_long>tiny_long&&incremented_long>one_long&&difference_long==epsilon_long,
        "FSK acquisition prefix requires actual long-double precision and gradual underflow");
    volatile float tiny_float=std::numeric_limits<float>::denorm_min();
    volatile double converted=tiny_float;
    volatile double tiny_double=std::numeric_limits<double>::denorm_min();
    volatile double doubled=tiny_double+tiny_double;
    volatile double normal=std::numeric_limits<double>::min();
    volatile double half=.5;
    volatile double subnormal=normal*half;
    require(converted>0&&converted==static_cast<double>(std::numeric_limits<float>::denorm_min())&&
        doubled>0&&doubled==2*std::numeric_limits<double>::denorm_min()&&
        subnormal>0&&subnormal==std::numeric_limits<double>::min()*.5,
        "FSK acquisition prefix requires preserved float input and gradual FP64 underflow");
}
std::size_t add(std::size_t a,std::size_t b) {
    require(b<=std::numeric_limits<std::size_t>::max()-a,"FSK acquisition prefix workspace overflow");return a+b;
}
std::size_t mul(std::size_t a,std::size_t b) {
    require(!b||a<=std::numeric_limits<std::size_t>::max()/b,"FSK acquisition prefix workspace overflow");return a*b;
}
std::uint64_t past_tick(std::uint64_t first,std::size_t count) {
    require(count<=std::numeric_limits<std::uint64_t>::max()-first,"FSK acquisition prefix tick overflow");
    return first+count;
}
R up(R x) {
    require(std::isfinite(x)&&x>=0,"FSK acquisition prefix error bound overflow");
    if(x==0)return 0;
    const auto value=std::nextafter(x,std::numeric_limits<R>::infinity());
    require(std::isfinite(value),"FSK acquisition prefix error bound overflow");return value;
}
R plus(R a,R b) {return up(a+b);}
R times(R a,R b) {return up(a*b);}
R gamma(std::size_t count) {
    const auto x=times(R(count),std::numeric_limits<double>::epsilon());
    require(x<.5L,"FSK acquisition prefix arithmetic exceeds its numerical envelope");
    return up(x/std::nextafter(1-x,-std::numeric_limits<R>::infinity()));
}
double narrow_up(R value) {
    value=up(value);if(value==0)return 0;
    const auto result=std::nextafter(static_cast<double>(value),std::numeric_limits<double>::infinity());
    require(std::isfinite(result),"FSK acquisition prefix error bound exceeds double range");return result;
}
bool finite(C value) {return std::isfinite(value.real())&&std::isfinite(value.imag());}
R abs1(C value) {return plus(std::abs(R(value.real())),std::abs(R(value.imag())));}

struct Query {std::uint64_t first=0;const FskTimingBank* bank=nullptr;std::size_t raw=0,shape=0;};
struct OrderedQuery {FskAcquisitionWindow window;std::size_t original=0;};
struct RawWindow {std::uint64_t first=0;std::size_t count=0;};
struct OrderedRaw {RawWindow window;std::size_t query=0;};
struct Edge {std::size_t index=0;double correction=0;};
struct Shape {std::size_t count=0;bool ramp_up=false,ramp_down=false;std::vector<Edge> edges;};
struct Term {double frequency=0;std::size_t query=0,flat=0;};
struct Correlation {std::size_t query=0,first_endpoint=0,past_endpoint=0;};
struct Job {
    double frequency=0;
    std::size_t first_correlation=0,past_correlation=0;
    std::array<bool,maximum_shapes> shapes{};
    std::size_t edge_count=0;
};
struct Endpoint {C sum{},phase{};};
struct Value {C correlation{};double error=0;};
struct RawValue {double energy=0,error=0;};
struct ActiveLease {
    std::atomic<std::size_t>& active;
    ActiveLease(std::atomic<std::size_t>& a,std::atomic<std::size_t>& peak):active(a) {
        const auto value=active.fetch_add(1,std::memory_order_relaxed)+1;
        auto old=peak.load(std::memory_order_relaxed);
        while(old<value&&!peak.compare_exchange_weak(old,value,std::memory_order_relaxed)){}
    }
    ~ActiveLease() {active.fetch_sub(1,std::memory_order_relaxed);}
};
void maximum(std::atomic<std::size_t>& target,std::size_t value) {
    auto before=target.load(std::memory_order_relaxed);
    while(before<value&&!target.compare_exchange_weak(before,value,std::memory_order_relaxed)){}
}

// Complex-L1 error for one window correlation. Each endpoint prefix uses
// eight interleaved ordinary FP64 sums, then an ascending eight-term sum;
// gamma(steps+16) conservatively covers every product and addition path.
R correlation_error(std::uint32_t fs,std::size_t steps,std::size_t edges,R absolute_input) {
    if(absolute_input==0)return 0;
    const R recurrence=fsk_bounded_recurrence_coefficient_error_upper(fs,steps);
    const R center=fsk_bounded_rotation_coefficient_error_upper();
    const auto prefix=times(times(2,absolute_input),plus(recurrence,times(gamma(add(steps,16)),plus(1,recurrence))));
    const auto difference=plus(times(2,prefix),times(gamma(1),plus(times(4,absolute_input),times(2,prefix))));
    const auto seed_error=times(2,recurrence),center_error=times(2,center);
    const auto rotation_error=plus(plus(times(2,seed_error),times(plus(2,seed_error),center_error)),
        times(gamma(3),times(plus(2,seed_error),plus(2,center_error))));
    const auto rectangle=plus(plus(times(2,difference),times(plus(times(2,absolute_input),difference),rotation_error)),
        times(gamma(3),times(plus(times(2,absolute_input),difference),plus(2,rotation_error))));
    // Stored amplitude weights are canonical. Subtracting one and multiplying
    // the bounded centered phasor are charged separately from Gram w^2-1.
    const auto edge_coefficient=plus(center,times(4*std::numeric_limits<double>::epsilon(),plus(1,center)));
    const auto edge=edges?times(absolute_input,plus(times(2,edge_coefficient),
        times(gamma(add(edges,2)),plus(2,times(2,edge_coefficient))))):R(0);
    auto result=plus(plus(rectangle,edge),times(gamma(1),plus(times(edges?4:2,absolute_input),plus(rectangle,edge))));
    // Cover gradual underflow in products/sums too. Float input gives ample
    // exponent margin, but cancellation zeros must not assume relative error.
    result=plus(result,times(R(add(mul(64,steps),add(mul(32,edges),256))),
        std::numeric_limits<double>::min()));
    return result;
}
}

struct FskAcquisitionPrefix::Impl {
    std::uint32_t sample_rate=0;
    std::size_t tones=0,bins=0,retained_bytes=0,maximum_endpoints=0,maximum_edge_count=0;
    std::uint64_t first_tick=0,past_last_tick=0,frequency_products=0,edge_products=0,raw_products=0;
    std::vector<Query> queries;
    std::vector<std::size_t> originals,links;
    std::vector<RawWindow> raw_windows;
    std::vector<Shape> shapes;
    std::vector<Correlation> correlations;
    std::vector<Job> jobs;
    std::vector<std::uint64_t> endpoints;

    explicit Impl(std::span<const FskAcquisitionWindow> windows,std::stop_token stop) {
        cancelled(stop);arithmetic_environment();
        std::size_t metadata_work=0;
        const auto checkpoint=[&] {if((metadata_work++&255)==0)cancelled(stop);};
        require(!windows.empty()&&windows.front().bank,"FSK acquisition prefix requires nonempty valid queries");
        const auto& first_bank=*windows.front().bank;
        sample_rate=first_bank.sample_rate();tones=first_bank.tones();bins=first_bank.bins_per_tone();
        (void)FskAcquisitionPrefix::metadata_bound(windows.size(),tones,bins);
        require(sample_rate>=44100&&sample_rate<=192000,"FSK acquisition prefix sample rate is unsupported");
        const auto low=static_cast<std::size_t>(fsk::symbol_samples_floor(sample_rate)),high=static_cast<std::size_t>(fsk::symbol_samples_ceil(sample_rate));
        std::vector<OrderedQuery> ordered;ordered.reserve(windows.size());
        for(std::size_t i=0;i<windows.size();++i) {
            checkpoint();
            const auto& window=windows[i];require(window.bank,"FSK acquisition prefix received a null timing bank");
            const auto& bank=*window.bank;
            require(bank.sample_rate()==sample_rate&&bank.tones()==tones&&bank.bins_per_tone()==bins&&
                (bank.sample_count()==low||bank.sample_count()==high),"FSK acquisition prefix bank geometries disagree");
            (void)past_tick(window.first_input_tick,bank.sample_count());ordered.push_back({window,i});
        }
        std::sort(ordered.begin(),ordered.end(),[&](const auto& a,const auto& b) {
            checkpoint();
            if(a.window.first_input_tick!=b.window.first_input_tick)return a.window.first_input_tick<b.window.first_input_tick;
            return std::less<const FskTimingBank*>{}(a.window.bank,b.window.bank);
        });
        originals.resize(windows.size());queries.reserve(windows.size());shapes.reserve(maximum_shapes);
        for(const auto& item:ordered) {
            checkpoint();
            if(queries.empty()||queries.back().first!=item.window.first_input_tick||queries.back().bank!=item.window.bank)
                queries.push_back({item.window.first_input_tick,item.window.bank});
            originals[item.original]=queries.size()-1;
        }
        std::vector<OrderedRaw> ordered_raw;ordered_raw.reserve(queries.size());raw_windows.reserve(queries.size());
        const auto ramp=static_cast<std::size_t>(std::ceil(sample_rate*fsk::ramp_seconds));
        for(std::size_t i=0;i<queries.size();++i) {
            checkpoint();
            auto& query=queries[i];const auto count=query.bank->sample_count();
            ordered_raw.push_back({{query.first,count},i});
            const auto weights=query.bank->amplitude_weights();
            require(weights.size()==count,"FSK acquisition prefix bank has invalid amplitude weights");
            const bool rise=weights.front()!=1.,fall=weights.back()!=1.;
            auto shape=std::find_if(shapes.begin(),shapes.end(),[&](const auto& s) {
                return s.count==count&&s.ramp_up==rise&&s.ramp_down==fall;
            });
            if(shape==shapes.end()) {
                require(shapes.size()<maximum_shapes,"FSK acquisition prefix exceeds canonical shape geometry");
                Shape value;value.count=count;value.ramp_up=rise;value.ramp_down=fall;
                value.edges.reserve(2*ramp);
                const auto add_edge=[&](std::size_t index) {
                    checkpoint();
                    const auto w=weights[index];require(std::isfinite(w)&&w>=0&&w<=1,"FSK acquisition prefix invalid amplitude weight");
                    if(w!=1)value.edges.push_back({index,w-1});
                };
                if(rise)for(std::size_t n=0;n<ramp;++n)add_edge(n);
                if(fall)for(std::size_t n=count-ramp;n<count;++n)add_edge(n);
                shapes.push_back(std::move(value));query.shape=shapes.size()-1;
            } else query.shape=static_cast<std::size_t>(shape-shapes.begin());
        }
        std::sort(ordered_raw.begin(),ordered_raw.end(),[&](const auto& a,const auto& b) {
            checkpoint();
            return std::tie(a.window.first,a.window.count)<std::tie(b.window.first,b.window.count);
        });
        for(const auto& item:ordered_raw) {
            checkpoint();
            if(raw_windows.empty()||raw_windows.back().first!=item.window.first||raw_windows.back().count!=item.window.count)
                raw_windows.push_back(item.window);
            queries[item.query].raw=raw_windows.size()-1;
        }
        first_tick=raw_windows.front().first;
        for(const auto& raw:raw_windows) {
            checkpoint();
            past_last_tick=std::max(past_last_tick,past_tick(raw.first,raw.count));raw_products=add(raw_products,raw.count);
        }
        require(past_last_tick-first_tick<=33ULL*sample_rate,"FSK acquisition prefix observation exceeds bounded local phase support");
        endpoints.reserve(mul(2,raw_windows.size()));
        for(const auto& raw:raw_windows) {checkpoint();endpoints.push_back(raw.first);endpoints.push_back(past_tick(raw.first,raw.count));}
        std::sort(endpoints.begin(),endpoints.end(),[&](auto a,auto b) {checkpoint();return a<b;});
        endpoints.erase(std::unique(endpoints.begin(),endpoints.end(),[&](auto a,auto b) {checkpoint();return a==b;}),endpoints.end());
        maximum_endpoints=endpoints.size();
        const auto term_count=mul(mul(queries.size(),tones),bins);
        std::vector<Term> terms;terms.reserve(term_count);links.resize(term_count);
        for(std::size_t q=0;q<queries.size();++q)for(std::size_t tone=0;tone<tones;++tone) {
            const auto frequencies=queries[q].bank->frequencies_hz(tone);
            require(frequencies.size()==bins,"FSK acquisition prefix invalid bank frequency dimension");
            for(std::size_t side=0;side<bins;++side) {
                checkpoint();
                const auto f=frequencies[side];require(std::isfinite(f)&&std::abs(f)<=.45*sample_rate,
                    "FSK acquisition prefix frequency exceeds its certified oscillator domain");
                terms.push_back({f,q,(q*tones+tone)*bins+side});
            }
        }
        std::sort(terms.begin(),terms.end(),[&](const auto& a,const auto& b) {
            checkpoint();
            return std::tie(a.frequency,a.query,a.flat)<std::tie(b.frequency,b.query,b.flat);
        });
        std::size_t frequency_count=0,correlation_count=0;
        for(std::size_t i=0;i<terms.size();++i) {
            checkpoint();
            if(!i||terms[i].frequency!=terms[i-1].frequency)++frequency_count;
            if(!i||terms[i].frequency!=terms[i-1].frequency||terms[i].query!=terms[i-1].query)++correlation_count;
        }
        correlations.reserve(correlation_count);jobs.reserve(frequency_count);
        for(std::size_t first=0;first<terms.size();) {
            checkpoint();auto past=first+1;
            while(past<terms.size()&&terms[past].frequency==terms[first].frequency) {checkpoint();++past;}
            Job job;job.frequency=terms[first].frequency;job.first_correlation=correlations.size();
            for(auto t=first;t<past;++t) {
                checkpoint();
                const auto q=terms[t].query;
                if(t==first||q!=terms[t-1].query) {
                    const auto begin=static_cast<std::size_t>(std::lower_bound(endpoints.begin(),endpoints.end(),queries[q].first)-endpoints.begin());
                    const auto end=static_cast<std::size_t>(std::lower_bound(endpoints.begin(),endpoints.end(),
                        past_tick(queries[q].first,queries[q].bank->sample_count()))-endpoints.begin());
                    correlations.push_back({q,begin,end});
                    job.shapes[queries[q].shape]=true;
                    edge_products=add(edge_products,shapes[queries[q].shape].edges.size());
                }
                links[terms[t].flat]=correlations.size()-1;
            }
            job.past_correlation=correlations.size();
            for(std::size_t s=0;s<shapes.size();++s)if(job.shapes[s])job.edge_count=add(job.edge_count,shapes[s].edges.size());
            maximum_edge_count=std::max(maximum_edge_count,job.edge_count);
            frequency_products=add(frequency_products,past_last_tick-first_tick);
            jobs.push_back(job);first=past;
        }
        retained_bytes=sizeof(FskAcquisitionPrefix)+sizeof(Impl)+4096;
        const auto charge=[&](std::size_t capacity,std::size_t bytes) {retained_bytes=add(retained_bytes,mul(capacity,bytes));};
        charge(queries.capacity(),sizeof(Query));charge(originals.capacity(),sizeof(std::size_t));charge(links.capacity(),sizeof(std::size_t));
        charge(raw_windows.capacity(),sizeof(RawWindow));charge(shapes.capacity(),sizeof(Shape));
        for(const auto& shape:shapes)charge(shape.edges.capacity(),sizeof(Edge));
        charge(correlations.capacity(),sizeof(Correlation));charge(jobs.capacity(),sizeof(Job));charge(endpoints.capacity(),sizeof(std::uint64_t));
        require(retained_bytes<=FskAcquisitionPrefix::metadata_bound(windows.size(),tones,bins),
            "FSK acquisition prefix metadata exceeded its preallocation bound");
        cancelled(stop);
    }

    FskAcquisitionPrefixWorkspace workspace(unsigned lanes) const {
        FskAcquisitionPrefixWorkspace out;
        try {
            require(lanes>0,"FSK acquisition prefix requires a positive worker budget");
            out.query_count=originals.size();out.unique_queries=queries.size();out.unique_raw_windows=raw_windows.size();
            out.frequency_count=jobs.size();out.endpoint_count=endpoints.size();out.correlation_count=correlations.size();
            out.retained_bytes=retained_bytes;
            auto common=add(mul(correlations.size(),sizeof(Value)),mul(raw_windows.size(),sizeof(RawValue)));
            common=add(common,mul(mul(queries.size(),tones),2*sizeof(double)));
            common=add(common,mul(mul(originals.size(),tones),2*sizeof(double)));
            common=add(common,mul(originals.size(),2*sizeof(double)));
            out.common_bytes=mul(add(common,8192),2);
            out.per_lane_bytes=mul(add(add(mul(maximum_endpoints,sizeof(Endpoint)),mul(maximum_edge_count,sizeof(C))),4096),2);
            out.active_lanes=std::min<std::size_t>(lanes,jobs.size());
            out.peak_bytes=add(add(out.retained_bytes,out.common_bytes),mul(out.active_lanes,out.per_lane_bytes));
            out.qualified=true;
        } catch(const Error& error) {out.reason=error.what();}
        return out;
    }

    FskAcquisitionPrefixResult measure(std::span<const float> input,std::uint64_t input_first,
        std::stop_token stop,SsbWorkPool* workers) const {
        FskAcquisitionPrefixResult result;
        try {
            cancelled(stop);arithmetic_environment();
            const auto input_past=past_tick(input_first,input.size());
            require(first_tick>=input_first&&past_last_tick<=input_past,"FSK acquisition prefix requires every actual input window");
            const auto count=static_cast<std::size_t>(past_last_tick-first_tick);
            const auto samples=input.subspan(static_cast<std::size_t>(first_tick-input_first),count);
            result.work=workspace(workers?workers->worker_budget():1);require(result.work.qualified,result.work.reason.c_str());
            double absolute=0;
            for(std::size_t i=0;i<samples.size();++i) {
                if(i%256==0)cancelled(stop);
                require(std::isfinite(samples[i]),"FSK acquisition prefix received nonfinite input");
                absolute+=std::abs(double(samples[i]));
            }
            const auto absolute_upper=absolute==0?R(0):up(R(absolute)/
                std::nextafter(1-gamma(samples.size()),-std::numeric_limits<R>::infinity()));
            std::vector<Value> values(correlations.size());std::vector<RawValue> raw(raw_windows.size());
            std::vector<double> unique_energy(mul(queries.size(),tones)),unique_error(unique_energy.size());
            std::atomic<std::size_t> active=0,peak_active=0,maximum_scratch=0;
            const auto frequency_action=[&](std::size_t index) {
                cancelled(stop);arithmetic_environment();
                if(index>=jobs.size()) {
                    const auto r=index-jobs.size();const auto& window=raw_windows[r];
                    const auto offset=static_cast<std::size_t>(window.first-first_tick);
                    double sum=0;for(std::size_t i=0;i<window.count;++i) {
                        if(i%256==0)cancelled(stop);
                        const double value=samples[offset+i];sum+=value*value;
                    }
                    const auto central=(sum/window.count)*window.count;
                    require(std::isfinite(central),"FSK acquisition prefix raw energy overflow");
                    const auto g=gamma(add(window.count,2));
                    const auto exact_upper=sum==0?R(0):up(R(sum)/std::nextafter(1-gamma(window.count),-std::numeric_limits<R>::infinity()));
                    raw[r]={central,narrow_up(times(g,exact_upper))};return;
                }
                ActiveLease lease(active,peak_active);const auto& job=jobs[index];
                const auto ticks=std::span(endpoints);
                const auto first=ticks.front();
                const auto steps=static_cast<std::size_t>(ticks.back()-first);
                std::vector<Endpoint> observed(ticks.size());std::vector<C> edge_coefficients(job.edge_count);
                maximum(maximum_scratch,add(add(mul(observed.capacity(),sizeof(Endpoint)),mul(edge_coefficients.capacity(),sizeof(C))),4096));
                std::array<C,8> sums{};C phase{1,0};std::size_t n=0;
                const auto step=fsk_bounded_rotation(sample_rate,job.frequency,1);
                const auto begin=static_cast<std::size_t>(first-first_tick);
                for(std::size_t e=0;e<ticks.size();++e) {
                    const auto target=static_cast<std::size_t>(ticks[e]-first);
                    while(n<target) {
                        if(n%256==0)cancelled(stop);
                        sums[n&7]+=double(samples[begin+n])*phase;
                        phase*=step;++n;
                    }
                    C sum{};for(const auto value:sums)sum+=value;
                    require(finite(sum)&&finite(phase),"FSK acquisition prefix nonfinite endpoint");observed[e]={sum,phase};
                }
                std::array<C,maximum_shapes> centers{};
                std::array<std::size_t,maximum_shapes> edge_offsets{};
                std::array<double,maximum_shapes> errors{};std::size_t edge_offset=0;
                for(std::size_t s=0;s<shapes.size();++s)if(job.shapes[s]) {
                    cancelled(stop);const auto& shape=shapes[s];edge_offsets[s]=edge_offset;
                    centers[s]=fsk_bounded_rotation(sample_rate,job.frequency,-double(shape.count-1)*.5);
                    for(const auto& edge:shape.edges)
                        edge_coefficients[edge_offset++]=edge.correction*fsk_bounded_rotation(sample_rate,job.frequency,
                            double(edge.index)-double(shape.count-1)*.5);
                    errors[s]=narrow_up(correlation_error(sample_rate,steps,shape.edges.size(),absolute_upper));
                }
                for(auto c=job.first_correlation;c<job.past_correlation;++c) {
                    if((c-job.first_correlation)%64==0)cancelled(stop);
                    const auto& correlation=correlations[c];const auto& query=queries[correlation.query];
                    const auto& start=observed[correlation.first_endpoint];const auto& end=observed[correlation.past_endpoint];
                    const auto rotation=std::conj(start.phase)*centers[query.shape];
                    C value=(end.sum-start.sum)*rotation,edge_sum{};
                    const auto& shape=shapes[query.shape];const auto offset=static_cast<std::size_t>(query.first-first_tick);
                    for(std::size_t e=0;e<shape.edges.size();++e)
                        edge_sum+=double(samples[offset+shape.edges[e].index])*edge_coefficients[edge_offsets[query.shape]+e];
                    value+=edge_sum;require(finite(value),"FSK acquisition prefix correlation overflow");values[c]={value,errors[query.shape]};
                }
            };
            const auto run=[&](std::size_t total,const auto& action) {
                if(workers)require(workers->for_each(total,action,stop),"FSK acquisition prefix cancelled");
                else for(std::size_t i=0;i<total;++i) {action(i);cancelled(stop);}
            };
            run(add(jobs.size(),raw_windows.size()),frequency_action);
            const auto score_action=[&](std::size_t index) {
                cancelled(stop);arithmetic_environment();
                const auto q=index/tones,tone=index%tones;const auto& query=queries[q];
                std::array<double,maximum_bins> cosine{},sine{};R magnitude=0,error=0;
                for(std::size_t side=0;side<bins;++side) {
                    const auto& value=values[links[index*bins+side]];
                    cosine[side]=value.correlation.real();sine[side]=value.correlation.imag();
                    magnitude=plus(magnitude,abs1(value.correlation));error=plus(error,value.error);
                }
                const auto score=query.bank->score_correlations(tone,std::span(cosine).first(bins),std::span(sine).first(bins));
                require(std::isfinite(score)&&score>=0,"FSK acquisition prefix projection energy is nonfinite");
                const R norm=query.bank->inverse_operator_norm_upper(tone),rank=2*bins;
                const auto perturbation=times(norm,plus(times(times(2,magnitude),error),times(error,error)));
                const auto evaluation=times(times(times(32,rank*rank),std::numeric_limits<double>::epsilon()),times(norm,times(magnitude,magnitude)));
                const auto input_energy=plus(raw[query.raw].energy,raw[query.raw].error);
                const auto gram=times(query.bank->gram_projector_error_upper(tone),input_energy);
                unique_energy[index]=score;unique_error[index]=narrow_up(plus(plus(perturbation,evaluation),gram));
            };
            run(unique_energy.size(),score_action);
            result.energies.resize(mul(originals.size(),tones));result.absolute_energy_errors.resize(result.energies.size());
            result.raw_energies.resize(originals.size());result.raw_energy_errors.resize(originals.size());
            for(std::size_t i=0;i<originals.size();++i) {
                if(i%64==0)cancelled(stop);
                const auto q=originals[i];
                std::copy_n(unique_energy.begin()+static_cast<std::ptrdiff_t>(q*tones),tones,result.energies.begin()+static_cast<std::ptrdiff_t>(i*tones));
                std::copy_n(unique_error.begin()+static_cast<std::ptrdiff_t>(q*tones),tones,result.absolute_energy_errors.begin()+static_cast<std::ptrdiff_t>(i*tones));
                result.raw_energies[i]=raw[queries[q].raw].energy;result.raw_energy_errors[i]=raw[queries[q].raw].error;
            }
            auto common=add(mul(values.capacity(),sizeof(Value)),mul(raw.capacity(),sizeof(RawValue)));
            common=add(common,mul(add(unique_energy.capacity(),unique_error.capacity()),sizeof(double)));
            common=add(common,mul(add(result.energies.capacity(),result.absolute_energy_errors.capacity()),sizeof(double)));
            common=add(common,mul(add(result.raw_energies.capacity(),result.raw_energy_errors.capacity()),sizeof(double)));
            result.workspace_bytes=add(add(retained_bytes,add(common,8192)),mul(peak_active.load(),maximum_scratch.load()));
            require(result.workspace_bytes<=result.work.peak_bytes,"FSK acquisition prefix exceeded its workspace bound");
            result.frequency_sample_products=frequency_products;result.edge_sample_products=edge_products;result.raw_sample_products=raw_products;
            result.complete=true;result.reason="complete canonical all-tone acquisition window batch with finite numerical enclosure";
        } catch(const Error& error) {
            result.complete=false;result.reason=error.what();result.energies.clear();result.absolute_energy_errors.clear();
            result.raw_energies.clear();result.raw_energy_errors.clear();
        }
        return result;
    }
};

FskAcquisitionPrefix::FskAcquisitionPrefix(std::span<const FskAcquisitionWindow> windows,std::stop_token stop)
    :impl_(std::make_unique<Impl>(windows,stop)) {}
FskAcquisitionPrefix::~FskAcquisitionPrefix()=default;
FskAcquisitionPrefix::FskAcquisitionPrefix(FskAcquisitionPrefix&&) noexcept=default;
FskAcquisitionPrefix& FskAcquisitionPrefix::operator=(FskAcquisitionPrefix&&) noexcept=default;
std::size_t FskAcquisitionPrefix::metadata_bound(std::size_t queries,std::size_t tones,std::size_t bins) {
    require(queries>0&&tones>0&&tones<=256&&bins>0&&bins<=maximum_bins&&bins%2==1,
        "FSK acquisition prefix metadata dimensions are invalid");
    const auto terms=mul(mul(queries,tones),bins);
    auto bytes=add(sizeof(FskAcquisitionPrefix)+sizeof(Impl),8192);
    bytes=add(bytes,mul(queries,sizeof(OrderedQuery)+sizeof(Query)+sizeof(OrderedRaw)+sizeof(RawWindow)+sizeof(std::size_t)));
    bytes=add(bytes,mul(terms,sizeof(Term)+sizeof(std::size_t)+sizeof(Correlation)+sizeof(Job)+2*sizeof(std::uint64_t)));
    bytes=add(bytes,mul(maximum_shapes,sizeof(Shape)+maximum_edges*sizeof(Edge)));
    return mul(bytes,2);
}
FskAcquisitionPrefixWorkspace FskAcquisitionPrefix::workspace_bound(unsigned lanes) const {return impl_->workspace(lanes);}
std::uint64_t FskAcquisitionPrefix::first_input_tick() const noexcept {return impl_->first_tick;}
std::uint64_t FskAcquisitionPrefix::past_last_input_tick() const noexcept {return impl_->past_last_tick;}
FskAcquisitionPrefixResult FskAcquisitionPrefix::measure(std::span<const float> input,std::uint64_t first,
    std::stop_token stop,SsbWorkPool* workers) const {return impl_->measure(input,first,stop,workers);}
} // namespace datapump::fast::detail
