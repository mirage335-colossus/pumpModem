#pragma once

#include "fast_coherent_clock_interval.hpp"
#include "fast/coherent_quiet_curve.hpp"
#include "fast/filter_history.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

// Bounded theoretical calculation on actual native cubic observations. This
// owns no decoder, search grid, persistent receiver or operating quiet decision.
namespace datapump::fast::appraisal::clock_threshold {
namespace iv=clock_interval;
using R=long double;
using I=iv::Interval;
using C=iv::ComplexInterval;
using NativeC=std::complex<double>;
using CP=std::array<C,7>;
using RP=std::array<I,7>;
using namespace datapump::fast::detail;

using iv::conjugate;
inline C scale(C a,I b) {return {a.real*b,a.imag*b};}
inline C add(C a,C b) {return {a.real+b.real,a.imag+b.imag};}
inline C subtract(C a,C b) {return {a.real-b.real,a.imag-b.imag};}
inline C multiply(C a,C b) {
    return {a.real*b.real-a.imag*b.imag,a.real*b.imag+a.imag*b.real};
}
inline R abs_upper(I a) {return std::max(std::abs(a.lo),std::abs(a.hi));}
inline R positive_upper(I a) {
    if(!std::isfinite(a.hi)||a.hi<0)throw std::runtime_error("Invalid nonnegative threshold enclosure");
    return a.hi;
}
inline R norm_upper(C a) {
    const auto x=iv::point(abs_upper(a.real)),y=iv::point(abs_upper(a.imag));
    return iv::sqrt_upper(positive_upper(x*x+y*y));
}
template<std::size_t N> inline I polynomial_range(const std::array<I,N>& power) {
    return iv::range(iv::bernstein(power));
}
template<std::size_t N> inline I component_range(const CP& power,bool imaginary) {
    std::array<I,N> out{};
    for(std::size_t i=0;i<N;++i)out[i]=imaginary?power[i].imag:power[i].real;
    return polynomial_range(out);
}
inline C polynomial_value(const CP& p,R x) {
    C out{};
    for(auto i=p.size();i-->0;)out=add(scale(out,iv::point(x)),p[i]);
    return out;
}
inline CP product(const CP& a,const CP& b,unsigned na,unsigned nb,bool conjugate_a=false) {
    CP out{};
    for(unsigned i=0;i<na;++i)for(unsigned j=0;j<nb;++j) {
        const auto x=conjugate_a?conjugate(a[i]):a[i];
        out[i+j]=add(out[i+j],multiply(x,b[j]));
    }
    return out;
}

struct Input {
    CoherentQuietHistory history;
    CoherentQuietWord word;
    const CoherentQuietCurve* reference=nullptr;
    std::uint64_t reference_tick=0;
    R low=0,high=0;
    double period_low=0,period_high=0;
    R phase_error=0;
    // A previously declared affine member of the same relaxed local family.
    R affine_center=0;
    double affine_period=0;
};
struct SegmentResult {
    bool supported=false;
    R low=0,high=0,upper=0,base=0,linear=0,projected_quadratic=0,remainder=0;
    R separate_upper=0,joint_base_linear_upper=0,joint_upper=0;
    R nominal_norm_upper=0,first_order_norm=0,second_order_norm=0,projected_cross=0;
    R target_norm_squared_upper=0,known_energy_upper=0,quantitative_q_upper=1;
};
struct PathResult {
    bool checked=false;
    R coherence=0,functional=0;
    unsigned crossed_knots=0;
};
struct Result {
    bool supported=true,strict_fragment=false;
    std::size_t segments=0,unresolved_segments=0;
    R threshold=.8,maximum_upper=-std::numeric_limits<R>::infinity();
    R maximum_separate_upper=-std::numeric_limits<R>::infinity();
    R maximum_joint_upper=-std::numeric_limits<R>::infinity();
    R quantitative_q_upper=0;
    SegmentResult worst;
    PathResult affine,sign_changing;
};

inline NativeC sample_at(const Input& input,std::int64_t relative) {
    std::uint64_t at=0;
    if(relative<0) {
        if(std::uint64_t(-relative)>input.reference_tick)throw std::runtime_error("Threshold sample precedes native origin");
        at=input.reference_tick-std::uint64_t(-relative);
    } else {
        if(std::uint64_t(relative)>std::numeric_limits<std::uint64_t>::max()-input.reference_tick)
            throw std::runtime_error("Threshold sample overflows native origin");
        at=input.reference_tick+std::uint64_t(relative);
    }
    const auto retained=input.history.past_last_tick>input.history.ring.size()?
        input.history.past_last_tick-input.history.ring.size():0;
    if(input.history.ring.empty()||at<retained||at>=input.history.past_last_tick)
        throw std::runtime_error("Threshold calculation lacks actual observed samples");
    const auto value=input.history.ring[at%input.history.ring.size()];
    if(!std::isfinite(value.real())||!std::isfinite(value.imag()))
        throw std::runtime_error("Threshold calculation has nonfinite observed samples");
    return value;
}
inline NativeC native_sample(const Input& input,R relative) {
    if(!std::isfinite(relative)||std::abs(relative)>=0x1p51L)
        throw std::runtime_error("Threshold path exceeds native coordinates");
    const auto whole=static_cast<std::int64_t>(std::floor(relative));
    (void)sample_at(input,whole-1);(void)sample_at(input,whole+2);
    const auto at=whole<0?input.reference_tick-std::uint64_t(-whole):input.reference_tick+std::uint64_t(whole);
    const auto value=cubic_history_point(input.history.ring,at,double(relative-whole));
    if(!std::isfinite(value.real())||!std::isfinite(value.imag()))
        throw std::runtime_error("Threshold native cubic path was nonfinite");
    return value;
}

struct LocalInputs {
    std::array<CP,16> y{},derivative{};
    std::array<R,16> lever{};
    std::array<I,16> increment{};
    std::array<std::array<int,16>,16> incidence{};
    I known_energy{};
};
inline LocalInputs polynomials(const Input& input,R segment_low,R low,R high) {
    LocalInputs out;
    const auto p0=input.reference->diagnostics().nominal_period;
    if(p0!=32||input.word.count!=16||input.word.filter_taps!=1||input.word.weights[0]!=NativeC(1))
        throw std::runtime_error("Threshold calculator supports only its declared P0=32 identity fixture");
    const auto middle=R(input.word.symbol_offsets.back())/2;
    const auto floor=std::floor(segment_low);
    if(std::abs(floor)>=0x1p50L||low<segment_low||low>high||high-floor>1)
        throw std::runtime_error("Threshold polynomial skipped an existing native knot");
    const auto f=iv::point(low)-iv::point(floor),h=iv::point(high)-iv::point(low);
    const auto f2=f*f,h2=h*h,h3=h2*h;
    for(std::size_t k=0;k<16;++k) {
        if(input.word.symbol_offsets[k]!=k)
            throw std::runtime_error("Threshold calculator requires its declared contiguous sixteen-symbol word");
        const auto a=R(input.word.symbol_offsets[k])-middle;
        out.lever[k]=a;
        const auto shift=a*p0;
        if(shift!=std::floor(shift)||std::abs(shift)>=0x1p50L)
            throw std::runtime_error("Threshold fixture lost its exact integer shifted knots");
        const auto n=static_cast<std::int64_t>(floor+shift);
        const auto A=iv::complex(sample_at(input,n-1)),B=iv::complex(sample_at(input,n));
        const auto C0=iv::complex(sample_at(input,n+1)),D=iv::complex(sample_at(input,n+2));
        const auto c1=scale(subtract(C0,A),iv::point(.5L));
        const auto c2=subtract(add(subtract(A,scale(B,iv::point(2.5L))),scale(C0,iv::point(2))),
            scale(D,iv::point(.5L)));
        const auto c3=add(scale(subtract(B,C0),iv::point(1.5L)),scale(subtract(D,A),iv::point(.5L)));
        auto& y=out.y[k];auto& derivative=out.derivative[k];
        y[0]=add(B,scale(add(c1,scale(add(c2,scale(c3,f)),f)),f));
        y[1]=scale(add(c1,add(scale(c2,iv::point(2)*f),scale(c3,iv::point(3)*f2))),h);
        y[2]=scale(add(c2,scale(c3,iv::point(3)*f)),h2);y[3]=scale(c3,h3);
        derivative[0]=add(c1,add(scale(c2,iv::point(2)*f),scale(c3,iv::point(3)*f2)));
        derivative[1]=scale(add(scale(c2,iv::point(2)),scale(c3,iv::point(6)*f)),h);
        derivative[2]=scale(c3,iv::point(3)*h2);
        const auto known=iv::complex(input.word.known[k]);
        out.known_energy=out.known_energy+multiply(conjugate(known),known).real;
    }
    // Eight real average-rate increments on each side of the actual midpoint.
    // Negative-side physical forward increments enter the sample time with -1.
    for(std::size_t side=0;side<2;++side)for(std::size_t m=0;m<8;++m) {
        const auto column=side*8+m;
        const auto distance=R(m)+.5L;
        const auto delta=m?R(1):R(.5);
        out.increment[column]=(I{R(input.period_low),R(input.period_high)}-iv::point(p0))*iv::point(delta);
        for(std::size_t k=0;k<16;++k)if((side==0&&out.lever[k]<0)||(side==1&&out.lever[k]>0))
            if(std::abs(out.lever[k])>=distance)out.incidence[k][column]=side==0?-1:1;
    }
    return out;
}

// Bounds on actual native cubic derivatives over a checked input interval.
// The second derivative is linear within each source cell; no optimization
// or extra timing lattice is introduced by its two endpoint evaluations.
struct Differential {R first=0,second=0,input_metric=0;};
inline Differential differential(const Input& input,R low,R high) {
    if(!std::isfinite(low)||!std::isfinite(high)||low>high||std::abs(low)>=0x1p50L||std::abs(high)>=0x1p50L)
        throw std::runtime_error("Threshold differential support is invalid");
    Differential out;
    for(auto n=static_cast<std::int64_t>(std::floor(low));n<=static_cast<std::int64_t>(std::floor(high));++n) {
        const auto a=iv::complex(sample_at(input,n-1)),b=iv::complex(sample_at(input,n));
        const auto c=iv::complex(sample_at(input,n+1)),d=iv::complex(sample_at(input,n+2));
        const auto c1=scale(subtract(c,a),iv::point(.5L));
        const auto c2=subtract(add(subtract(a,scale(b,iv::point(2.5L))),scale(c,iv::point(2))),scale(d,iv::point(.5L)));
        const auto c3=add(scale(subtract(b,c),iv::point(1.5L)),scale(subtract(d,a),iv::point(.5L)));
        const auto f=I{std::max(R(0),low-n),std::min(R(1),high-n)};
        const auto first=add(c1,add(scale(c2,iv::point(2)*f),scale(c3,iv::point(3)*f*f)));
        const auto second=add(scale(c2,iv::point(2)),scale(c3,iv::point(6)*f));
        out.first=std::max(out.first,norm_upper(first));out.second=std::max(out.second,norm_upper(second));
        const auto metric=iv::point(norm_upper(a))+iv::point(norm_upper(b))+
            iv::point(norm_upper(c))+iv::point(norm_upper(d));
        out.input_metric=std::max(out.input_metric,metric.hi);
    }
    return out;
}

inline SegmentResult segment_bound(const Input& input,const CoherentQuietCurveInterval& segment,R low,R high) {
    SegmentResult result;result.low=low;result.high=high;
    const R tau=R(double(.8));
    if(!(segment.n_lower>0)||segment.nominal_q>=tau)return result;
    const auto data=polynomials(input,segment.low,low,high);
    const auto S=data.known_energy;
    if(!(S.lo>0))throw std::runtime_error("Threshold known vector has no positive norm");
    CP c0{};RP energy{};
    for(std::size_t k=0;k<16;++k) {
        const auto known=iv::complex(input.word.known[k]);
        for(std::size_t i=0;i<4;++i)c0[i]=add(c0[i],multiply(conjugate(known),data.y[k][i]));
        const auto e=product(data.y[k],data.y[k],4,4,true);
        for(std::size_t i=0;i<7;++i)energy[i]=energy[i]+e[i].real;
    }
    const auto norm_range=polynomial_range(energy);
    const auto r0=iv::sqrt_upper(std::max(R(0),norm_range.hi));
    // Retain the common X dependence of the nominal functional and every
    // real-increment gradient. The existing separate extrema remain below.
    // These are POWER coefficients of degree six on this SAME native segment.
    const auto cross_squared=product(c0,c0,4,4,true);
    RP functional{};
    for(std::size_t i=0;i<7;++i)
        functional[i]=cross_squared[i].real-iv::point(tau)*S*energy[i];
    auto joint_controls=iv::bernstein(functional);
    I linear{},cross_real{},cross_imag{};
    for(std::size_t column=0;column<16;++column) {
        CP cm{},energy_gradient{};
        for(std::size_t k=0;k<16;++k)if(data.incidence[k][column]) {
            CP b{};const auto sign=iv::point(R(data.incidence[k][column]));
            for(std::size_t i=0;i<3;++i)b[i]=scale(data.derivative[k][i],sign);
            const auto known=iv::complex(input.word.known[k]);
            for(std::size_t i=0;i<3;++i)cm[i]=add(cm[i],multiply(conjugate(known),b[i]));
            const auto term=product(data.y[k],b,4,3,true);
            for(std::size_t i=0;i<6;++i)energy_gradient[i]=add(energy_gradient[i],term[i]);
        }
        const auto cross_gradient=product(c0,cm,4,3,true);
        std::array<I,6> gradient{};
        for(std::size_t i=0;i<6;++i)
            gradient[i]=iv::point(2)*(cross_gradient[i].real-iv::point(tau)*S*energy_gradient[i].real);
        const auto support=polynomial_range(gradient)*data.increment[column];
        linear=linear+iv::point(support.hi);
        // Elevate degree FIVE to SIX by zero-padding POWER coefficients,
        // rather than appending a zero Bernstein control. For each control,
        // interval multiplication checks all coefficient/rate endpoint pairs.
        RP gradient_degree_six{};
        std::copy(gradient.begin(),gradient.end(),gradient_degree_six.begin());
        const auto gradient_controls=iv::bernstein(gradient_degree_six);
        for(std::size_t i=0;i<7;++i) {
            const auto control_support=gradient_controls[i]*data.increment[column];
            joint_controls[i]=joint_controls[i]+iv::point(control_support.hi);
        }
        cross_real=cross_real+component_range<3>(cm,false)*data.increment[column];
        cross_imag=cross_imag+component_range<3>(cm,true)*data.increment[column];
    }
    const auto ce=norm_upper({cross_real,cross_imag});
    I first_squared{},remainder_squared{},target_squared{};
    const auto p0=input.reference->diagnostics().nominal_period;
    for(std::size_t k=0;k<16;++k) {
        const auto a=data.lever[k],nominal=a*p0;
        const auto increment=iv::point(a)*I{R(input.period_low),R(input.period_high)};
        const auto residual=increment-iv::point(nominal);
        const auto r=abs_upper(residual);
        const auto rounding=1024*std::numeric_limits<double>::epsilon()*
            (std::max(std::abs(low),std::abs(high))+std::abs(nominal)+abs_upper(increment)+1);
        const auto bounds=differential(input,low+std::min(nominal,increment.lo)-rounding,
            high+std::max(nominal,increment.hi)+rounding);
        const auto e1=iv::point(r)*iv::point(bounds.first);
        const auto e2=iv::point(.5L)*iv::point(r)*iv::point(r)*iv::point(bounds.second);
        const auto target=iv::point(1024*std::numeric_limits<double>::epsilon())*iv::point(bounds.input_metric)+
            iv::point(rounding)*iv::point(bounds.first);
        first_squared=first_squared+e1*e1;remainder_squared=remainder_squared+e2*e2;
        target_squared=target_squared+target*target;
    }
    const auto e1=iv::sqrt_upper(positive_upper(first_squared));
    const auto clock_remainder=iv::sqrt_upper(positive_upper(remainder_squared));
    const auto target_native=iv::sqrt_upper(positive_upper(target_squared));
    auto e2=iv::point(clock_remainder)+iv::point(target_native)+iv::point(segment.native_error);
    const auto phase=std::min(R(2),input.phase_error);
    e2=e2+iv::point(phase)*(iv::point(r0)+iv::point(e1)+e2);
    const auto op=iv::point(S.hi)*iv::point(std::max(tau,1-tau));
    const auto base=iv::point(S.lo)*iv::point(segment.n_lower)*(iv::point(segment.nominal_q)-iv::point(tau));
    const auto quadratic=iv::point(1-tau)*iv::point(ce)*iv::point(ce);
    const auto tail=iv::point(2)*op*(iv::point(r0)+iv::point(e1))*e2+op*e2*e2;
    const auto total=base+linear+quadratic+tail;
    // Nonnegative degree-six Bernstein weights sum to one. Thus the maximum
    // control upper encloses F0(X)+sum_m g_m(X)*d_m for EVERY common X and
    // every real increment vector in its original box, with no new mesh.
    const auto joint_base_linear=iv::range(joint_controls);
    const auto joint_total=iv::point(joint_base_linear.hi)+quadratic+tail;
    result.supported=true;result.upper=std::min(total.hi,joint_total.hi);
    result.separate_upper=total.hi;result.joint_base_linear_upper=joint_base_linear.hi;
    result.joint_upper=joint_total.hi;result.base=base.hi;result.linear=linear.hi;
    result.projected_quadratic=quadratic.hi;result.remainder=tail.hi;
    result.nominal_norm_upper=r0;result.first_order_norm=e1;result.second_order_norm=e2.hi;
    result.projected_cross=ce;
    result.known_energy_upper=S.hi;
    const auto target_norm=iv::point(r0)+iv::point(e1)+e2;
    result.target_norm_squared_upper=(target_norm*target_norm).hi;
    if(result.upper<0) {
        const auto denominator=iv::point(S.hi)*iv::point(result.target_norm_squared_upper);
        const auto q=iv::point(tau)+iv::point(result.upper)/denominator;
        if(q.hi<0)throw std::runtime_error("Threshold margin produced an inconsistent quantitative cap");
        // A tiny proven strict margin can disappear in outward division. The
        // separate strict flag remains valid; its closed numerical cap is tau.
        result.quantitative_q_upper=std::min(tau,q.hi);
    }
    return result;
}

inline PathResult path_value(const Input& input,R center,const std::array<R,16>& residual) {
    const auto p0=input.reference->diagnostics().nominal_period;
    const auto mid=R(input.word.symbol_offsets.back())/2;
    std::complex<R> cross{};R norm=0,S=0;
    PathResult result;result.checked=true;
    for(std::size_t k=0;k<16;++k) {
        const auto a=R(input.word.symbol_offsets[k])-mid;
        const auto baseline=center+a*p0,target=baseline+residual[k];
        const auto native=native_sample(input,target);
        const std::complex<R> y(native.real(),native.imag());
        const auto native_known=input.word.known[k];
        const std::complex<R> s(native_known.real(),native_known.imag());
        cross+=std::conj(s)*y;norm+=std::norm(y);S+=std::norm(s);
        result.crossed_knots+=std::floor(target)!=std::floor(baseline);
    }
    if(!(norm>0&&S>0))throw std::runtime_error("Threshold falsifier has no finite vector norm");
    result.coherence=std::norm(cross)/(S*norm);
    result.functional=std::norm(cross)-R(double(.8))*S*norm;
    return result;
}

inline Result calculate(const Input& input) {
    iv::require_nearest();
    if(!input.reference||!std::isfinite(input.low)||!std::isfinite(input.high)||input.low>input.high||
       input.low<input.reference->low()||input.high>input.reference->high()||
       input.affine_center<input.low||input.affine_center>input.high||
       input.period_low<=0||input.period_low>input.period_high||
       !std::isfinite(input.phase_error)||input.phase_error<0)
        throw std::runtime_error("Invalid threshold calculation input");
    Result result;
    for(const auto& segment:input.reference->intervals())if(segment.high>=input.low&&segment.low<=input.high) {
        const auto low=std::max(segment.low,input.low),high=std::min(segment.high,input.high);
        const auto bound=segment_bound(input,segment,low,high);++result.segments;
        if(!bound.supported) {++result.unresolved_segments;result.supported=false;result.quantitative_q_upper=1;continue;}
        result.quantitative_q_upper=std::max(result.quantitative_q_upper,bound.quantitative_q_upper);
        result.maximum_separate_upper=std::max(result.maximum_separate_upper,bound.separate_upper);
        result.maximum_joint_upper=std::max(result.maximum_joint_upper,bound.joint_upper);
        if(bound.upper>result.maximum_upper) {result.maximum_upper=bound.upper;result.worst=bound;}
    }
    if(!result.segments)throw std::runtime_error("Threshold calculation omitted its full reachable hull");
    result.strict_fragment=result.supported&&result.maximum_upper<0;
    const auto p0=input.reference->diagnostics().nominal_period;
    const auto mid=R(input.word.symbol_offsets.back())/2;
    std::array<R,16> affine{},changing{};
    for(std::size_t k=0;k<16;++k)affine[k]=(R(input.word.symbol_offsets[k])-mid)*(input.affine_period-p0);
    result.affine=path_value(input,input.affine_center,affine);
    R knot=input.low;
    for(const auto& segment:input.reference->intervals())if(segment.low>=input.low&&segment.low<=input.high) {
        knot=segment.low;break;
    }
    std::array<R,16> increment{};
    for(std::size_t side=0;side<2;++side) {
        R sum=0;
        for(std::size_t m=0;m<8;++m) {
            const auto delta=m?R(1):R(.5);
            const auto low=(R(input.period_low)-p0)*delta,high=(R(input.period_high)-p0)*delta;
            increment[side*8+m]=low+(high-low)*(m%2?R(.25):R(.75));
            sum+=increment[side*8+m];
            const auto k=side==0?7-m:8+m;changing[k]=side==0?-sum:sum;
            const auto rate=p0+increment[side*8+m]/delta;
            if(rate<input.period_low||rate>input.period_high)
                throw std::runtime_error("Sign-changing falsifier violated the admitted instantaneous rate");
        }
    }
    result.sign_changing=path_value(input,knot,changing);
    if(!result.sign_changing.crossed_knots)
        throw std::runtime_error("Sign-changing threshold falsifier did not exercise a native knot crossing");
    if(result.supported&&(result.affine.functional>result.maximum_upper||
       result.sign_changing.functional>result.maximum_upper))
        throw std::runtime_error("Threshold interval bound excluded an actual declared path");
    return result;
}
} // namespace datapump::fast::appraisal::clock_threshold
