#include "fsk_quiet_threshold.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace datapump::fast::detail {
namespace {
using Real=long double;
constexpr auto infinity=std::numeric_limits<Real>::infinity();
constexpr auto epsilon=std::numeric_limits<Real>::epsilon();
constexpr std::size_t maximum_block_dimension=72,maximum_dimension=144;
constexpr unsigned maximum_sweeps=64;
// Round below the exact rational 1/100 rather than accepting binary64's
// microscopically larger nearest representation of 0.01.
const double target_tail=std::nextafter(.01,0.);

Real up(Real value) {return std::nextafter(value,infinity);}
Real down(Real value) {return std::nextafter(value,-infinity);}
double upper_double(Real value) {
    auto result=static_cast<double>(value);
    if(static_cast<Real>(result)<value)result=std::nextafter(result,std::numeric_limits<double>::infinity());
    return result;
}
double lower_double(Real value) {
    auto result=static_cast<double>(value);
    if(static_cast<Real>(result)>value)result=std::nextafter(result,-std::numeric_limits<double>::infinity());
    return result;
}
bool valid_rank(unsigned rank) {return rank>=2&&rank<=18&&rank%4==2;}

// All recurrence quantities are nonnegative. One outward representable step
// encloses each correctly rounded basic operation, including subnormal output.
// In particular an underflowed upper product becomes denorm_min, never zero.
struct Positive {
    Real lo,hi;
    explicit Positive(Real value):lo(value),hi(value) {}
    Positive(Real low,Real high):lo(low),hi(high) {}
};
Positive add(Positive a,Positive b) {
    return {std::max(Real(0),down(a.lo+b.lo)),up(a.hi+b.hi)};
}
Positive multiply(Positive a,Positive b) {
    return {std::max(Real(0),down(a.lo*b.lo)),up(a.hi*b.hi)};
}
Positive divide(Positive a,Positive b) {
    return {std::max(Real(0),down(a.lo/b.hi)),up(a.hi/b.lo)};
}
Positive subtract_positive(Positive a,Positive b) {
    return {down(a.lo-b.hi),up(a.hi-b.lo)};
}
Positive integer_power(Positive base,std::size_t power) {
    Positive result(1);
    while(power) {
        if(power&1U)result=multiply(result,base);
        power>>=1U;
        if(power)base=multiply(base,base);
    }
    return result;
}

// An absolute dot-product error envelope. epsilon is twice the usual unit
// roundoff; 8*(n+2) also covers the following subtraction and norm accumulation.
Real dot_error(std::size_t n,Real absolute_sum) {
    return up(8*static_cast<Real>(n+2)*epsilon*absolute_sum+
        8*static_cast<Real>(n+2)*std::numeric_limits<Real>::denorm_min());
}

struct Spectrum {
    bool bounded=false;
    std::string reason;
    Real error=0;
    unsigned sweeps=0;
    std::size_t rotations=0;
    std::vector<double> lower,upper;
};
Spectrum spectrum(const FskQuietGramBlock& block,unsigned sweep_limit) {
    Spectrum result;
    const auto n=block.dimension;
    if(!n||n>maximum_block_dimension||block.values.size()!=n*n||
       !std::isfinite(block.operator_error_bound)||block.operator_error_bound<0) {
        result.reason="invalid quiet Gram size or operator-error bound";return result;
    }
    Real norm=0;
    for(std::size_t i=0;i<n;++i) {
        Real row=0;
        for(std::size_t j=0;j<n;++j) {
            const auto value=block.values[i*n+j];
            if(!std::isfinite(value)||value!=block.values[j*n+i]) {
                result.reason="quiet Gram must be finite and exactly symmetric";return result;
            }
            row=up(row+std::abs(static_cast<Real>(value)));
        }
        norm=std::max(norm,row);
    }
    if(!(norm>0)||norm>1e6L) {
        result.reason="quiet Gram has zero or unsupported operator scale";return result;
    }
    std::vector<Real> a(block.values.begin(),block.values.end()),v(n*n);
    for(std::size_t i=0;i<n;++i)v[i*n+i]=1;
    const auto off_diagonal=[&] {
        Real residual=0;
        for(std::size_t i=0;i<n;++i) {
            Real row=0;
            for(std::size_t j=0;j<n;++j)if(i!=j)row+=std::abs(a[i*n+j]);
            residual=std::max(residual,row);
        }
        return residual;
    };
    // This is only an iteration stopping criterion. The independent original
    // matrix residual below, not convergence or Jacobi update accuracy, is the
    // authority for the returned eigenvalue bounds.
    const auto tolerance=64*epsilon*norm*static_cast<Real>(n);
    bool converged=off_diagonal()<=tolerance;
    for(unsigned sweep=0;!converged&&sweep<sweep_limit;++sweep) {
        for(std::size_t p=0;p<n;++p)for(std::size_t q=p+1;q<n;++q) {
            const auto apq=a[p*n+q];
            if(apq==0)continue;
            const auto tau=(a[q*n+q]-a[p*n+p])/(2*apq);
            const auto t=std::copysign(Real(1),tau)/(std::abs(tau)+std::hypot(Real(1),tau));
            const auto c=1/std::hypot(Real(1),t),s=t*c;
            if(!std::isfinite(c)||!std::isfinite(s)) {
                result.reason="quiet Gram rotation was nonfinite";return result;
            }
            const auto app=a[p*n+p],aqq=a[q*n+q];
            a[p*n+p]=app-t*apq;a[q*n+q]=aqq+t*apq;
            a[p*n+q]=a[q*n+p]=0;
            for(std::size_t k=0;k<n;++k)if(k!=p&&k!=q) {
                const auto akp=a[k*n+p],akq=a[k*n+q];
                a[k*n+p]=a[p*n+k]=c*akp-s*akq;
                a[k*n+q]=a[q*n+k]=s*akp+c*akq;
            }
            for(std::size_t k=0;k<n;++k) {
                const auto vkp=v[k*n+p],vkq=v[k*n+q];
                v[k*n+p]=c*vkp-s*vkq;v[k*n+q]=s*vkp+c*vkq;
            }
            ++result.rotations;
        }
        ++result.sweeps;
        converged=off_diagonal()<=tolerance;
    }
    if(!converged) {result.reason="quiet Gram Jacobi work limit exhausted";return result;}

    // Certify against the supplied ORIGINAL matrix, independently of the
    // rounded rotations. Let R=A V-V D, delta=||V'V-I||_F. Polar V=U W^(1/2)
    // gives an orthogonal U and
    // ||A-U D U'|| <= ||R||_F sqrt(1+delta)+||A|| delta
    //   +||D|| delta/(1+sqrt(1-delta))*(sqrt(1+delta)+1).
    // Weyl then bounds every ordered eigenvalue by a diagonal value +/- error.
    Real orthogonal_square=0,residual_square=0,diagonal_norm=0;
    for(std::size_t i=0;i<n;++i)diagonal_norm=std::max(diagonal_norm,std::abs(a[i*n+i]));
    for(std::size_t i=0;i<n;++i)for(std::size_t j=0;j<n;++j) {
        Real gram=0,gram_absolute=0,residual=0,residual_absolute=0;
        for(std::size_t k=0;k<n;++k) {
            const auto product=v[k*n+i]*v[k*n+j];
            gram+=product;gram_absolute+=std::abs(product);
            const auto term=static_cast<Real>(block.values[i*n+k])*v[k*n+j];
            residual+=term;residual_absolute+=std::abs(term);
        }
        const auto diagonal_term=v[i*n+j]*a[j*n+j];
        residual-=diagonal_term;residual_absolute+=std::abs(diagonal_term);
        gram-=i==j?1:0;
        const auto g=up(std::abs(gram)+dot_error(n,gram_absolute+1));
        const auto r=up(std::abs(residual)+dot_error(n,residual_absolute));
        orthogonal_square=up(orthogonal_square+up(g*g));
        residual_square=up(residual_square+up(r*r));
    }
    const auto delta=up(std::sqrt(orthogonal_square));
    const auto residual=up(std::sqrt(residual_square));
    if(!std::isfinite(delta)||!std::isfinite(residual)||delta>=.25L) {
        result.reason="quiet Gram orthogonality/residual certificate failed";return result;
    }
    const auto vnorm=up(std::sqrt(up(1+delta)));
    const auto polar_error=up(delta/down(1+down(std::sqrt(down(1-delta)))));
    const auto arithmetic_error=up(up(up(residual*vnorm)+up(norm*delta))+
        up(up(diagonal_norm*polar_error)*up(vnorm+1)));
    result.error=up(arithmetic_error+block.operator_error_bound);
    if(!std::isfinite(result.error)) {result.reason="quiet Gram eigenvalue error is nonfinite";return result;}
    result.lower.reserve(n);result.upper.reserve(n);
    for(std::size_t i=0;i<n;++i) {
        if(a[i*n+i]<-result.error) {
            result.reason="quiet Gram is not positive semidefinite within its error bound";return result;
        }
        result.lower.push_back(std::max(0.,lower_double(down(a[i*n+i]-result.error))));
        result.upper.push_back(std::max(0.,upper_double(up(a[i*n+i]+result.error))));
    }
    std::sort(result.lower.begin(),result.lower.end());
    std::sort(result.upper.begin(),result.upper.end());
    result.bounded=true;return result;
}

struct EigenInterval {Real lower,upper;std::size_t multiplicity=1;};
enum class AlarmSide {lower,upper};
struct ChernoffBound {bool bounded=false;Real squared_upper=1;};

// Square the Chernoff MGF, eliminating fractional powers. Every evaluated
// positive s in the stated pole-free domain supplies a valid bound; finding
// an exact optimum is unnecessary for correctness.
ChernoffBound alarm_chernoff(std::span<const EigenInterval> eigenvalues,
    AlarmSide side,Real ratio,Real s) {
    if(!(s>0)||!std::isfinite(s)||!(ratio>0)||!std::isfinite(ratio))return {};
    Positive product(1);
    for(const auto& eigen:eigenvalues) {
        const auto two_s_upper=multiply(multiply(Positive(2),Positive(s)),Positive(eigen.upper));
        const auto two_s_lower=multiply(multiply(Positive(2),Positive(s)),Positive(eigen.lower));
        const auto pole=side==AlarmSide::upper?two_s_upper:
            divide(multiply(two_s_upper,Positive(ratio)),Positive(8));
        const auto damping=side==AlarmSide::upper?
            divide(multiply(two_s_lower,Positive(ratio)),Positive(8)):two_s_lower;
        const auto positive=subtract_positive(Positive(1),pole);
        if(!(positive.lo>0)||!std::isfinite(positive.hi))return {};
        const auto negative=add(Positive(1),damping);
        const auto one=divide(Positive(1),positive),other=divide(Positive(1),negative);
        const auto factor=side==AlarmSide::upper?
            multiply(one,integer_power(other,8)):multiply(integer_power(one,8),other);
        product=multiply(product,integer_power(factor,eigen.multiplicity));
        if(!std::isfinite(product.hi)||product.hi<0)return {};
    }
    return {true,product.hi};
}

ChernoffBound best_alarm_chernoff(std::span<const EigenInterval> eigenvalues,
    AlarmSide side,Real ratio,std::size_t& evaluations) {
    Real maximum=0;
    for(const auto& eigen:eigenvalues)maximum=std::max(maximum,eigen.upper);
    if(!(maximum>0))return {};
    const auto pole=side==AlarmSide::upper?1/(2*maximum):4/(ratio*maximum);
    if(!std::isfinite(pole)||!(pole>0))return {};
    // This approximate convex log-MGF derivative only locates candidates.
    // The outward product above independently certifies every accepted one.
    const auto derivative=[&](Real s) {
        Real result=0;
        for(const auto& eigen:eigenvalues) {
            const auto value=side==AlarmSide::upper?
                eigen.upper/(1-2*s*eigen.upper)-ratio*eigen.lower/(1+s*ratio*eigen.lower/4):
                ratio*eigen.upper/(1-s*ratio*eigen.upper/4)-eigen.lower/(1+2*s*eigen.lower);
            result+=static_cast<Real>(eigen.multiplicity)*value;
        }
        return result;
    };
    if(!(derivative(0)<0))return {true,1};
    Real low=0,high=pole*(1-std::ldexp(Real(1),-20));
    for(unsigned iteration=0;iteration<64;++iteration) {
        const auto middle=std::midpoint(low,high);
        if(middle==low||middle==high)break;
        if(derivative(middle)<0)low=middle;else high=middle;
    }
    ChernoffBound best;
    for(const auto candidate:{low,std::midpoint(low,high),high}) {
        ++evaluations;
        const auto evaluated=alarm_chernoff(eigenvalues,side,ratio,candidate);
        if(evaluated.bounded&&(!best.bounded||evaluated.squared_upper<best.squared_upper))best=evaluated;
    }
    return best;
}
} // namespace

FskQuietTailBound fsk_quiet_white_tail_upper(std::span<const double> eigenvalues,
    unsigned rank,double ratio) {
    FskQuietTailBound result;
    if(!valid_rank(rank)||eigenvalues.empty()||eigenvalues.size()>maximum_dimension||
       !std::isfinite(ratio)||ratio<0)return result;
    if(ratio==0) {result.bounded=true;return result;}
    const auto n=static_cast<std::size_t>(8*rank);
    std::vector<Positive> powers(n,Positive(0)),coefficients(n,Positive(0));
    Positive c0(1);
    bool positive=false;
    for(const auto lambda:eigenvalues) {
        if(!std::isfinite(lambda)||lambda<0)return result;
        if(lambda==0)continue;
        positive=true;
        // b=q*lambda/4, since K=8. Integer fourth powers avoid a
        // transcendental-function accuracy assumption for c0.
        const auto b=divide(multiply(Positive(ratio),Positive(lambda)),Positive(4));
        const auto denominator=add(Positive(1),b);
        const auto inverse=divide(Positive(1),denominator);
        const auto square=multiply(inverse,inverse);
        c0=multiply(c0,multiply(square,square));
        const auto p=divide(b,denominator);
        auto power=p;
        for(std::size_t l=1;l<n;++l) {
            powers[l]=add(powers[l],multiply(Positive(4),power));
            power=multiply(power,p);
        }
    }
    if(!positive)return result;
    // Store c_k/c_0 so an extremely small c_0 cannot destroy all polynomial
    // terms. With <=144 eigenvalues and n<=144 these coefficients are bounded
    // by binomial(719,143), comfortably inside even binary64's exponent range.
    coefficients[0]=Positive(1);
    Positive sum(1);
    for(std::size_t k=1;k<n;++k) {
        Positive coefficient(0);
        for(std::size_t l=1;l<=k;++l)
            coefficient=add(coefficient,multiply(powers[l],coefficients[k-l]));
        coefficients[k]=divide(coefficient,Positive(static_cast<Real>(k)));
        sum=add(sum,coefficients[k]);
    }
    const auto tail=multiply(c0,sum);
    if(!std::isfinite(tail.hi)||tail.hi<0)return result;
    result.bounded=true;result.upper=std::min(1.,upper_double(tail.hi));return result;
}

FskQuietThreshold fsk_quiet_threshold(const FskQuietGram& gram,unsigned rank,
    FskQuietThresholdOptions options) {
    FskQuietThreshold result;
    result.denominator_eigenvalues_lower.reserve(maximum_dimension);
    result.numerator_norm_upper=gram.numerator_norm_upper;
    result.denominator_scale_lower=gram.denominator_scale_lower;
    if(!valid_rank(rank)||options.jacobi_sweep_limit>maximum_sweeps||
       !std::isfinite(gram.numerator_norm_upper)||gram.numerator_norm_upper<1||
       !std::isfinite(gram.denominator_scale_lower)||gram.denominator_scale_lower<=0||
       gram.denominator_scale_lower>1) {
        result.reason="invalid quiet reference rank, scale or work budget";return result;
    }
    Real trace=0,trace_error=0;
    for(const auto& block:gram.blocks) {
        if(block.dimension>static_cast<std::size_t>(4*rank)) {
            result.reason="quiet Gram exceeds eight public sync projectors";return result;
        }
        auto bound=spectrum(block,options.jacobi_sweep_limit);
        result.jacobi_sweeps+=bound.sweeps;result.jacobi_rotations+=bound.rotations;
        if(!bound.bounded) {result.reason=std::move(bound.reason);return result;}
        result.eigenvalue_error_bound=std::max(result.eigenvalue_error_bound,upper_double(bound.error));
        result.reference_dimension+=block.dimension;
        result.workspace_bytes_upper=std::max(result.workspace_bytes_upper,
            2*block.dimension*block.dimension*sizeof(Real)+
            (bound.lower.capacity()+bound.upper.capacity()+
                result.denominator_eigenvalues_lower.capacity())*sizeof(double));
        for(std::size_t i=0;i<block.dimension;++i)
            trace+=static_cast<Real>(block.values[i*block.dimension+i]);
        trace_error+=block.operator_error_bound*static_cast<Real>(block.dimension);
        for(const auto value:bound.lower)
            result.denominator_eigenvalues_lower.push_back(std::max(0.,
                lower_double(down(static_cast<Real>(value)*gram.denominator_scale_lower))));
    }
    const auto expected=static_cast<Real>(8*rank);
    // Actual inverse-Gram scores may differ from ideal projectors within the
    // supplied norm allowance. Grossly mismatched score/rank inputs fail closed.
    const auto trace_allowance=trace_error+expected*(gram.numerator_norm_upper-1)+
        dot_error(result.reference_dimension,std::abs(trace)+expected);
    if(!std::isfinite(trace)||std::abs(trace-expected)>trace_allowance) {
        result.reason="quiet Gram trace does not match eight declared-rank sync scores";return result;
    }
    result.workspace_bytes_upper=std::max(result.workspace_bytes_upper,
        4*static_cast<std::size_t>(8*rank)*sizeof(Real)+
        result.denominator_eigenvalues_lower.capacity()*sizeof(double));
    const auto tail=[&](double cutoff) {
        ++result.tail_evaluations;
        // Scaling downward keeps the tail upper bound conservative.
        return fsk_quiet_white_tail_upper(result.denominator_eigenvalues_lower,rank,
            std::max(0.,lower_double(down(static_cast<Real>(cutoff)/gram.numerator_norm_upper))));
    };
    double low=0,high=1;
    auto evaluated=tail(high);
    for(unsigned doubling=0;evaluated.bounded&&evaluated.upper>target_tail&&doubling<16;++doubling) {
        low=high;high*=2;evaluated=tail(high);
    }
    if(!evaluated.bounded||evaluated.upper>target_tail) {
        result.reason="quiet reference tail could not be bounded within the cutoff search";return result;
    }
    for(unsigned iteration=0;iteration<56;++iteration) {
        const auto middle=std::midpoint(low,high);
        if(middle==low||middle==high)break;
        const auto tested=tail(middle);
        if(!tested.bounded) {result.reason="quiet reference tail arithmetic failed";return result;}
        if(tested.upper<=target_tail) {high=middle;evaluated=tested;}
        else low=middle;
    }
    result.ratio_cutoff=high;result.white_tail_upper=evaluated.upper;
    result.bounded=true;
    result.reason="one-percent white-noise reference tail; fixed eight OFF cores and two full groups";
    return result;
}

FskReferenceAlarmBounds fsk_reference_alarm_bounds(const FskQuietGram& gram,
    std::size_t maximum_checks,std::size_t raw_core_count,FskQuietThresholdOptions options) {
    FskReferenceAlarmBounds result;
    result.maximum_checks_per_nominal_public_hour=maximum_checks;
    result.raw_core_count=raw_core_count;
    if(!maximum_checks||!raw_core_count||options.jacobi_sweep_limit>maximum_sweeps) {
        result.reason="invalid OFF reference calendar, core size or work budget";return result;
    }
    // Account for integer-to-floating conversion even on platforms whose long
    // double has fewer mantissa bits than size_t. The lower alpha is used.
    const Positive count(std::max(Real(1),down(static_cast<Real>(maximum_checks))),
        up(static_cast<Real>(maximum_checks)));
    const auto alpha=divide(divide(Positive(1),Positive(1000)),multiply(Positive(4),count));
    result.per_tail_budget=lower_double(alpha.lo);
    const auto target=multiply(Positive(result.per_tail_budget),Positive(result.per_tail_budget));
    const auto squared_budget=static_cast<Real>(lower_double(target.lo));
    if(!(squared_budget>0)||!std::isfinite(squared_budget)) {
        result.reason="OFF reference tail budget is not representable";return result;
    }
    std::vector<EigenInterval> eigenvalues;eigenvalues.reserve(maximum_dimension);
    for(const auto& block:gram.blocks) {
        auto bound=spectrum(block,options.jacobi_sweep_limit);
        result.jacobi_sweeps+=bound.sweeps;result.jacobi_rotations+=bound.rotations;
        if(!bound.bounded) {result.reason=std::move(bound.reason);return result;}
        result.eigenvalue_error_bound=std::max(result.eigenvalue_error_bound,upper_double(bound.error));
        result.reference_dimension+=block.dimension;
        result.workspace_bytes_upper=std::max(result.workspace_bytes_upper,
            2*block.dimension*block.dimension*sizeof(Real)+
            (bound.lower.capacity()+bound.upper.capacity())*sizeof(double)+
            eigenvalues.capacity()*sizeof(EigenInterval));
        for(std::size_t i=0;i<block.dimension;++i)
            eigenvalues.push_back({bound.lower[i],bound.upper[i],1});
    }
    // The unchanged raw-power guard consumes the other half of the reference
    // budget. A raw core has identity quadratic form. Aggregate its repeated
    // eigenvalue algebraically; never allocate one entry per PCM sample.
    const std::array raw{EigenInterval{1,1,raw_core_count}};
    ++result.chernoff_evaluations;
    const auto raw_lower=alarm_chernoff(raw,AlarmSide::lower,.5L,4.L/9);
    ++result.chernoff_evaluations;
    const auto raw_upper=alarm_chernoff(raw,AlarmSide::upper,2.L,2.L/9);
    if(!raw_lower.bounded||!raw_upper.bounded||raw_lower.squared_upper>squared_budget||
       raw_upper.squared_upper>squared_budget) {
        result.reason="fixed raw OFF power alarms exceed their white reference budget";return result;
    }
    result.raw_lower_tail_squared_upper=upper_double(raw_lower.squared_upper);
    result.raw_upper_tail_squared_upper=upper_double(raw_upper.squared_upper);

    const auto find_cutoff=[&](AlarmSide side,double& cutoff,double& achieved) {
        const bool upper=side==AlarmSide::upper;
        double failed=1,passed=upper?2:.5;
        auto evaluated=best_alarm_chernoff(eigenvalues,side,passed,result.chernoff_evaluations);
        for(unsigned expansion=0;(!evaluated.bounded||evaluated.squared_upper>squared_budget)&&expansion<32;++expansion) {
            failed=passed;passed=upper?passed*2:passed/2;
            evaluated=best_alarm_chernoff(eigenvalues,side,passed,result.chernoff_evaluations);
        }
        if(!evaluated.bounded||evaluated.squared_upper>squared_budget)return false;
        for(unsigned iteration=0;iteration<56;++iteration) {
            const auto middle=std::midpoint(failed,passed);
            if(middle==failed||middle==passed)break;
            const auto tested=best_alarm_chernoff(eigenvalues,side,middle,result.chernoff_evaluations);
            if(tested.bounded&&tested.squared_upper<=squared_budget) {
                passed=middle;evaluated=tested;
            } else failed=middle;
        }
        cutoff=passed;achieved=upper_double(evaluated.squared_upper);return true;
    };
    if(!find_cutoff(AlarmSide::lower,result.lower_ratio,result.lower_tail_squared_upper)||
       !find_cutoff(AlarmSide::upper,result.upper_ratio,result.upper_tail_squared_upper)) {
        result.reason="OFF spectral reference alarm search could not certify both tails";return result;
    }
    if(!(result.lower_ratio>0&&result.lower_ratio<1&&result.upper_ratio>1)||
       !std::isfinite(result.upper_ratio)) {
        result.reason="OFF spectral reference alarm thresholds are invalid";return result;
    }
    result.bounded=true;
    result.reason="white fixed-geometry reference: four tails total at most 1e-3 per nominal public-calendar hour";
    return result;
}
} // namespace datapump::fast::detail
