#pragma once

#include "fast_coherent_clock_threshold.hpp"
#include "fast/coherent_quiet_polynomial.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numeric>
#include <stop_token>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

// Component-only certificate on the canonical finite cubic. There is no
// receiver dispatch, waveform generator, additional timing mesh or f bank.
namespace datapump::fast::appraisal::clock_generalized {
namespace iv=clock_interval;
namespace algebra=clock_threshold;
using namespace datapump::fast::detail;
using R=long double;
using I=iv::Interval;
using C=iv::ComplexInterval;
using CP=algebra::CP;
using RP=algebra::RP;
constexpr std::size_t maximum_terms=coherent_quiet_word_symbols*coherent_quiet_filter_taps;
constexpr R native_roundoff=1024*std::numeric_limits<double>::epsilon();

struct Limits {
    std::size_t maximum_blocks=4096,maximum_segments=100000;
    std::size_t maximum_coefficient_products=8*1024*1024;
};
struct Work {
    Limits limits;
    std::size_t blocks=0,segments=0,coefficient_products=0,term_assemblies=0;
    std::size_t primitive_interval_reads=0,replayed_blocks=0,peak_scratch_bytes=0;
    std::size_t native_read_calls=0,failed_queries=0;
    SweepWork native;
    bool exhausted=false;
    std::string last_error;
    struct Key {const CoherentQuietCurve* curve;R origin;double f0;bool raw;};
    std::vector<Key> seen;
    void charge(std::size_t& count,std::size_t n,std::size_t limit) {
        if(count>limit||n>limit-count) {exhausted=true;throw std::runtime_error("General clock component work cap");}
        count+=n;
    }
    void product(std::size_t n) {charge(coefficient_products,n,limits.maximum_coefficient_products);}
};
struct Input {
    CoherentQuietHistory history;
    CoherentQuietWord word;
    bool raw=true;
    const CoherentQuietCurve* reference=nullptr;
    std::uint64_t reference_tick=0;
    R low=0,high=0;
    double period_low=0,period_high=0,frequency_low=0,frequency_high=0;
    double threshold=.8;
};
struct Result {
    bool supported=false,strict=false;
    R maximum_F_upper=-std::numeric_limits<R>::infinity(),q_upper=1;
    std::size_t segments=0;
    std::string_view reason="unscored";
};

inline C scale(C a,I b) {return algebra::scale(a,b);}
inline C add(C a,C b) {return algebra::add(a,b);}
inline C subtract(C a,C b) {return algebra::subtract(a,b);}
inline C multiply(C a,C b) {return algebra::multiply(a,b);}
inline R magnitude(C a) {return algebra::norm_upper(a);}
inline R abs_upper(I a) {return algebra::abs_upper(a);}

// The two neighboring representable constants enclose the literal's rounded
// pi value. Range reduction and the finite Taylor remainder are enclosed by
// elementary interval operations; native libm path scores remain falsifiers.
inline C rotation(I angle) {
    constexpr R pi0=3.141592653589793238462643383279502884197169399375105820974944L;
    const I pi{std::nextafter(pi0,-std::numeric_limits<R>::infinity()),
        std::nextafter(pi0,std::numeric_limits<R>::infinity())};
    const R turns=std::round(std::midpoint(angle.lo,angle.hi)/(2*pi0));
    if(!std::isfinite(turns)||std::abs(turns)>=0x1p48L)
        throw std::runtime_error("General clock carrier range reduction exceeded");
    angle=angle-iv::point(turns)*iv::point(2)*pi;
    if(abs_upper(angle)>4)throw std::runtime_error("General clock reduced carrier exceeds Taylor scope");
    C term{iv::point(1),iv::point(0)},sum=term;
    for(unsigned n=1;n<=48;++n) {
        term=scale(multiply(term,{iv::point(0),angle}),iv::point(1)/iv::point(n));
        sum=add(sum,term);
    }
    // |R48| <= exp(4)*4^49/49! < 64*4^49/49!, without a libm exp bound.
    I remainder=iv::point(64);
    for(unsigned n=1;n<=49;++n)remainder=remainder*iv::point(4)/iv::point(n);
    const I slack{-remainder.hi,remainder.hi};
    return {sum.real+slack,sum.imag+slack};
}

inline algebra::Input reader(const Input& in) {
    algebra::Input out;out.history=in.history;out.word=in.word;out.reference=in.reference;
    out.reference_tick=in.reference_tick;return out;
}
inline std::array<C,4> primitive(const Input& in,R origin,R floor,R shift) {
    if(!std::isfinite(floor)||floor!=std::floor(floor)||std::abs(floor)>=0x1p51L)
        throw std::runtime_error("General clock source floor is invalid");
    const auto r=reader(in);const auto n=static_cast<std::int64_t>(floor);
    const auto a=iv::complex(algebra::sample_at(r,n-1)),b=iv::complex(algebra::sample_at(r,n));
    const auto c=iv::complex(algebra::sample_at(r,n+1)),d=iv::complex(algebra::sample_at(r,n+2));
    const auto c1=scale(subtract(c,a),iv::point(.5L));
    const auto c2=subtract(add(subtract(a,scale(b,iv::point(2.5L))),scale(c,iv::point(2))),scale(d,iv::point(.5L)));
    const auto c3=add(scale(subtract(b,c),iv::point(1.5L)),scale(subtract(d,a),iv::point(.5L)));
    const auto f=iv::point(origin)+iv::point(shift)-iv::point(floor);
    return {add(b,scale(add(c1,scale(add(c2,scale(c3,f)),f)),f)),
        add(c1,add(scale(c2,iv::point(2)*f),scale(c3,iv::point(3)*f*f))),
        add(c2,scale(c3,iv::point(3)*f)),c3};
}
inline CP normalized(const std::array<C,4>& p,I offset,I width) {
    const auto f=offset,h=width;CP out{};
    out[0]=add(p[0],scale(add(p[1],scale(add(p[2],scale(p[3],f)),f)),f));
    out[1]=scale(add(p[1],add(scale(p[2],iv::point(2)*f),scale(p[3],iv::point(3)*f*f))),h);
    out[2]=scale(add(p[2],scale(p[3],iv::point(3)*f)),h*h);out[3]=scale(p[3],h*h*h);
    return out;
}

struct Context {
    const Input& in;
    Work& work;
    R p0=0,delta_p=0,fc=0,half_f=0,origin=std::numeric_limits<R>::infinity();
    I S{};
    std::array<C,16> known{};
    std::array<std::array<C,4>,maximum_terms> before{},after{};
    std::array<bool,maximum_terms> selected_after{};
    std::array<std::array<C,4>,16> y{};
    std::array<algebra::Differential,maximum_terms> differential{};
    std::array<std::size_t,maximum_terms> first_term{},next_term{};
    Result result;
    explicit Context(const Input& input,Work& w):in(input),work(w) {
        p0=in.reference->diagnostics().nominal_period;
        delta_p=std::max(std::abs(R(in.period_low)-p0),std::abs(R(in.period_high)-p0));
        fc=std::midpoint(in.frequency_low,in.frequency_high);
        // The rounded binary64 midpoint need not be the exact midpoint of
        // its endpoints. Enclose BOTH endpoint distances around actual fc.
        half_f=abs_upper(I{in.frequency_low,in.frequency_high}-iv::point(fc));
        const R middle=R(in.word.symbol_offsets.back())/2;
        for(std::size_t k=0;k<16;++k) {
            const auto angle=iv::point(fc)*iv::point(p0)*iv::point(R(in.word.symbol_offsets[k])-middle);
            known[k]=multiply(iv::complex(in.word.known[k]),rotation(angle));
            S=S+multiply(iv::conjugate(known[k]),known[k]).real;
        }
        if(!(S.lo>0))throw std::runtime_error("General clock known energy is not positive");
        work.peak_scratch_bytes=std::max(work.peak_scratch_bytes,sizeof(Context)+
            maximum_terms*(sizeof(quiet_sweep_detail::Term)+sizeof(quiet_sweep_detail::Primitive)+
            sizeof(quiet_sweep_detail::Crossing)+5*sizeof(std::size_t))+
            2*16*sizeof(quiet_sweep_detail::Poly)+
            3*(maximum_terms+1)*sizeof(CP)+maximum_terms*sizeof(C)+
            16*sizeof(CP)+4096+work.seen.capacity()*sizeof(Work::Key));
    }
    CP product(const CP& a,const CP& b,unsigned na,unsigned nb,bool conjugate=false) {
        work.product(na*nb);return algebra::product(a,b,na,nb,conjugate);
    }
    void begin(const SweepPolynomialView& view) {
        work.charge(work.blocks,1,work.limits.maximum_blocks);
        if(std::ranges::any_of(work.seen,[&](const auto& key) {
            return key.curve==in.reference&&key.origin==view.block_origin&&key.f0==fc&&key.raw==in.raw;
        }))++work.replayed_blocks;
        work.seen.push_back({in.reference,view.block_origin,double(fc),in.raw});
        origin=view.block_origin;y={};selected_after.fill(false);first_term.fill(maximum_terms);
        const auto read=reader(in);
        for(std::size_t q=0;q<view.primitives.size();++q) {
            const auto& p=view.primitives[q];
            before[q]=primitive(in,origin,p.before_floor,p.shift);++work.primitive_interval_reads;
            if(p.crosses) {after[q]=primitive(in,origin,p.after_floor,p.shift);++work.primitive_interval_reads;}
            const R a=R(p.half_symbol)/2,r=std::abs(a)*delta_p;
            const auto low=std::max(in.low,origin),high=std::min(in.high,std::floor(origin)+1);
            const R rounding=native_roundoff*(std::max(std::abs(low),std::abs(high))+std::abs(p.shift)+r+1);
            differential[q]=algebra::differential(read,low+p.shift-r-rounding,high+p.shift+r+rounding);
        }
        for(std::size_t i=0;i<view.terms.size();++i) {
            const auto& term=view.terms[i];next_term[i]=first_term[term.primitive];first_term[term.primitive]=i;
            for(std::size_t d=0;d<4;++d)
                y[term.symbol][d]=add(y[term.symbol][d],multiply(iv::complex(term.weight),before[term.primitive][d]));
        }
        work.term_assemblies+=view.terms.size();
    }
    void visit(const SweepSegment& segment,const SweepPolynomialView& view) {
        work.charge(work.segments,1,work.limits.maximum_segments);
        if(origin!=view.block_origin)begin(view);
        for(std::size_t q=0;q<view.primitives.size();++q) {
            const auto& p=view.primitives[q];const bool current=p.crosses&&segment.low>=p.crossing;
            if(current==selected_after[q])continue;
            if(!current)throw std::runtime_error("General clock primitive moved backwards");
            for(auto i=first_term[q];i!=maximum_terms;i=next_term[i]) {
                const auto& term=view.terms[i];
                for(std::size_t d=0;d<4;++d)
                    y[term.symbol][d]=add(y[term.symbol][d],multiply(iv::complex(term.weight),subtract(after[q][d],before[q][d])));
            }
            selected_after[q]=true;
        }
        const auto offset=iv::point(segment.low)-iv::point(origin);
        const auto width=iv::point(segment.high)-iv::point(segment.low);
        std::array<CP,16> Y{};CP c0{};RP energy{};
        for(std::size_t k=0;k<16;++k) {
            Y[k]=normalized(y[k],offset,width);
            for(std::size_t d=0;d<4;++d)c0[d]=add(c0[d],multiply(iv::conjugate(known[k]),Y[k][d]));
            const auto square=product(Y[k],Y[k],4,4,true);
            for(std::size_t d=0;d<7;++d)energy[d]=energy[d]+square[d].real;
        }
        const auto cross_squared=product(c0,c0,4,4,true);RP F{};
        const auto tau=iv::point(in.threshold);
        for(std::size_t d=0;d<7;++d)F[d]=cross_squared[d].real-tau*S*energy[d];
        auto controls=iv::bernstein(F);
        std::array<CP,maximum_terms+1> gradients{},cross_derivatives{};
        std::array<CP,maximum_terms> weighted_y{};
        std::array<C,maximum_terms> projection{};
        std::array<int,maximum_terms+1> positions{};
        const auto count=view.primitives.size();
        for(const auto& term:view.terms) {
            const auto weight=iv::complex(term.weight);const auto q=term.primitive;
            projection[q]=add(projection[q],multiply(iv::conjugate(known[term.symbol]),weight));
            for(std::size_t d=0;d<4;++d)
                weighted_y[q][d]=add(weighted_y[q][d],multiply(weight,iv::conjugate(Y[term.symbol][d])));
        }
        for(std::size_t q=0;q<count;++q) {
            const auto& p=view.primitives[q];positions[q]=p.half_symbol;
            const auto& coefficients=selected_after[q]?after[q]:before[q];
            CP D{};
            // Derivative with respect to input time, not normalized segment z.
            D[0]=add(coefficients[1],add(scale(coefficients[2],iv::point(2)*offset),
                scale(coefficients[3],iv::point(3)*offset*offset)));
            D[1]=scale(add(scale(coefficients[2],iv::point(2)),scale(coefficients[3],iv::point(6)*offset)),width);
            D[2]=scale(coefficients[3],iv::point(3)*width*width);
            for(std::size_t d=0;d<3;++d)cross_derivatives[q][d]=multiply(projection[q],D[d]);
            const auto first=product(c0,cross_derivatives[q],4,3,true);
            const auto second=product(weighted_y[q],D,4,3);
            for(std::size_t d=0;d<6;++d)
                gradients[q][d].real=iv::point(2)*(first[d].real-tau*S*second[d].real);
        }
        // The midpoint is a genuine path anchor, even when no tap samples it.
        // Insert its zero derivative, preserving sorted UNIQUE half positions.
        auto zero=std::lower_bound(positions.begin(),positions.begin()+count,0);
        std::size_t total=count,zero_index=static_cast<std::size_t>(zero-positions.begin());
        if(zero==positions.begin()+count||*zero!=0) {
            for(auto q=count;q>zero_index;--q) {
                positions[q]=positions[q-1];gradients[q]=gradients[q-1];cross_derivatives[q]=cross_derivatives[q-1];
            }
            positions[zero_index]=0;gradients[zero_index]={};cross_derivatives[zero_index]={};++total;
        }
        CP prefix{},cm{};I cross_real{},cross_imag{};
        const auto column=[&](R distance,R sign) {
            const auto increment=(I{in.period_low,in.period_high}-iv::point(p0))*iv::point(distance);
            RP power{};for(std::size_t d=0;d<6;++d)power[d]=prefix[d].real*iv::point(sign);
            // Zero degree-six POWER coefficient performs exact elevation.
            const auto gradient_controls=iv::bernstein(power);
            for(std::size_t d=0;d<7;++d)controls[d]=controls[d]+iv::point((gradient_controls[d]*increment).hi);
            CP signed_cm=cm;for(std::size_t d=0;d<3;++d)signed_cm[d]=scale(cm[d],iv::point(sign));
            cross_real=cross_real+algebra::component_range<3>(signed_cm,false)*increment;
            cross_imag=cross_imag+algebra::component_range<3>(signed_cm,true)*increment;
        };
        for(std::size_t q=0;q<zero_index;++q) {
            for(std::size_t d=0;d<6;++d)prefix[d]=add(prefix[d],gradients[q][d]);
            for(std::size_t d=0;d<3;++d)cm[d]=add(cm[d],cross_derivatives[q][d]);
            column(R(positions[q+1]-positions[q])/2,-1);
        }
        prefix={};cm={};
        for(auto q=total;q-->zero_index+1;) {
            for(std::size_t d=0;d<6;++d)prefix[d]=add(prefix[d],gradients[q][d]);
            for(std::size_t d=0;d<3;++d)cm[d]=add(cm[d],cross_derivatives[q][d]);
            column(R(positions[q]-positions[q-1])/2,1);
        }
        std::array<I,16> first{},second{},native{};
        for(const auto& term:view.terms) {
            const auto& p=view.primitives[term.primitive];const auto& d=differential[term.primitive];
            const R r=std::abs(R(p.half_symbol)/2)*delta_p;
            const auto weight=iv::point(std::abs(term.weight.real())+std::abs(term.weight.imag()));
            first[term.symbol]=first[term.symbol]+weight*iv::point(r)*iv::point(d.first);
            second[term.symbol]=second[term.symbol]+weight*iv::point(.5L)*iv::point(r)*iv::point(r)*iv::point(d.second);
            const auto rounding=iv::point(native_roundoff)*iv::point(
                std::max(std::abs(segment.low),std::abs(segment.high))+std::abs(p.shift)+r+1);
            native[term.symbol]=native[term.symbol]+weight*(iv::point(2*native_roundoff)*iv::point(d.input_metric)+
                iv::point(2)*rounding*iv::point(d.first));
        }
        I first2{},second2{},native2{};
        for(std::size_t k=0;k<16;++k) {
            first2=first2+first[k]*first[k];second2=second2+second[k]*second[k];native2=native2+native[k]*native[k];
        }
        const auto r0=iv::sqrt_upper(std::max(R(0),algebra::polynomial_range(energy).hi));
        const auto E1=iv::sqrt_upper(first2.hi);
        auto E2=iv::point(iv::sqrt_upper(second2.hi))+iv::point(iv::sqrt_upper(native2.hi));
        const R a=R(in.word.symbol_offsets.back())/2;
        const auto phase=iv::point(a)*(iv::point(in.period_high)*iv::point(half_f)+iv::point(std::abs(fc))*iv::point(delta_p));
        E2=E2+iv::point(std::min(R(2),phase.hi))*(iv::point(r0)+iv::point(E1)+E2);
        const auto op=iv::point(S.hi)*iv::point(std::max(R(in.threshold),1-R(in.threshold)));
        const auto projected=magnitude({cross_real,cross_imag});
        const auto quadratic=(iv::point(1)-tau)*iv::point(projected)*iv::point(projected);
        const auto tail=iv::point(2)*op*(iv::point(r0)+iv::point(E1))*E2+op*E2*E2;
        const auto bound=iv::point(iv::range(controls).hi)+quadratic+tail;
        result.maximum_F_upper=std::max(result.maximum_F_upper,bound.hi);++result.segments;
        R cap=1;
        if(bound.hi<0) {
            const auto norm=iv::point(r0)+iv::point(E1)+E2;
            const auto denominator=iv::point(S.hi)*norm*norm;
            if(!(denominator.lo>0))throw std::runtime_error("General clock target norm is not positive");
            cap=std::min(R(in.threshold),(tau+iv::point(bound.hi)/denominator).hi);
            if(cap<0)throw std::runtime_error("General clock functional cap is inconsistent");
        }
        result.q_upper=std::max(result.segments==1?R(0):result.q_upper,cap);
    }
};

inline Result bound(const Input& in,Work& work,std::stop_token stop={}) {
    iv::require_nearest();
    Result failure;
    if(!in.reference||!std::isfinite(in.low)||!std::isfinite(in.high)||in.low>=in.high||
       in.low<in.reference->low()||in.high>in.reference->high()||
       in.period_low<=0||in.period_low>in.period_high||in.frequency_low>in.frequency_high||
       in.threshold<=0||in.threshold>=1||in.word.count!=16||!in.word.filter_taps||
       !(in.word.filter_taps&1)||in.word.filter_taps>coherent_quiet_filter_taps) {
        failure.reason="unsupported general clock input";return failure;
    }
    try {
        if(work.limits.maximum_blocks>100000||work.limits.maximum_segments>100000)
            throw std::runtime_error("General clock component exceeds its declared geometry cap");
        if(work.seen.capacity()<work.limits.maximum_blocks)work.seen.reserve(work.limits.maximum_blocks);
        if(!in.raw&&std::ranges::all_of(std::span(in.word.weights).first(in.word.filter_taps),
            [](auto weight) {return weight==std::complex<double>{};})) {
            failure.supported=true;failure.q_upper=0;failure.maximum_F_upper=0;
            failure.reason="identically zero frozen projection; raw branch remains mandatory";return failure;
        }
        Context context(in,work);
        const auto read=[&](R origin,R floor,R shift) {
            if(stop.stop_requested())throw std::runtime_error("General clock component cancelled");
            ++work.native_read_calls;
            if(!std::isfinite(floor)||floor!=std::floor(floor)||std::abs(floor)>=0x1p51L)
                throw std::runtime_error("General clock source floor is invalid");
            const auto r=reader(in);const auto n=static_cast<std::int64_t>(floor);
            const auto a=algebra::sample_at(r,n-1),b=algebra::sample_at(r,n),
                c=algebra::sample_at(r,n+1),d=algebra::sample_at(r,n+2);
            const std::array<std::complex<double>,4> p{b,(c-a)/2.,a-2.5*b+2.*c-d/2.,1.5*(b-c)+(d-a)/2.};
            const auto f=static_cast<double>(origin+shift-floor);
            SweepPrimitive out;
            out.polynomial={p[0]+f*(p[1]+f*(p[2]+f*p[3])),p[1]+f*(2.*p[2]+3.*f*p[3]),p[2]+3.*f*p[3],p[3]};
            out.input_l1=std::abs(a.real())+std::abs(a.imag())+std::abs(b.real())+std::abs(b.imag())+
                std::abs(c.real())+std::abs(c.imag())+std::abs(d.real())+std::abs(d.imag());
            out.arithmetic_operations=256;return out;
        };
        const auto native=sweep_quiet_polynomials(in.word,in.raw,context.p0,in.low,in.high,read,
            [&](const SweepSegment& segment,const SweepPolynomialView& view) {
                if(stop.stop_requested())throw std::runtime_error("General clock component cancelled");
                context.visit(segment,view);
            });
        work.native.blocks+=native.blocks;work.native.segments+=native.segments;
        work.native.primitive_rebuilds+=native.primitive_rebuilds;work.native.primitive_updates+=native.primitive_updates;
        work.native.symbol_updates+=native.symbol_updates;work.native.arithmetic_operations+=native.arithmetic_operations;
        context.result.supported=context.result.segments>0;
        context.result.strict=context.result.supported&&context.result.maximum_F_upper<0;
        context.result.reason=context.result.strict?"strict joint functional certificate":"retained general clock ambiguity";
        return context.result;
    } catch(const std::exception& error) {
        ++work.failed_queries;work.last_error=error.what();
        failure.reason=work.exhausted?"general clock work cap":"general clock support or arithmetic unavailable";
        return failure;
    }
}

struct Provider {
    CoherentQuietHistory history;
    std::array<CoherentQuietWord,coherent_quiet_words> words;
    std::uint64_t reference=0;
    CoherentQuietCell initial;
    Work& work;
    R extended_low=0,extended_high=0;
    std::size_t queries=0,angular_only=0,certificates=0,unavailable=0;
    Provider(CoherentQuietHistory h,std::span<const CoherentQuietWord,coherent_quiet_words> w,
        std::uint64_t r,CoherentQuietCell c,Work& budget):history(h),reference(r),initial(c),work(budget) {
        std::ranges::copy(w,words.begin());
        for(const auto& word:words) {
            const R tap=R(word.filter_taps/2)/2;
            extended_low=std::min(extended_low,R(word.first_symbol_offset)-tap);
            extended_high=std::max(extended_high,R(word.first_symbol_offset)+word.symbol_offsets.back()+tap);
        }
        if(!(extended_high>extended_low))throw std::runtime_error("General clock unit has no source span");
    }
    CoherentQuietComponentBounds hook() {
        return {this,[](void* p,std::size_t word,CoherentQuietCell cell,const CoherentQuietCurveCacheView& view) {
            return static_cast<Provider*>(p)->upper(word,cell,view);
        }};
    }
    std::pair<R,R> range(std::size_t word,CoherentQuietCell cell,const CoherentQuietCurveCacheView& view) const {
        const R m=R(words[word].first_symbol_offset)+R(words[word].symbol_offsets.back())/2;
        const auto L=iv::point(extended_high)-iv::point(extended_low);
        const auto u=iv::point(std::abs(m));
        const auto a=iv::point(initial.period_low)*u;
        const auto b=iv::point(cell.period_low)*L-iv::point(initial.period_high)*(L-u);
        const auto c=iv::point(initial.period_high)*u;
        const auto d=iv::point(cell.period_high)*L-iv::point(initial.period_low)*(L-u);
        I increment{std::max(a.lo,b.lo),std::min(c.hi,d.hi)};
        if(m<0)increment=-increment;
        const R displacement=reference>=view.reference_tick?R(reference-view.reference_tick):-R(view.reference_tick-reference);
        const auto x=iv::point(displacement)+I{cell.center_low,cell.center_high}+increment;
        return {x.lo,x.hi};
    }
    std::optional<double> upper(std::size_t word,CoherentQuietCell cell,const CoherentQuietCurveCacheView& view) {
        ++queries;
        if(word>=words.size()||!view.raw) {++unavailable;return {};}
        const auto [low,high]=range(word,cell,view);
        R maximum_offset=0;unsigned maximum_symbol=0;
        for(const auto& current:words) {
            maximum_offset=std::max(maximum_offset,std::max(std::abs(R(current.first_symbol_offset)),
                std::abs(R(current.first_symbol_offset)+current.symbol_offsets.back()))+R(current.filter_taps)/4);
            maximum_symbol=std::max(maximum_symbol,current.symbol_offsets.back());
        }
        const R period=std::midpoint(cell.period_low,cell.period_high);
        constexpr R pi=3.141592653589793238462643383279502884L;
        const bool terminal=(R(cell.center_high)-cell.center_low+
            (R(cell.period_high)-cell.period_low)*maximum_offset)/period<=R(.0625)&&
            (R(cell.frequency_high)-cell.frequency_low)*cell.period_high*maximum_symbol/(2*pi)<=R(.0625);
        R result=0;
        const auto branch=[&](const CoherentQuietCurve* curve,bool raw) -> std::optional<R> {
            if(!curve)return R(0);
            if(low<curve->low()||high>curve->high()||!(low<high))return {};
            R cap=curve->query(low,high);
            if(cap<=R(double(.3))||!terminal) {++angular_only;return cap;}
            Input input{history,view.word,raw,curve,view.reference_tick,low,high,
                initial.period_low,initial.period_high,cell.frequency_low,cell.frequency_high,.3};
            ++certificates;auto proof=bound(input,work);
            if(proof.supported)cap=std::min(cap,proof.q_upper);
            // These are certificate targets matching the EXISTING detector
            // guards, not new physical thresholds or timing hypotheses.
            if(cap>=R(double(.8))&&!work.exhausted) {
                input.threshold=.8;++certificates;proof=bound(input,work);
                if(proof.supported)cap=std::min(cap,proof.q_upper);
            }
            return cap;
        };
        const auto raw=branch(view.raw,true);if(!raw) {++unavailable;return {};}
        result=*raw;
        if(view.filtered) {
            const auto filtered=branch(view.filtered,false);if(!filtered) {++unavailable;return {};}
            result=std::max(result,*filtered);
        }
        return std::min(1.,std::nextafter(double(result),std::numeric_limits<double>::infinity()));
    }
};

struct Path {
    R coherence=0,functional=0;
    std::size_t knot_crossings=0;
};
inline Path path(const Input& in,R center,bool changing) {
    const R p0=in.reference->diagnostics().nominal_period;
    const R period=std::midpoint(in.period_low,in.period_high),fc=std::midpoint(in.frequency_low,in.frequency_high);
    const R middle=R(in.word.symbol_offsets.back())/2;
    std::array<R,maximum_terms+17> positions{},residual{};std::size_t count=1;
    const auto taps=in.raw?std::size_t(1):in.word.filter_taps;
    for(std::size_t k=0;k<16;++k)for(std::size_t j=0;j<taps;++j) {
        if(!in.raw&&in.word.weights[j]==std::complex<double>{})continue;
        positions[count++]=R(in.word.symbol_offsets[k])-middle+(in.raw?R(0):(R(j)-R(taps/2))/2);
    }
    for(std::size_t k=0;k<16;++k)positions[count++]=R(in.word.symbol_offsets[k])-middle;
    std::sort(positions.begin(),positions.begin()+count);
    count=static_cast<std::size_t>(std::unique(positions.begin(),positions.begin()+count)-positions.begin());
    const auto z=static_cast<std::size_t>(std::lower_bound(positions.begin(),positions.begin()+count,0)-positions.begin());
    for(std::size_t i=z+1;i<count;++i) {
        const R rate=changing?R(in.period_low)+(R(in.period_high)-in.period_low)*(i%2?R(.25):R(.75)):period;
        residual[i]=residual[i-1]+(rate-p0)*(positions[i]-positions[i-1]);
    }
    for(auto i=z;i-->0;) {
        const R rate=changing?R(in.period_low)+(R(in.period_high)-in.period_low)*(i%2?R(.25):R(.75)):period;
        residual[i]=residual[i+1]-(rate-p0)*(positions[i+1]-positions[i]);
    }
    const auto r=reader(in);
    const auto value=[&](R source) {
        const auto q=static_cast<std::size_t>(std::lower_bound(positions.begin(),positions.begin()+count,source)-positions.begin());
        if(q>=count||positions[q]!=source)throw std::runtime_error("General clock path source is absent");
        return source*p0+residual[q];
    };
    std::complex<R> cross{};R energy=0,S=0;Path out;
    for(std::size_t k=0;k<16;++k) {
        std::complex<R> y{};const R a=R(in.word.symbol_offsets[k])-middle;
        for(std::size_t j=0;j<taps;++j) {
            const auto weight=in.raw?std::complex<double>(1):in.word.weights[j];if(weight==std::complex<double>{})continue;
            const R source=a+(in.raw?R(0):(R(j)-R(taps/2))/2);
            const R target=center+value(source);
            const auto observed=algebra::native_sample(r,target);
            y+=std::complex<R>(weight.real(),weight.imag())*std::complex<R>(observed.real(),observed.imag());
            out.knot_crossings+=std::floor(target)!=std::floor(center+source*p0);
        }
        const auto known0=in.word.known[k];
        const auto known=std::complex<R>(known0.real(),known0.imag())*std::polar(R(1),fc*value(a));
        cross+=std::conj(known)*y;energy+=std::norm(y);S+=std::norm(known);
    }
    if(!(energy>0&&S>0))throw std::runtime_error("General clock native path has no norm");
    out.coherence=std::norm(cross)/(S*energy);out.functional=std::norm(cross)-R(in.threshold)*S*energy;return out;
}
} // namespace datapump::fast::appraisal::clock_generalized
