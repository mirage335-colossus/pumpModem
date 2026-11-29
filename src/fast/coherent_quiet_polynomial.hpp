#pragma once

#include "coherent_quiet.hpp"
#include "datapump/types.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <limits>
#include <numeric>
#include <span>
#include <stdexcept>
#include <type_traits>

namespace datapump::fast::detail {

using SweepComplex=std::complex<double>;
struct SweepPrimitive {
    std::array<SweepComplex,4> polynomial{};
    long double input_l1=0;
    std::size_t arithmetic_operations=0;
};
struct SweepSegment {
    long double low=0,high=0;
    // Unnormalized cross and energy in z=(t-low)/(high-low), z in [0,1].
    std::array<SweepComplex,4> cross{};
    std::array<double,7> energy{};
    long double input_metric=0;
    // Emitted-coefficient diagnostic only: component-1 cross magnitudes plus
    // absolute energy coefficients. This is not the former operand/result sum
    // and does not contribute to the caller's error envelope.
    long double coefficient_majorant=0;
    // Cumulative since this segment's block rebase, including reconstruction,
    // sparse updates and all translations so far in that block.
    std::size_t arithmetic_operations=0;
};
struct SweepWork {
    // Rebuild/update counts are native primitive reads at block starts/interior
    // knots. symbol_updates counts sparse changes, excluding full block builds.
    std::size_t blocks=0,primitive_rebuilds=0,primitive_updates=0,symbol_updates=0;
    std::size_t segments=0,arithmetic_operations=0;
    long double maximum_coefficient_majorant=0;
};

namespace quiet_sweep_detail {
using C=SweepComplex;
using L=long double;
using Poly=std::array<C,4>;
constexpr auto symbols=coherent_quiet_word_symbols;
constexpr auto maximum_terms=symbols*coherent_quiet_filter_taps;

inline void require(bool ok,const char* message) {
    if(!ok)throw Error(message);
}
inline bool finite(C value) {return std::isfinite(value.real())&&std::isfinite(value.imag());}
inline L up(L value) {
    require(std::isfinite(value)&&value>=0,"Quiet sweep magnitude overflow");
    if(value==0)return 0;
    const auto result=std::nextafter(value,std::numeric_limits<L>::infinity());
    require(std::isfinite(result),"Quiet sweep magnitude overflow");
    return result;
}
inline L magnitude(C value) {
    require(finite(value),"Quiet sweep nonfinite polynomial coefficient");
    return up(std::abs(L(value.real()))+std::abs(L(value.imag())));
}
inline void increment(std::size_t& counter,std::size_t amount=1) {
    require(amount<=std::numeric_limits<std::size_t>::max()-counter,"Quiet sweep work counter overflow");
    counter+=amount;
}

// Checked batch counts cover polynomial reconstruction/state/translation,
// not processor instructions or bookkeeping/magnitude diagnostics. Exact
// real-operation costs preserve the previous complex-mul8, complex-add2,
// real-add/mul1 convention without intercepting individual FP64 operations.
struct Arithmetic {
    SweepWork& work;
    std::size_t operations=0;
    void charge(std::size_t amount) {
        increment(operations,amount);increment(work.arithmetic_operations,amount);
    }
    void charge_batch(std::size_t count,std::size_t per_item) {
        require(!per_item||count<=std::numeric_limits<std::size_t>::max()/per_item,
            "Quiet sweep batch work counter overflow");
        charge(count*per_item);
    }
};

struct Term {std::size_t symbol=0,primitive=0;int half_symbol=0;C weight{};};
struct Primitive {
    int half_symbol=0;
    L shift=0,crossing=0;
    L before_floor=0,after_floor=0;
    bool crosses=false;
    SweepPrimitive before{},after{};
};
struct Crossing {L position=0;std::size_t primitive=0;};

inline void validate_primitive(const SweepPrimitive& primitive,Arithmetic& arithmetic) {
    require(std::isfinite(primitive.input_l1)&&primitive.input_l1>=0,
        "Quiet sweep invalid native-input magnitude");
    arithmetic.charge(primitive.arithmetic_operations);
    for(const auto coefficient:primitive.polynomial)
        require(finite(coefficient),"Quiet sweep nonfinite primitive coefficient");
}
inline L emitted_majorant(const SweepSegment& segment) {
    L result=0;
    for(const auto coefficient:segment.cross) {
        require(finite(coefficient),"Quiet sweep nonfinite emitted cross coefficient");
        result+=std::abs(L(coefficient.real()))+std::abs(L(coefficient.imag()));
    }
    for(const auto coefficient:segment.energy) {
        require(std::isfinite(coefficient),"Quiet sweep nonfinite emitted energy coefficient");
        result+=std::abs(L(coefficient));
    }
    require(std::isfinite(result),"Quiet sweep emitted diagnostic magnitude overflow");
    return result;
}

// Translate a degree-N polynomial from block-local u to segment-local z.
// The binomials are exact small integers. All polynomial arithmetic is FP64.
template<class T,std::size_t N>
std::array<T,N> translate(const std::array<T,N>& input,double offset,double width) {
    constexpr unsigned binomial[7][7]={{1},{1,1},{1,2,1},{1,3,3,1},
        {1,4,6,4,1},{1,5,10,10,5,1},{1,6,15,20,15,6,1}};
    std::array<double,N> offset_power{},width_power{};
    offset_power[0]=width_power[0]=1.;
    for(std::size_t i=1;i<N;++i) {
        offset_power[i]=offset_power[i-1]*offset;
        width_power[i]=width_power[i-1]*width;
    }
    std::array<T,N> result{};
    for(std::size_t k=0;k<N;++k)for(std::size_t i=k;i<N;++i) {
        const auto factor=(double(binomial[i][k])*offset_power[i-k])*width_power[k];
        result[k]=result[k]+input[i]*factor;
    }
    return result;
}
} // namespace quiet_sweep_detail

// Read-only snapshot of the current canonical block algebra. All spans borrow
// the sweep's arrays and expire when the emit callback returns. For a segment,
// a primitive uses after iff crosses && segment.low>=crossing, else before.
// Symbol polynomials are in block-local u, before segment translation.
struct SweepPolynomialView {
    long double block_origin=0;
    std::span<const quiet_sweep_detail::Poly,16> symbol_polynomials;
    std::span<const quiet_sweep_detail::Term> terms;
    std::span<const quiet_sweep_detail::Primitive> primitives;
};

// Shared algebra over the canonical native cubic supplied by read.
// read(block_origin,source_floor,shift) returns x(block_origin+u+shift), using
// the explicit integer source cell [source_floor,source_floor+1]. This also
// covers intervals between adjacent representable knots, which have no
// representable midpoint. No receiver, waveform, history
// padding, angular bound or absence decision is implemented here.
template<class ReadPrimitive,class Emit>
SweepWork sweep_quiet_polynomials(const CoherentQuietWord& word,bool raw,
    long double p0,long double low,long double high,ReadPrimitive read,Emit emit) {
    using namespace quiet_sweep_detail;
    require(std::isfinite(p0)&&p0>0&&std::isfinite(low)&&std::isfinite(high)&&low<high,
        "Quiet sweep invalid local geometry");
    require(word.count==symbols&&word.filter_taps&&word.filter_taps<=coherent_quiet_filter_taps&&
        (word.filter_taps&1)&&std::isfinite(word.first_symbol_offset),"Quiet sweep invalid public word");
    require(word.symbol_offsets.front()==0&&word.symbol_offsets.back()<=coherent_quiet_maximum_symbol_offset,
        "Quiet sweep invalid public symbol extent");
    for(std::size_t k=0;k<symbols;++k) {
        require(finite(word.known[k]),"Quiet sweep nonfinite known symbol");
        require(k==0||word.symbol_offsets[k]>word.symbol_offsets[k-1],"Quiet sweep unordered public symbols");
    }
    if(!raw)for(std::size_t j=0;j<word.filter_taps;++j)
        require(finite(word.weights[j]),"Quiet sweep nonfinite filter weight");

    std::array<Term,maximum_terms> terms{};
    std::array<int,maximum_terms> half_symbols{};
    std::size_t term_count=0;
    const auto taps=raw?std::size_t{1}:word.filter_taps;
    for(std::size_t k=0;k<symbols;++k)for(std::size_t j=0;j<taps;++j) {
        const auto weight=raw?C(1.):word.weights[j];
        if(weight==C{})continue;
        const int q=2*int(word.symbol_offsets[k])-int(word.symbol_offsets.back())+
            (raw?0:int(j)-int(taps/2));
        terms[term_count]={k,0,q,weight};half_symbols[term_count]=q;++term_count;
    }
    std::sort(half_symbols.begin(),half_symbols.begin()+term_count);
    const auto primitive_count=static_cast<std::size_t>(
        std::unique(half_symbols.begin(),half_symbols.begin()+term_count)-half_symbols.begin());
    std::array<Primitive,maximum_terms> primitives{};
    std::array<std::size_t,maximum_terms> first_term{},next_term{};
    first_term.fill(maximum_terms);
    SweepWork work;
    for(std::size_t i=0;i<primitive_count;++i) {
        primitives[i].half_symbol=half_symbols[i];
        primitives[i].shift=L(half_symbols[i])*p0*.5L;
        require(std::isfinite(primitives[i].shift),"Quiet sweep primitive shift overflow");
        increment(work.arithmetic_operations,2);
    }
    for(std::size_t i=0;i<term_count;++i) {
        terms[i].primitive=static_cast<std::size_t>(std::lower_bound(
            half_symbols.begin(),half_symbols.begin()+primitive_count,terms[i].half_symbol)-half_symbols.begin());
        next_term[i]=first_term[terms[i].primitive];first_term[terms[i].primitive]=i;
    }

    for(L block=low;block<high;) {
        const auto next_integer=std::floor(block)+1;
        const auto block_high=std::min(high,next_integer);
        require(block_high>block&&block_high-block<=1,"Quiet sweep block cannot advance by at most one sample");
        increment(work.blocks);
        Arithmetic arithmetic{work};
        // Charge the fixed shifts at each rebase for the segment's local error
        // accounting; their actual one-time work is already counted above.
        arithmetic.operations=2*primitive_count;
        std::array<Crossing,maximum_terms> crossings{};
        std::size_t crossing_count=0;
        for(std::size_t i=0;i<primitive_count;++i) {
            auto& primitive=primitives[i];
            const auto shifted=block+primitive.shift;
            require(std::isfinite(shifted),"Quiet sweep shifted coordinate overflow");
            auto integer=std::floor(shifted);
            auto crossing=integer-primitive.shift;
            if(crossing<=block) {integer+=1;crossing=integer-primitive.shift;}
            require(crossing>block,"Quiet sweep primitive knot cannot advance");
            primitive.crosses=crossing<block_high;
            primitive.crossing=crossing;
            primitive.before_floor=integer-1;
            primitive.after_floor=integer;
            primitive.before=read(block,primitive.before_floor,primitive.shift);
            increment(work.primitive_rebuilds);validate_primitive(primitive.before,arithmetic);
            if(primitive.crosses) {
                require((integer+1)-primitive.shift>=block_high,
                    "Quiet sweep primitive crossed twice in one block");
                primitive.after=read(block,primitive.after_floor,primitive.shift);
                increment(work.primitive_updates);validate_primitive(primitive.after,arithmetic);
                crossings[crossing_count++]={crossing,i};
            }
        }
        std::sort(crossings.begin(),crossings.begin()+crossing_count,
            [](const Crossing& a,const Crossing& b) {
                return a.position<b.position||(a.position==b.position&&a.primitive<b.primitive);
            });

        std::array<Poly,symbols> y{};
        std::array<L,symbols> input_bound{};
        arithmetic.charge_batch(term_count,40); // Four complex multiply/adds.
        for(std::size_t i=0;i<term_count;++i) {
            const auto& term=terms[i];const auto& primitive=primitives[term.primitive];
            for(std::size_t degree=0;degree<4;++degree)
                y[term.symbol][degree]=y[term.symbol][degree]+
                    term.weight*primitive.before.polynomial[degree];
            const auto input=primitive.crosses?std::max(primitive.before.input_l1,primitive.after.input_l1):
                primitive.before.input_l1;
            // Component-1 weight magnitude conservatively bounds |weight|.
            input_bound[term.symbol]=up(input_bound[term.symbol]+up(magnitude(term.weight)*input));
        }
        L input_metric=0;
        for(const auto bound:input_bound)input_metric=up(input_metric+up(bound*bound));
        require(std::isfinite(input_metric)&&input_metric>=0,"Quiet sweep invalid input metric");
        Poly cross{};std::array<double,7> energy{};
        arithmetic.charge(640+2304); // 16*4*(8+2) cross; 16*16*(8+1) energy.
        for(std::size_t k=0;k<symbols;++k) {
            for(std::size_t i=0;i<4;++i)
                cross[i]=cross[i]+std::conj(word.known[k])*y[k][i];
            for(std::size_t i=0;i<4;++i)for(std::size_t j=0;j<4;++j)
                energy[i+j]=energy[i+j]+(y[k][i]*std::conj(y[k][j])).real();
        }

        const auto output=[&](L segment_low,L segment_high) {
            require(segment_high>segment_low,"Quiet sweep empty emitted segment");
            const auto offset=static_cast<double>(segment_low-block);
            const auto width=static_cast<double>(segment_high-segment_low);
            require(std::isfinite(offset)&&std::isfinite(width)&&width>0,"Quiet sweep local translation overflow");
            SweepSegment segment;segment.low=segment_low;segment.high=segment_high;
            arithmetic.charge(190); // Degree3 complex:66; degree6 real:124.
            segment.cross=translate(cross,offset,width);
            segment.energy=translate(energy,offset,width);
            segment.input_metric=input_metric;segment.coefficient_majorant=emitted_majorant(segment);
            segment.arithmetic_operations=arithmetic.operations;
            work.maximum_coefficient_majorant=std::max(work.maximum_coefficient_majorant,segment.coefficient_majorant);
            increment(work.segments);
            if constexpr(std::is_invocable_v<Emit&,const SweepSegment&,const SweepPolynomialView&>) {
                const SweepPolynomialView view{block,y,
                    {terms.data(),term_count},{primitives.data(),primitive_count}};
                emit(static_cast<const SweepSegment&>(segment),view);
            } else emit(segment);
        };

        L segment_low=block;
        for(std::size_t first=0;first<crossing_count;) {
            const auto at=crossings[first].position;
            output(segment_low,at);
            auto end=first+1;
            while(end<crossing_count&&crossings[end].position==at)++end;
            std::array<Poly,symbols> delta{};
            std::array<bool,symbols> affected{};
            for(auto event=first;event<end;++event) {
                const auto primitive_index=crossings[event].primitive;
                const auto& primitive=primitives[primitive_index];Poly change{};
                arithmetic.charge(8); // Four complex coefficient differences.
                for(std::size_t degree=0;degree<4;++degree)
                    change[degree]=primitive.after.polynomial[degree]-primitive.before.polynomial[degree];
                for(auto i=first_term[primitive_index];i!=maximum_terms;i=next_term[i]) {
                    const auto& term=terms[i];affected[term.symbol]=true;
                    arithmetic.charge(40); // Four weighted complex delta adds.
                    for(std::size_t degree=0;degree<4;++degree)
                        delta[term.symbol][degree]=delta[term.symbol][degree]+term.weight*change[degree];
                }
            }
            for(std::size_t k=0;k<symbols;++k)if(affected[k]) {
                increment(work.symbol_updates);
                arithmetic.charge(352); // Cross40 + energy304 + updated Y8.
                for(std::size_t i=0;i<4;++i)
                    cross[i]=cross[i]+std::conj(word.known[k])*delta[k][i];
                for(std::size_t i=0;i<4;++i)for(std::size_t j=0;j<4;++j) {
                    const auto mixed=(y[k][i]*std::conj(delta[k][j])).real();
                    const auto squared=(delta[k][i]*std::conj(delta[k][j])).real();
                    energy[i+j]=energy[i+j]+((2.*mixed)+squared);
                }
                for(std::size_t degree=0;degree<4;++degree)y[k][degree]=y[k][degree]+delta[k][degree];
            }
            segment_low=at;first=end;
        }
        output(segment_low,block_high);
        block=block_high;
    }
    return work;
}

} // namespace datapump::fast::detail
