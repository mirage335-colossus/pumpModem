#include "fsk_timing_word.hpp"
#include "fsk_schedule.hpp"
#include "ssb_acquisition_workers.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cfenv>
#include <cmath>
#include <compare>
#include <limits>
#include <map>
#include <tuple>

namespace datapump::fast::detail {
namespace {
using R=long double;
using C=std::complex<double>;
using Z=std::complex<R>;
constexpr std::size_t maximum_symbols=16,maximum_bins=9,maximum_weight_shapes=8;
constexpr auto zero_index=std::numeric_limits<std::size_t>::max();
void require(bool ok,const char* why) {if(!ok)throw Error(why);}
void cancelled(std::stop_token stop) {require(!stop.stop_requested(),"FSK timing word measurement cancelled");}
bool finite(C z) {return std::isfinite(z.real())&&std::isfinite(z.imag());}
bool finite(Z z) {return std::isfinite(z.real())&&std::isfinite(z.imag());}
Z wide(C z) {return {z.real(),z.imag()};}
std::size_t add_size(std::size_t a,std::size_t b) {
    require(b<=std::numeric_limits<std::size_t>::max()-a,"FSK timing word workspace overflow");return a+b;
}
std::size_t multiply_size(std::size_t a,std::size_t b) {
    require(!b||a<=std::numeric_limits<std::size_t>::max()/b,"FSK timing word workspace overflow");return a*b;
}
R upper(R x) {
    require(std::isfinite(x)&&x>=0,"FSK timing word numerical bound overflow");
    if(x==0)return 0;
    const auto y=std::nextafter(x,std::numeric_limits<R>::infinity());
    require(std::isfinite(y),"FSK timing word numerical bound overflow");return y;
}
R plus(R a,R b) {return upper(a+b);}
R times(R a,R b) {return upper(a*b);}
R divide(R a,R b) {require(b>0&&std::isfinite(b),"FSK timing word invalid bound divisor");return upper(a/b);}
R gamma(std::size_t operations,R unit) {
    const auto scaled=times(R(operations),unit);
    require(scaled<.5L,"FSK timing word arithmetic count exceeds its numerical envelope");
    const auto lower=std::nextafter(1-scaled,-std::numeric_limits<R>::infinity());
    return divide(scaled,lower);
}
R abs1(Z z) {return plus(std::abs(z.real()),std::abs(z.imag()));}
std::uint64_t add_tick(std::uint64_t tick,std::uint64_t amount) {
    require(amount<=std::numeric_limits<std::uint64_t>::max()-tick,"FSK timing word tick overflow");return tick+amount;
}
std::uint64_t at_origin(std::int64_t origin,std::uint64_t nominal) {
    if(origin>=0)return add_tick(nominal,static_cast<std::uint64_t>(origin));
    const auto magnitude=std::uint64_t(-(origin+1))+1;
    require(nominal>=magnitude,"FSK timing word precedes available absolute coordinates");return nominal-magnitude;
}
std::size_t origin_count(std::int64_t first,std::int64_t last,std::size_t full_count) {
    require(first<=last,"FSK timing word origin interval is reversed");
    const auto distance=std::uint64_t(last)-std::uint64_t(first);
    require(distance<=2ULL*full_count,"FSK timing word origin interval exceeds two public symbols");
    return static_cast<std::size_t>(distance+1);
}
std::size_t ramp_count(std::uint32_t fs) {return static_cast<std::size_t>(std::ceil(fs*fsk::ramp_seconds));}

struct Edge {
    std::size_t index=0;
    std::array<C,maximum_bins> coefficient{};
};
struct Symbol {
    FskTimingKnownSymbol known;
    std::shared_ptr<const FskTimingProjector> full,plain;
    std::vector<Edge> edges;
};
struct Assignment {double frequency=0;std::size_t symbol=0,side=0;};
struct FrequencyJob {double frequency=0;std::size_t first=0,past=0;};
struct Geometry {
    std::size_t start=0,past=0,inner_first=0,inner_past=0,possible_past=0;
    std::shared_ptr<const FskTimingProjector> point,interior;
};
struct ProjectorKey {
    std::size_t count=0,first=0,past=0;
    unsigned tone=0;bool up=false,down=false;
    auto operator<=>(const ProjectorKey&) const=default;
};
using ProjectorCache=std::map<ProjectorKey,std::shared_ptr<const FskTimingProjector>>;
struct Interval {std::size_t first=0,past=0;};

// One uniform component error covers prefix construction/subtraction, phase
// translation, cached edge corrections and the canonical direct correlations.
// Every phase argument is local, bounded and independent of global tick size.
R correlation_error(std::size_t samples,std::size_t symbol_samples,std::size_t edge_samples,R absolute_sum) {
    if(absolute_sum==0)return 0;
    const R u=std::numeric_limits<double>::epsilon(),ul=std::numeric_limits<R>::epsilon();
    const R e=fsk_bounded_rotation_coefficient_error_upper();
    const auto coefficient=plus(1,e);
    const auto gp=gamma(multiply_size(2,samples),ul);
    const auto prefix=times(plus(e,times(gp,coefficient)),absolute_sum);
    const auto prefix_size=times(times(coefficient,plus(1,gp)),absolute_sum);
    const auto difference=plus(times(2,prefix),times(times(2,gamma(1,ul)),prefix_size));
    const auto rotated=plus(plus(times(times(2,coefficient),difference),times(times(2,e),absolute_sum)),
        times(times(times(2,gamma(3,ul)),plus(absolute_sum,difference)),coefficient));
    const auto edge_coefficient=plus(e,times(plus(gamma(2,u),times(2,u)),coefficient));
    const auto edge=times(plus(edge_coefficient,
        times(gamma(multiply_size(2,edge_samples),ul),plus(1,edge_coefficient))),absolute_sum);
    const auto sum_magnitude=plus(times(2,absolute_sum),plus(rotated,edge));
    const auto sum_round=times(gamma(1,ul),sum_magnitude);
    const auto cast_round=times(gamma(1,u),plus(sum_magnitude,sum_round));
    const auto canonical_factor=times(times(plus(1,gamma(2,u)),plus(1,gamma(symbol_samples,ul))),plus(1,u));
    const auto canonical=times(plus(e,times(upper(canonical_factor-1),coefficient)),absolute_sum);
    auto result=plus(plus(plus(rotated,edge),plus(sum_round,cast_round)),canonical);
    // IEEE underflow slack is negligible for nonzero float input, but remains
    // explicit rather than assuming relative error at a cancellation zero.
    result=plus(result,times(R(add_size(multiply_size(8,samples),64)),
        R(std::numeric_limits<double>::denorm_min())));
    return result;
}
R score_error(const FskTimingProjector& projector,std::span<const double> cosine,
    std::span<const double> sine,R component_error,R energy_upper) {
    R q=0;
    for(const auto value:cosine)q=plus(q,std::abs(R(value)));
    for(const auto value:sine)q=plus(q,std::abs(R(value)));
    const auto delta=times(R(projector.rank()),component_error);
    const R norm=projector.inverse_operator_norm_upper();
    const auto perturbation=times(norm,plus(times(times(2,q),delta),times(delta,delta)));
    const auto evaluation=times(times(times(32,R(projector.rank())*projector.rank()),
        R(std::numeric_limits<double>::epsilon())),times(norm,
        plus(times(q,q),times(plus(q,delta),plus(q,delta)))));
    return plus(plus(perturbation,evaluation),times(R(projector.projector_error_upper()),energy_upper));
}
struct ScratchLease {
    std::atomic<std::size_t>& active;
    ScratchLease(std::atomic<std::size_t>& count,std::atomic<std::size_t>& peak):active(count) {
        const auto current=active.fetch_add(1,std::memory_order_relaxed)+1;
        auto before=peak.load(std::memory_order_relaxed);
        while(before<current&&!peak.compare_exchange_weak(before,current,std::memory_order_relaxed)){}
    }
    ~ScratchLease() {active.fetch_sub(1,std::memory_order_relaxed);}
};
}

struct FskTimingWord::Impl {
    Profile profile;
    FskCompatibility receipt;
    double offset=0;
    std::vector<Symbol> symbols;
    std::vector<Assignment> assignments;
    std::vector<FrequencyJob> jobs;
    std::size_t retained_bytes=0,maximum_symbol_samples=0;
    std::array<const void*,maximum_weight_shapes> weight_identities{};
    std::size_t weight_count=0;

    Impl(const Profile& p,const FskCompatibility& compatibility,std::span<const FskTimingKnownSymbol> known,double cfo)
        :profile(p),receipt(compatibility),offset(cfo) {
        require(!known.empty()&&known.size()<=maximum_symbols,"FSK timing word requires one through sixteen known symbols");
        require(std::isfinite(offset),"FSK timing word requires a finite fixed CFO");
        require(std::fegetround()==FE_TONEAREST,"FSK timing word requires round-to-nearest arithmetic");
        // Validate the receipt before its rank controls any vector reservation.
        (void)FskTimingProjector::owned_workspace_upper_bound(profile,receipt);
        symbols.reserve(known.size());assignments.reserve(known.size()*receipt.bins_per_tone);
        jobs.reserve(known.size()*receipt.bins_per_tone);
        for(std::size_t k=0;k<known.size();++k) {
            const auto& item=known[k];
            require(item.sample_count>0,"FSK timing word has an empty known symbol");
            maximum_symbol_samples=std::max(maximum_symbol_samples,item.sample_count);
            if(k)require(item.nominal_tick>=add_tick(known[k-1].nominal_tick,known[k-1].sample_count),
                "FSK timing word known symbols overlap or are unordered");
            Symbol symbol;symbol.known=item;
            const FskTimingProjector* weight_owner=nullptr;
            for(const auto& previous:symbols) {
                if(previous.known.sample_count!=item.sample_count)continue;
                if(!symbol.plain)symbol.plain=previous.plain;
                if(previous.known.ramp_up==item.ramp_up&&previous.known.ramp_down==item.ramp_down)
                    weight_owner=previous.full.get();
            }
            if(!weight_owner&&!item.ramp_up&&!item.ramp_down)weight_owner=symbol.plain.get();
            symbol.full=std::make_shared<FskTimingProjector>(profile,receipt,item.sample_count,
                item.ramp_up,item.ramp_down,item.tone,0,item.sample_count,offset,weight_owner);
            // Interior projectors use a rectangular basis. Keep its full
            // immutable shape alive explicitly, once per actual sample count.
            if(!symbol.plain) {
                if(!item.ramp_up&&!item.ramp_down)symbol.plain=symbol.full;
                else symbol.plain=std::make_shared<FskTimingProjector>(profile,receipt,item.sample_count,
                    false,false,item.tone,0,item.sample_count,offset);
            }
            require(symbol.full->rank()==2*receipt.bins_per_tone&&receipt.bins_per_tone<=maximum_bins,
                "FSK timing word has unsupported projector rank");
            const auto edge_count=ramp_count(profile.sample_rate);
            symbol.edges.reserve(2*edge_count);
            const fsk::Schedule::Position position{fsk::Schedule::Kind::sync,0,0,item.ramp_up,item.ramp_down};
            const auto add_edge=[&](std::size_t index) {
                const auto weight=fsk::amplitude_envelope(position,index,item.sample_count,profile.sample_rate);
                require(std::isfinite(weight)&&weight>=0&&weight<=1,"FSK timing word invalid canonical ramp");
                if(weight==1)return;
                Edge edge;edge.index=index;
                for(std::size_t side=0;side<receipt.bins_per_tone;++side)
                    edge.coefficient[side]=(weight-1)*fsk_bounded_rotation(profile.sample_rate,
                        symbol.full->frequencies_hz()[side],double(index)-(item.sample_count-1)*.5);
                symbol.edges.push_back(edge);
            };
            if(item.ramp_up)for(std::size_t i=0;i<std::min(edge_count,item.sample_count);++i)add_edge(i);
            if(item.ramp_down)for(std::size_t i=std::max(item.ramp_up?std::min(edge_count,item.sample_count):0,
                item.sample_count>edge_count?item.sample_count-edge_count:0);i<item.sample_count;++i)add_edge(i);
            for(std::size_t side=0;side<receipt.bins_per_tone;++side)
                assignments.push_back({symbol.full->frequencies_hz()[side],k,side});
            symbols.push_back(std::move(symbol));
        }
        std::sort(assignments.begin(),assignments.end(),[](const auto& a,const auto& b) {
            return std::tie(a.frequency,a.symbol,a.side)<std::tie(b.frequency,b.symbol,b.side);
        });
        for(std::size_t first=0;first<assignments.size();) {
            auto past=first+1;while(past<assignments.size()&&assignments[past].frequency==assignments[first].frequency)++past;
            jobs.push_back({assignments[first].frequency,first,past});first=past;
        }
        retained_bytes=sizeof(FskTimingWord)+sizeof(Impl)+receipt.reason.capacity()+1;
        retained_bytes=add_size(retained_bytes,multiply_size(symbols.capacity(),sizeof(Symbol)));
        retained_bytes=add_size(retained_bytes,multiply_size(assignments.capacity(),sizeof(Assignment)));
        retained_bytes=add_size(retained_bytes,multiply_size(jobs.capacity(),sizeof(FrequencyJob)));
        std::array<const FskTimingProjector*,2*maximum_symbols> owners{};std::size_t owner_count=0;
        for(const auto& symbol:symbols) {
            retained_bytes=add_size(retained_bytes,multiply_size(symbol.edges.capacity(),sizeof(Edge)));
            for(const auto* owner:{symbol.full.get(),symbol.plain.get()}) {
                if(std::find(owners.begin(),owners.begin()+owner_count,owner)==owners.begin()+owner_count) {
                    owners[owner_count++]=owner;
                    retained_bytes=add_size(retained_bytes,owner->owned_workspace_bytes()+64);
                }
                const auto identity=owner->shared_weights_identity();
                if(std::find(weight_identities.begin(),weight_identities.begin()+weight_count,identity)==
                    weight_identities.begin()+weight_count) {
                    require(weight_count<weight_identities.size(),"FSK timing word exceeded its immutable weight-shape bound");
                    weight_identities[weight_count++]=identity;
                    retained_bytes=add_size(retained_bytes,owner->shared_weights_workspace_bytes());
                }
            }
        }
    }

    FskTimingWordResult measure(std::span<const float> input,std::uint64_t input_first,std::int64_t first,
        std::int64_t last,std::uint64_t reference,std::optional<std::uint64_t> requested_past,
        std::stop_token stop,SsbWorkPool* workers) const {
        FskTimingWordResult result;
        try {
            cancelled(stop);
            require(std::fegetround()==FE_TONEAREST,"FSK timing word requires round-to-nearest arithmetic");
            const auto origins=origin_count(first,last,receipt.full_count),known=symbols.size(),bins=std::size_t(receipt.bins_per_tone);
            const auto common_first=at_origin(first,symbols.front().known.nominal_tick);
            const auto natural_past=add_tick(at_origin(last,symbols.back().known.nominal_tick),symbols.back().known.sample_count);
            const auto common_past=requested_past?std::min(natural_past,*requested_past):natural_past;
            require(common_past>common_first,"FSK timing word has an empty common observation");
            const auto input_past=add_tick(input_first,input.size());
            require(common_first>=input_first&&common_past<=input_past,"FSK timing word common observation is not fully available");
            const auto sample_count=static_cast<std::size_t>(common_past-common_first);
            require(sample_count<=33ULL*profile.sample_rate,"FSK timing word common observation exceeds bounded local phase support");
            const auto samples=input.subspan(static_cast<std::size_t>(common_first-input_first),sample_count);
            const auto lanes=workers?workers->worker_budget():1;
            const auto budget=FskTimingWord::workspace_bound(profile,receipt,known,origins,sample_count,lanes);
            require(budget.qualified,budget.reason.c_str());
            result.common_first_input_tick=common_first;result.common_past_input_tick=common_past;
            result.known_symbol_count=known;result.rank=static_cast<unsigned>(known*2*bins);
            const auto reference_first=at_origin(first,reference),reference_last=at_origin(last,reference);
            const auto exact_half_limit=std::ldexp(R(1),std::numeric_limits<R>::digits-1);
            require(R(reference_first)<exact_half_limit&&R(reference_last)<exact_half_limit,
                "FSK timing word absolute half-sample cell coordinates are not exactly representable");

            std::vector<R> energy(sample_count+1);R absolute=0;
            for(std::size_t n=0;n<sample_count;++n) {
                if(n%256==0)cancelled(stop);
                require(std::isfinite(samples[n]),"FSK timing word input contains a nonfinite sample");
                const double value=samples[n];
                energy[n+1]=energy[n]+value*value;absolute+=std::abs(R(value));
            }
            const auto accumulation=gamma(sample_count,std::numeric_limits<R>::epsilon());
            const auto positive_divisor=std::nextafter(1-accumulation,-std::numeric_limits<R>::infinity());
            const auto total_energy=divide(upper(energy.back()),positive_divisor);
            const auto total_absolute=divide(upper(absolute),positive_divisor);
            const auto interval_energy=[&](std::size_t a,std::size_t b) {
                require(a<=b&&b<=sample_count,"FSK timing word invalid energy interval");
                if(a==b)return R(0);
                const auto cancellation=times(gamma(1,std::numeric_limits<R>::epsilon()),plus(std::abs(energy[a]),std::abs(energy[b])));
                const auto error=plus(times(times(2,accumulation),total_energy),cancellation);
                return std::min(total_energy,plus(std::max(R(0),energy[b]-energy[a]),error));
            };
            const auto component_error=correlation_error(sample_count,maximum_symbol_samples,
                2*ramp_count(profile.sample_rate),total_absolute);

            ProjectorCache cache;
            const auto plan_limit=add_size(multiply_size(2,origins),multiply_size(4,known));
            const auto plan=[&](const Symbol& symbol,std::size_t a,std::size_t b,bool weighted) {
                if(weighted&&a==0&&b==symbol.known.sample_count)return symbol.full;
                const ProjectorKey key{symbol.known.sample_count,a,b,symbol.known.tone,
                    weighted&&symbol.known.ramp_up,weighted&&symbol.known.ramp_down};
                if(const auto found=cache.find(key);found!=cache.end())return found->second;
                require(cache.size()<plan_limit,"FSK timing word exceeds its public geometry-cache bound");
                auto value=std::make_shared<FskTimingProjector>(profile,receipt,key.count,key.up,key.down,
                    key.tone,key.first,key.past,offset,weighted?symbol.full.get():symbol.plain.get());
                std::shared_ptr<const FskTimingProjector> stored=value;cache.emplace(key,stored);return stored;
            };
            std::vector<Geometry> geometry(multiply_size(origins,known));
            const auto ramp=ramp_count(profile.sample_rate);
            for(std::size_t i=0;i<origins;++i) {
                cancelled(stop);
                const auto origin=first+static_cast<std::int64_t>(i);
                const std::size_t extra=i+1<origins?1:0;
                for(std::size_t k=0;k<known;++k) {
                    const auto& symbol=symbols[k];auto& g=geometry[i*known+k];
                    const auto start=at_origin(origin,symbol.known.nominal_tick);
                    require(start>=common_first&&start<common_past,
                        "FSK timing word cannot retain every supplied symbol for every origin");
                    g.start=static_cast<std::size_t>(start-common_first);
                    g.past=std::min(sample_count,add_size(g.start,symbol.known.sample_count));
                    g.possible_past=std::min(sample_count,add_size(add_size(g.start,symbol.known.sample_count),extra));
                    g.inner_first=add_size(add_size(g.start,symbol.known.ramp_up?ramp:0),extra);
                    g.inner_past=std::min(sample_count,add_size(g.start,symbol.known.sample_count-(symbol.known.ramp_down?ramp:0)));
                    require(g.inner_first<g.inner_past,
                        "FSK timing word continuous cell has no common full-rank interior");
                    require(R(g.start)+(symbol.known.sample_count-1)*.5L<=33.L*profile.sample_rate,
                        "FSK timing word phase center exceeds bounded local support");
                    g.point=plan(symbol,0,g.past-g.start,true);
                    g.interior=plan(symbol,g.inner_first-g.start,g.inner_past-g.start,false);
                    require(g.point->rank()==2*bins&&g.interior->rank()==2*bins,
                        "FSK timing word cannot certify equal rank across every continuous cell");
                }
            }

            const auto packed=multiply_size(multiply_size(origins,known),bins);
            std::vector<C> point(packed),interior(packed);
            std::atomic<std::size_t> active=0,peak_active=0,largest_prefix=0;
            const auto run=[&](std::size_t index) {
                ScratchLease lease(active,peak_active); // Outlives and charges prefix allocation.
                std::vector<Z> prefix(sample_count+1);
                auto before=largest_prefix.load(std::memory_order_relaxed);
                while(before<prefix.capacity()&&!largest_prefix.compare_exchange_weak(before,prefix.capacity(),std::memory_order_relaxed)){}
                const auto& job=jobs[index];
                for(std::size_t n=0;n<sample_count;++n) {
                    if(n%256==0)cancelled(stop);
                    const auto rotation=fsk_bounded_rotation(profile.sample_rate,job.frequency,double(n));
                    prefix[n+1]=prefix[n]+R(samples[n])*wide(rotation);
                }
                require(finite(prefix.back()),"FSK timing word nonfinite correlation prefix");
                for(auto assignment=job.first;assignment<job.past;++assignment) {
                    const auto k=assignments[assignment].symbol,side=assignments[assignment].side;
                    const auto& symbol=symbols[k];
                    for(std::size_t i=0;i<origins;++i) {
                        if(i%64==0)cancelled(stop);
                        const auto& g=geometry[i*known+k];
                        const auto phase=fsk_bounded_rotation(profile.sample_rate,job.frequency,
                            -(double(g.start)+(symbol.known.sample_count-1)*.5));
                        auto value=(prefix[g.past]-prefix[g.start])*wide(phase);
                        Z correction{};
                        for(const auto& edge:symbol.edges)if(edge.index<g.past-g.start)
                            correction+=R(samples[g.start+edge.index])*wide(edge.coefficient[side]);
                        value+=correction;
                        const auto plain=(prefix[g.inner_past]-prefix[g.inner_first])*wide(phase);
                        const auto at=(i*known+k)*bins+side;
                        point[at]={static_cast<double>(value.real()),static_cast<double>(value.imag())};
                        interior[at]={static_cast<double>(plain.real()),static_cast<double>(plain.imag())};
                        require(finite(point[at])&&finite(interior[at]),"FSK timing word nonfinite correlation");
                    }
                }
            };
            if(workers)require(workers->for_each(jobs.size(),run,stop),"FSK timing word measurement cancelled");
            else for(std::size_t j=0;j<jobs.size();++j)run(j);

            result.cells.resize(origins);result.point_scores.resize(origins);
            for(std::size_t i=0;i<origins;++i) {
                cancelled(stop);
                R lower_score=0,upper_score=0,raw_score=0;
                std::array<Interval,2*maximum_symbols> edges{};std::size_t edge_count=0;
                for(std::size_t k=0;k<known;++k) {
                    const auto& g=geometry[i*known+k];std::array<double,maximum_bins> cosine{},sine{};
                    for(std::size_t side=0;side<bins;++side) {
                        const auto value=point[(i*known+k)*bins+side];cosine[side]=value.real();sine[side]=value.imag();
                    }
                    const auto c=std::span(cosine).first(bins),s=std::span(sine).first(bins);
                    const auto value=g.point->score_correlations(c,s);
                    require(std::isfinite(value)&&value>=0,"FSK timing word nonfinite point score");
                    const auto error=score_error(*g.point,c,s,component_error,interval_energy(g.start,g.past));
                    const auto local_lower=std::max(R(0),std::nextafter(R(value)-error,-std::numeric_limits<R>::infinity()));
                    lower_score=std::max(R(0),std::nextafter(lower_score+local_lower,-std::numeric_limits<R>::infinity()));
                    raw_score+=value;
                    for(std::size_t side=0;side<bins;++side) {
                        const auto q=interior[(i*known+k)*bins+side];cosine[side]=q.real();sine[side]=q.imag();
                    }
                    const auto upper_value=g.interior->score_correlations(c,s);
                    const auto upper_error=score_error(*g.interior,c,s,component_error,interval_energy(g.inner_first,g.inner_past));
                    upper_score=plus(upper_score,plus(R(upper_value),upper_error));
                    if(g.start<g.inner_first)edges[edge_count++]={g.start,g.inner_first};
                    if(g.inner_past<g.possible_past)edges[edge_count++]={g.inner_past,g.possible_past};
                }
                std::sort(edges.begin(),edges.begin()+edge_count,[](auto a,auto b) {return std::tie(a.first,a.past)<std::tie(b.first,b.past);});
                for(std::size_t begin=0;begin<edge_count;) {
                    auto merged=edges[begin];auto end=begin+1;
                    while(end<edge_count&&edges[end].first<=merged.past) {merged.past=std::max(merged.past,edges[end].past);++end;}
                    upper_score=plus(upper_score,interval_energy(merged.first,merged.past));begin=end;
                }
                const auto absolute_origin=at_origin(first+static_cast<std::int64_t>(i),reference);
                const R center=absolute_origin;
                result.cells[i]={center-(i?.5L:0.L),center+(i+1<origins?.5L:0.L),
                    lower_score,std::min(total_energy,upper_score)};
                result.point_scores[i]=static_cast<double>(raw_score);
                require(std::isfinite(result.point_scores[i])&&result.cells[i].score_lower<=result.cells[i].score_upper,
                    "FSK timing word score enclosure is inconsistent");
            }
            auto common_bytes=multiply_size(energy.capacity(),sizeof(R));
            common_bytes=add_size(common_bytes,multiply_size(geometry.capacity(),sizeof(Geometry)));
            common_bytes=add_size(common_bytes,multiply_size(point.capacity()+interior.capacity(),sizeof(C)));
            common_bytes=add_size(common_bytes,multiply_size(result.cells.capacity(),sizeof(FskTimingScoreCell)));
            common_bytes=add_size(common_bytes,multiply_size(result.point_scores.capacity(),sizeof(double)));
            common_bytes=add_size(common_bytes,multiply_size(cache.size(),sizeof(ProjectorKey)+sizeof(std::shared_ptr<const FskTimingProjector>)+128));
            for(const auto& [key,projector]:cache) {
                (void)key;common_bytes=add_size(common_bytes,projector->owned_workspace_bytes()+64);
                const auto identity=projector->shared_weights_identity();
                require(std::find(weight_identities.begin(),weight_identities.begin()+weight_count,identity)!=
                    weight_identities.begin()+weight_count,
                    "FSK timing word clipped projector did not retain its explicit immutable weight owner");
            }
            common_bytes=add_size(common_bytes,FskTimingProjector::construction_workspace_upper_bound(receipt)+8192);
            const auto lane_bytes=add_size(multiply_size(largest_prefix.load(),sizeof(Z)),4096);
            result.workspace_bytes=add_size(add_size(retained_bytes,common_bytes),multiply_size(peak_active.load(),lane_bytes));
            require(result.workspace_bytes<=budget.peak_bytes,"FSK timing word exceeded its preallocated workspace bound");
            result.qualified=true;
            result.reason="fixed-CFO numerical point/cell projector enclosure; physical model coverage remains external";
        } catch(const Error& error) {
            result.qualified=false;result.reason=error.what();result.cells.clear();result.point_scores.clear();
        }
        return result;
    }
};

FskTimingWord::FskTimingWord(const Profile& p,const FskCompatibility& receipt,std::span<const FskTimingKnownSymbol> symbols,double offset)
    :impl_(std::make_unique<Impl>(p,receipt,symbols,offset)) {}
FskTimingWord::~FskTimingWord()=default;
FskTimingWord::FskTimingWord(FskTimingWord&&) noexcept=default;
FskTimingWord& FskTimingWord::operator=(FskTimingWord&&) noexcept=default;
std::size_t FskTimingWord::workspace_bytes() const noexcept {return impl_->retained_bytes;}
FskTimingWordResult FskTimingWord::measure(std::span<const float> input,std::uint64_t input_first,
    std::int64_t first,std::int64_t last,std::uint64_t reference,std::optional<std::uint64_t> past,
    std::stop_token stop,SsbWorkPool* workers) const {return impl_->measure(input,input_first,first,last,reference,past,stop,workers);}
FskTimingWordWorkspace FskTimingWord::workspace_bound(const Profile& p,const FskCompatibility& receipt,
    std::size_t known,std::size_t origins,std::size_t samples,unsigned lanes) {
    FskTimingWordWorkspace out;
    try {
        require(known>0&&known<=maximum_symbols&&origins>0&&origins<=2*receipt.full_count+1&&
            samples>0&&samples<=33ULL*p.sample_rate&&lanes>0,"FSK timing word workspace geometry is unsupported");
        const auto owned=FskTimingProjector::owned_workspace_upper_bound(p,receipt);
        const auto shared=FskTimingProjector::shared_weights_upper_bound(p.sample_rate,fsk::symbol_samples_ceil(p.sample_rate));
        const auto bins=std::size_t(receipt.bins_per_tone);
        require(bins>0&&bins<=maximum_bins,"FSK timing word workspace rank is unsupported");
        const auto assignments=multiply_size(known,bins),geometries=multiply_size(known,origins);
        const auto plans=add_size(multiply_size(2,origins),multiply_size(4,known));
        const std::size_t actual_counts=fsk::symbol_samples_floor(p.sample_rate)!=fsk::symbol_samples_ceil(p.sample_rate)?2:1;
        const auto full_plans=add_size(known,std::min(known,actual_counts));
        const auto weight_shapes=std::min(multiply_size(2,known),multiply_size(4,actual_counts));
        auto retained=sizeof(FskTimingWord)+sizeof(Impl)+256;
        retained=add_size(retained,multiply_size(2,receipt.reason.size()+1));
        retained=add_size(retained,multiply_size(known,sizeof(Symbol)));
        retained=add_size(retained,multiply_size(full_plans,owned+64));
        retained=add_size(retained,multiply_size(assignments,sizeof(Assignment)+sizeof(FrequencyJob)));
        retained=add_size(retained,multiply_size(multiply_size(known,2*ramp_count(p.sample_rate)),sizeof(Edge)));
        // Each ramp/count shape has a retained owner. Every full or clipped
        // projector borrows its immutable weights explicitly; global weak-cache
        // eviction cannot duplicate these allocations inside this word.
        retained=add_size(retained,multiply_size(weight_shapes,shared));
        auto common=multiply_size(samples+1,sizeof(R));
        common=add_size(common,multiply_size(geometries,sizeof(Geometry)+2*bins*sizeof(C)));
        common=add_size(common,multiply_size(origins,sizeof(FskTimingScoreCell)+sizeof(double)));
        common=add_size(common,multiply_size(plans,owned+64+sizeof(ProjectorKey)+sizeof(std::shared_ptr<const FskTimingProjector>)+128));
        common=add_size(common,FskTimingProjector::construction_workspace_upper_bound(receipt)+8192);
        // Explicit twofold capacity leases cover standard-library allocation
        // slack. Pool ownership and started thread stacks remain caller-owned.
        out.retained_bytes=multiply_size(retained,2);out.common_bytes=multiply_size(common,2);
        out.per_lane_bytes=multiply_size(add_size(multiply_size(samples+1,sizeof(Z)),4096),2);
        out.active_lanes=std::min<std::size_t>(lanes,assignments);
        out.peak_bytes=add_size(add_size(out.retained_bytes,out.common_bytes),multiply_size(out.active_lanes,out.per_lane_bytes));
        out.qualified=true;
    } catch(const Error& error) {out.reason=error.what();}
    return out;
}

} // namespace datapump::fast::detail
