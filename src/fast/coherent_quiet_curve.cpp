#include "coherent_quiet_curve.hpp"
#include "coherent_quiet_polynomial.hpp"
#include "ssb_acquisition_workers.hpp"
#include "datapump/types.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <limits>
#include <numeric>
#include <vector>

namespace datapump::fast::detail {
namespace {
using R=long double;
using C=std::complex<R>;
constexpr R roundoff=1024*std::numeric_limits<double>::epsilon();
constexpr std::size_t maximum_segments=100000;
constexpr std::size_t primitive_operations=256;
constexpr std::array<unsigned,7> choose6{1,6,15,20,15,6,1};
void require(bool ok,const char* message) {if(!ok)throw Error(message);}
void cancelled(std::stop_token stop) {require(!stop.stop_requested(),"Coherent quiet curve preparation cancelled");}
R abs1(C value) {return std::abs(value.real())+std::abs(value.imag());}
C wide(std::complex<double> value) {return {value.real(),value.imag()};}
bool finite(std::complex<double> value) {return std::isfinite(value.real())&&std::isfinite(value.imag());}
R difference(std::uint64_t a,std::uint64_t b) {return a>=b?R(a-b):-R(b-a);}
void add(std::size_t& total,std::size_t count) {
    require(count<=std::numeric_limits<std::size_t>::max()-total,"Coherent quiet curve size overflow");total+=count;
}
std::size_t bytes(std::size_t count,std::size_t size) {
    require(!size||count<=std::numeric_limits<std::size_t>::max()/size,"Coherent quiet curve size overflow");
    return count*size;
}
unsigned choose(unsigned n,unsigned k) {
    unsigned value=1;for(unsigned i=1;i<=k;++i)value=value*(n+1-i)/i;return value;
}
std::array<R,7> bernstein(const std::array<R,7>& power) {
    std::array<R,7> result{};
    for(unsigned i=0;i<7;++i)for(unsigned k=0;k<=i;++k)result[i]+=power[k]*R(choose(i,k))/choose6[k];
    return result;
}
struct Sample {std::uint64_t integer;double fraction;};
Sample absolute_coordinate(std::uint64_t reference,R time) {
    require(std::isfinite(time),"Coherent quiet curve nonfinite relative coordinate");
    const auto integral=std::floor(time);
    require(std::abs(integral)<0x1p51L,"Coherent quiet curve relative coordinate exceeded");
    const auto offset=static_cast<std::int64_t>(integral);
    require(offset>=0||std::uint64_t(-offset)<=reference,"Coherent quiet curve coordinate precedes input");
    require(offset<0||std::uint64_t(offset)<=std::numeric_limits<std::uint64_t>::max()-reference,
        "Coherent quiet curve absolute coordinate overflow");
    const auto integer=offset<0?reference-std::uint64_t(-offset):reference+std::uint64_t(offset);
    return {integer,static_cast<double>(time-integral)};
}
Sample coordinate(CoherentQuietHistory history,std::uint64_t reference,R time) {
    const auto at=absolute_coordinate(reference,time);
    const auto retained=history.past_last_tick>history.ring.size()?history.past_last_tick-history.ring.size():0;
    if(history.past_last_tick<4||at.integer<retained+1||at.integer>history.past_last_tick-3)
        throw CoherentQuietCurveInputUnavailable("Coherent quiet curve cubic support unavailable");
    return at;
}
std::complex<double> input(CoherentQuietHistory history,std::uint64_t index) {
    const auto value=history.ring[index%history.ring.size()];
    require(finite(value),"Coherent quiet curve nonfinite observed input");return value;
}
std::array<C,4> coefficients(C a,C b,C c,C d) {
    return {b,(c-a)/2.L,a-2.5L*b+2.L*c-d/2.L,1.5L*(b-c)+(d-a)/2.L};
}
R derivative(const std::array<C,4>& p) {
    const auto component=[](R a,R b,R c) {
        auto bound=std::max(std::abs(a),std::abs(a+2*b+3*c));
        if(c!=0) {const auto t=-b/(3*c);if(t>0&&t<1)bound=std::max(bound,std::abs(a+2*b*t+3*c*t*t));}
        return bound;
    };
    R scale=0;for(const auto value:p)scale+=abs1(value);
    return component(p[1].real(),p[2].real(),p[3].real())+
        component(p[1].imag(),p[2].imag(),p[3].imag())+roundoff*scale;
}
constexpr std::size_t kernel_workspace() {
    using namespace quiet_sweep_detail;
    // Fixed kernel arrays, nested translation/callback temporaries and scalar
    // frames. The receiver separately charges the borrowed pool's full stacks.
    return maximum_terms*(sizeof(Term)+sizeof(int)+sizeof(Primitive)+2*sizeof(std::size_t)+sizeof(Crossing))+
        2*symbols*sizeof(Poly)+symbols*(sizeof(L)+sizeof(bool))+4096;
}
void accumulate(CoherentQuietCurveDiagnostics& out,const SweepWork& work) {
    add(out.blocks,work.blocks);add(out.primitive_rebuilds,work.primitive_rebuilds);
    add(out.primitive_updates,work.primitive_updates);add(out.symbol_updates,work.symbol_updates);
    add(out.arithmetic_operations,work.arithmetic_operations);
    out.maximum_coefficient_majorant=std::max(out.maximum_coefficient_majorant,work.maximum_coefficient_majorant);
}
struct Geometry {
    R low=0,high=0,p0=0,midpoint=0,template_energy=0,weight_sum=0,lever_squared=0,delta_p=0;
    R input_low=0,input_high=0;
    std::size_t primitives=0,terms=0,block_capacity=1,segment_capacity=1;
    bool zero_filter=false;
};
Geometry geometry(const CoherentQuietWord& word,bool raw,CoherentQuietCell initial,double nominal) {
    Geometry g;g.p0=nominal;
    require(std::isfinite(g.p0)&&g.p0>0&&std::isfinite(initial.center_low)&&std::isfinite(initial.center_high)&&
        initial.center_low<=initial.center_high&&std::isfinite(initial.period_low)&&std::isfinite(initial.period_high)&&
        initial.period_low>0&&initial.period_low<=initial.period_high&&std::isfinite(initial.frequency_low)&&
        std::isfinite(initial.frequency_high)&&initial.frequency_low<=initial.frequency_high,
        "Coherent quiet curve invalid physical family");
    // An integral half-period puts cubic joins on exact sample
    // boundaries. Near it, avoid artificial joins a few ulps apart. The
    // exact period endpoints are still charged against this reference below.
    const auto aligned=std::round(g.p0*.5L)*2.L;
    if(aligned>0.&&std::abs(aligned-g.p0)<=8*std::numeric_limits<double>::epsilon()*g.p0)
        g.p0=aligned;
    require(word.count==coherent_quiet_word_symbols&&word.filter_taps&&
        word.filter_taps<=coherent_quiet_filter_taps&&(word.filter_taps&1)&&std::isfinite(word.first_symbol_offset),
        "Coherent quiet curve invalid public word");
    require(word.symbol_offsets.front()==0&&word.symbol_offsets.back()<=coherent_quiet_maximum_symbol_offset,
        "Coherent quiet curve invalid public symbol extent");
    for(std::size_t k=0;k<word.count;++k) {
        require(finite(word.known[k])&&(!k||word.symbol_offsets[k]>word.symbol_offsets[k-1]),
            "Coherent quiet curve invalid known symbols");
        g.template_energy+=std::norm(wide(word.known[k]));
    }
    require(std::isfinite(g.template_energy)&&g.template_energy>0,"Coherent quiet curve zero or nonfinite template");
    if(!raw)for(std::size_t j=0;j<word.filter_taps;++j)
        require(finite(word.weights[j]),"Coherent quiet curve nonfinite frozen filter");
    g.midpoint=word.symbol_offsets.back()/2.L;
    const R source_center=word.first_symbol_offset+g.midpoint;
    g.low=std::numeric_limits<R>::infinity();g.high=-g.low;
    for(const auto t:{initial.center_low,initial.center_high})for(const auto p:{initial.period_low,initial.period_high}) {
        const auto value=R(t)+source_center*p;
        require(std::isfinite(value),"Coherent quiet curve center endpoint overflow");
        g.low=std::min(g.low,value);g.high=std::max(g.high,value);
    }
    if(g.low==g.high) {g.low-=.5L;g.high+=.5L;}
    require(std::isfinite(g.low)&&std::isfinite(g.high)&&g.low<g.high,
        "Coherent quiet curve center domain cannot be represented");
    const auto taps=raw?std::size_t{1}:word.filter_taps;
    for(std::size_t j=0;j<taps;++j)g.weight_sum+=raw?1:abs1(wide(word.weights[j]));
    require(std::isfinite(g.weight_sum),"Coherent quiet curve filter magnitude overflow");
    g.zero_filter=g.weight_sum==0;
    if(g.zero_filter)return g;
    const auto minimum_blocks=std::ceil(g.high)-std::floor(g.low);
    require(minimum_blocks<=R(maximum_segments),
        "Coherent quiet curve exceeds its 100000-block minimum segment bound");
    g.block_capacity=static_cast<std::size_t>(minimum_blocks)+1;
    g.delta_p=std::max(std::abs(R(initial.period_low)-g.p0),std::abs(R(initial.period_high)-g.p0));
    g.input_low=std::numeric_limits<R>::infinity();g.input_high=-g.input_low;
    std::array<int,quiet_sweep_detail::maximum_terms> shifts{};std::size_t shift_count=0;
    for(std::size_t k=0;k<word.count;++k) {
        R lever=0;
        for(std::size_t j=0;j<taps;++j) {
            const auto weight=raw?C(1):wide(word.weights[j]);if(weight==C{})continue;
            const R symbols=R(word.symbol_offsets[k])-g.midpoint+(raw?0:(R(j)-R(taps/2))*.5L);
            const R shift=symbols*g.p0;
            lever+=abs1(weight)*std::abs(symbols);
            const auto first=g.low+shift-std::abs(symbols)*g.delta_p;
            const auto last=g.high+shift+std::abs(symbols)*g.delta_p;
            require(std::isfinite(first)&&std::isfinite(last),"Coherent quiet curve input support overflow");
            g.input_low=std::min(g.input_low,first);g.input_high=std::max(g.input_high,last);
            shifts[shift_count++]=2*int(word.symbol_offsets[k])-int(word.symbol_offsets.back())+
                (raw?0:int(j)-int(taps/2));
        }
        g.lever_squared+=lever*lever;
    }
    require(std::isfinite(g.lever_squared),"Coherent quiet curve period lever overflow");
    g.terms=shift_count;
    std::sort(shifts.begin(),shifts.begin()+shift_count);
    g.primitives=static_cast<std::size_t>(std::unique(shifts.begin(),shifts.begin()+shift_count)-shifts.begin());
    // Each primitive has at most one interior knot in a <=1-sample block.
    // The flat parallel record buffer obeys this cap, not B*(Q+1) capacities.
    const auto aligned_half_period=g.p0*.5L==std::floor(g.p0*.5L);
    g.segment_capacity=std::min(maximum_segments,aligned_half_period?g.block_capacity:
        bytes(g.block_capacity,g.primitives+1));
    return g;
}
CoherentQuietCurveSupport support(const Geometry& g,std::uint64_t reference) {
    if(g.zero_filter)return {};
    const auto first=absolute_coordinate(reference,g.input_low),last=absolute_coordinate(reference,g.input_high);
    require(first.integer>=1&&last.integer<=std::numeric_limits<std::uint64_t>::max()-3,
        "Coherent quiet curve cubic halo exceeds native coordinates");
    return {first.integer-1,last.integer+3};
}
constexpr auto no_record=std::numeric_limits<std::size_t>::max();
struct PreparedSegment {SweepSegment segment;std::size_t next=no_record;};
struct PreparedBlock {
    R low=0,high=0;SweepWork work;
    std::size_t first=no_record,last=no_record,count=0;
};
constexpr std::size_t geometry_workspace=sizeof(Geometry)+quiet_sweep_detail::maximum_terms*sizeof(int)+4096;
std::size_t retained_bound(const Geometry& g,std::size_t object_bytes) {
    auto result=object_bytes;
    add(result,bytes(g.segment_capacity+1,sizeof(R)));
    add(result,bytes(g.segment_capacity,sizeof(CoherentQuietCurveInterval)));
    add(result,bytes(std::min<std::size_t>(32,g.segment_capacity),sizeof(CoherentQuietCurveCheck)));
    add(result,bytes(2*std::bit_ceil(g.segment_capacity),sizeof(R)));
    return result;
}
std::size_t temporary_bound(const Geometry& g,unsigned lanes) {
    require(lanes>0,"Coherent quiet curve requires at least one numerical lane");
    auto result=geometry_workspace;
    if(g.zero_filter)return result;
    add(result,bytes(g.block_capacity,sizeof(PreparedBlock)));
    add(result,bytes(g.segment_capacity,sizeof(PreparedSegment)));
    add(result,bytes(std::min<std::size_t>(lanes,g.block_capacity),kernel_workspace()));
    return result;
}
std::size_t allocation_bound(const Geometry& g,unsigned lanes,std::size_t object_bytes) {
    auto total=retained_bound(g,object_bytes);add(total,temporary_bound(g,lanes));
    // Explicit capacities eliminate growth; the extra lease conservatively
    // covers allocator bookkeeping and implementation capacity slack.
    return bytes(total,2);
}
}

struct CoherentQuietCurve::Impl {
    CoherentQuietWord word;
    bool raw=false;
    R low=0,high=0,p0=0,derivative_max=0;
    std::vector<R> knots,tree;
    std::vector<CoherentQuietCurveInterval> segments;
    std::vector<CoherentQuietCurveCheck> checks;
    std::size_t leaves=0;
    CoherentQuietCurveDiagnostics diagnostics;

    Impl(CoherentQuietHistory history,CoherentQuietWord descriptor,bool identity,std::uint64_t reference,
        CoherentQuietCell initial,double nominal,std::shared_ptr<SsbWorkPool> workers,std::stop_token stop)
        :word(descriptor),raw(identity) {
        cancelled(stop);
        require(history.ring.size()>=4,"Coherent quiet curve invalid history");
        const auto g=geometry(word,raw,initial,nominal);
        const auto workspace_limit=allocation_bound(g,workers?workers->worker_budget():1,
            sizeof(CoherentQuietCurve)+sizeof(Impl));
        low=g.low;high=g.high;p0=g.p0;
        const auto midpoint=g.midpoint,template_energy=g.template_energy,weight_sum=g.weight_sum;
        const auto delta_p=g.delta_p,lever_squared=g.lever_squared;
        const auto required=support(g,reference);
        const auto retained=history.past_last_tick>history.ring.size()?history.past_last_tick-history.ring.size():0;
        if(required.past_last&&(required.first<retained||required.past_last>history.past_last_tick))
            throw CoherentQuietCurveInputUnavailable("Coherent quiet curve prepared support unavailable");
        // The complete curve support contains every cubic input sample
        // across timing, clock, and frozen-filter taps. A zero fragment
        // can occur in a mixed rolling family while other words still
        // require their full observed curves. Test actual binary64 zeros,
        // including signed zeros, without treating subnormals as zero.
        bool zero_support=true;
        for(auto i=required.first;i<required.past_last;++i) {
            if((i-required.first)%256==0)cancelled(stop);
            const auto value=input(history,i);
            const auto bits=std::bit_cast<std::uint64_t>(value.real())|std::bit_cast<std::uint64_t>(value.imag());
            if(bits<<1) {zero_support=false;break;}
        }
        if(g.zero_filter||zero_support) {
            diagnostics.nominal_period=p0;diagnostics.delta_period=delta_p;
            segments.push_back({low,high,0,0,0,0});knots={low,high};leaves=1;tree.assign(2,0);
            finish_workspace(geometry_workspace);
            require(diagnostics.workspace_bytes<=workspace_limit,"Coherent quiet curve exceeded its workspace lease");
            return;
        }
        // Nonzero curves reserve all retained vectors before preparation.
        // No append can grow beyond the admitted reservation.
        knots.reserve(g.segment_capacity+1);segments.reserve(g.segment_capacity);
        checks.reserve(std::min<std::size_t>(32,g.segment_capacity));
        tree.reserve(2*std::bit_ceil(g.segment_capacity));
        knots.push_back(low);
        const auto first=coordinate(history,reference,g.input_low),last=coordinate(history,reference,g.input_high);
        for(auto i=first.integer;i<=last.integer;++i) {
            cancelled(stop);
            const auto bound=derivative(coefficients(
                wide(input(history,i-1)),wide(input(history,i)),wide(input(history,i+1)),wide(input(history,i+2))));
            require(std::isfinite(bound),"Coherent quiet curve derivative bound overflow");
            derivative_max=std::max(derivative_max,bound);
        }
        const R clock_error=delta_p*derivative_max*std::sqrt(lever_squared);
        // Cover any declared carrier interval by its zero-centered hull. The
        // entire interval is retained; no best-frequency point narrows it.
        const R phase_error=midpoint*R(initial.period_high)*
            std::max(std::abs(R(initial.frequency_low)),std::abs(R(initial.frequency_high)));
        diagnostics.nominal_period=p0;diagnostics.delta_period=delta_p;
        diagnostics.global_derivative=derivative_max;diagnostics.clock_error=clock_error;
        diagnostics.phase_error=phase_error;
        require(std::isfinite(clock_error)&&std::isfinite(phase_error),"Coherent quiet curve uncertainty overflow");
        const auto read=[&](R origin,R source_floor,R shift) {
            cancelled(stop);
            require(std::isfinite(source_floor)&&source_floor==std::floor(source_floor)&&std::abs(source_floor)<0x1p51L,
                "Coherent quiet curve source cell is not a bounded integer");
            const auto at=coordinate(history,reference,source_floor);
            const auto a=input(history,at.integer-1),b=input(history,at.integer),
                c=input(history,at.integer+1),d=input(history,at.integer+2);
            const std::array<std::complex<double>,4> p{b,(c-a)/2.,a-2.5*b+2.*c-d/2.,1.5*(b-c)+(d-a)/2.};
            const auto fraction=static_cast<double>(origin+shift-difference(at.integer,reference));
            SweepPrimitive result;
            result.polynomial={p[0]+fraction*(p[1]+fraction*(p[2]+fraction*p[3])),
                p[1]+fraction*(2.*p[2]+3.*fraction*p[3]),p[2]+3.*fraction*p[3],p[3]};
            result.input_l1=abs1(wide(a))+abs1(wide(b))+abs1(wide(c))+abs1(wide(d));
            result.arithmetic_operations=primitive_operations;
            return result;
        };
        const auto append=[&](const SweepSegment& segment) {
            cancelled(stop);
            if(segments.size()>=g.segment_capacity)
                throw CoherentQuietCurveCapacityUnavailable("Coherent quiet curve exceeds its reserved segment bound");
            require(segment.low==knots.back()&&segment.high>segment.low,"Coherent quiet curve segment coverage gap");
            std::array<C,4> cross{};std::array<R,7> energy{},numerator{};
            for(std::size_t i=0;i<4;++i)cross[i]=wide(segment.cross[i]);
            for(std::size_t i=0;i<7;++i)energy[i]=segment.energy[i];
            const auto scaled=R(segment.arithmetic_operations)*std::numeric_limits<double>::epsilon();
            require(scaled<1,"Coherent quiet curve block arithmetic bound exceeded");
            const auto coefficient_error=scaled/(1-scaled)*8192*448*segment.input_metric;
            require(std::isfinite(coefficient_error),"Coherent quiet curve coefficient allowance overflow");
            for(std::size_t u=0;u<4;++u)for(std::size_t v=0;v<4;++v)
                numerator[u+v]+=(cross[u]*std::conj(cross[v])).real();
            const auto n=bernstein(energy),N=bernstein(numerator);
            R q=0,n_lower=std::numeric_limits<R>::infinity();
            for(std::size_t i=0;i<7;++i) {
                require(std::isfinite(n[i])&&std::isfinite(N[i]),"Coherent quiet curve Bernstein overflow");
                const auto denominator=n[i]-coefficient_error;
                require(std::isfinite(denominator),"Coherent quiet curve denominator bound overflow");
                n_lower=std::min(n_lower,denominator);
                if(!(denominator>0)) {q=1;continue;}
                const auto upper=N[i]+template_energy*coefficient_error;
                const auto lower=template_energy*denominator;
                require(std::isfinite(upper)&&std::isfinite(lower)&&lower>0,
                    "Coherent quiet curve normalized coefficient overflow");
                const auto ratio=upper/lower;
                require(std::isfinite(ratio),"Coherent quiet curve coherence ratio overflow");
                q=std::max(q,ratio);
            }
            q=std::clamp(q,R(0),R(1));
            const auto nominal_q=q;
            R native_error=0;
            if(n_lower>0) {
                ++diagnostics.observable_segments;
                const auto coordinate_error=roundoff*(std::max(std::abs(low),std::abs(high))+midpoint*p0+16*p0+1);
                native_error=roundoff*std::sqrt(segment.input_metric)+
                    derivative_max*coordinate_error*weight_sum*std::sqrt(R(word.count));
                const auto epsilon=(clock_error+native_error)/std::sqrt(n_lower)+phase_error;
                require(std::isfinite(epsilon),"Coherent quiet curve angular uncertainty overflow");
                if(epsilon>=1||epsilon*epsilon>=1-q)q=1;
                else q=std::pow(std::sqrt(q)*std::sqrt(1-epsilon*epsilon)+std::sqrt(1-q)*epsilon,2);
            } else q=1;
            q=std::min(R(1),q+roundoff*(1+q));
            require(std::isfinite(q)&&std::isfinite(n_lower),"Coherent quiet curve nonfinite segment bound");
            segments.push_back({segment.low,segment.high,q,n_lower,nominal_q,native_error});knots.push_back(segment.high);
            CoherentQuietCurveCheck check{segment.low,segment.high,segment.cross,segment.energy,segment.input_metric,coefficient_error};
            if(checks.size()<32)checks.push_back(check);else checks[16+(segments.size()%16)]=check;
        };

        std::size_t temporary_bytes=geometry_workspace;
        add(temporary_bytes,kernel_workspace());
        if(!workers) {
            accumulate(diagnostics,sweep_quiet_polynomials(word,raw,p0,low,high,read,append));
        } else {
            std::vector<PreparedBlock> blocks;blocks.reserve(g.block_capacity);
            for(R at=low;at<high;) {
                cancelled(stop);
                require(blocks.size()<maximum_segments&&blocks.size()<g.block_capacity,
                    "Coherent quiet curve block bound exceeded");
                const auto end=std::min(high,std::floor(at)+1);
                require(end>at,"Coherent quiet curve block cannot advance");
                PreparedBlock block;block.low=at;block.high=end;blocks.push_back(block);at=end;
            }
            // One fixed global record lease avoids reserving B*(Q+1) records
            // while claiming the smaller global segment cap. Each block owns
            // its linked indices, so merge order is independent of dispatch.
            std::vector<PreparedSegment> prepared;prepared.reserve(g.segment_capacity);
            prepared.resize(g.segment_capacity);
            std::atomic<std::size_t> segment_count=0;
            const auto prepare=[&](std::size_t index) {
                auto& block=blocks[index];
                block.work=sweep_quiet_polynomials(word,raw,p0,block.low,block.high,read,[&](const SweepSegment& segment) {
                    cancelled(stop);
                    const auto slot=segment_count.fetch_add(1,std::memory_order_relaxed);
                    if(slot>=g.segment_capacity)
                        throw CoherentQuietCurveCapacityUnavailable("Coherent quiet curve exceeds its reserved segment bound");
                    prepared[slot].segment=segment;
                    if(block.last!=no_record)prepared[block.last].next=slot;else block.first=slot;
                    block.last=slot;++block.count;
                });
            };
            require(workers->for_each(blocks.size(),prepare,stop),"Coherent quiet curve preparation cancelled");
            temporary_bytes=geometry_workspace;
            add(temporary_bytes,bytes(std::min<std::size_t>(workers->worker_budget(),blocks.size()),kernel_workspace()));
            add(temporary_bytes,bytes(blocks.capacity(),sizeof(PreparedBlock)));
            add(temporary_bytes,bytes(prepared.capacity(),sizeof(PreparedSegment)));
            for(const auto& block:blocks) {
                accumulate(diagnostics,block.work);
                require(block.work.segments==block.count,"Coherent quiet curve incomplete prepared block");
                auto index=block.first;
                for(std::size_t i=0;i<block.count;++i) {
                    require(index<g.segment_capacity,"Coherent quiet curve invalid prepared record");
                    append(prepared[index].segment);index=prepared[index].next;
                }
                require(index==no_record,"Coherent quiet curve prepared-record cycle");
            }
        }
        require(!segments.empty()&&knots.back()==high,"Coherent quiet curve incomplete prepared family");
        leaves=std::bit_ceil(segments.size());tree.assign(2*leaves,0);
        for(std::size_t i=0;i<segments.size();++i)tree[leaves+i]=segments[i].q;
        for(auto i=leaves;i-->1;)tree[i]=std::max(tree[2*i],tree[2*i+1]);
        finish_workspace(temporary_bytes);
        require(diagnostics.workspace_bytes<=workspace_limit,"Coherent quiet curve exceeded its workspace lease");
    }

    void finish_workspace(std::size_t temporary) {
        auto total=sizeof(CoherentQuietCurve)+sizeof(Impl);
        std::size_t retained_dynamic=0;
        add(retained_dynamic,bytes(knots.capacity(),sizeof(R)));add(retained_dynamic,bytes(tree.capacity(),sizeof(R)));
        add(retained_dynamic,bytes(segments.capacity(),sizeof(CoherentQuietCurveInterval)));
        add(retained_dynamic,bytes(checks.capacity(),sizeof(CoherentQuietCurveCheck)));
        add(total,retained_dynamic);
        diagnostics.retained_bytes=total;diagnostics.temporary_bytes=temporary;
        add(total,temporary);
        diagnostics.workspace_bytes=total;
    }
    R query(R first,R end) const {
        if(!std::isfinite(first)||!std::isfinite(end)||first<low||end>high||end<first)return 1;
        auto a=std::upper_bound(knots.begin(),knots.end(),first)-knots.begin();
        auto b=std::lower_bound(knots.begin(),knots.end(),end)-knots.begin();
        if(a)a-=1;
        a=std::min<std::size_t>(a,segments.size()-1);
        b=std::min<std::size_t>(segments.size(),std::max<std::size_t>(a+1,b));
        R result=0;for(a+=leaves,b+=leaves;a<b;a/=2,b/=2) {
            if(a&1)result=std::max(result,tree[a++]);
            if(b&1)result=std::max(result,tree[--b]);
        }
        return result;
    }
};

CoherentQuietCurve::CoherentQuietCurve(CoherentQuietHistory history,CoherentQuietWord word,bool raw,
    std::uint64_t reference,CoherentQuietCell initial,double nominal,std::shared_ptr<SsbWorkPool> workers,std::stop_token stop)
    :impl_(std::make_unique<Impl>(history,word,raw,reference,initial,nominal,std::move(workers),stop)) {}
CoherentQuietCurve::~CoherentQuietCurve()=default;
CoherentQuietCurve::CoherentQuietCurve(CoherentQuietCurve&&) noexcept=default;
CoherentQuietCurve& CoherentQuietCurve::operator=(CoherentQuietCurve&&) noexcept=default;
long double CoherentQuietCurve::query(long double low,long double high) const {return impl_->query(low,high);}
long double CoherentQuietCurve::low() const noexcept {return impl_->low;}
long double CoherentQuietCurve::high() const noexcept {return impl_->high;}
std::span<const CoherentQuietCurveInterval> CoherentQuietCurve::intervals() const noexcept {return impl_->segments;}
std::span<const CoherentQuietCurveCheck> CoherentQuietCurve::checks() const noexcept {return impl_->checks;}
const CoherentQuietCurveDiagnostics& CoherentQuietCurve::diagnostics() const noexcept {return impl_->diagnostics;}
std::size_t CoherentQuietCurve::workspace_bound(CoherentQuietWord word,bool raw,CoherentQuietCell initial,
    double nominal,unsigned lanes) {
    const auto g=geometry(word,raw,initial,nominal);
    return allocation_bound(g,lanes,sizeof(CoherentQuietCurve)+sizeof(Impl));
}
std::size_t CoherentQuietCurve::counted_operation_bound(CoherentQuietWord word,bool raw,
    CoherentQuietCell initial,double nominal) {
    const auto g=geometry(word,raw,initial,nominal);
    if(g.zero_filter)return 0;
    // An exact integral half-period makes every half-symbol primitive shift
    // integral, with knots only at block boundaries: one read per primitive,
    // no sparse updates and one segment per block.
    // Otherwise each primitive reads at most twice and crosses once, each
    // term updates once, affected-symbol updates are at most T, and at most
    // Q+1 segments are translated. Per-block setup covers serial/parallel use.
    std::size_t block=640+2304+190;
    const auto half_period=g.p0*.5L;
    if(half_period==std::floor(half_period)) {
        add(block,bytes(g.primitives,2+primitive_operations));
        add(block,bytes(g.terms,40));
    } else {
        add(block,bytes(g.primitives,2+2*primitive_operations+8+190));
        add(block,bytes(g.terms,40+40+352));
    }
    return bytes(g.block_capacity,block);
}
CoherentQuietCurveSupport CoherentQuietCurve::required_support(CoherentQuietWord word,bool raw,
    std::uint64_t reference,CoherentQuietCell initial,double nominal) {
    return support(geometry(word,raw,initial,nominal),reference);
}

} // namespace datapump::fast::detail
